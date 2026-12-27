// What the player does with a queue: the end of a list part keeps the sound
// already buffered, a jump back reaches the song still heard, and skipping fast
// neither crashes nor ends in silence.
#include "SpircController.h"
#include "BellLogger.h"
#include <cstdio>
#include <cstdlib>

std::shared_ptr<ConfigJSON> configMan;
char deviceId[] = "test-device";
struct Quiet : bell::AbstractLogger {
    void debug(const char *, int, const char *, const char *, ...) override {}
    void info(const char *, int, const char *, const char *, ...) override {}
    void error(const char *, int, const char *, const char *, ...) override {}
};
struct Sink : AudioSink { void feedPCMFrames(const uint8_t *, size_t) override {} };
static void check(bool ok, const char *message) { if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::_Exit(1); } }
using Stream = ChunkedAudioStream;
static SpircController *controller;
template <class T> static void until(T ready, const char *message) {
    auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (controller->update(), !ready()) { check(std::chrono::steady_clock::now() < limit, message); std::this_thread::yield(); }
}
static std::string song(int n) { std::string id(22, '0'); id[20] = '0' + n / 10; id[21] = '0' + n % 10; return "spotify:track:" + id; }
static int number(const std::vector<uint8_t> &gid) { int v = gid[14] * 256 + gid[15]; return v / 62 * 10 + v % 62; }

static int flushes = 0, ends = 0, failures = 0;
static Stream *hear(int n) {
    SpotifyTrack *track = nullptr;
    until([&] { track = SpotifyTrack::newest.exchange(nullptr); return track; }, "a song is asked for");
    check(number(track->gid) == n, "the right song is asked for");
    track->key();
    Stream *stream = track->audioStream.get();
    until([&] { return Stream::playing == stream; }, "the song starts");
    return stream;
}

// A frame from the phone of the same account.
static void phone(MessageType type, bool active, bool on = false, int64_t since = 0) {
    Frame frame = {};
    frame.has_typ = true; frame.typ = type; frame.ident = strdup("phone");
    frame.has_device_state = true; frame.device_state.has_is_active = true; frame.device_state.is_active = active;
    if (since) { frame.device_state.has_became_active_at = true; frame.device_state.became_active_at = since; }
    frame.has_state = frame.state.has_shuffle = frame.state.has_repeat = true;
    frame.state.shuffle = frame.state.repeat = on;
    auto part = pbEncode(Frame_fields, &frame);
    pb_release(Frame_fields, &frame);
    std::vector<uint8_t> data(15);
    data.push_back(part.size() >> 8); data.push_back(part.size());
    data.insert(data.end(), part.begin(), part.end());
    MercuryManager::frames(std::make_unique<MercuryResponse>(data));
}

