#include "Player.h"
#include "Logger.h"
#include "ConfigJSON.h"
#include "TaskPriority.h"

// #include <valgrind/memcheck.h>

// ov_read returns at most one Vorbis block, 1024 frames at 44.1 kHz.
static constexpr size_t PCM_BLOCK = 4096;

Player::Player(std::shared_ptr<MercuryManager> manager, std::shared_ptr<AudioSink> audioSink): bell::Task("player", 10 * 1024, -2, 1)
{
    this->audioSink = audioSink;
    this->manager = manager;
    startTask();
}

// currentTrackMutex guards currentTrack: the player task deletes it when a
// track ends while the spirc thread pauses, seeks or cancels it. Upstream
// declared the mutex and never took it.
// The buttons are for the latest song: a loaded one waits a moment for the
// player task to pick it up.
void Player::onStream(const std::function<void(ChunkedAudioStream &)> &act)
{
    this->nextTrackMutex.lock();
    currentTrackMutex.lock();
    SpotifyTrack *track = nextTrack != nullptr && nextTrack->loaded ? nextTrack : currentTrack;
    if (track != nullptr && track->audioStream != nullptr) act(*track->audioStream);
    currentTrackMutex.unlock();
    this->nextTrackMutex.unlock();
}

void Player::pause()
{
    onStream([](ChunkedAudioStream &stream) { stream.setPaused(true); });
}

void Player::play()
{
    onStream([](ChunkedAudioStream &stream) { stream.setPaused(false); });
}

void Player::setVolume(uint32_t volume)
{
    this->volume = (volume / (double)MAX_VOLUME) * 255;

    // Calculate and cache log volume value
    auto vol = 255 - this->volume;
    uint32_t value = (log10(255 / ((float)vol + 1)) * 105.54571334);
    if (value >= 254) value = 256;
    logVolume = value << 8; // *256

    // Pass volume event to the sink if volume is sink-handled
    if (!this->audioSink->softwareVolumeControl)
    {
        this->audioSink->volumeChanged(volume);
    }
}

void Player::seekMs(size_t positionMs)
{
    onStream([=](ChunkedAudioStream &stream) { stream.seekMs(positionMs); });
}

void Player::feedPCM(uint8_t *data, size_t len)
{
    // Simple digital volume control alg
    // @TODO actually extract it somewhere
    if (this->audioSink->softwareVolumeControl)
    {
        int16_t* psample;
        int32_t temp;
        psample = (int16_t*)(data);
        size_t half_len = len / 2;
        for (uint32_t i = 0; i < half_len; i++)
        {
            // Offset data for unsigned sinks
            if (this->audioSink->usign)
            {
                temp = ((int32_t)psample[i] + 0x8000) * logVolume;
            }
            else
            {
                temp = ((int32_t)psample[i]) * logVolume;
            }
            psample[i] = (temp >> 16) & 0xFFFF;
        }
    }

    this->audioSink->feedPCMFrames(data, len);
}

void Player::runTask()
{
    // bell::Task ignores priorities off ESP32. The PCM output then lowers this
    // one while its buffer is comfortable.
    setTaskPriority(TaskPriority::Decode);
    uint8_t *pcmOut = (uint8_t *) malloc(PCM_BLOCK);
    std::scoped_lock lock(this->runningMutex);
    this->isRunning = true;
    while (isRunning)
    {
        // Looked at under the lock: a skip may be deleting this very track.
        SpotifyTrack *ready = nullptr;
        uint32_t load = 0;
        {
            std::unique_lock<std::mutex> nextLock(this->nextTrackMutex);
            this->nextTrackCv.wait(nextLock, [this]() {
                return !this->isRunning.load() || (this->nextTrack != nullptr && this->nextTrack->loaded);
            });
            if (!this->isRunning.load()) break;
            ready = this->nextTrack;
            load = loads;
            currentTrackMutex.lock();
            currentTrack = ready;
            this->nextTrack = nullptr;
            currentTrackMutex.unlock();
        }
        if (ready != nullptr)
        {
            try {
                currentTrack->audioStream->startPlaybackLoop(pcmOut, PCM_BLOCK);
            } catch (const std::exception &e) {
                CSPOT_LOG(error, "Audio stream failed: %s", e.what());
                if (loadFailedCallback) loadFailedCallback(load, -1);
            }
            // Deleted outside the lock: the destructor waits for a Mercury
            // callback on the cspot thread, which may be taking this lock in
            // cancelCurrentTrack.
            currentTrackMutex.lock();
            SpotifyTrack *finished = currentTrack;
            currentTrack = nullptr;
            currentTrackMutex.unlock();
            delete finished;
        }
    }
    free(pcmOut);
}

