#ifndef PLAYER_H
#define PLAYER_H

#include <vector>
#include <string>
#include <functional>
#include <atomic>
#include <condition_variable>
#include <mutex>

#include "Utils.h"
#include "MercuryManager.h"
#include "TrackReference.h"
#include "Session.h"
#include "SpotifyTrack.h"
#include "AudioSink.h"
#include "Task.h"

class Player : public bell::Task {
private:
    std::shared_ptr<MercuryManager> manager;
    SpotifyTrack *currentTrack = nullptr;
    SpotifyTrack *nextTrack = nullptr;
    // What should come after currentTrack: its key and the head of its file.
    // Only the thread of the commands knows it.
    SpotifyTrack *prepared = nullptr;
    std::shared_ptr<AudioSink> audioSink;
    std::mutex loadTrackMutex;
    std::mutex nextTrackMutex;
    std::condition_variable nextTrackCv;
    WrappedMutex currentTrackMutex;
    void runTask();

public:
    Player(std::shared_ptr<MercuryManager> manager, std::shared_ptr<AudioSink> audioSink);
    // Changes with every load asked for or given up. The two callbacks below say
    // which one they are about: a later one, started meanwhile, makes them void.
    uint32_t loads = 0;
    std::function<void(uint32_t load)> endOfFileCallback;            // on the player thread
    std::function<void(uint32_t load, int code)> loadFailedCallback; // on either thread
    int volume = 255;
    uint32_t logVolume;
    std::atomic<bool> isRunning = false;
    trackChangedCallback trackChanged;
    std::mutex runningMutex;

    void setVolume(uint32_t volume);
    void handleLoad(std::shared_ptr<TrackReference> track, std::function<bool()> trackLoadedCallback, uint32_t position_ms, bool isPaused);
    void pause();
    void cancelCurrentTrack();
    void onStream(const std::function<void(ChunkedAudioStream &)> &act);
    // Gives up the song that loads, if any. Returns the number of the next load.
    uint32_t dropLoad();
    // Call often: the song that loads may be waiting for a key.
    void update();
    // Call often, with the song that will follow, or nullptr. Fetches its start
    // while the network is free, and gives it up when another one is to follow.
    void prepare(const TrackRef *next);
    void seekMs(size_t positionMs);
    void feedPCM(uint8_t *data, size_t len);
    void play();
    void stop();

};

#endif
