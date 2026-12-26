#include "SpotifyTrack.h"
#include "unistd.h"
#include "MercuryManager.h"
#include "Logger.h"
#include "ConfigJSON.h"

SpotifyTrack::SpotifyTrack(std::shared_ptr<MercuryManager> manager, std::shared_ptr<TrackReference> trackReference, uint32_t position_ms, bool isPaused)
{
    this->manager = manager;
    this->fileId = std::vector<uint8_t>();
    episodeInfo = {};
    trackInfo = {};

    mercuryCallback trackResponseLambda = [=](std::unique_ptr<MercuryResponse> res) {
        this->trackInformationCallback(std::move(res), position_ms, isPaused);
    };

    mercuryCallback episodeResponseLambda = [=](std::unique_ptr<MercuryResponse> res) {
        this->episodeInformationCallback(std::move(res), position_ms, isPaused);
    };

    if (trackReference->isEpisode)
    {
        this->reqSeqNum = this->manager->execute(MercuryType::GET, "hm://metadata/3/episode/" + bytesToHexString(trackReference->gid), episodeResponseLambda);
    }
    else
    {
        this->reqSeqNum = this->manager->execute(MercuryType::GET, "hm://metadata/3/track/" + bytesToHexString(trackReference->gid), trackResponseLambda);
    }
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
    if (failedTrackCallback) failedTrackCallback(Unavailable);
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
    if(altIndex < 0)
    {
        for (int x = 0; x < trackInfo.restriction_count; x++)
        {
            if (trackInfo.restriction[x].countries_allowed != nullptr)
            {
                return countryListContains(trackInfo.restriction[x].countries_allowed, manager->countryCode);
            }

            if (trackInfo.restriction[x].countries_forbidden != nullptr)
            {
                return !countryListContains(trackInfo.restriction[x].countries_forbidden, manager->countryCode);
            }
        }
    }
    else
    {
        for (int x = 0; x < trackInfo.alternative[altIndex].restriction_count; x++)
        {
            if (trackInfo.alternative[altIndex].restriction[x].countries_allowed != nullptr)
            {
                return countryListContains(trackInfo.alternative[altIndex].restriction[x].countries_allowed, manager->countryCode);
            }

            if (trackInfo.alternative[altIndex].restriction[x].countries_forbidden != nullptr)
            {
                return !countryListContains(trackInfo.alternative[altIndex].restriction[x].countries_forbidden, manager->countryCode);
            }
        }
    }
    return true;
}

void SpotifyTrack::trackInformationCallback(std::unique_ptr<MercuryResponse> response, uint32_t position_ms, bool isPaused)
{
    if (this->fileId.size() != 0)
        return;
    if (response->parts.empty() || response->parts[0].empty()) return unavailable("Spotify does not know it");

    pb_release(Track_fields, &trackInfo);
    trackInfo = {};
    pbDecode(trackInfo, Track_fields, response->parts[0]);

    CSPOT_LOG(info, "Track name: %s", text(trackInfo.name).c_str());
    CSPOT_LOG(info, "Track duration: %d", trackInfo.duration);
    CSPOT_LOG(debug, "trackInfo.restriction.size() = %d", trackInfo.restriction_count);

    int altIndex = -1;
    bool playable = true;
    while (playable && !canPlayTrack(altIndex))
    {
        altIndex++;
        CSPOT_LOG(info, "Trying alternative %d", altIndex);
        playable = altIndex < trackInfo.alternative_count;
    }

    // Said even of a song that cannot play: the screen names what is refused.
    if (trackInfoReceived != nullptr)
    {
        auto gid = bytes(trackInfo.gid);
        TrackInfo simpleTrackInfo = {
            .name = text(trackInfo.name),
            .album = text(trackInfo.album.name),
            .artist = trackInfo.artist_count > 0 ? text(trackInfo.artist[0].name) : "",
            .imageUrl = coverUrl(&trackInfo.album.cover_group),
            .duration = trackInfo.duration,
            .gid = bytesToHexString(gid),
        };

        trackInfoReceived(simpleTrackInfo);
    }
    if (!playable) return unavailable("not in this country");

    const Track &version = altIndex < 0 ? trackInfo : trackInfo.alternative[altIndex];
    auto trackId = bytes(version.gid);
    int file = pickAudioFile(version.file, version.file_count, configMan->format);
    if (file >= 0) this->fileId = bytes(version.file[file].file_id);
    if (this->fileId.empty()) return unavailable("no Vorbis file");

    this->requestAudioKey(this->fileId, trackId, trackInfo.duration, position_ms, isPaused);
}

void SpotifyTrack::episodeInformationCallback(std::unique_ptr<MercuryResponse> response, uint32_t position_ms, bool isPaused)
{
    if (this->fileId.size() != 0)
        return;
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

    if (trackInfoReceived != nullptr)
    {
        TrackInfo simpleTrackInfo = {
            .name = text(episodeInfo.name),
            .album = "",
            .artist = "",
            .imageUrl = coverUrl(episodeInfo.covers),
            .duration = episodeInfo.duration,

        };

        trackInfoReceived(simpleTrackInfo);
    }

    if (this->fileId.empty()) return unavailable("no Vorbis file");
    this->requestAudioKey(this->fileId, bytes(episodeInfo.gid), episodeInfo.duration, position_ms, isPaused);
}

void SpotifyTrack::requestAudioKey(std::vector<uint8_t> fileId, std::vector<uint8_t> trackId, int32_t trackDuration, uint32_t position_ms, bool isPaused)
{
    audioKeyCallback audioKeyLambda = [=](bool success, std::vector<uint8_t> res) {
        if (success)
        {
            CSPOT_LOG(info, "Successfully got audio key!");
            auto audioKey = std::vector<uint8_t>(res.begin() + 4, res.end());
            this->audioStream = std::make_unique<ChunkedAudioStream>(this->fileId, audioKey, trackDuration, this->manager, position_ms, isPaused);
            loadedTrackCallback();
        }
        else
        {
            auto code = ntohs(extract<uint16_t>(res, 4));
            CSPOT_LOG(error, "Error while fetching audiokey, error code: %d", code);
            if (++audioKeyFailures < 3) {
                CSPOT_LOG(info, "Retrying audio key (%u/2)", audioKeyFailures);
                usleep(200000);
                requestAudioKey(fileId, trackId, trackDuration, position_ms, isPaused);
            } else if (failedTrackCallback) {
                failedTrackCallback(code);
            }
        }
    };

    this->manager->requestAudioKey(trackId, fileId, audioKeyLambda, this);
}
