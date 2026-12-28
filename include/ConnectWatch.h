#pragma once

#include "ConnectView.h"
#include "Config.h"
#include <atomic>
#include <cstdint>
#include <mutex>  // NOLINT
#include <string>
#include <vector>

class API;
class WebSocket;
struct cJSON;

// A hidden observer on the dealer websocket, the way the web player listens:
// it opens a websocket to a dealer, reads the connection id, registers a
// hidden device that cannot play (PUT connect-state/v1/devices/hobs_<id>) and
// then receives every cluster update of the account. Runs on its own thread
// and reconnects on its own.
class ConnectWatch {
 public:
    explicit ConnectWatch(API *api) : api_(api) {}
    void start(const std::string &me);
    ConnectState snapshot() const;
    // Music starts on this PSP: it has the sound, whatever Spotify still says.
    void claim();
    // Shows what the other device is about to do.
    void expect(const std::string &action, int64_t value);
    std::string debugJson() const;

    // Asks device targetId to pause, resume, skip_next, skip_prev or seek_to
    // valueMs. Blocking, like the two below: call from the net worker.
    bool command(const std::string &targetId, const std::string &endpoint, int64_t valueMs = -1);
    // Moves playback from the active device to targetId, where it continues.
    bool transfer(const std::string &targetId);
    // Replaces the state as if a cluster said so and holds it against real
    // clusters until release() (devkit tests).
    void inject(ConnectState s);
    void release();

 private:
    static void *threadMain(void *arg);
    void loop();
    bool session();
    bool handleMessage(WebSocket &socket, const std::string &msg);
    bool registerObserver();
    void applyCluster(cJSON *cluster);
    void setStatus(const std::string &s);

    API *api_;
    std::atomic<bool> started_{false};
    mutable std::mutex mutex_;
    mutable ConnectView view_{""};
    std::vector<std::string> hosts_;   // dealers left to try
    std::string status_ = "idle";
    std::string connectionId_;
    std::string hobsId_;
    std::string sample_;           // start of the last cluster (devkit)
    int messages_ = 0;
    int clusters_ = 0;
};
