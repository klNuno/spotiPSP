#include "SpotifyTrack.h"
#include "MercuryManager.h"
#include "Logger.h"
#include "ConfigJSON.h"

SpotifyTrack::SpotifyTrack(std::shared_ptr<MercuryManager> manager, std::shared_ptr<TrackReference> trackReference, uint32_t position_ms, bool isPaused)
    : episode(trackReference->isEpisode), gid(trackReference->gid), format(configMan->format)
{
    this->manager = manager;
    startMs = position_ms;
    paused = isPaused;
    episodeInfo = {};
    trackInfo = {};
    askInformation();
}

void SpotifyTrack::askInformation()
{
    askedAt = AudioChunk::clockMs() | 1;
    mercuryCallback answer = [this](std::unique_ptr<MercuryResponse> res) {
        episode ? episodeInformationCallback(std::move(res)) : trackInformationCallback(std::move(res));
    };
    this->reqSeqNum = this->manager->execute(MercuryType::GET, (episode ? "hm://metadata/3/episode/" : "hm://metadata/3/track/") + bytesToHexString(gid), answer);
}

SpotifyTrack::~SpotifyTrack()
{
    // Both wait for a callback of this track running on the cspot thread,
    // and only drop what this track registered.
    this->manager->unregisterMercuryCallback(this->reqSeqNum);
    this->manager->freeAudioKeyCallback(this);
    pb_release(Track_fields, &this->trackInfo);
    pb_release(Episode_fields, &this->episodeInfo);
}

// Index of the file to stream: the configured bitrate first, then the other
// Vorbis files from the highest down. Some tracks carry only a subset, and an
// empty fileId used to stall playback with no error.
static int pickAudioFile(const AudioFile *files, pb_size_t count, AudioFormat want)
{
    const AudioFormat order[] = {want, AudioFormat_OGG_VORBIS_160,
                                 AudioFormat_OGG_VORBIS_96, AudioFormat_OGG_VORBIS_320};
    auto rate = [](AudioFormat f) { return f == AudioFormat_OGG_VORBIS_96 ? 96 : f == AudioFormat_OGG_VORBIS_160 ? 160 : 320; };
    for (AudioFormat f : order)
    {
        for (int x = 0; x < count; x++)
        {
            if (files[x].format == f){
                CSPOT_LOG(info,"audio bitrate requested=%d selected=%d",rate(want),rate(f));
                return x;
            }
        }
    }
    return -1;
}

// Spotify leaves out what it does not know: a cover, an artist, a name.
static std::string text(const char *s) { return s == nullptr ? "" : s; }
static std::vector<uint8_t> bytes(pb_bytes_array_t *b) { return b == nullptr ? std::vector<uint8_t>() : pbArrayToVector(b); }
static std::string coverUrl(const ImageGroup *covers)
{
    if (covers == nullptr || covers->image_count == 0) return "";
    auto id = bytes(covers->image[0].file_id);
    return id.empty() ? "" : "https://i.scdn.co/image/" + bytesToHexString(id);
}

void SpotifyTrack::unavailable(const char *reason)
{
    CSPOT_LOG(error, "This song cannot play: %s", reason);
    fail(Unavailable);
}

void SpotifyTrack::fail(int code)
{
    if (code != Waiting)
    {
        failed = true;
        // An answer that comes later must not start a song given up.
        this->manager->freeAudioKeyCallback(this);
    }
    if (failedTrackCallback) failedTrackCallback(code);
}

void SpotifyTrack::describe(TrackInfo what)
{
    info = std::move(what);
    described = true;
    if (trackInfoReceived) trackInfoReceived(info);
}

void SpotifyTrack::start(uint32_t position_ms, bool isPaused)
{
    startMs = position_ms;
    paused = isPaused;
    if (described && trackInfoReceived) trackInfoReceived(info);
    if (audioStream == nullptr) return;
    if (startMs) audioStream->seekMs(startMs);
    // A copy: the player may take this song and delete it before the call returns.
    auto loaded = loadedTrackCallback;
    loaded();
}

bool SpotifyTrack::countryListContains(char *countryList, char *country)
{
    uint16_t countryList_length = strlen(countryList);
    for (int x = 0; x < countryList_length; x += 2)
    {
        if (countryList[x] == country[0] && countryList[x + 1] == country[1])
        {
            return true;
        }
    }
    return false;
}

bool SpotifyTrack::canPlayTrack(int altIndex)
{
    const Track &version = altIndex < 0 ? trackInfo : trackInfo.alternative[altIndex];
    for (int x = 0; x < version.restriction_count && manager->countryCode[0]; x++)
    {
        auto &rule = version.restriction[x];
        if (rule.countries_allowed != nullptr) return countryListContains(rule.countries_allowed, manager->countryCode);
        if (rule.countries_forbidden != nullptr) return !countryListContains(rule.countries_forbidden, manager->countryCode);
    }
    return true;
}

