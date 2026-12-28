// A track must open without holding the thread that answers the buttons, play
// to its end once, and a track that was skipped must not count as finished: it
// used to skip a second one when the link was slow.
#include "fake_mercury.h"
#include "ChunkedAudioStream.h"
#include "BellLogger.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <unistd.h>

static void check(bool ok, const char *message) { if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); } }
using Clock = std::chrono::steady_clock;
static double since(Clock::time_point t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); }

struct Heard { std::atomic<size_t> bytes{0}; int finished = 0; uint32_t sum = 2166136261u; };
static void listen(ChunkedAudioStream &stream, Heard &heard) {
    stream.pcmCallback = [&heard](uint8_t *pcm, size_t n) {
        for (size_t i = 0; i < n; i += 2) heard.sum = (heard.sum ^ uint32_t(pcm[i] | pcm[i + 1] << 8)) * 16777619u;
        heard.bytes += n;
    };
    stream.streamFinishedCallback = [&heard] { heard.finished++; };
}

static std::vector<uint8_t> load(const char *path) {
    std::ifstream file(path, std::ios::binary);
    std::vector<uint8_t> song(167);   // Spotify puts 167 bytes before the Ogg
    song.insert(song.end(), std::istreambuf_iterator<char>(file), {});
    return song;
}

