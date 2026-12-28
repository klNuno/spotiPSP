// Our own question to the name servers: what goes out, whatever may come back,
// and two servers that stay silent, are late or refuse.
#include "Dns.h"
#include "Utils.h"
#include <arpa/inet.h>
#include <pspnet_apctl.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <unistd.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <random>
#include <string>
#include <thread>
#include <vector>
using Bytes = std::vector<uint8_t>;
static void check(bool ok, const char *message) { if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::_Exit(1); } }
static std::atomic<bool> up{true};
static const char *first = "127.0.0.1", *second = "127.0.0.2";
int sceKernelDelayThread(SceUInt micros) { usleep(micros); return 0; }
bool network_up() { return up; }
int sceNetApctlGetInfo(int code, SceNetApctlInfo *info) { std::strcpy(info->primaryDns, code == PSP_NET_APCTL_INFO_PRIMDNS ? first : second); return 0; }
extern "C" int mbedtls_hardware_poll(void *, unsigned char *out, size_t size, size_t *got) { *got = size; return getrandom(out, size, 0) == ssize_t(size) ? 0 : -1; }

static Bytes wire(const std::string &name) {
    Bytes b; size_t at = 0;
    while (at < name.size()) { size_t dot = std::min(name.find('.', at), name.size()); b.push_back(uint8_t(dot - at)); b.insert(b.end(), name.begin() + at, name.begin() + dot); at = dot + 1; }
    b.push_back(0); return b;
}
static Bytes operator+(Bytes a, const Bytes &b) { a.insert(a.end(), b.begin(), b.end()); return a; }
static Bytes link(unsigned at) { return {uint8_t(0xc0 | at >> 8), uint8_t(at)}; }
static Bytes record(const Bytes &name, unsigned type, const Bytes &data) { return name + Bytes{0, uint8_t(type), 0, 1, 0, 0, 0, 60, uint8_t(data.size() >> 8), uint8_t(data.size())} + data; }
static Bytes question(const char *name, uint16_t id = 0x1234) { Bytes b(300); b.resize(dnsQuestion(name, id, b.data(), b.size())); return b; }
// The packet a server makes of a question: flags, then records.
static Bytes answer(Bytes q, const std::vector<Bytes> &records, unsigned flags = 0x8180) {
    q[2] = uint8_t(flags >> 8); q[3] = uint8_t(flags); q[7] = uint8_t(records.size());
    for (auto &r : records) q = q + r;
    return q;
}
static in_addr found;
// Copies of the exact size: ASan sees one byte read past the end.
static DnsReply read(const Bytes &q, const Bytes &p) {
    Bytes a(q), b(p); a.shrink_to_fit(); b.shrink_to_fit(); found.s_addr = 0;
    return dnsReply(a.data(), a.size(), b.data(), b.size(), found);
}
static bool gives(const Bytes &q, const Bytes &p, const char *address) { return read(q, p) == DnsReply::Found && found.s_addr == inet_addr(address); }

