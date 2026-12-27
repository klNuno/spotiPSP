#include "SpotifyTrack.h"
#include "ConfigJSON.h"
#include "Logger.h"
#include <chrono>
#include <cstdio>
#include <thread>

std::shared_ptr<ConfigJSON> configMan;
char deviceId[] = "test";
void spotivita_fail_next_write() {}
static void check(bool ok, const char *message) { if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::_Exit(1); } }
template <class T> static void until(T ready, const char *message) {
    auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!ready()) { check(std::chrono::steady_clock::now() < limit, message); std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
}
static size_t sent() { std::lock_guard<std::mutex> g(Server::mutex); return Server::sent.size(); }
static Packet take() {
    until([] { return sent() > 0; }, "something is sent");
    std::lock_guard<std::mutex> g(Server::mutex);
    Packet p = Server::sent.front(); Server::sent.pop_front(); return p;
}
// The answer to a request, with these parts.
static void answer(MercuryManager &manager, const Packet &request, const std::vector<std::vector<uint8_t>> &parts) {
    std::vector<uint8_t> data(request.data.begin(), request.data.begin() + 10);
    auto add = [&](size_t n) { data.push_back(n >> 8); data.push_back(n); };
    data.push_back(1); add(parts.size() + 1); add(0);
    for (auto &part : parts) { add(part.size()); data.insert(data.end(), part.begin(), part.end()); }
    Server::change([&] { Server::answers.push_back(Packet(0xb2, data)); });
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    manager.updateQueue();
}
static pb_bytes_array_t *bytes(int n) { return vectorToPbArray(std::vector<uint8_t>(n, 7)); }
struct Song {
    Track t = {};
    AudioFile file = {};
    Restriction elsewhere = {};
    Song(const char *name) { t.gid = bytes(16); t.name = strdup(name); }
    Song &vorbis() { file.file_id = bytes(20); file.has_format = true; file.format = AudioFormat_OGG_VORBIS_320; t.file = &file; t.file_count = 1; return *this; }
    Song &onlyIn(const char *countries) { elsewhere.countries_allowed = strdup(countries); t.restriction = &elsewhere; t.restriction_count = 1; return *this; }
    std::vector<uint8_t> encoded() { return pbEncode(Track_fields, &t); }
};

