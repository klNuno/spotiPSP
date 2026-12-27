// What goes to Spotify leaves in one piece: a queue of 80 songs used to cost
// 130 calls to the network, each a packet of its own on the Wi-Fi, on the
// thread that answers the buttons.
#include "ShannonConnection.h"
#include "BellLogger.h"
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

static void check(bool ok, const char *message) { if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::_Exit(1); } }
static int ends[2], sends = 0;
static size_t most = ~size_t(0);
int spotipsp_connect(const char *, int) { return ends[0]; }
extern "C" ssize_t __real_send(int, const void *, size_t, int);
extern "C" ssize_t __wrap_send(int s, const void *data, size_t n, int flags) { sends++; return __real_send(s, data, n < most ? n : most, flags); }

static std::shared_ptr<PlainConnection> link(int own) {
    auto conn = std::make_shared<PlainConnection>();
    ends[0] = own;
    conn->connectToAp("spotify:4070");
    return conn;
}

int main() {
    alarm(20);
    bell::setDefaultLogger();
    int pair[2];
    check(socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0, "two ends");
    auto here = link(pair[0]), there = link(pair[1]);
    std::vector<uint8_t> a(32, 1), b(32, 2);
    ShannonConnection psp, spotify;
    psp.wrapConnection(here, a, b);
    spotify.wrapConnection(there, b, a);

    std::vector<uint8_t> queue(8000);
    for (size_t i = 0; i < queue.size(); i++) queue[i] = uint8_t(i * 7);
    sends = 0;
    psp.sendPacket(0xb2, queue);
    check(sends == 1, "a packet and its signature leave in one call");
    auto got = spotify.recvPacket();
    check(got->command == 0xb2 && got->data == queue, "and arrive whole");

    // The stack takes less than asked: the rest follows.
    most = 1000;
    psp.sendPacket(0xb3, queue);
    most = ~size_t(0);
    got = spotify.recvPacket();
    check(got->command == 0xb3 && got->data == queue, "a packet taken in parts arrives whole");
    std::vector<uint8_t> nothing;
    psp.sendPacket(0x49, nothing);
    got = spotify.recvPacket();
    check(got->command == 0x49 && got->data.empty(), "an empty packet too");

    // The other end is gone: the link is closed, and nothing is thrown at the buttons.
    signal(SIGPIPE, SIG_IGN);
    there->closeSocket();
    psp.sendPacket(0xb2, queue);
    std::puts("PASS connection: one call for a packet, packets taken in parts, a link that died");
    std::fflush(stdout);
    std::_Exit(0);
}