static void packets() {
    auto q = question("api.spotify.com");
    check(q == Bytes{0x12, 0x34, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0} + wire("api.spotify.com") + Bytes{0, 1, 0, 1}, "the question");
    check(question("api.spotify.com.") == q, "a dot at the end");
    std::string label(63, 'x'), most = label + "." + label + "." + label + "." + std::string(61, 'x');
    check(question(most.c_str()).size() == 12 + 255 + 4, "the longest name");
    for (auto bad : {std::string(), std::string("."), std::string("a..b"), std::string(".a"), label + "x.com", most + "x", std::string(5000, 'a')}) check(question(bad.c_str()).empty(), "a name nobody can have");
    uint8_t small[20]; check(!dnsQuestion("api.spotify.com", 1, small, sizeof(small)), "no room");

    const Bytes one{1, 2, 3, 4}; auto self = link(12);
    check(gives(q, answer(q, {record(self, 1, one)}), "1.2.3.4"), "an address");
    auto loud = answer(q, {record(wire("API.Spotify.com"), 1, one)}); loud[13] = 'A';
    check(gives(q, loud, "1.2.3.4"), "in capitals");
    auto a = record(self, 5, wire("edge.example")), b = record(wire("edge.example"), 5, Bytes{2, 'x', '1'} + link(16)), c = record(wire("x1.spotify.com"), 1, one), other = record(wire("evil.example"), 1, {6, 6, 6, 6});
    check(gives(q, answer(q, {a, b, c}), "1.2.3.4") && gives(q, answer(q, {c, other, b, a}), "1.2.3.4"), "through two aliases, in any order");
    check(gives(q, answer(q, {record(self, 28, Bytes(16)), other, record(self, 1, one)}), "1.2.3.4"), "past records of other kinds and names");
    check(read(q, answer(q, {other})) == DnsReply::NoSuchName && read(q, answer(q, {})) == DnsReply::NoSuchName, "nothing for us");
    check(read(q, answer(q, {}, 0x8183)) == DnsReply::NoSuchName, "no such name");
    check(read(q, answer(q, {}, 0x8182)) == DnsReply::Failed && read(q, answer(q, {}, 0x8185)) == DnsReply::Failed, "a server that can not or will not");
    check(gives(q, answer(q, {record(self, 1, one)}, 0x8380), "1.2.3.4") && read(q, answer(q, {a}, 0x8380)) == DnsReply::Failed, "a cut answer serves when it has the address");
    check(read(question("api.spotify.com", 0x1235), answer(q, {record(self, 1, one)})) == DnsReply::NotOurs, "another id");
    check(read(question("spotify.com"), answer(q, {record(self, 1, one)})) == DnsReply::NotOurs, "another name");
    check(read(q, q) == DnsReply::NotOurs, "our own question");
    check(read(q, answer(q, {record(self, 1, Bytes(16))})) == DnsReply::NoSuchName, "an address of 16 bytes");
    check(read(q, answer(q, {record(self, 5, self)})) == DnsReply::Failed && read(q, answer(q, {a, record(wire("edge.example"), 5, self)})) == DnsReply::Failed, "aliases in a circle");
    unsigned here = unsigned(q.size());
    check(read(q, answer(q, {record(link(here), 1, one)})) == DnsReply::Failed && read(q, answer(q, {record(link(here + 40), 1, one)})) == DnsReply::Failed, "a link to itself, or ahead");
    auto lying = record(self, 1, one); lying[11] = 200;
    check(read(q, answer(q, {lying})) == DnsReply::Failed, "a record longer than the packet");

    // Whatever comes: cut anywhere, any byte changed, noise behind a good head.
    auto good = answer(q, {a, other, b, c});
    for (size_t n = 0; n < good.size(); n++) check(read(q, Bytes(good.begin(), good.begin() + n)) != DnsReply::Found, "a packet cut short");
    for (size_t at = 0; at < good.size(); at++) for (int v = 0; v < 256; v++) { auto p = good; p[at] = uint8_t(v); read(q, p); }
    std::mt19937 noise(7);
    for (int i = 0; i < 200000; i++) {
        Bytes p = Bytes(q.begin(), q.begin() + (i % 2 ? 0 : q.size())); size_t size = p.size() + noise() % 120;
        while (p.size() < size) p.push_back(noise() % 4 ? uint8_t(noise()) : uint8_t(0xc0));
        if (p.size() > 12 && !(i % 2)) { p[2] = 0x81; p[3] = 0x80; p[7] = uint8_t(noise()); }
        read(q, p);
    }
}

