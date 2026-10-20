#pragma once
#include "API.h"
#include "ConnectWatch.h"
#include "PlayerModel.h"
#include "NetWorker.h"
#include "PspAudio.h"
#include <atomic>
#include <deque>
#include <functional>
#include <memory>
class SpircController;
enum class LoginAction { None, Retry, Pair, Saved };
struct LoginState {
    bool saved = false;
    bool discoverable = false;
    std::string address;
    std::string error;
};
class Runtime {
    std::mutex commandsMutex;
    std::deque<std::function<void(SpircController&)>> commands;
    static void *run(void*);
    std::mutex loginMutex;
    LoginState loginState;
    std::atomic<LoginAction> loginRequest{LoginAction::None};
public:
    static constexpr int Pairing = -2, LoginFailed = -3, WorkerFailed = -4,
        PairingFailed = -5, SavedAccount = -6, PairingExpired = -7, ApiFailed = -8;
    API api;
    ConnectWatch connect{&api};
    PlayerModel model;
    NetWorker net;
    std::shared_ptr<PspAudio> audio;
    std::atomic<int> status{0};
    std::atomic<bool> queueEnded{false};
    std::atomic<int> bitrate{96};
    std::atomic<bool> credentialsSaved{true};
    std::atomic<bool> browsingOnly{false};
    void start();
    void command(std::function<void(SpircController&)>);
    void play(std::vector<std::string>,std::string,int,bool=false);
    void quality(int);
    LoginState loginSnapshot();
    void login(LoginAction);
};