void SpotifyTrack::trackInformationCallback(std::unique_ptr<MercuryResponse> response)
{
    if (this->fileId.size() != 0)
        return;
    askedAt = 0;
    if (response->parts.empty() || response->parts[0].empty()) return unavailable("Spotify does not know it");

    pb_release(Track_fields, &trackInfo);
    trackInfo = {};
    pbDecode(trackInfo, Track_fields, response->parts[0]);

    CSPOT_LOG(info, "Track name: %s", text(trackInfo.name).c_str());
    CSPOT_LOG(info, "Track duration: %d", trackInfo.duration);
    CSPOT_LOG(debug, "trackInfo.restriction.size() = %d", trackInfo.restriction_count);

    // Said even of a song that cannot play: the screen names what is refused.
    describe({
        .name = text(trackInfo.name),
        .album = text(trackInfo.album.name),
        .artist = trackInfo.artist_count > 0 ? text(trackInfo.artist[0].name) : "",
        .imageUrl = coverUrl(&trackInfo.album.cover_group),
        .duration = trackInfo.duration,
        .gid = bytesToHexString(bytes(trackInfo.gid)),
    });

    // Some songs have their files on another version only.
    bool allowed = false;
    for (int i = -1; i < int(trackInfo.alternative_count) && this->fileId.empty(); i++)
    {
        if (!canPlayTrack(i)) continue;
        allowed = true;
        const Track &version = i < 0 ? trackInfo : trackInfo.alternative[i];
        int file = pickAudioFile(version.file, version.file_count, format);
        if (file < 0) continue;
        this->fileId = bytes(version.file[file].file_id);
        this->keyId = bytes(version.gid);
        this->length = version.duration > 0 ? version.duration : trackInfo.duration;
        if (i >= 0) CSPOT_LOG(info, "Playing alternative %d", i);
    }
    if (this->fileId.empty()) return unavailable(allowed ? "no Vorbis file" : "not in this country");
    wantsKey = true;
    update();
}

void SpotifyTrack::episodeInformationCallback(std::unique_ptr<MercuryResponse> response)
{
    if (this->fileId.size() != 0)
        return;
    askedAt = 0;
    CSPOT_LOG(debug, "Got to episode");
    if (response->parts.empty() || response->parts[0].empty()) return unavailable("Spotify does not know it");
    pb_release(Episode_fields, &episodeInfo);
    episodeInfo = {};
    pbDecode(episodeInfo, Episode_fields, response->parts[0]);

    CSPOT_LOG(info, "--- Episode name: %s", text(episodeInfo.name).c_str());

    // TODO: option to set file quality
    for (int x = 0; x < episodeInfo.audio_count; x++)
    {
        if (episodeInfo.audio[x].format == AudioFormat_OGG_VORBIS_96)
        {
            this->fileId = bytes(episodeInfo.audio[x].file_id);
            break; // If file found stop searching
        }
    }

    describe({
        .name = text(episodeInfo.name),
        .album = "",
        .artist = "",
        .imageUrl = coverUrl(episodeInfo.covers),
        .duration = episodeInfo.duration,
    });

    if (this->fileId.empty()) return unavailable("no Vorbis file");
    this->keyId = bytes(episodeInfo.gid);
    this->length = episodeInfo.duration;
    wantsKey = true;
    update();
}

void SpotifyTrack::update()
{
    // Signed: | 1 below may put it a millisecond ahead.
    if (askedAt && int32_t(AudioChunk::clockMs() - askedAt) > KEY_PATIENCE_MS)
    {
        askedAt = 0;
        if (!this->manager->isConnected()) return;   // the song is loaded again once the link is back
        CSPOT_LOG(error, "No answer about %s", described ? "the audio key" : "the song");
        if (!failedTrackCallback || ++keyRefusals > 3) return fail(Silent);
        if (!described)
        {
            this->manager->unregisterMercuryCallback(this->reqSeqNum);
            return askInformation();
        }
        wantsKey = true;
    }
    if (!wantsKey) return;
    wantsKey = false;   // the answer may come at once
    askedAt = AudioChunk::clockMs() | 1;
    audioKeyCallback answer = [this](bool given, std::vector<uint8_t> res) { keyAnswered(given, res); };
    if (this->manager->requestAudioKey(keyId, fileId, answer, this)) return;
    wantsKey = true;
    askedAt = 0;
    // Not for the moment that groups a burst of skips.
    if (!waitTold && failedTrackCallback && this->manager->keyRest() > 1000)
    {
        waitTold = true;
        fail(Waiting);
    }
}

void SpotifyTrack::keyAnswered(bool given, const std::vector<uint8_t> &answer)
{
    askedAt = 0;
    if (given)
    {
        CSPOT_LOG(info, "Successfully got audio key!");
        this->audioStream = std::make_unique<ChunkedAudioStream>(this->fileId, std::vector<uint8_t>(answer.begin() + 4, answer.end()), length, this->manager, startMs, paused);
        if (loadedTrackCallback) loadedTrackCallback();
        return;
    }
    int code = ntohs(extract<uint16_t>(answer, 4));
    CSPOT_LOG(error, "Error while fetching audiokey, error code: %d", code);
    // Too many keys: the manager says when. Nobody waits for a prepared song.
    if (code == Refused || !failedTrackCallback || ++keyRefusals > 3) return fail(code);
    if (code != 2) this->manager->restKeys(500);
    wantsKey = true;
    update();
}