// A name server: what it does with each question, the first one being number 1.
struct Server {
    int s; std::atomic<int> asked{0}; sockaddr_in from{}; Bytes last; std::function<void(Server &, int)> act; std::thread thread;
    explicit Server(const char *address) {
        sockaddr_in at{}; at.sin_family = AF_INET; at.sin_port = htons(DNS_PORT); at.sin_addr.s_addr = inet_addr(address);
        s = socket(AF_INET, SOCK_DGRAM, 0); check(!bind(s, reinterpret_cast<sockaddr *>(&at), sizeof(at)), "a name server listens");
        thread = std::thread([this] {
            for (;;) { Bytes b(600); socklen_t size = sizeof(from); int n = int(recvfrom(s, b.data(), b.size(), 0, reinterpret_cast<sockaddr *>(&from), &size)); if (n < 12) return; b.resize(size_t(n)); last = b; act(*this, ++asked); }
        });
        thread.detach();
    }
    void say(const Bytes &p) { sendto(s, p.data(), p.size(), 0, reinterpret_cast<sockaddr *>(&from), sizeof(from)); }
    void address(uint8_t end) { say(answer(last, {record(link(12), 1, {10, 0, 0, end})})); }
};
static void network() {
    static Server a("127.0.0.1"), b("127.0.0.2"), stranger("127.0.0.3");
    in_addr out; uint64_t began;
    auto ask = [&] { a.asked = b.asked = 0; out.s_addr = 0; began = nowMicros(); return askNameServers("api.spotify.com", out); };
    auto ms = [&] { return unsigned((nowMicros() - began) / 1000); };
    auto end = [&] { return ntohl(out.s_addr) & 255; };
    auto silent = [](Server &, int) {}; stranger.act = silent;
    b.act = [](Server &s, int) { s.address(2); };

    a.act = [](Server &s, int) { s.address(1); };
    check(ask() && end() == 1 && ms() < 100 && b.asked == 0, "the first server answers");
    auto port = a.from.sin_port; Bytes id(a.last.begin(), a.last.begin() + 2); int same = 0;
    for (int i = 0; i < 8; i++) { ask(); same += a.from.sin_port == port || Bytes(a.last.begin(), a.last.begin() + 2) == id; }
    check(same < 3, "each question has a port and an id of its own");
    a.act = silent; check(ask() && end() == 2 && ms() >= 390 && ms() < 600, "a silent one costs 0.4 s, then the second");
    a.act = [](Server &s, int) { s.say(answer(s.last, {}, 0x8182)); };
    check(ask() && end() == 2 && ms() < 100 && a.asked == 1, "one that fails costs nothing");
    a.act = [](Server &s, int n) { if (n == 1) { usleep(600000); s.address(3); } }; b.act = silent;
    check(ask() && end() == 3 && ms() >= 590 && ms() < 780, "a late answer to the first question serves");
    a.act = [](Server &s, int) { s.say(answer(s.last, {}, 0x8183)); };
    check(!ask() && ms() < 100 && b.asked == 0, "no such name is an answer too");
    a.act = [](Server &s, int n) { stranger.from = s.from; stranger.last = s.last; stranger.address(66); auto wrong = answer(s.last, {record(link(12), 1, {10, 0, 0, 66})}); wrong[1] ^= 1; s.say(wrong); if (n == 2) s.address(4); };
    check(ask() && end() == 4, "a stranger, or another id, is not listened to");
    a.act = silent; check(!ask() && ms() >= 4900 && ms() < 5400 && a.asked == 3 && b.asked == 3, "nobody: three questions to each, 5 s in all");
    second = "0.0.0.0"; a.act = [](Server &s, int n) { if (n == 2) s.address(5); };
    check(ask() && end() == 5 && ms() < 600, "one server only: asked again");
    a.act = [](Server &s, int) { s.say(answer(s.last, {}, 0x8182)); }; check(!ask() && ms() < 100, "one server that fails");
    first = ""; in_addr none[2]; check(nameServers(none) == 0 && !ask() && ms() < 50, "no server known yet");
    first = second = "127.0.0.1"; check(nameServers(none) == 1, "twice the same is one");
    a.act = silent; up = false; check(!ask() && ms() < 50, "no question without a network");
}
int main() {
    alarm(50);
    packets(); network();
    std::puts("PASS names: question, aliases, damaged packets, silent, late and failing servers, strangers, 5 s at most");
    std::fflush(stdout); std::_Exit(0);
}