void Player::stop() {
    CSPOT_LOG(info, "Trying to stop");
    {
        std::lock_guard<std::mutex> nextLock(this->nextTrackMutex);
        this->isRunning = false;
    }
    this->nextTrackCv.notify_all();
    cancelCurrentTrack();
    std::scoped_lock lock(this->runningMutex);
    delete this->nextTrack;
    this->nextTrack = nullptr;
    prepare(nullptr);
    this->isRunning = false;
    CSPOT_LOG(info, "Track cancelled");
    cancelCurrentTrack();
    CSPOT_LOG(info, "Stopping player");
}

void Player::cancelCurrentTrack()
{
    currentTrackMutex.lock();
    if (currentTrack != nullptr)
    {
        if (currentTrack->audioStream != nullptr)
        {
            currentTrack->audioStream->cancel();
        }
    }
    currentTrackMutex.unlock();
}

uint32_t Player::dropLoad()
{
    // The track being replaced is deleted outside nextTrackMutex: its
    // destructor waits for its Mercury callback, which takes that mutex in
    // loadedTrackCallback. Skipping fast used to delete it under the callback
    // (use after free in the audio key callback).
    this->nextTrackMutex.lock();
    SpotifyTrack *replaced = this->nextTrack;
    this->nextTrack = nullptr;
    uint32_t load = ++loads;
    this->nextTrackMutex.unlock();
    delete replaced;
    return load;
}

void Player::update()
{
    this->nextTrackMutex.lock();
    SpotifyTrack *track = this->nextTrack != nullptr && !this->nextTrack->loaded ? this->nextTrack : nullptr;
    this->nextTrackMutex.unlock();
    // Not under the lock, which its callbacks take. Until it is loaded, only
    // this thread deletes it.
    if (track != nullptr) track->update();
}

static bool same(const SpotifyTrack &track, const std::vector<uint8_t> &gid)
{
    return track.format == configMan->format && track.gid == gid;
}

void Player::prepare(const TrackRef *next)
{
    auto gid = next != nullptr && next->gid != nullptr ? pbArrayToVector(next->gid) : std::vector<uint8_t>();
    if (prepared != nullptr && !same(*prepared, gid))
    {
        delete prepared;
        prepared = nullptr;
    }
    if (gid.empty()) return;
    if (prepared != nullptr) return prepared->update();
    bool settled = false;
    currentTrackMutex.lock();
    if (currentTrack != nullptr) settled = currentTrack->audioStream->settled();
    currentTrackMutex.unlock();
    // A key it may not even use: not one of those that are counted.
    if (!settled || manager->keyRest() || !manager->isConnected()) return;
    prepared = new SpotifyTrack(manager, std::make_shared<TrackReference>(const_cast<TrackRef *>(next)), 0, true);
}

void Player::handleLoad(std::shared_ptr<TrackReference> trackReference, std::function<bool()> trackLoadedCallback, uint32_t position_ms, bool isPaused)
{
    std::lock_guard<std::mutex> guard(loadTrackMutex);

    pcmDataCallback framesCallback = [=](uint8_t *frames, size_t len) {
        this->feedPCM(frames, len);
     };

    uint32_t load = dropLoad();
    SpotifyTrack *track = prepared;
    prepared = nullptr;
    if (track != nullptr && (track->failed || !same(*track, trackReference->gid)))
    {
        delete track;
        track = nullptr;
    }
    if (track == nullptr) track = new SpotifyTrack(this->manager, trackReference, position_ms, isPaused);
    track->trackInfoReceived = this->trackChanged;
    track->failedTrackCallback = [this, track, load](int code) {
        this->nextTrackMutex.lock();
        bool current = this->nextTrack == track;
        this->nextTrackMutex.unlock();
        if (current && loadFailedCallback) loadFailedCallback(load, code);
    };
    track->loadedTrackCallback = [this, framesCallback, trackLoadedCallback, track, load]() {
        this->nextTrackMutex.lock();
        bool current = this->nextTrack == track;   // not replaced while its key was on the way
        this->nextTrackMutex.unlock();
        if (!current) return;
        track->audioStream->setPaused(trackLoadedCallback());

        // Before the new song is offered: the player task may take it at once.
        cancelCurrentTrack();
        bool notify = false;
        this->nextTrackMutex.lock();
        if (this->nextTrack == track)
        {
            track->audioStream->streamFinishedCallback = [this, load, stream = track->audioStream.get()]() {
                stream->sounded ? endOfFileCallback(load) : loadFailedCallback(load, SpotifyTrack::Silent);
            };
            track->audioStream->audioSink = this->audioSink;
            track->audioStream->pcmCallback = framesCallback;
            track->loaded = true;
            notify = true;
        }
        this->nextTrackMutex.unlock();
        if (notify) this->nextTrackCv.notify_one();
    };
    this->nextTrackMutex.lock();
    this->nextTrack = track;
    this->nextTrackMutex.unlock();
    track->start(position_ms, isPaused);
}
