// A track must open without holding the thread that answers the buttons, play
// to its end once, and a track that was skipped must not count as finished: it
// used to skip a second one when the link was slow.
#include "fake_mercury.h"
#include "ChunkedAudioStream.h"
#include "BellLogger.h"
#include <cstdio>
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

int main(int, char **argv) {
    alarm(50);
    bell::setDefaultLogger();
    std::ifstream file(argv[1], std::ios::binary);
    std::vector<uint8_t> song(167), id(20, 1), key(16, 0x42), pcm(4096);   // Spotify puts 167 bytes before the Ogg
    song.insert(song.end(), std::istreambuf_iterator<char>(file), {});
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
    std::puts("PASS audio stream: lost header, link down, exact samples, jump while opening and playing, skip during a stall, skip before the start");
}
