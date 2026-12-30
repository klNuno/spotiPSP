#ifndef SPIRCCONTROLLER_H
#define SPIRCCONTROLLER_H

#include <vector>
#include <string>
#include <functional>
#include "Utils.h"
#include "MercuryManager.h"
#include "Session.h"
#include "PlayerState.h"
#include "SpotifyTrack.h"
#include "ConstantParameters.h"
#include "Player.h"
#include "ConfigJSON.h"
#include <cassert>
#include <variant>
#include <atomic>
#include <chrono>

enum class CSpotEventType {
    PLAY_PAUSE,
    VOLUME,
    TRACK_INFO,
    NEXT,
    PREV,
    SEEK,
	LOAD,
    PLAYBACK_START,
    LOAD_FAILED,
    LOAD_WAITS,   // for a key: Spotify gave too many in a row
    QUEUE_END
};

struct CSpotEvent {
    CSpotEventType eventType;
    std::variant<TrackInfo, int, bool> data;
};

typedef std::function<void(CSpotEvent&)> cspotEventHandler;

class SpircController {
private:
    std::shared_ptr<MercuryManager> manager;
    std::string username;
    bool firstFrame = true;
    bool repeatQueue = false;
    bool queueContinues = false;   // the app has more of the list after this queue
    bool queueFollows = false;     // and songs before it
    bool queueMoving = false;      // it was asked for them
    bool asksMore = false;         // or for more, no answer yet
    std::atomic<int> previousIndex{-1};   // last song heard to its end, or left at the end of the queue; -1 once the queue is replaced
    // PlayerState reports "paused" for every loading track, so a toggle during a
    // load reads these instead. What was asked last also holds for the songs that
    // follow by themselves.
    std::atomic<bool> loading{false};
    std::atomic<bool> pauseAsked{false};
    std::atomic<bool> stopped{false};   // the queue ended or its song failed: play loads the current one
    uint32_t loadPositionMs = 0;   // arguments of the running load, for reloadAfterReconnect
    bool fromStart = false;   // the song loads, or plays, from its first note
    std::chrono::steady_clock::time_point loadedAt, toldAt;   // when the load began, and the account was told
    bool untold = false;   // something changed since
    int silentInRow = 0, unavailableInRow = 0;   // songs nobody asked for, since the last one that played
    bool followsSong = false;   // the running load comes after a song that ended, nobody asked for it
    std::unique_ptr<Player> player;
    std::unique_ptr<PlayerState> state;
    std::shared_ptr<AudioSink> audioSink;
    std::shared_ptr<ConfigJSON> config;

    cspotEventHandler eventHandler;
    void sendCmd(MessageType typ);
    void notify();
	void sendEvent(CSpotEventType eventType, std::variant<TrackInfo, int, bool> data = 0);
    void handleFrame(std::vector<uint8_t> &data);
    void loadTrack(uint32_t position_ms = 0, bool isPaused = 0, bool follows = false);
    void skipTo();
    bool aboutToPlay(const pb_bytes_array_t *gid);
    // The queue belongs to the thread that runs the commands. The player ends a
    // song on its own thread and leaves the rest to update().
    std::mutex eventsMutex;
    std::vector<std::function<void()>> events;
    void post(uint32_t load, std::function<void()> event);
    void songEnded();
    void goOn();
    void askMore();
    void backToShown();
    void moveQueue(int by);
    void loadFailed(int code);
    void queueReplaced(bool continues, bool before);
    bool queueTracks(const std::vector<std::string> &uris, const std::string &contextUri, uint32_t index);
    void reportQueue();
public:
    /**
     * @brief Drops the PCM already queued in the sink
     *
     * The sink buffers about 3 s; without this a skip or a seek kept playing
     * the old audio until the buffer drained.
     */
    std::function<void()> flushAudio = []() {};

    /**
     * @brief Whether any sound came out since the last flushAudio()
     */
    std::function<bool()> heard = []() { return true; };

    /**
     * @brief Runs on the cspot thread when a queue from playTracks(..., true)
     * runs out (end of its last track, or next on it): the app then sends the
     * next part of its list. Repeat-all does not wrap such a queue.
     */
    std::function<void()> queueEnded = []() {};