int main() {
    alarm(50);
    bell::bellGlobalLogger = std::make_shared<Quiet>();
    configMan = std::make_shared<ConfigJSON>("", nullptr);
    SpircController player(std::make_shared<MercuryManager>(), "someone", std::make_shared<Sink>());
    controller = &player;
    std::atomic<bool> queueEnded{false};
    player.flushAudio = [] { flushes++; };
    player.queueEnded = [&] { queueEnded = true; };

    // Every button and every frame of a phone before a song was ever chosen.
    int plays = 0;
    auto everything = [&] {
        for (bool on : {true, false}) {
            for (auto type : {MessageType_kMessageTypeShuffle, MessageType_kMessageTypeRepeat, MessageType_kMessageTypeNext,
                              MessageType_kMessageTypePrev, MessageType_kMessageTypePlay, MessageType_kMessageTypeLoad}) phone(type, false, on);
            player.prevSong(); player.nextSong(); player.playToggle(); player.playToggle(); player.seek(1000);
        }
        player.reloadAfterReconnect();
    };
    player.setEventHandler([&](CSpotEvent &e) { if (e.eventType == CSpotEventType::LOAD || (e.eventType == CSpotEventType::PLAY_PAUSE && !std::get<bool>(e.data))) plays++; });
    everything();
    check(!SpotifyTrack::newest && !plays, "nothing plays without a song");
    check(!MercuryManager::active, "nor takes the sound from another device");
    ends = flushes = 0;
    player.setEventHandler([](CSpotEvent &e) { if (e.eventType == CSpotEventType::QUEUE_END) ends++; if (e.eventType == CSpotEventType::LOAD_FAILED) failures++; });

    player.playTracks({song(1), song(2)}, "", 0, true);
    check(flushes == 1, "choosing a song stops the one before");
    hear(1)->ended = true;
    hear(2)->ended = true;
    until([&] { return queueEnded.load(); }, "the app is asked for the rest of the list");
    player.playTracks({song(3), song(4), song(5)}, "", 0, false, true);
    Stream *third = hear(3);
    check(flushes == 1, "the next part of a list must not cut the end of the song");
    check(!trespassed, "the end of a song is handled by the thread of the commands");
    player.seekPrevious(1000, false);
    check(flushes == 1 && !third->cancelled, "a song of the part before is out of reach");

    third->ended = true;
    hear(4);
    player.seekPrevious(9000, true);
    Stream *again = hear(3);
    check(again->startMs == 9000 && again->isPaused && flushes == 2, "a jump back in the last seconds reaches the song heard");
    again->ended = true;
    hear(4)->ended = true;
    hear(5)->ended = true;
    until([] { return ends == 1; }, "the end of the queue is announced");
    player.seekPrevious(2000, false);
    again = hear(5);
    check(again->startMs == 2000, "also at the end of the queue");

    again->ended = true;
    until([] { return ends == 2; }, "the end again");
    player.setPause(false);
    hear(3);

    // R on the last song leaves it on the screen: a jump goes there.
    player.nextSong();
    hear(4);
    player.nextSong();
    hear(5);
    player.nextSong();
    check(ends == 3, "next on the last song ends the queue");
    player.seekPrevious(3000, true);
    again = hear(5);
    check(again->startMs == 3000 && again->isPaused, "a jump after the end stays on the song shown");
    player.playTracks({song(3), song(4), song(5)}, "", 0);
    hear(3);

    // R twice before the last song has loaded: the queue is over, its key comes too late.
    player.nextSong();
    hear(4);
    player.nextSong();
    SpotifyTrack *late = SpotifyTrack::newest.exchange(nullptr);
    player.nextSong();
    check(ends == 4, "R while the last song loads ends the queue");
    SpotifyTrack::lateKey(late);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    controller->update();
    check(!SpotifyTrack::newest && !Stream::playing, "a song that loads after the end stays silent");
    player.playToggle();
    hear(3);

    // The last song ends as R is pressed: over, once.
    player.nextSong();
    hear(4);
    player.nextSong();
    hear(5)->ended = true;
    auto over = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (Stream::playing) check(std::chrono::steady_clock::now() < over, "the last song ends");
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    player.nextSong();
    controller->update();
    check(ends == 5 && !SpotifyTrack::newest, "R as the last song ends does not start the queue again");
    player.playToggle();
    hear(3);

    // Play after a refused key asks for the same song again.
    player.nextSong();
    SpotifyTrack::newest.exchange(nullptr)->failedTrackCallback(2);
    until([] { return failures == 1; }, "a refused key is announced");
    player.playToggle();
    check(!hear(4)->isPaused, "play tries the same song again");

    // One that cannot play is passed over when the music gets there by itself.
    // Asked for, it says why there is no sound.
    player.playTracks({song(1), song(2), song(3), song(4)}, "", 0);
    hear(1)->ended = true;
    auto refuse = [](int n) {
        SpotifyTrack *track = nullptr;
        until([&] { track = SpotifyTrack::newest.exchange(nullptr); return track; }, "a song is asked for");
        check(number(track->gid) == n, "the song that cannot play is asked for");
        track->failedTrackCallback(SpotifyTrack::Unavailable);
    };
    refuse(2); refuse(3);
    hear(4);
    check(failures == 1, "the music goes on without a song that cannot play");
    player.prevSong();
    refuse(3);
    until([] { return failures == 2; }, "a song asked for that cannot play is announced");
    player.nextSong();
    hear(4)->ended = true;
    until([] { return ends == 6; }, "the end of this queue");
    player.prevSong();
    refuse(3);
    until([] { return failures == 3; }, "L after the end goes to the song before the last");
    player.playTracks({song(3), song(4), song(5)}, "", 0);
    hear(3);

    // Buttons pressed while a song loads.
    player.nextSong();
    player.seek(7000);
    check(hear(4)->startMs == 7000, "a jump while the song loads is kept");
    player.seekPrevious(0, true);
    player.prevSong();
    hear(3)->ended = true;
    SpotifyTrack::newest = nullptr;
    until([] { return SpotifyTrack::newest.load(); }, "the next one loads");
    player.seekPrevious(5000, true);
    player.playToggle();
    check(!hear(3)->isPaused, "play while a song loads paused");
    player.nextSong();
    player.playToggle();
    check(hear(4)->isPaused, "pause while a song loads");

    // A phone sends an empty list: the song here goes on.
    Stream *kept = Stream::playing;
    phone(MessageType_kMessageTypeLoad, false);
    check(Stream::playing == kept && !kept->cancelled, "an empty list from a phone changes nothing");

    // X again and again on a song that takes its time: it loads once.
    static std::atomic<bool> heard{false};
    player.heard = [] { return heard.load(); };
    std::vector<std::string> album = {song(1), song(2), song(3)}, longer = {song(0), song(1), song(2), song(3)};
    flushes = 0;
    player.playTracks(album, "", 1);
    SpotifyTrack *only = SpotifyTrack::newest.exchange(nullptr);
    player.playTracks(album, "", 1);
    player.playTracks(longer, "", 2);
    check(!SpotifyTrack::newest && flushes == 1, "a song that loads is not asked for again");
    only->key();
    Stream *patient = only->audioStream.get();
    until([&] { return Stream::playing == patient; }, "it starts");
    player.playTracks(longer, "", 2);
    check(!SpotifyTrack::newest && !patient->cancelled && flushes == 1, "nor before its first note");
    player.playToggle();
    player.playTracks(longer, "", 2);
    check(!patient->isPaused && !SpotifyTrack::newest, "X on it plays it if it was paused");
    player.nextSong();
    check(number(SpotifyTrack::newest.load()->gid) == 3, "the last list sent is the one that goes on");
    player.prevSong();
    hear(2);
    heard = true;
    player.playTracks(longer, "", 2);
    hear(2);
    check(flushes == 4, "once heard, X starts it again");
    heard = false;
    player.seek(30000);
    player.playTracks(longer, "", 2);
    hear(2);
    player.playTracks(longer, "", 1);
    hear(1);
    player.playTracks(longer, "", 0);
    hear(0);
    player.prevSong();
    check(!SpotifyTrack::newest, "L on the first song does not stop it before it is heard");
    heard = true;
    player.prevSong();
    hear(0);

    // Every button tells the account the whole queue, 10 KB: once in a while,
    // the last state, and not while the network takes nothing.
    auto pass = [&](int ms) { auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms); while (std::chrono::steady_clock::now() < end) { player.update(); std::this_thread::sleep_for(std::chrono::milliseconds(1)); } };
    pass(600);
    MercuryManager::told = 0;
    player.nextSong(); player.update();
    check(MercuryManager::told == 1, "the first press is told at once");
    player.nextSong(); player.update(); player.prevSong(); player.update(); player.nextSong(); player.update();
    check(MercuryManager::told == 1, "the next ones together");
    pass(300);
    check(MercuryManager::told == 2 && MercuryManager::index == 2, "with where they led");
    MercuryManager::stalled = true;
    player.nextSong(); pass(300); player.prevSong(); pass(300);
    check(MercuryManager::told == 2, "nothing piles up on a stalled link");
    MercuryManager::stalled = false;
    player.update();
    check(MercuryManager::told == 3 && MercuryManager::index == 2, "the account hears where the music is once it is back");
    hear(2);
    player.playTracks({song(3), song(4), song(5)}, "", 1);
    hear(4);
    player.setPause(true);

    // Another device takes over: play here goes on where it was left.
    player.setPause(false);
    Stream *left = Stream::playing;
    phone(MessageType_kMessageTypeNotify, true, false, 1000);
    check(!left->isPaused, "what the phone sent before the song started here does not stop it");
    phone(MessageType_kMessageTypeNotify, true);
    check(left->isPaused, "another device playing stops the sound here");
    player.playToggle();
    check(Stream::playing == left && !left->cancelled && !left->isPaused, "play goes on with the same song");
    player.prevSong();
    hear(3);
    player.nextSong();
    hear(4);

    // The song ends and next is pressed before that is handled: one song on, not two.
    player.nextSong();
    Stream *fifth = hear(5);
    player.prevSong();
    Stream *fourth = hear(4);
    check(fifth != fourth, "back to the song before");
    fourth->ended = true;
    auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (Stream::playing) check(std::chrono::steady_clock::now() < limit, "the song ends");
    std::this_thread::sleep_for(std::chrono::milliseconds(20));   // it says so right after
    player.nextSong();
    controller->update();
    hear(5);

    // A button while a loaded song waits for the player to take it.
    Stream::holding = true;
    player.nextSong(); player.prevSong();
    SpotifyTrack *waiting = SpotifyTrack::newest.exchange(nullptr);
    waiting->key();
    Stream *offered = waiting->audioStream.get();
    player.setPause(true);
    check(offered->isPaused, "a pause reaches a song that is about to start");
    player.setPause(false);
    check(!offered->isPaused, "play too");
    Stream::holding = false;
    until([&] { return Stream::playing == offered; }, "and it starts");

    // Keys arrive while the player looks for its next song, and are overtaken.
    for (int round = 0; round < 20000; round++) {
        if (round % 1000 == 0) alarm(50);   // a busy machine is slow, a deadlock stops
        player.nextSong();
        if (round % 3) player.prevSong();
        SpotifyTrack *track = SpotifyTrack::newest.exchange(nullptr);
        if (round % 5) { track->key(); if (round % 7 == 0) std::this_thread::yield(); }
        if (round % 10 == 6) {
            Stream *stream = track->audioStream.get();
            until([&] { return Stream::playing == stream; }, "the last song asked for starts");
            check(!stream->cancelled, "the last song asked for keeps playing");
        }
    }
    check(!trespassed, "one thread owns the queue");
    std::puts("PASS player: a song that loads is not started again, few words to the account, buttons without a song, list parts without a cut, jump back at the end of a song, play after the end or a failure, 20000 skips");
    std::fflush(stdout);
    std::_Exit(0);
}
