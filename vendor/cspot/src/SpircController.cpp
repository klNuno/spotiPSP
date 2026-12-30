#include "SpircController.h"
#include "ConfigJSON.h"
#include "Logger.h"
#include "SpotifyTrack.h"
#include <cstring>

// The account is told the whole queue, about 10 KB for a hundred songs.
static constexpr std::chrono::milliseconds TELL_EVERY{250};
// A song that is still silent after this can be asked for again.
static constexpr std::chrono::seconds LOAD_PATIENCE{15};
// Songs asked for closer than this are a burst of skips: only the one it stops
// on costs a key.
static constexpr uint32_t BURST_MS = 600;
// Songs without sound cost a key each, those that are withdrawn only a question.
static constexpr int SILENT_IN_ROW = 3, UNAVAILABLE_IN_ROW = 20;

SpircController::SpircController(std::shared_ptr<MercuryManager> manager,
                                 std::string username,
                                 std::shared_ptr<AudioSink> audioSink) {

    this->manager = manager;
    this->player = std::make_unique<Player>(manager, audioSink);
    this->state = std::make_unique<PlayerState>(manager->timeProvider);
    this->username = username;

    player->endOfFileCallback = [this](uint32_t load) { post(load, [this] { songEnded(); }); };
    player->loadFailedCallback = [this](uint32_t load, int code) { post(load, [this, code] { loadFailed(code); }); };
    player->setVolume(configMan->volume);
    subscribe();
}

SpircController::~SpircController() {
}

void SpircController::post(uint32_t load, std::function<void()> event) {
    std::lock_guard<std::mutex> guard(eventsMutex);
    events.push_back([this, load, event = std::move(event)] {
        if (load == player->loads) event();   // else a skip came first
    });
    manager->wake();
}

void SpircController::update() {
    std::vector<std::function<void()>> ready;
    {
        std::lock_guard<std::mutex> guard(eventsMutex);
        ready.swap(events);
    }
    for (auto &event : ready) event();
    player->update();
    if (!loading) player->prepare(stopped ? nullptr : state->following(repeatQueue && !queueContinues && !lastRound, lastRound));

    // Not while the last word is still waiting for the network.
    auto now = std::chrono::steady_clock::now();
    if (!untold || now - toldAt < TELL_EVERY || !manager->flush()) return;
    untold = false;
    toldAt = now;
    sendCmd(MessageType_kMessageTypeNotify);
}

void SpircController::songEnded() {
    silentInRow = unavailableInRow = 0;
    previousIndex = state->innerFrame.state.playing_track_index;
    goOn();
}

void SpircController::goOn() {
    // nextTrack() wraps to index 0 and pauses at the end of the queue.
    if (state->nextTrack(lastRound)) {
        loadTrack(0, pauseAsked, true);
    } else if (queueContinues) {
        askMore();
    } else if (repeatQueue && !lastRound) {
        loadTrack(0, pauseAsked, true);
    } else {
        stopped = true;
        sendEvent(CSpotEventType::QUEUE_END);
        notify();
    }
}

// The app sends the next part of a long list, or says endQueue().
void SpircController::askMore() {
    asksMore = true;
    queueEnded();
}

void SpircController::endQueue() {
    if (!asksMore) return;   // a song was asked for since
    asksMore = false;
    stopped = true;
    sendEvent(CSpotEventType::QUEUE_END);
    notify();
}

void SpircController::loadFailed(int code) {
    if (code == SpotifyTrack::Waiting) return sendEvent(CSpotEventType::LOAD_WAITS);
    loading = false;
    // The music goes on without it, but not through the whole queue. Only a song
    // asked for says why it is silent.
    if (code == SpotifyTrack::Silent && ++silentInRow < SILENT_IN_ROW) return goOn();
    if (code == SpotifyTrack::Unavailable && followsSong && ++unavailableInRow < UNAVAILABLE_IN_ROW) return goOn();
    previousIndex = state->innerFrame.state.playing_track_index;
    flushAudio();
    setPause(true);
    stopped = true;
    sendEvent(CSpotEventType::LOAD_FAILED, code);
}

void SpircController::subscribe() {
    mercuryCallback responseLambda = [=](std::unique_ptr<MercuryResponse> res) {
        // this->trackInformationCallback(std::move(res));
        sendCmd(MessageType_kMessageTypeHello);
        CSPOT_LOG(debug, "Sent kMessageTypeHello!");
    };
    mercuryCallback subLambda = [=](std::unique_ptr<MercuryResponse> res) {
        if (!res->parts.empty()) this->handleFrame(res->parts[0]);
    };

    manager->execute(MercuryType::SUB,
                     "hm://remote/user/" + this->username + "/", responseLambda,
                     subLambda);
}