    /**
     * @brief The app's other answer to queueEnded: there is no more, the queue ends
     */
    void endQueue();

    /**
     * @brief The queue plays to its end and stops there, whatever repeats and
     * whoever asked for it, this app or a phone. Of the thread of the commands.
     */
    bool lastRound = false;

    /**
     * @brief The other way: back (-1) from the first track of a queue that has
     * songs before it. The app then sends the queue from the one before. A skip
     * that comes sooner than this queue is told too, forward (+1) or back.
     */
    std::function<void(int)> queueMoves = [](int) {};

    /**
     * @brief Another device sent its own queue: the tracks' gids, and the one
     * that plays. Runs on the cspot thread.
     */
    std::function<void(std::vector<std::vector<uint8_t>>, uint32_t)> queueTaken = nullptr;

    SpircController(std::shared_ptr<MercuryManager> manager, std::string username, std::shared_ptr<AudioSink> audioSink);
    ~SpircController();
    void subscribe();

    /**
     * @brief Goes on after a song that ended or failed, and tells the account what changed.
     * Call often, on the thread of the commands.
     */
    void update();

    /**
     * @brief Loads the current track again if a load was running (cspot thread)
     *
     * Its metadata or audio key request may have gone out on the link that
     * died, and that answer never comes: the track then never started.
     */
    void reloadAfterReconnect();

    /** 
     * @brief Pauses / Plays current song
     *
     * Calling this function will pause or resume playback, setting the 
     * necessary state value and notifying spotify SPIRC.
     *
     * @param pause if true pause content, play otherwise
     */
    void setPause(bool pause, bool notifyPlayer = true);

    /** 
     * @brief Toggle Play/Pause
     */
	void playToggle();

    /** 
     * @brief Notifies spotify servers about volume change
     *
     * @param volume int between 0 and `MAX_VOLUME`
     */
    void setRemoteVolume(int volume);

	/** 
     * @brief Set device volume and notifies spotify
     *
     * @param volume int between 0 and `MAX_VOLUME`
     */
	void setVolume(int volume);

	/** 
     * @brief change volume by a given value
     *
     * @param volume int between 0 and `MAX_VOLUME`
     */
    void adjustVolume(int by);

    /** 
     * @brief Goes back to previous track and notfies spotify SPIRC
     */
    void prevSong();

    /** 
    * @brief Skips to next track and notfies spotify SPIRC
    */
    void nextSong();
    /**
     * @brief Starts local playback of a track list, no remote controller needed
     *
     * The Web API player endpoints answer 429 to tokens minted for this
     * client, so the Vita builds its own queue and becomes the active device.
     *
     * @param uris spotify:track:<base62> URIs, played in order
     * @param contextUri playlist URI shown to other clients, may be empty
     * @param index position in `uris` to start from
     * @param continues more of the list comes after these tracks
     * @param follows these come after the ones just played: the sound still
     * buffered is heard to its end
     * @param before the list has songs before these tracks
     */
    void playTracks(const std::vector<std::string> &uris, const std::string &contextUri, uint32_t index,
                    bool continues = false, bool follows = false, bool before = false);

    /**
     * @brief Replaces the queue around the playing track, which goes on
     *
     * For shuffle, repeat and edits. The playing track is looked up in `uris`.
     */
    void updateQueue(const std::vector<std::string> &uris, const std::string &contextUri, bool continues,
                     bool before = false);

    /**
     * @brief Seeks the current track and notifies spotify SPIRC
     */
    void seek(uint32_t positionMs);

    /**
     * @brief Seeks in the song before, whose end is still heard while the
     * decoder is on the next one
     */
    void seekPrevious(uint32_t positionMs, bool paused);

    /**
     * @brief Sets shuffle on the local queue and notifies spotify SPIRC
     */
    void setShuffle(bool shuffle);

    /**
     * @brief Sets repeat: 0 off, 1 whole queue, 2 current track
     */
    void setRepeat(int mode);

    void setEventHandler(cspotEventHandler handler);
    void stopPlayer();

    /**
     * @brief Another device of the account started playing: pause here and
     * give up the active slot. Phones announce it through connect-state only,
     * never with a notify frame, so the app calls this too.
     */
    void yieldPlayback();
};

#endif
