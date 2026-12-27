// What goes to Spotify leaves in one piece: a queue of 80 songs used to cost
// 130 calls to the network, each a packet of its own on the Wi-Fi, on the
// thread that answers the buttons.
#include "ShannonConnection.h"
#include "BellLogger.h"
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

static void check(bool ok, const char *message) { if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::_Exit(1); } }
static int ends[2], sends = 0;
static size_t most = ~size_t(0);
int spotipsp_connect(const char *, int) { fcntl(ends[0], F_SETFL, O_NONBLOCK); return ends[0]; }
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
    int room = 16 * 1024;
    for (int end : pair) setsockopt(end, SOL_SOCKET, SO_SNDBUF, &room, sizeof(room));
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

    // The Wi-Fi stalls: nobody reads. Whoever presses a button does not wait,
    // and all of it arrives, in order, once it is back.
    auto began = std::chrono::steady_clock::now();
    for (int i = 0; i < 12; i++) { queue[0] = uint8_t(i); psp.sendPacket(0xb2, queue); }
    check(std::chrono::steady_clock::now() - began < std::chrono::milliseconds(200), "a write never waits for the network");
    check(!here->flush(), "some of it is still to leave");
    // The far end answers: whoever reads sends the rest on the way.
    std::thread reader([&] { check(psp.recvPacket()->command == 0x04, "an answer"); });
    for (int i = 0; i < 12; i++) { got = spotify.recvPacket(); check(got->data.size() == queue.size() && got->data[0] == i, "what waited arrives in order"); }
    spotify.sendPacket(0x04, nothing);
    reader.join();
    check(here->flush(), "nothing is left");

    // The other end is gone: the link is closed, and nothing is thrown at the buttons.
    signal(SIGPIPE, SIG_IGN);
    there->closeSocket();
    psp.sendPacket(0xb2, queue);
    char end;
    check(recv(here->apSock, &end, 1, 0) <= 0 && here->flush(), "the link is closed");
    std::puts("PASS connection: one call for a packet, packets taken in parts, a stalled link holds nobody, a link that died");
    std::fflush(stdout);
    std::_Exit(0);
}
