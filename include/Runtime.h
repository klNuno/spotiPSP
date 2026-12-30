#pragma once
#include "API.h"
#include "ConnectWatch.h"
#include "PlayerModel.h"
#include "NetWorker.h"
#include "RemotePresses.h"
#include "PspAudio.h"
#include <atomic>
#include <deque>
#include <functional>
#include <memory>
class SpircController;
class MercuryManager;
enum class LoginAction { None, Retry, Pair, Saved };
struct LoginState {
    bool saved = false;
    bool discoverable = false;
    std::string address;
    std::string error;
};
// What the account is playing, here or on another device.
struct Playing {
    PlayerModel::Snapshot song;
    bool elsewhere=false;
    std::string device,deviceId;
    unsigned version=0;
    bool nothing() const {return song.uri.empty()&&!song.loading&&(!elsewhere||song.name.empty());}
};
// Less sound kept ahead, for the 32 MB models. Before anything of the player starts.
void playerMemory(bool small);
class Runtime {
    std::mutex commandsMutex;
    struct Command { uint64_t at; std::function<void(SpircController&)> run; };
    std::deque<Command> commands;
    std::shared_ptr<MercuryManager> link;       // whose wait a command cuts short
    RemotePresses presses;
    static void *run(void*);
    std::mutex loginMutex;
    LoginState loginState;
    std::atomic<LoginAction> loginRequest{LoginAction::None};
    // The decoder runs up to three seconds ahead of the ear. What it announces
    // is shown when the sound buffered before it has been heard.
    struct Later { uint32_t mark; std::function<void()> run; };
    std::mutex laterMutex;
    std::deque<Later> later;
    void whenHeard(std::function<void()>);
public:
    static constexpr int Pairing = -2, LoginFailed = -3, WorkerFailed = -4,
        PairingFailed = -5, SavedAccount = -6, PairingExpired = -7, ApiFailed = -8, NoServer = -9;
    API api;
    ConnectWatch connect{&api};
    PlayerModel model;
    NetWorker net;
    std::shared_ptr<PspAudio> audio;
    std::atomic<int> status{0};
    std::atomic<bool> queueEnded{false};
    // Another device sent its queue. Called on the GUI thread.
    std::function<void(std::vector<std::string>,int)> queueTaken;
    // Skips to a song before those the player holds. The same.
    std::function<void(int)> queueMoves;
    std::atomic<int> bitrate{320};
    std::atomic<int> loadPosition{0};
    std::atomic<bool> ending{false};             // the last song of the queue is decoded, its end still plays
    std::atomic<bool> ended{false};              // the queue played to its end
    unsigned finished=0;                         // lists heard to their end. GUI thread
    std::atomic<bool> lastRound{false};          // the sleep timer waits for that end: whatever repeats, there is one
    std::atomic<bool> credentialsSaved{true};
    enum Trouble { None, NoWifi, NoSpotify, Refused };
    std::atomic<int> trouble{None};              // for more than two seconds
    std::atomic<bool> wifiSaving{false};         // the PSP's "WLAN Power Save" is on
    std::atomic<bool> browsingOnly{false};
    void start();
    void command(std::function<void(SpircController&)>);
    // `more`: the list goes on after these. `follows`: they go on from the last ones.
    void play(std::vector<std::string>,std::string,bool more,bool follows,bool before=false);
    // Changes what follows the playing track.
    void requeue(std::vector<std::string>,std::string,bool more,bool before);
    // GUI thread, every frame. True if the shown track changed.
    bool followSound();
    // The end of a track is still playing while the decoder is on the next one.
    bool tail(uint32_t &end);
    void next();
    Playing playing();
    // toggle, pause, resume, skip_next, skip_prev, seek_to: on the device that plays.
    void transport(const std::string &action,int value=-1);
    void quality(int);
    LoginState loginSnapshot();
#ifdef SPOTIPSP_DEVKIT
    void showPairing(){loginState.discoverable=true;}   // for captures
    std::string rehearsal;                      // address of a silent access point, instead of an account
#endif
    void login(LoginAction);
};