void SpircController::setPause(bool isPaused, bool notifyPlayer) {
    if (!isPaused && !state->innerFrame.state.track_count) return;   // nothing was chosen yet
    pauseAsked = isPaused;
    // Playing again after yieldPlayback: claim the active slot back, so Spotify
    // stops the device that took it.
    if (!isPaused && !state->isActive()) state->setActive(true);
    if (!isPaused && stopped) {
        loadTrack();
        notify();
        return;
    }
    sendEvent(CSpotEventType::PLAY_PAUSE, isPaused);
    if (isPaused) {
        CSPOT_LOG(debug, "External pause command");
        if (notifyPlayer) player->pause();
        state->setPlaybackState(PlaybackState::Paused);
    } else {
        CSPOT_LOG(debug, "External play command");
        if (notifyPlayer) player->play();
        state->setPlaybackState(PlaybackState::Playing);
    }
    notify();
}

void SpircController::yieldPlayback() {
    state->setActive(false);
    setPause(true);
}

void SpircController::playToggle() {
    bool paused = loading ? pauseAsked.load()
                          : state->innerFrame.state.status == PlayStatus_kPlayStatusPause;
    setPause(!paused);
}

void SpircController::adjustVolume(int by) {
    if (state->innerFrame.device_state.has_volume) {
        int volume = state->innerFrame.device_state.volume + by;
        if (volume < 0) volume = 0;
        else if (volume > MAX_VOLUME) volume = MAX_VOLUME;
        setVolume(volume);
    }
}

void SpircController::setVolume(int volume) {
    setRemoteVolume(volume);
    player->setVolume(volume);
    configMan->save();
}

void SpircController::setRemoteVolume(int volume) {
    state->setVolume(volume);
    notify();
}

// A skip asked by a user (here or on another device): stop the current track and
// its buffered audio now instead of letting them play while the next one loads.
// The end of a track takes endOfFileCallback instead and stays gapless.
// So does a song still loading: past the end of the queue nothing replaces it,
// and it started the queue again once loaded.
void SpircController::skipTo() {
    player->dropLoad();
    loading = false;
    player->cancelCurrentTrack();
    flushAudio();
}

// X pressed again on a song that takes a few seconds to come started it over
// each time, from the first request.
bool SpircController::aboutToPlay(const pb_bytes_array_t *gid) {
    auto &s = state->innerFrame.state;
    if (!fromStart || followsSong || stopped || !gid || s.playing_track_index >= s.track_count || (!loading && heard())) return false;
    if (std::chrono::steady_clock::now() - loadedAt > LOAD_PATIENCE) return false;
    auto own = s.track[s.playing_track_index].gid;
    return own && own->size == gid->size && memcmp(own->bytes, gid->bytes, gid->size) == 0;
}

// Once stopped, R and L start from the song shown: the queue is back on its
// first one.
void SpircController::backToShown() {
    if (stopped && previousIndex >= 0) state->innerFrame.state.playing_track_index = previousIndex;
}

void SpircController::moveQueue(int by) {
    queueMoving = true;
    pauseAsked = false;
    queueMoves(by);
}

void SpircController::nextSong() {
    if (queueMoving) return moveQueue(1);
    if (asksMore) return;   // a skip already led to the end, the app says what comes in a moment
    skipTo();
    backToShown();
    // "Repeat this track" holds at its end, not against a skip.
    int left = state->innerFrame.state.playing_track_index;
    if (state->nextTrack(true)) {
        loadTrack();
        return notify();
    }
    previousIndex = left;   // still the song shown
    if (queueContinues) {
        pauseAsked = false;
        askMore();
    } else if (repeatQueue && !lastRound) {
        loadTrack();
    } else {
        stopped = true;
        sendEvent(CSpotEventType::QUEUE_END);
    }
    notify();
}

void SpircController::prevSong() {
    backToShown();
    auto &s = state->innerFrame.state;
    uint32_t left = s.playing_track_index;
    if (queueMoving || (left == 0 && queueFollows)) return moveQueue(-1);
    state->prevTrack();
    if (s.playing_track_index == left && s.track_count && aboutToPlay(s.track[left].gid)) return;
    skipTo();
    loadTrack();
    notify();
}

