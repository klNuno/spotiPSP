// Connections whose first packet is lost, names, and what a wait costs.
#include "Sockets.h"
#include "Utils.h"
#include <arpa/inet.h>
#include <netdb.h>
#include <poll.h>
#include <pspnet_apctl.h>
#include <pspnet_inet.h>
#include <condition_variable>
#include <mutex>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#include <errno.h>
#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <string>
#include <thread>
#include <vector>
int spotipsp_connect(const char *host, int port);
static void check(bool ok, const char *message) { if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::_Exit(1); } }
static std::atomic<unsigned> pauses{0}, lookups{0}, connects{0};
static std::atomic<bool> up{true}, deafNames{false}, stuckNames{false};
static std::atomic<int> lost{0};   // connections whose first packet never arrives
int sceKernelDelayThread(SceUInt micros) { pauses++; std::this_thread::sleep_for(std::chrono::microseconds(micros)); return 0; }
bool network_up() { return up; }
void logLine(const char *format, ...) { va_list a; va_start(a, format); std::vprintf(format, a); va_end(a); std::puts(""); }
int sceNetResolverCreate(int *id, void *, unsigned) { *id = 1; return 0; }
int sceNetResolverDelete(int) { return 0; }
// One lookup that only ends when it is told to.
static std::mutex stopMutex; static std::condition_variable stopped; static unsigned stops = 0;
int sceNetResolverStop(int) { std::lock_guard<std::mutex> g(stopMutex); stops++; stopped.notify_all(); return 0; }
// No name server: every name goes to the firmware here. tests/dns.cpp has the others.
int sceNetApctlGetInfo(int, SceNetApctlInfo *) { return -1; }
extern "C" int mbedtls_hardware_poll(void *, unsigned char *, size_t, size_t *) { return -1; }
// "a7" is 127.0.0.7. Slow enough for eight of them to overlap.
int sceNetResolverStartNtoA(int, const char *name, in_addr *out, unsigned, int) {
    lookups++;
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    if (stuckNames) { std::unique_lock<std::mutex> g(stopMutex); auto before = stops; stopped.wait(g, [&] { return stops != before; }); return -2; }
    if (deafNames) return -1;
    out->s_addr = htonl(0x7f000000 + atoi(name + 1));
    return 0;
}
static sockaddr_in listening(int backlog, int &s) {
    sockaddr_in at{}; at.sin_family = AF_INET; at.sin_addr.s_addr = htonl(0x7f000001);
    socklen_t size = sizeof(at);
    s = socket(AF_INET, SOCK_STREAM, 0);
    check(!bind(s, reinterpret_cast<sockaddr *>(&at), size) && !listen(s, backlog) && !getsockname(s, reinterpret_cast<sockaddr *>(&at), &size), "a server listens");
    return at;
}
static sockaddr_in hole;
extern "C" int __real_connect(int, const sockaddr *, socklen_t);
extern "C" int __wrap_connect(int s, const sockaddr *to, socklen_t size) {
    connects++;
    if (lost > 0) { lost--; to = reinterpret_cast<sockaddr *>(&hole); }
    return __real_connect(s, to, size);
}
// The descriptors of libcglue. The firmware counts on from 100 here, and only
// knows its own numbers.
struct Descriptor { uint32_t id, flags, users; char *file; uint8_t type; };
extern "C" { Descriptor *__descriptormap[1024]; }
static Descriptor descriptors[1024];
static std::atomic<unsigned> polls{0};
static std::atomic<int> pollError{0};
int sceNetInetGetErrno() { return pollError; }
int sceNetInetPoll(SceNetInetPollfd *asked, size_t count, int timeout) {
    polls++; check(count <= 8 && timeout == 0, "the firmware is asked without a wait");
    if (pollError) return -1;
    pollfd real[8];
    for (size_t i = 0; i < count; i++) { check(asked[i].fd >= 100, "by its own number"); real[i] = {asked[i].fd - 100, asked[i].events & SCE_NET_INET_POLLIN ? short(POLLIN) : short(0), 0}; if (asked[i].events & SCE_NET_INET_POLLOUT) real[i].events |= POLLOUT; }
    int ready = poll(real, count, 0);
    for (size_t i = 0; i < count; i++) {
        int r = real[i].revents;
        asked[i].revents = short((r & POLLIN ? SCE_NET_INET_POLLIN : 0) | (r & POLLOUT ? SCE_NET_INET_POLLOUT : 0) | (r & POLLERR ? SCE_NET_INET_POLLERR : 0) | (r & POLLHUP ? SCE_NET_INET_POLLHUP : 0) | (r & POLLNVAL ? SCE_NET_INET_POLLNVAL : 0));
    }
    return ready;
}
static unsigned ms(uint64_t since) { return unsigned((nowMicros() - since) / 1000); }

