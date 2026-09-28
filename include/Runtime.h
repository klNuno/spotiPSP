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
class Runtime {
    std::mutex commandsMutex;
    std::deque<std::function<void(SpircController&)>> commands;
    static void *run(void*);
public:
    API api;
    ConnectWatch connect{&api};
    PlayerModel model;
    NetWorker net;
    std::shared_ptr<PspAudio> audio;
    std::atomic<int> status{0};
    std::atomic<bool> queueEnded{false};
    std::atomic<int> bitrate{96};
    void start();
    void command(std::function<void(SpircController&)>);
    void play(std::vector<std::string>,std::string,int,bool=false);
    void quality(int);
};