void SpircController::seekPrevious(uint32_t positionMs, bool paused) {
    if (previousIndex < 0) return;
    skipTo();
    state->innerFrame.state.playing_track_index = previousIndex;
    loadTrack(positionMs, paused);
    state->updatePositionMs(positionMs);
    notify();
}

void SpircController::queueReplaced(bool continues, bool before) {
    queueContinues = continues;
    queueFollows = before;
    queueMoving = false;
    previousIndex = -1;
}

void SpircController::handleFrame(std::vector<uint8_t> &data) {
    pb_release(Frame_fields, &state->remoteFrame);
    pbDecode(state->remoteFrame, Frame_fields, data);
#ifdef SPOTIPSP_DEVKIT
    if(state->remoteFrame.typ==MessageType_kMessageTypeLoad){
        FILE *f=fopen("spirc-load.bin","wb");if(f){fwrite(data.data(),1,data.size(),f);fclose(f);}
        auto before=pbEncode(Frame_fields,&state->innerFrame);
        f=fopen("spirc-before.bin","wb");if(f){fwrite(before.data(),1,before.size(),f);fclose(f);}
    }
#endif

    // Every spirc device of the account gets every frame: a phone that loads
    // a song on the PC sends it to all of them. Upstream cspot ran them all,
    // so the Vita played what was meant for the PC and took it over. Like
    // librespot, act only on frames from another device that name this one
    // or nobody.
    const char *self = state->innerFrame.ident != NULL ? state->innerFrame.ident : "";
    const char *from = state->remoteFrame.ident != NULL ? state->remoteFrame.ident : "";
    std::string to;
    bool forUs = state->remoteFrame.recipient_count == 0;
    for (pb_size_t i = 0; i < state->remoteFrame.recipient_count; i++) {
        const char *r = state->remoteFrame.recipient[i];
        if (r == NULL) continue;
        if (!to.empty()) to += ",";
        to += std::string(r).substr(0, 8);
        if (strcmp(r, self) == 0) forUs = true;
    }
    bool mine = strcmp(from, self) == 0;
    CSPOT_LOG(info, "spirc frame %d from %.8s to [%s] active=%d%s", (int) state->remoteFrame.typ, from,
              to.c_str(), (int) state->remoteFrame.device_state.is_active,
              mine || !forUs ? ", ignored" : "");
    if (mine || !forUs) return;

    switch (state->remoteFrame.typ) {
    case MessageType_kMessageTypeNotify: {
        CSPOT_LOG(debug, "Notify frame");
        // Pause the playback if another player took control
        if (state->isActive() &&
            state->remoteFrame.device_state.is_active &&
            !state->saidBefore(state->remoteFrame.device_state)) {
            yieldPlayback();
        }
        break;
    }
    case MessageType_kMessageTypeSeek: {
        CSPOT_LOG(info, "Seek command");
        seek(state->remoteFrame.position);
        break;
    }
    case MessageType_kMessageTypeVolume:
        sendEvent(CSpotEventType::VOLUME, (int) state->remoteFrame.volume);
        setVolume(state->remoteFrame.volume);
        break;
    case MessageType_kMessageTypePause:
        setPause(true);
        break;
    case MessageType_kMessageTypePlay:
        setPause(false);
        break;
    case MessageType_kMessageTypeNext:
        sendEvent(CSpotEventType::NEXT);
        nextSong();
        break;
    case MessageType_kMessageTypePrev:
        sendEvent(CSpotEventType::PREV);
        prevSong();
        break;
    case MessageType_kMessageTypeLoad: {
        CSPOT_LOG(info, "Load frame!");
        if (!state->remoteFrame.state.track_count) break;

        state->setActive(true);
        skipTo();
        queueReplaced(false, false);   // a phone's queue, not the app's long list

        // Every sane person on the planet would expect std::move to work here.
        // And it does... on every single platform EXCEPT for ESP32 for some
        // reason. For which it corrupts memory and makes printf fail. so yeah.
        // its cursed.
        state->updateTracks();

        // bool isPaused = (state->remoteFrame.state->status.value() ==
        // PlayStatus::kPlayStatusPlay) ? false : true;
        loadTrack(state->remoteFrame.state.position_ms,
                  state->remoteFrame.state.status != PlayStatus_kPlayStatusPlay);
        state->updatePositionMs(state->remoteFrame.state.position_ms);
        reportQueue();

        this->notify();
        break;
    }
    case MessageType_kMessageTypeReplace: {
        CSPOT_LOG(debug, "Got replace frame!");
        state->updateTracks();
        queueReplaced(false, false);
        reportQueue();
        this->notify();
        break;
    }
    case MessageType_kMessageTypeShuffle: {
        CSPOT_LOG(debug, "Got shuffle frame");
        state->setShuffle(state->remoteFrame.state.shuffle);
        queueReplaced(false, false);
        reportQueue();
        this->notify();
        break;
    }
    case MessageType_kMessageTypeRepeat: {
        CSPOT_LOG(debug, "Got repeat frame");
        state->setRepeat(state->remoteFrame.state.repeat);
        this->notify();
        break;
    }
    default:
        break;
    }
}

