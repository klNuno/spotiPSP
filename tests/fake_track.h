// Stands in for MercuryManager.h, Session.h and SpotifyTrack.h: a song loads
// when the test sends its key and ends when the test says so.
#pragma once
#include "MercuryResponse.h"
#include "TimeProvider.h"
#include "TrackReference.h"
#include "ConfigJSON.h"
#include "AudioSink.h"
#include "WrappedMutex.h"
#include "ConstantParameters.h"
#include <atomic>
#include <cmath>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <thread>
#include <unistd.h>
#define usleep(us) std::this_thread::yield()   // the player's idle wait, too slow for thousands of skips

typedef std::function<void(std::unique_ptr<MercuryResponse>)> mercuryCallback;
typedef std::function<void(uint8_t *, size_t)> pcmDataCallback;
enum class MercuryType { SUB, SEND };

// The queue and the frames sent to Spotify belong to the thread that runs the
// commands. Set when another one touches them.
inline const std::thread::id commands = std::this_thread::get_id();
inline std::atomic<bool> trespassed{false};
inline void onCommandThread() { if (std::this_thread::get_id() != commands) trespassed = true; }

struct MercuryManager {
    std::shared_ptr<TimeProvider> timeProvider = std::make_shared<TimeProvider>();
    static inline mercuryCallback frames;   // what the account's other devices say comes through here
    uint64_t execute(MercuryType, std::string, mercuryCallback &, mercuryCallback &subscription) { onCommandThread(); frames = subscription; return 0; }
    static inline int told = 0, index = -1; // frames sent, and the song in the last one
    static inline bool stalled = false;     // the network takes nothing
    bool flush() { return !stalled; }
    void wake() {}
    static inline uint32_t rest = 0;        // no key for that long
    static inline int bursts = 0;
    uint32_t keyRest() { return rest; }
    void restKeys(uint32_t) { bursts++; }
    bool isConnected() { return true; }
    static inline bool active = false;      // what this one last told them: it has the sound
    uint64_t execute(MercuryType, std::string, mercuryCallback &, mercuryParts &parts) {
        onCommandThread();
        Frame frame = Frame_init_zero;
        pbDecode(frame, Frame_fields, parts[0]);
        active = frame.device_state.is_active;
        told++;
        index = int(frame.state.playing_track_index);
        pb_release(Frame_fields, &frame);
        return 0;
    }
};

struct TrackInfo { std::string name, album, artist, imageUrl; int duration; std::string gid; };
typedef std::function<void(TrackInfo &)> trackChangedCallback;

struct ChunkedAudioStream {
    static inline std::atomic<ChunkedAudioStream *> playing{nullptr};
    static inline std::atomic<bool> holding{false};     // the player task is busy with the song given up
    static inline std::atomic<bool> ahead{false};       // enough of the song is there
    bool settled() const { return ahead; }
    std::vector<uint8_t> gid;
    uint32_t startMs;
    std::atomic<bool> isPaused, cancelled{false}, ended{false}, sounded{true};
    std::atomic<int> soughtMs{-1};
    std::function<void()> streamFinishedCallback;
    std::shared_ptr<AudioSink> audioSink;
    pcmDataCallback pcmCallback;
    ChunkedAudioStream(std::vector<uint8_t> gid, uint32_t startMs, bool paused) : gid(gid), startMs(startMs), isPaused(paused) {}
    void setPaused(bool p) { isPaused = p; }
    void cancel() { cancelled = true; }
    void seekMs(uint32_t ms) { soughtMs = int(ms); }
    void startPlaybackLoop(uint8_t *, size_t) {
        playing = this;
        while ((!cancelled && !ended) || holding) std::this_thread::yield();
        playing = nullptr;
        if (!cancelled) streamFinishedCallback();
    }
};

struct SpotifyTrack {
    static constexpr int Unavailable = -2, Waiting = -3, Silent = -4;
    static inline std::atomic<SpotifyTrack *> newest{nullptr};
    static inline std::recursive_mutex callbackMutex;   // MercuryManager's: held while key() runs, awaited by the destructor
    std::vector<uint8_t> gid;
    AudioFormat format = configMan->format;
    uint32_t startMs;
    bool paused;
    std::atomic<bool> loaded{false}, failed{false};
    void update() { onCommandThread(); }
    void start(uint32_t ms, bool isPaused) {
        startMs = ms; paused = isPaused;
        if (audioStream) { audioStream->startMs = ms; loadedTrackCallback(); }
    }
    std::function<void()> loadedTrackCallback;
    std::function<void(int)> failedTrackCallback;
    std::unique_ptr<ChunkedAudioStream> audioStream;
    trackChangedCallback trackInfoReceived;
    SpotifyTrack(std::shared_ptr<MercuryManager>, std::shared_ptr<TrackReference> track, uint32_t ms, bool paused)
        : gid(track->gid), startMs(ms), paused(paused) {
        onCommandThread();
        std::lock_guard<std::recursive_mutex> guard(callbackMutex);
        asked.insert(this);
        newest = this;
    }
    ~SpotifyTrack() { std::lock_guard<std::recursive_mutex> guard(callbackMutex); asked.erase(this); }
    static inline std::set<SpotifyTrack *> asked;
    static inline int count = 0;
    const int made = ++count;
    // A key for a song given up finds nobody: its request went with it.
    static void lateKey(SpotifyTrack *track) {
        std::lock_guard<std::recursive_mutex> guard(callbackMutex);
        if (asked.count(track)) track->key();
    }
    void key() {
        std::lock_guard<std::recursive_mutex> guard(callbackMutex);
        audioStream = std::make_unique<ChunkedAudioStream>(gid, startMs, paused);
        if (loadedTrackCallback) loadedTrackCallback();
    }
};