int main() {
    alarm(50);
    bell::setDefaultLogger();
    configMan = std::make_shared<ConfigJSON>("", nullptr);
    configMan->format = AudioFormat_OGG_VORBIS_320;
    auto manager = std::make_shared<MercuryManager>(std::make_unique<Session>());
    manager->countryCode[0] = 'F'; manager->countryCode[1] = 'R';
    std::atomic<int> resubscribed{0};
    manager->reconnectedCallback = [&] { resubscribed++; };
    manager->startTask();
    until([&] { return bool(manager->isRunning); }, "the receiver runs");

    // What Spotify says of a song, and what comes of it.
    auto load = [&](const std::vector<std::vector<uint8_t>> &parts, int &failed, std::string &title) {
        TrackRef gid = {}; gid.gid = bytes(16);
        auto ref = std::make_shared<TrackReference>(&gid);
        free(gid.gid);
        SpotifyTrack track(manager, ref, 0, false);
        failed = 0; title = "none";
        track.failedTrackCallback = [&](int code) { failed = code; };
        track.trackInfoReceived = [&](TrackInfo &info) { title = info.name; };
        answer(*manager, take(), parts);
        size_t asked = sent();
        if (asked) take();
        return asked > 0;   // for the key
    };
    int failed; std::string title;
    check(load({Song("Plain").vorbis().encoded()}, failed, title) && !failed && title == "Plain", "a song without cover nor artist plays");
    check(!load({}, failed, title) && failed == SpotifyTrack::Unavailable, "a song Spotify no longer knows is announced");
    check(!load({{}}, failed, title) && failed == SpotifyTrack::Unavailable, "an empty answer too");
    check(!load({Song("Silent").encoded()}, failed, title) && failed == SpotifyTrack::Unavailable && title == "Silent", "a song without a file too");
    check(!load({Song("Abroad").vorbis().onlyIn("DEUS").encoded()}, failed, title) && failed == SpotifyTrack::Unavailable && title == "Abroad", "a song for other countries too");
    check(load({Song("Here").vorbis().onlyIn("DEFR").encoded()}, failed, title) && !failed, "a song for this country plays");

    // The network goes away: the thread of the buttons must not wait for it.
    Server::change([] { Server::away = Server::dead = true; });
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    std::atomic<bool> back{false};
    std::thread buttons([&] {
        mercuryCallback none = [](std::unique_ptr<MercuryResponse>) {};
        audioKeyCallback key = [](bool, std::vector<uint8_t>) {};
        mercuryParts parts({{1}});
        manager->execute(MercuryType::SEND, "hm://remote/user/someone/", none, parts);
        manager->requestAudioKey({1}, {2}, key);
        back = true;
    });
    until([&] { return bool(back); }, "a button works while the link is down");
    buttons.join();
    check(sent() == 0, "nothing goes out on a dead link");
    Server::change([] { Server::away = false; });
    until([&] { return resubscribed == 1; }, "the link comes back");
    until([] { std::lock_guard<std::mutex> g(Server::mutex); return !Server::dead && Server::logins == 1; }, "signed in again");
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    check(!(*ShannonConnection::timeout)(), "a new link gets its two minutes before the first ping");
    // A song asked for on a link that went silent: only the missing answer tells.
    auto silent = [] { return (*ShannonConnection::timeout)(); };
    auto wait = [] { std::this_thread::sleep_for(std::chrono::milliseconds(AUDIOCHUNK_TIMEOUT_MS + 100)); };
    load({Song("Silent").encoded()}, failed, title);
    wait();
    check(!silent(), "an answered request leaves the link alone");
    TrackRef gid = {}; gid.gid = bytes(16);
    auto ref = std::make_shared<TrackReference>(&gid);
    free(gid.gid);
    auto lost = std::make_unique<SpotifyTrack>(manager, ref, 0, false);
    take();
    // At every millisecond, odd or even: the date is never ahead of the clock.
    mercuryCallback none = [](std::unique_ptr<MercuryResponse>) {};
    for (auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(20); std::chrono::steady_clock::now() < end;) {
        manager->execute(MercuryType::GET, "hm://metadata/3/track/00", none);
        check(!silent(), "a song is given time to come");
    }
    Server::change([] { Server::sent.clear(); });
    wait();
    check(silent(), "a song that never comes means a dead link");
    lost.reset();

    // Nothing comes through a Wi-Fi that says it is there: it is left and joined.
    std::vector<bool> joins;
    manager->connectNetwork = [&](bool again) { joins.push_back(again); };
    Server::change([] { Server::unreachable = 3; Server::dead = true; });
    until([&] { return resubscribed == 2; }, "the link comes back after failures");
    check(joins == std::vector<bool>({false, false, true, false}), "the Wi-Fi is joined afresh after two failures, not at each one");
    // A login turned down is no link: the next try waits.
    Server::change([] { Server::refusals = 1; Server::dead = true; });
    auto logins = [] { std::lock_guard<std::mutex> g(Server::mutex); return Server::logins; };
    until([&] { return logins() == 3; }, "signs in again");
    std::this_thread::sleep_for(std::chrono::milliseconds(RECONNECTION_RETRY_MS / 2));
    check(!manager->isConnected() && resubscribed == 2 && logins() == 3, "a refused login is not a link, and is not repeated at once");
    until([&] { return resubscribed == 3; }, "the next login is tried");
    check(manager->isConnected() && logins() == 4, "and makes the link");
    joins.clear();
    Server::change([] { Server::refusals = 3; Server::dead = true; });
    until([&] { return resubscribed == 4; }, "signed in after three refusals");
    check(joins == std::vector<bool>({false, false, false, false}), "a refused login came through the Wi-Fi: it is not left for that");
    std::puts("PASS link: songs that cannot play are announced, bare metadata, buttons while the link is down, new link kept, silent link, Wi-Fi joined afresh, refused login");
    std::fflush(stdout);
    std::_Exit(0);
}