// spotify:track:<22 base62 chars> -> the 16-byte big-endian gid. Returns an
// empty vector for anything else (episodes, local files, bad input).
static std::vector<uint8_t> trackGid(const std::string &uri) {
    static const std::string header = "spotify:track:";
    static const char alphabet[] =
        "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
    if (uri.compare(0, header.size(), header) != 0) return {};
    std::string id = uri.substr(header.size());
    if (id.size() != 22) return {};
    std::vector<uint8_t> gid(16, 0);
    for (char c : id) {
        const char *pos = strchr(alphabet, c);
        if (pos == NULL || pos - alphabet >= 62) return {};  // strchr also finds the terminator
        uint32_t carry = static_cast<uint32_t>(pos - alphabet);
        for (int i = 15; i >= 0; i--) {
            carry += gid[i] * 62u;
            gid[i] = carry & 0xFF;
            carry >>= 8;
        }
        if (carry != 0) return {};
    }
    return gid;
}

void SpircController::reportQueue() {
    if (!queueTaken) return;
    std::vector<std::vector<uint8_t>> gids;
    auto &s = state->innerFrame.state;
    for (pb_size_t i = 0; i < s.track_count; i++) {
        auto gid = s.track[i].gid;
        gids.push_back(gid ? std::vector<uint8_t>(gid->bytes, gid->bytes + gid->size) : std::vector<uint8_t>());
    }
    queueTaken(std::move(gids), s.playing_track_index);
}

bool SpircController::queueTracks(const std::vector<std::string> &uris,
                                  const std::string &contextUri, uint32_t index) {
    std::vector<std::pair<std::string, std::vector<uint8_t>>> tracks;
    uint32_t start = 0;
    for (size_t i = 0; i < uris.size(); i++) {
        auto gid = trackGid(uris[i]);
        if (gid.empty()) continue;
        if (i == index) start = tracks.size();
        tracks.push_back({uris[i], gid});
    }
    if (tracks.empty()) {
        CSPOT_LOG(error, "queue: no playable track");
        return false;
    }

    // Build the queue in remoteFrame and let updateTracks copy it, the same
    // path a Load frame from a phone takes.
    pb_release(Frame_fields, &state->remoteFrame);
    memset(&state->remoteFrame, 0, sizeof(Frame));
    state->remoteFrame.has_state = true;
    State &rs = state->remoteFrame.state;
    rs.track = (TrackRef *) calloc(tracks.size(), sizeof(TrackRef));
    rs.track_count = tracks.size();
    for (size_t i = 0; i < tracks.size(); i++) {
        const auto &gid = tracks[i].second;
        rs.track[i].gid = (pb_bytes_array_t *) malloc(PB_BYTES_ARRAY_T_ALLOCSIZE(gid.size()));
        rs.track[i].gid->size = gid.size();
        memcpy(rs.track[i].gid->bytes, gid.data(), gid.size());
        rs.track[i].uri = strdup(tracks[i].first.c_str());
        rs.track[i].context = strdup(contextUri.c_str());
    }
    rs.context_uri = strdup(contextUri.c_str());
    rs.has_playing_track_index = true;
    rs.playing_track_index = start;
    return true;
}

void SpircController::updateQueue(const std::vector<std::string> &uris,
                                  const std::string &contextUri, bool continues, bool before) {
    auto &s = state->innerFrame.state;
    if (s.track_count == 0 || s.playing_track_index >= s.track_count) return;
    auto playing = s.track[s.playing_track_index].gid;
    uint32_t index = 0;
    for (size_t i = 0; playing && i < uris.size(); i++) {
        auto gid = trackGid(uris[i]);
        if (gid.size() == playing->size && memcmp(gid.data(), playing->bytes, gid.size()) == 0) { index = i; break; }
    }
    if (!queueTracks(uris, contextUri, index)) return;
    queueReplaced(continues, before);
    state->updateTracks();
    notify();
}

