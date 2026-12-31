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
    Server::answer(Packet(0xb2, data));
    manager.updateQueue();
}
// The answer to a request for a key: the key, or why there is none.
static void answerKey(MercuryManager &manager, const Packet &request, int refusal = 0) {
    std::vector<uint8_t> data(request.data.begin() + 36, request.data.begin() + 40);
    if (refusal) { data.push_back(0); data.push_back(refusal); } else data.resize(20, 9);
    Server::answer(Packet(refusal ? 0x0e : 0x0d, data));
    manager.updateQueue();
}
static int songs = 6;   // each its own gid and file
static pb_bytes_array_t *bytes(int n) { return vectorToPbArray(std::vector<uint8_t>(n, songs)); }
struct Song {
    Track t = {};
    AudioFile file = {};
    Restriction elsewhere = {};
    Song(const char *name) { songs++; t.gid = bytes(16); t.name = strdup(name); }
    Song &vorbis() { file.file_id = bytes(20); file.has_format = true; file.format = AudioFormat_OGG_VORBIS_320; t.file = &file; t.file_count = 1; return *this; }
    Song &onlyIn(const char *countries) { elsewhere.countries_allowed = strdup(countries); t.restriction = &elsewhere; t.restriction_count = 1; return *this; }
    Song &instead(Song *versions, int n) { t.alternative = new Track[n]; t.alternative_count = n; for (int i = 0; i < n; i++) t.alternative[i] = versions[i].t; return *this; }
    std::vector<uint8_t> encoded() { return pbEncode(Track_fields, &t); }
};