int main() {
    alarm(30);
    for (int i = 0; i < 1024; i++) { descriptors[i] = {uint32_t(i + 100), 0, 1, nullptr, 3}; __descriptormap[i] = &descriptors[i]; }
    // A listener whose queue is full lets every first packet fall.
    int full; hole = listening(0, full);
    for (int i = 0; i < 4; i++) { int s = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0); __real_connect(s, reinterpret_cast<sockaddr *>(&hole), sizeof(hole)); }
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    int server; auto at = listening(8, server);

    int s = openSocket(at);
    check(s >= 0 && !takeRetries(), "a connection opens at once");
    check(fcntl(s, F_GETFL, 0) & O_NONBLOCK, "and does not block"); close(s);
    lost = 1; auto began = nowMicros(); s = openSocket(at);
    check(s >= 0 && takeRetries() == 1, "a lost first packet is sent again");
    check(ms(began) >= 200 && ms(began) < 600, "after one try, not twelve seconds"); close(s);
    lost = 9; connects = 0; began = nowMicros();
    check(openSocket(at) < 0 && connects == 4 && ms(began) < 1200, "four tries, then an error"); lost = 0; takeRetries();
    up = false; connects = 0;
    check(openSocket(at) < 0 && connects == 0, "none without a network"); up = true;
    int gone; auto nobody = listening(1, gone); close(gone); began = nowMicros();
    check(openSocket(nobody) < 0 && ms(began) < 150, "a refusal is not tried again");

    // Names: one lookup, then memory, and an old answer rather than none.
    in_addr a;
    check(resolveName("127.0.0.9", a) && ntohl(a.s_addr) == 0x7f000009 && lookups == 0, "an address needs no lookup");
    check(resolveName("a1", a) && resolveName("a1", a) && ntohl(a.s_addr) == 0x7f000001 && lookups == 1, "a name is asked for once");
    s = spotipsp_connect("a1", ntohs(at.sin_port));
    check(s >= 0 && fcntl(s, F_GETFL, 0) & O_NONBLOCK, "cspot too gets a socket that does not block"); close(s);
    lost = 4; check(spotipsp_connect("a1", ntohs(at.sin_port)) < 0, "no connection"); lost = 0;
    lookups = 0; deafNames = true;
    check(resolveName("a1", a) && lookups == 1 && ntohl(a.s_addr) == 0x7f000001, "after that the name is asked for again, its old address used if nobody answers");
    check(resolveName("a1", a) && lookups == 1, "without asking for each connection");
    lost = 4; check(spotipsp_connect("a1", ntohs(at.sin_port)) < 0, "until one fails"); lost = 0;
    check(!resolveName("a2", a) && !gethostbyname("a2"), "a name never known fails"); deafNames = false;
    stuckNames = true; began = nowMicros();
    check(resolveName("a1", a) && ntohl(a.s_addr) == 0x7f000001 && stops == 1 && ms(began) >= 290 && ms(began) < 600, "a lookup of the firmware that never ends is stopped");
    check(!resolveName("a3", a) && stops == 2, "for a new name too"); stuckNames = false;
    std::vector<std::thread> threads; std::atomic<int> wrong{0};
    for (int n = 10; n < 18; n++) threads.emplace_back([n, &wrong] {
        auto e = gethostbyname(("a" + std::to_string(n)).c_str());
        if (!e || ntohl(reinterpret_cast<in_addr *>(e->h_addr)->s_addr) != 0x7f000000u + n) wrong++;
    });
    for (auto &t : threads) t.join();
    check(!wrong, "eight threads get each their own answer");

    // Waiting.
    int pipes[2]; check(!pipe(pipes), "pipe");
    auto wait = [&](int limitMs) { fd_set in; FD_ZERO(&in); FD_SET(pipes[0], &in); timeval t = {limitMs / 1000, limitMs % 1000 * 1000}; int n = select(pipes[0] + 1, &in, nullptr, nullptr, &t); return n > 0 && FD_ISSET(pipes[0], &in); };
    pauses = 0; began = nowMicros();
    check(!wait(1000) && ms(began) >= 1000 && ms(began) < 1100, "a wait lasts what was asked");
    std::printf("one second of waiting: %u looks\n", pauses.load());
    check(pauses < 300, "and leaves the processor alone");
    std::thread later([&] { std::this_thread::sleep_for(std::chrono::milliseconds(300)); check(write(pipes[1], "x", 1) == 1, "write"); });
    began = nowMicros();
    check(wait(2000) && ms(began) >= 290 && ms(began) < 340, "it ends when something comes");
    later.join(); began = nowMicros();
    check(wait(2000) && ms(began) < 5, "at once if it is there");
    check(polls > 0 && highestSocket() >= 100, "sockets are asked for by the number of the firmware, 64 and more included");
    // Two sockets, one ready each way, and each error under its own name.
    int two[2]; check(!socketpair(AF_UNIX, SOCK_STREAM, 0, two), "socketpair");
    auto look = [&](fd_set &in, fd_set &out, int s, int t) { FD_ZERO(&in); FD_ZERO(&out); FD_SET(s, &in); FD_SET(t, &in); FD_SET(t, &out); timeval none = {0, 0}; return select(std::max(s, t) + 1, &in, &out, nullptr, &none); };
    fd_set in, out;
    check(look(in, out, pipes[0], two[0]) == 2 && FD_ISSET(pipes[0], &in) && !FD_ISSET(two[0], &in) && FD_ISSET(two[0], &out), "each set keeps what is ready");
    close(two[1]);
    check(look(in, out, pipes[0], two[0]) == 3 && FD_ISSET(two[0], &in), "a connection closed at the other end is ready to be read");
    errno = EINPROGRESS; pollError = ENOBUFS; check(look(in, out, pipes[0], two[0]) == -1 && errno == ENOBUFS, "an error of the firmware comes with its own number"); pollError = 0;
    int closed = two[0]; close(closed);
    check(look(in, out, pipes[0], closed) == -1 && errno == EBADF, "a socket the firmware has closed");
    descriptors[closed].type = 0; check(look(in, out, pipes[0], closed) == -1 && errno == EBADF, "a file is not a socket"); descriptors[closed].type = 3;
    check(select(-1, nullptr, nullptr, nullptr, nullptr) == -1 && errno == EINVAL, "a count below zero");
    std::puts("PASS sockets: lost first packet, four tries, no network, refusal, names kept and apart, a stuck lookup stopped, quiet waits by firmware number");
}