void SpircController::playTracks(const std::vector<std::string> &uris,
                                 const std::string &contextUri, uint32_t index,
                                 bool continues, bool follows, bool before) {
    if (!queueTracks(uris, contextUri, index)) return;
    queueReplaced(continues, before);
    state->setActive(true);
    auto &asked = state->remoteFrame.state;
    if (!follows && aboutToPlay(asked.track[asked.playing_track_index].gid)) {
        state->updateTracks();
        if (loading ? pauseAsked.load() : state->innerFrame.state.status == PlayStatus_kPlayStatusPause) setPause(false);
        notify();
        return;
    }
    if (!follows) skipTo();
    state->updateTracks();
    state->updatePositionMs(0);
    loadTrack(0, follows && pauseAsked, follows);
    notify();
}

void SpircController::seek(uint32_t positionMs) {
    if (loading) {
        loadTrack(positionMs, pauseAsked, followsSong);   // there is no stream to move yet
    } else {
        fromStart = false;
        sendEvent(CSpotEventType::SEEK, (int) positionMs);
        player->seekMs(positionMs);
    }
    state->updatePositionMs(positionMs);
    flushAudio();
    notify();
}

void SpircController::setShuffle(bool shuffle) {
    if (state->innerFrame.state.track_count == 0) return;
    state->setShuffle(shuffle);
    notify();
}

void SpircController::setRepeat(int mode) {
    // PlayerState's repeat flag replays the current track; the queue repeat
    // lives here.
    repeatQueue = (mode == 1);
    state->setRepeat(mode == 2);
    notify();
}

void SpircController::reloadAfterReconnect() {
    player->prepare(nullptr);   // its answers went with the link
    if (!loading) return;
    CSPOT_LOG(info, "Reconnected during a load, loading the track again");
    loadTrack(loadPositionMs, pauseAsked, followsSong);
}

void SpircController::loadTrack(uint32_t position_ms, bool isPaused, bool follows) {
    if (!state->innerFrame.state.track_count) return;   // L before any song was chosen
    sendEvent(CSpotEventType::LOAD, (int) position_ms);
    state->setPlaybackState(PlaybackState::Loading);
    pauseAsked = isPaused;
    stopped = asksMore = false;
    followsSong = follows;
    loading = true;
    loadPositionMs = position_ms;
    fromStart = position_ms == 0;
    auto now = std::chrono::steady_clock::now();
    if (!follows) {
        silentInRow = unavailableInRow = 0;
        if (now - loadedAt < std::chrono::milliseconds(BURST_MS)) manager->restKeys(BURST_MS);
    }
    loadedAt = now;
    std::function<bool()> loadedLambda = [=]() {
        // Loading finished, notify that playback started. What was asked while
        // it loaded, pause or play, holds.
        bool paused = pauseAsked;
        loading = false;
        setPause(paused, false);
        sendEvent(CSpotEventType::PLAYBACK_START);
        return paused;
    };

    player->handleLoad(state->getCurrentTrack(), loadedLambda, position_ms,
                       isPaused);
}

// update() tells it. Each press used to send the queue, twice when a song
// started, on the thread that answers the next press.
void SpircController::notify() {
    untold = true;
}

void SpircController::sendEvent(CSpotEventType eventType, std::variant<TrackInfo, int, bool> data) {
    if (eventHandler != nullptr) {
        CSpotEvent event = {
            .eventType = eventType,
            .data = data,
        };

        eventHandler(event);
    }
}

void SpircController::setEventHandler(cspotEventHandler callback) {
    this->eventHandler = callback;

    player->trackChanged = ([this](TrackInfo &track) {
            TrackInfo info;
            info.album = track.album;
            info.artist = track.artist;
            info.imageUrl = track.imageUrl;
            info.name = track.name;
            info.duration = track.duration;
            info.gid = track.gid;
            this->sendEvent(CSpotEventType::TRACK_INFO, info);
    });
}

void SpircController::stopPlayer() { this->player->stop(); }

void SpircController::sendCmd(MessageType typ) {
    // Serialize current player state
    auto encodedFrame = state->encodeCurrentFrame(typ);

    mercuryCallback responseLambda = [=](std::unique_ptr<MercuryResponse> res) {
    };
    auto parts = mercuryParts({encodedFrame});
    this->manager->execute(MercuryType::SEND,
                           "hm://remote/user/" + this->username + "/",
                           responseLambda, parts);
}