int main() {
    alarm(60);
    logOutput = logToScreen;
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

    // Why an account gets no songs: only Spotify's word on it tells.
    auto account = [&](const std::string &said) { Server::answer(Packet(0x50, std::vector<uint8_t>(said.begin(), said.end()))); manager->updateQueue(); return bool(manager->notPremium); };
    check(!manager->notPremium, "an account is not called free before Spotify says so");
    check(account("<products><product><type>free</type><catalogue>free</catalogue></product></products>"), "a free account is known");
    check(!account("<products><product><catalogue>premium</catalogue><type>premium</type></product></products>"), "a Premium one too");
    check(!account("<products><product><type>free") && !account("") && !account("</type><type>"), "a torn answer changes nothing");

    // One that has its file on another version only, and not on the first.
    {
        Song versions[] = {Song("There"), Song("Bare"), Song("Good")};
        versions[0].vorbis().onlyIn("DE"); versions[2].vorbis().onlyIn("FR");
        Song song("Moved"); song.instead(versions, 3);
        TrackRef gid = {}; gid.gid = bytes(16);
        auto ref = std::make_shared<TrackReference>(&gid);
        SpotifyTrack track(manager, ref, 0, false);
        answer(*manager, take(), {song.encoded()});
        check(sent() == 1 && !track.failed, "a song with its file on another version plays");
        auto key = take();
        auto id = [](pb_bytes_array_t *b) { return pbArrayToVector(b); };
        check(std::vector<uint8_t>(key.data.begin(), key.data.begin() + 20) == id(versions[2].file.file_id)
            && std::vector<uint8_t>(key.data.begin() + 20, key.data.begin() + 36) == id(versions[2].t.gid), "with the file and the key of the version for this country");
    }
    // Keys are rationed: each is asked for once, and a refusal is not insisted on.
    {
        struct Asked {
            std::vector<uint8_t> what; std::unique_ptr<SpotifyTrack> track; int loaded = 0; std::vector<int> said;
            Asked(std::shared_ptr<MercuryManager> &manager, Song &song, bool heard = true) : what(song.encoded()) {
                TrackRef gid = {}; gid.gid = song.t.gid;
                track = std::make_unique<SpotifyTrack>(manager, std::make_shared<TrackReference>(&gid), 0, false);
                if (heard) listen();
                answer(*manager, take(), {what});
            }
            void listen() { track->loadedTrackCallback = [this] { loaded++; }; track->failedTrackCallback = [this](int code) { said.push_back(code); }; }
        };
        using Codes = std::vector<int>;
        Song first("First"); first.vorbis();
        {
            Asked a(manager, first); auto key = take();
            a.track.reset();
            Asked b(manager, first);
            check(sent() == 0, "a key on its way is not asked for twice");
            answerKey(*manager, key);
            check(b.loaded == 1 && b.said.empty(), "it serves the song that wants it now");
        }
        {
            Asked again(manager, first);
            check(sent() == 0 && again.loaded == 1, "a song played before needs no new key");
        }
        Song second("Second"); second.vorbis();
        {
            Asked ahead(manager, second, false);
            answerKey(*manager, take());
            check(ahead.track->audioStream != nullptr && !ahead.track->failed, "a song is prepared in silence");
            ahead.listen(); ahead.track->start(0, false);
            check(ahead.loaded == 1, "and starts at once");
        }
        Song banned("Banned"); banned.vorbis();
        {
            Asked a(manager, banned);
            answerKey(*manager, take(), 1);
            a.track->update();
            check(a.said == Codes{SpotifyTrack::Refused} && sent() == 0 && !manager->keyRest(), "a key refused for good is not asked for again");
        }
        Song rationed("Rationed"); rationed.vorbis(); Song other("Other"); other.vorbis();
        {
            Asked a(manager, rationed);
            auto began = std::chrono::steady_clock::now();
            auto spent = [&] { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began).count(); };
            answerKey(*manager, take(), 2);
            check(spent() < 500, "the thread of the buttons does not wait for a key");
            check(a.said == Codes{SpotifyTrack::Waiting} && !a.track->failed, "too many keys: said once");
            Asked b(manager, other);
            check(sent() == 0 && b.said == Codes{SpotifyTrack::Waiting}, "another song waits as well");
            Asked known(manager, first);
            check(known.loaded == 1, "one with its key does not");
            b.track.reset();
            until([&] { a.track->update(); return sent() > 0; }, "the key is asked for again");
            check(spent() >= KEY_REST_MS - 1 && spent() < KEY_REST_MS + 500, "after the first wait");
            began = std::chrono::steady_clock::now();
            answerKey(*manager, take(), 2);
            until([&] { a.track->update(); return sent() > 0; }, "and again");
            check(spent() >= 2 * KEY_REST_MS - 1 && a.said.size() == 1, "the next wait is twice as long");
            answerKey(*manager, take());
            check(a.loaded == 1 && a.said.size() == 1, "the song plays in the end");
        }
        // No answer at all, while the link lives.
        Song slow("Slow"); slow.vorbis(); Song deaf("Deaf"); deaf.vorbis();
        {
            Asked a(manager, slow); auto key = take();
            for (auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(KEY_PATIENCE_MS / 5); std::chrono::steady_clock::now() < end; std::this_thread::yield()) a.track->update();
            check(sent() == 0, "a key is given the time to come");
            until([&] { a.track->update(); return sent() > 0; }, "a key that does not come is asked for again");
            auto twice = take();
            answerKey(*manager, key);
            check(a.loaded == 1 && a.said.empty(), "the first answer still serves");
            answerKey(*manager, twice);
            a.track->update();
            check(a.loaded == 1 && sent() == 0, "once");
        }
        {
            Asked a(manager, deaf);
            Packet last = take();
            for (int i = 0; i < 3; i++) { until([&] { a.track->update(); return sent() > 0; }, "asked for four times"); last = take(); }
            until([&] { a.track->update(); return !a.said.empty(); }, "then given up");
            check(a.said == Codes{SpotifyTrack::Silent} && a.track->failed && sent() == 0, "as a song without sound");
            answerKey(*manager, last);
            check(a.loaded == 0 && !a.track->audioStream, "a key that comes after that does not start it");
            Asked b(manager, deaf);
            check(sent() == 0 && b.loaded == 1, "it serves when the song is chosen again");
        }
        Song late("Late"); late.vorbis();
        {
            Asked a(manager, late); auto key = take();
            until([&] { a.track->update(); return sent() > 0; }, "asked for twice");
            auto twice = take();
            answerKey(*manager, key, 1);
            check(a.said.empty(), "a refusal of the first request leaves the second");
            answerKey(*manager, twice);
            check(a.loaded == 1, "whose key serves");
        }
        {
            TrackRef gid = {}; gid.gid = late.t.gid;
            SpotifyTrack track(manager, std::make_shared<TrackReference>(&gid), 0, false);
            int loaded = 0;
            track.loadedTrackCallback = [&] { loaded++; }; track.failedTrackCallback = [](int) {};
            auto lost = take();
            until([&] { track.update(); return sent() > 0; }, "what a song is, is asked for again too");
            auto again = take();
            answer(*manager, lost, {late.encoded()});
            answer(*manager, again, {late.encoded()});
            check(loaded == 1 && sent() == 0, "it plays once");
        }
    }

    // The network goes away: the thread of the buttons must not wait for it.
    std::vector<uint8_t> soundKey(16, 9);
    auto sound = manager->fetchAudioChunk(std::vector<uint8_t>(20, 9), soundKey, 0, 0x4000);
    take();
    check(!sound->isFailed, "a part of a song is awaited");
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
    check(sound->isFailed && sound->linkLost, "the part that was on its way is known to be cut, not refused");
    Server::change([] { Server::away = false; });
    until([&] { return resubscribed == 1; }, "the link comes back");
    until([] { std::lock_guard<std::mutex> g(Server::mutex); return !Server::dead && Server::logins == 1; }, "signed in again");
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    check(!(*ShannonConnection::timeout)(), "a new link gets its two minutes before the first ping");
    // A song asked for on a link that went silent: only the missing answer tells.
    auto silent = [] {
        std::unique_lock<std::mutex> g(Server::mutex);
        auto &timeout = *ShannonConnection::timeout;   // written each time the receiver is back for more
        g.unlock();
        return timeout();
    };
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
    // Pressed again and again on a dead link, a button must not hide it.
    Server::change([] { Server::dead = true; });
    until([&] { return resubscribed == 2; }, "a fresh link");
    auto part = [](int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); };
    for (int i = 0; i < 4; i++) { manager->execute(MercuryType::GET, "hm://metadata/3/track/00", none); part(AUDIOCHUNK_TIMEOUT_MS / 3); }
    check(silent(), "the oldest question counts, not the last one");
    Server::change([] { Server::sent.clear(); Server::dead = true; });
    until([&] { return resubscribed == 3; }, "a fresh link again");
    // The same for the parts of a song: two on their way, then a third.
    auto ask = [&] { return manager->fetchAudioChunk(std::vector<uint8_t>(20, 9), soundKey, 0, 0x4000); };
    auto bring = [&](const Packet &request, size_t bytes) {
        std::vector<uint8_t> data(request.data.begin(), request.data.begin() + 2);
        data.resize(2 + bytes, 7);
        Server::change([&] { Server::answers.push_back(Packet(0x09, data)); });
    };
    {
        auto one = ask(); part(AUDIOCHUNK_TIMEOUT_MS / 2); auto two = ask(); part(AUDIOCHUNK_TIMEOUT_MS * 2 / 3);
        check(silent(), "the first part that never comes means a dead link, whatever is asked for after it");
        // Slow is not dead: something of the first came.
        auto first = take(), second = take();
        bring(first, 64);
        until([&] { return !silent(); }, "a part that is coming keeps the link");
        wait();
        check(silent(), "one that stops halfway means a dead link too");
        bring(first, 0); bring(second, 0);
        until([&] { return one->isLoaded && two->isLoaded; }, "both are complete");
        wait();
        check(!silent(), "with nothing left on its way, silence is fine");
        auto skipped = ask(); take(); skipped.reset();
        wait();
        check(!silent(), "nobody waits for a part of a song that was skipped");
    }

    // Nothing comes through a Wi-Fi that says it is there: it is left and joined.
    std::vector<bool> joins;
    manager->connectNetwork = [&](bool again) { joins.push_back(again); };
    Server::change([] { Server::unreachable = 3; Server::dead = true; });
    until([&] { return resubscribed == 4; }, "the link comes back after failures");
    check(joins == std::vector<bool>({false, false, true, false}), "the Wi-Fi is joined afresh after two failures, not at each one");
    // A login turned down is no link: the next try waits.
    Server::change([] { Server::refusals = 1; Server::dead = true; });
    auto logins = [] { std::lock_guard<std::mutex> g(Server::mutex); return Server::logins; };
    until([&] { return logins() == 5; }, "signs in again");
    std::this_thread::sleep_for(std::chrono::milliseconds(RECONNECTION_RETRY_MS / 2));
    check(!manager->isConnected() && resubscribed == 4 && logins() == 5, "a refused login is not a link, and is not repeated at once");
    until([&] { return resubscribed == 5; }, "the next login is tried");
    check(manager->isConnected() && logins() == 6, "and makes the link");
    joins.clear();
    Server::change([] { Server::refusals = 3; Server::dead = true; });
    until([&] { return resubscribed == 6; }, "signed in after three refusals");
    check(joins == std::vector<bool>({false, false, false, false}), "a refused login came through the Wi-Fi: it is not left for that");
    // Refused each time, as when the account was signed out everywhere: it is
    // said, and asked for once in a while, not every five seconds for good.
    Server::change([] { Server::refusals = 4; Server::dead = true; });
    int before = logins();
    until([&] { return logins() == before + 3; }, "three tries");
    std::this_thread::sleep_for(std::chrono::milliseconds(RECONNECTION_RETRY_MS * 3 / 2));
    check(logins() == before + 3 && manager->refused(), "after three refusals the next try waits longer");
    until([&] { return resubscribed == 7; }, "signed in when the account is taken again");
    check(!manager->refused() && logins() == before + 5, "and it is no longer refused");
    // No network: no access point is tried, and none is given up for it.
    int looks = 0;
    manager->networkUp = [&] { return ++looks > 2; };
    Server::change([] { Server::unreachable = 1; Server::dead = true; });
    until([&] { return resubscribed == 8; }, "signed in once there is a network");
    check(looks == 4, "servers are left alone without a network");
    std::puts("PASS link: songs that cannot play are announced, a free account known, other versions, keys rationed, kept, shared and lost, bare metadata, buttons while the link is down, new link kept, silent link, Wi-Fi joined afresh, refused login");
    std::fflush(stdout);
    std::_Exit(0);
}
