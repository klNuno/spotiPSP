// Connections whose first packet is lost, names, and what a wait costs.
#include "Sockets.h"
#include "Utils.h"
#include <arpa/inet.h>
#include <netdb.h>
#include <poll.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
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
static std::atomic<bool> up{true}, deafNames{false};
static std::atomic<int> lost{0};   // connections whose first packet never arrives
int sceKernelDelayThread(SceUInt micros) { pauses++; std::this_thread::sleep_for(std::chrono::microseconds(micros)); return 0; }
bool network_up() { return up; }
void logLine(const char *format, ...) { va_list a; va_start(a, format); std::vprintf(format, a); va_end(a); std::puts(""); }
int sceNetResolverCreate(int *id, void *, unsigned) { *id = 1; return 0; }
int sceNetResolverDelete(int) { return 0; }
// "a7" is 127.0.0.7. Slow enough for eight of them to overlap.
int sceNetResolverStartNtoA(int, const char *name, in_addr *out, unsigned, int) {
    lookups++;
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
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
static unsigned ms(uint64_t since) { return unsigned((nowMicros() - since) / 1000); }

int main() {
    alarm(30);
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
    check(!resolveName("a2", a) && !gethostbyname("a2"), "a name never known fails"); deafNames = false;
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
    std::puts("PASS sockets: lost first packet, four tries, no network, refusal, names kept and apart, quiet waits");
}