int main(int, char **argv) {
    alarm(50);
    bell::setDefaultLogger();
    std::vector<uint8_t> song = load(argv[1]), id(20, 1), key(16, 0x42), pcm(4096);
    check(song.size() > 200000, "the song is there");
    {
        auto manager = std::make_shared<MercuryManager>(song, key);
        manager->loseStart = 0;
        auto began = Clock::now();
        ChunkedAudioStream stream(id, key, 0, manager, 0, false);
        check(since(began) < 100, "opening a track must not wait for its header");
        Heard heard; listen(stream, heard);
        stream.startPlaybackLoop(pcm.data(), pcm.size());
        check(manager->lost == 1 && heard.bytes == 8 * 44100 * 4, "the whole song after a lost header");
        check(heard.finished == 1, "the end is announced once");
        check(heard.sum == 0xcd5919c9, "the samples the hardware test expects");
    }
    // The volume Spotify measured for the song: only ever turned down.
    {
        struct Case { float gain, peak; int level; } cases[] = {{-6, 0.5, 16423}, {3, 0.5, 0x8000}, {0, 1.25, 26214}, {-6, 1.25, 16423},
            {0, 0, 0x8000}, {NAN, 1, 0x8000}, {-3, NAN, 0x8000}, {-INFINITY, 1, 0x8000}};
        for (auto &c : cases) {
            auto tagged = song;
            std::memcpy(&tagged[144], &c.gain, 4); std::memcpy(&tagged[148], &c.peak, 4);
            auto manager = std::make_shared<MercuryManager>(tagged, key);
            ChunkedAudioStream stream(id, key, 8000, manager, 0, false);
            struct Sink : AudioSink { int level = 0, times = 0; void feedPCMFrames(const uint8_t *, size_t) override {} void songStarts(int l) override { level = l; times++; } };
            auto sink = std::make_shared<Sink>();
            stream.audioSink = sink;
            Heard heard; listen(stream, heard);
            stream.startPlaybackLoop(pcm.data(), pcm.size());
            if (sink->times != 1 || std::abs(sink->level - c.level) > 2) std::fprintf(stderr, "gain %f peak %f: %d, %d times\n", c.gain, c.peak, sink->level, sink->times);
            check(sink->times == 1 && std::abs(sink->level - c.level) <= 2 && heard.sum == 0xcd5919c9, "the volume of the song is told once, its samples are left alone");
        }
    }
    // The length Spotify announces is enough to start: on a PSP-3000 the end of
    // the file, read only to learn it, held a song back for 6.8 s. The length
    // may be off, the samples are the same.
    const uint32_t tail = (song.size() / 4 - 0x1000 + 3) / 4 * 16;
    for (uint32_t announced : {8000, 7600, 8400}) {
        auto manager = std::make_shared<MercuryManager>(song, key);
        manager->loseStart = tail;
        manager->loseForever = true;
        ChunkedAudioStream stream(id, key, announced, manager, 0, false);
        Heard heard; listen(stream, heard);
        stream.startPlaybackLoop(pcm.data(), pcm.size());
        check(!manager->requests(tail), "a song starts without the end of its file");
        check(heard.bytes == 8 * 44100 * 4 && heard.sum == 0xcd5919c9 && heard.finished == 1, "and plays whole, the same samples");
    }
    for (uint32_t to : {1, 500, 2000, 4321, 6000, 7999}) {
        uint32_t sums[2]; size_t lengths[2];
        for (int known : {0, 1}) {
            auto manager = std::make_shared<MercuryManager>(song, key);
            ChunkedAudioStream stream(id, key, known ? 8000 : 0, manager, to, false);
            Heard heard; listen(stream, heard);
            stream.startPlaybackLoop(pcm.data(), pcm.size());
            sums[known] = heard.sum; lengths[known] = heard.bytes;
        }
        check(sums[0] == sums[1] && lengths[0] == lengths[1], "a jump lands on the same sample without the end of the file");
        check(lengths[1] == size_t(8 * 44100 - to * 441 / 10) * 4, "the one asked for");
    }
    {
        // The Wi-Fi is away when the song opens. The other thread stands for
        // the decoder's: only that one may wait.
        auto manager = std::make_shared<MercuryManager>(song, key);
        manager->connected = false;
        std::thread back([&] { std::this_thread::sleep_for(std::chrono::milliseconds(300)); manager->connected = true; });
        auto began = Clock::now();
        ChunkedAudioStream stream(id, key, 0, manager, 0, false);
        check(since(began) < 100, "opening a track must not wait for the link");
        Heard heard; listen(stream, heard);
        stream.startPlaybackLoop(pcm.data(), pcm.size());
        back.join();
        check(heard.bytes == 8 * 44100 * 4 && heard.finished == 1, "the whole song once the link is back");
    }
    {
        // The end of the file, which the decoder reads to open, is late.
        auto manager = std::make_shared<MercuryManager>(song, key);
        manager->loseStart = (song.size() / 4 - 0x1000 + 3) / 4 * 16;
        ChunkedAudioStream stream(id, key, 0, manager, 0, false);
        Heard heard; listen(stream, heard);
        std::thread player([&] { stream.startPlaybackLoop(pcm.data(), pcm.size()); });
        while (!manager->lost) std::this_thread::yield();
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        auto began = Clock::now();
        stream.seekMs(6000);
        check(since(began) < 20, "a jump must not wait for the file");
        player.join();
        check(heard.bytes == 2 * 44100 * 4 && heard.finished == 1, "a jump made while the song opens is kept");
    }
    {
        auto manager = std::make_shared<MercuryManager>(song, key);
        ChunkedAudioStream stream(id, key, 0, manager, 3000, false);
        Heard heard; listen(stream, heard);
        std::atomic<bool> hold{true};
        auto count = stream.pcmCallback;
        stream.pcmCallback = [&](uint8_t *data, size_t n) { count(data, n); while (hold) std::this_thread::yield(); };
        std::thread player([&] { stream.startPlaybackLoop(pcm.data(), pcm.size()); });
        while (!heard.bytes) std::this_thread::yield();
        size_t before = heard.bytes;
        stream.seekMs(7000);
        hold = false;
        player.join();
        check(heard.bytes == before + 44100 * 4, "a jump lands on the sample asked for");
    }
    {
        auto manager = std::make_shared<MercuryManager>(song, key);
        manager->loseStart = AUDIO_CHUNK_SIZE;
        manager->loseForever = true;
        ChunkedAudioStream stream(id, key, 0, manager, 0, false);
        Heard heard; listen(stream, heard);
        std::thread player([&] { stream.startPlaybackLoop(pcm.data(), pcm.size()); });
        size_t before;
        do { before = heard.bytes; std::this_thread::sleep_for(std::chrono::milliseconds(30)); } while (!before || heard.bytes != before);
        auto began = Clock::now();
        stream.cancel();
        player.join();
        check(since(began) < 100, "a skip must not wait for the missing chunk");
        check(heard.finished == 0, "a skipped track is not a finished one");
    }
    {
        auto manager = std::make_shared<MercuryManager>(song, key);
        ChunkedAudioStream stream(id, key, 0, manager, 0, false);
        Heard heard; listen(stream, heard);
        stream.cancel();
        stream.startPlaybackLoop(pcm.data(), pcm.size());
        check(heard.bytes == 0 && heard.finished == 0, "a track skipped before it starts stays silent");
    }
    // The console plays 44.1 kHz stereo and nothing else: 441 Hz of one channel
    // come out of both, at their speed.
    {
        auto manager = std::make_shared<MercuryManager>(load("tests/mono.ogg"), key);
        ChunkedAudioStream stream(id, key, 2000, manager, 0, false);
        std::vector<int16_t> heard;
        int finished = 0;
        stream.pcmCallback = [&](uint8_t *data, size_t size) { heard.insert(heard.end(), (int16_t *) data, (int16_t *) (data + size)); };
        stream.streamFinishedCallback = [&] { finished++; };
        stream.startPlaybackLoop(pcm.data(), pcm.size());
        int rises = 0;
        bool same = true;
        for (size_t i = 0; i + 3 < heard.size(); i += 2) { same &= heard[i] == heard[i + 1]; rises += heard[i] < 0 && heard[i + 2] >= 0; }
        std::printf("mono: %zu frames, %d periods\n", heard.size() / 2, rises);
        check(heard.size() == 2 * 2 * 44100 && same && std::abs(rises - 882) <= 1 && finished == 1, "a mono song plays on both sides, at its speed");
    }
    // Another rate is refused, as a stream that fails, rather than played slower.
    {
        auto manager = std::make_shared<MercuryManager>(load("tests/48000.ogg"), key);
        ChunkedAudioStream stream(id, key, 2000, manager, 0, false);
        Heard heard; listen(stream, heard);
        bool refused = false;
        try { stream.startPlaybackLoop(pcm.data(), pcm.size()); } catch (const std::exception &) { refused = true; }
        check(refused && !heard.bytes && !heard.finished, "a song at 48 kHz is refused");
    }
    // A skip throws the sound ahead away, then the next song comes. The block
    // being decoded meanwhile followed it: a scrap of the old song before the new
    // one, and the next press of R dropped that scrap instead of a song.
    int scraps = 0;
    for (int i = 0; i < 40; i++) {
        auto manager = std::make_shared<MercuryManager>(song, key);
        ChunkedAudioStream stream(id, key, 8000, manager, 0, false);
        std::atomic<int> blocks{0};
        std::atomic<bool> skipped{false};
        stream.pcmCallback = [&](uint8_t *, size_t) { scraps += skipped; blocks++; };
        stream.streamFinishedCallback = [] {};
        std::thread player([&] { stream.startPlaybackLoop(pcm.data(), pcm.size()); });
        while (blocks < 10) {}
        stream.cancel();
        skipped = true;
        player.join();
    }
    std::printf("%d blocks after 40 skips\n", scraps);
    check(scraps < 10, "nothing of a song comes after it was skipped");
    // Half a chunk under the ear or ahead of it: the other half is asked for too.
    for (int64_t torn : {int64_t(0x10000), int64_t(AUDIO_CHUNK_SIZE)}) {
        auto manager = std::make_shared<MercuryManager>(song, key);
        manager->tearStart = torn;
        ChunkedAudioStream stream(id, key, 8000, manager, 0, false);
        Heard heard; listen(stream, heard);
        stream.startPlaybackLoop(pcm.data(), pcm.size());
        check(manager->tearStart == -1, "a chunk came torn");
        check(heard.bytes == 8 * 44100 * 4 && heard.finished == 1, "a song outlives a chunk cut short");
    }
    // Nothing is caught above the decoder, which is C: an exception that got
    // that far ended the program.
    {
        auto manager = std::make_shared<MercuryManager>(song, key);
        ChunkedAudioStream stream(id, key, 8000, manager, 0, false);
        Heard heard; listen(stream, heard);
        auto feed = stream.pcmCallback;
        stream.pcmCallback = [&](uint8_t *data, size_t size) { feed(data, size); manager->noMemory = true; };
        stream.startPlaybackLoop(pcm.data(), pcm.size());
        check(heard.bytes > 0 && heard.finished == 1, "a song without memory for its next chunk ends there");
    }
    // A range the server refuses, met by the reader or by a jump: the song ends
    // there, once, and is not asked for again every 1024 bytes back to its start.
    std::vector<uint8_t> longer = song;
    longer.resize(song.size() + 20 * AUDIO_CHUNK_SIZE);   // no sound there, only the way back from it
    for (bool jump : {false, true}) {
        auto manager = std::make_shared<MercuryManager>(jump ? longer : song, key);
        manager->refuseFrom = AUDIO_CHUNK_SIZE;
        ChunkedAudioStream stream(id, key, jump ? 60000 : 8000, manager, jump ? 50000 : 0, false);
        Heard heard; listen(stream, heard);
        stream.startPlaybackLoop(pcm.data(), pcm.size());
        std::printf("refused %d times\n", manager->refused.load());
        check(!jump || manager->refused <= 12, "a refused range is not asked for without end");
        check(heard.finished == 1, "the song ends there, once");
        check(!jump || !heard.bytes, "a jump that failed does not play from elsewhere");
    }
    // The jump fails, the link comes back: it is made all the same.
    {
        auto manager = std::make_shared<MercuryManager>(song, key);
        manager->refuseFrom = AUDIO_CHUNK_SIZE;
        manager->refuseCount = 5;
        ChunkedAudioStream stream(id, key, 8000, manager, 6000, false);
        Heard heard; listen(stream, heard);
        stream.startPlaybackLoop(pcm.data(), pcm.size());
        check(heard.bytes == 2 * 44100 * 4 && heard.finished == 1, "a jump cut by the network is made once it is back");
    }
    // A link that keeps going is not a refusal: the song waits for it, whole.
    for (int64_t from : {0, AUDIO_CHUNK_SIZE}) for (uint32_t to : {0, 6000}) {
        auto manager = std::make_shared<MercuryManager>(song, key);
        manager->refuseFrom = from;
        manager->refuseCount = 10;
        manager->linkLost = true;
        ChunkedAudioStream stream(id, key, 8000, manager, to, false);
        Heard heard; listen(stream, heard);
        stream.startPlaybackLoop(pcm.data(), pcm.size());
        check(heard.bytes == (8000 - to) / 1000 * 44100 * 4 && heard.finished == 1, "a song outlives a link that is lost ten times");
    }
    // To the end or past it, after a jump that failed too: the song is over, not started again.
    for (int refusals : {0, 5}) for (uint32_t to : {8000, 9000}) {
        auto manager = std::make_shared<MercuryManager>(song, key);
        if (refusals) manager->refuseFrom = AUDIO_CHUNK_SIZE;
        manager->refuseCount = refusals;
        ChunkedAudioStream stream(id, key, 8000, manager, to, false);
        Heard heard; listen(stream, heard);
        stream.startPlaybackLoop(pcm.data(), pcm.size());
        check(heard.bytes < 44100 * 4 / 10 && heard.finished == 1, "a jump to the end ends the song");
    }
    std::puts("PASS audio stream: start without the end of the file, lost header, link down, exact samples, jump while opening and playing, skip during a stall, skip before the start");
}
