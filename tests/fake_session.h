#pragma once
// The link to Spotify, for tests/link.cpp: the test plays the server. It holds
// what is sent, answers by hand, and takes the network away.
#include "platform/WrappedMutex.h"
#include "LoginBlob.h"
#include "Packet.h"
#include "Utils.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <vector>

struct Server {
    static inline std::mutex mutex;
    static inline std::condition_variable changed;
    static inline std::deque<Packet> sent, answers;
    static inline bool dead = false, away = false;
    static inline int taken = 0, queued = 0;   // answers the receiver took, and those the commands can see
    static inline int logins = 0, refusals = 0, unreachable = 0;   // logins to turn down, connections that fail
    /** Sends this answer and returns once updateQueue() can find it. */
    static void answer(Packet packet) {
        std::unique_lock<std::mutex> g(mutex);
        answers.push_back(std::move(packet));
        int due = taken + int(answers.size());
        changed.notify_all();
        changed.wait_for(g, std::chrono::seconds(5), [&] { return queued >= due; });
    }
    template <class F> static void change(F f) { { std::lock_guard<std::mutex> g(mutex); f(); } changed.notify_all(); }
};
struct PlainConnection { std::function<bool()> timeoutHandler; int apSock = -1; bool flush() { return true; } };
struct ShannonConnection {
    std::shared_ptr<PlainConnection> conn = std::make_shared<PlainConnection>();
    static inline std::function<bool()> *timeout = nullptr;   // of the running link
    void sendPacket(uint8_t command, std::vector<uint8_t> &data) { Server::change([&] { Server::sent.push_back(Packet(command, data)); }); }
    std::unique_ptr<Packet> recvPacket() {
        std::unique_lock<std::mutex> g(Server::mutex);
        timeout = &conn->timeoutHandler;
        Server::queued = Server::taken;   // back for more: the last one is in the queue
        Server::changed.notify_all();
        Server::changed.wait(g, [] { return Server::dead || !Server::answers.empty(); });
        if (Server::dead) throw std::runtime_error("the link is gone");
        auto packet = std::make_unique<Packet>(Server::answers.front());
        Server::answers.pop_front();
        Server::taken++;
        return packet;
    }
};
struct Session {
    std::shared_ptr<ShannonConnection> shanConn = std::make_shared<ShannonConnection>();
    std::shared_ptr<LoginBlob> authBlob;
    void connectWithRandomAp() {
        std::unique_lock<std::mutex> g(Server::mutex);
        Server::changed.wait(g, [] { return !Server::away; });
        if (Server::unreachable > 0) { Server::unreachable--; throw std::runtime_error("no connection"); }
        Server::dead = false;
    }
    // Empty when Spotify turns the login down, as the real one.
    std::vector<uint8_t> authenticate(std::shared_ptr<LoginBlob>) {
        bool refused = false;
        Server::change([&] { Server::logins++; refused = Server::refusals > 0 && Server::refusals--; });
        return std::vector<uint8_t>(refused ? 0 : 1);
    }
};
struct ChunkedAudioStream {
    ChunkedAudioStream(std::vector<uint8_t>, std::vector<uint8_t>, uint32_t, std::shared_ptr<class MercuryManager>, uint32_t, bool) {}
    void seekMs(uint32_t) {}
};
