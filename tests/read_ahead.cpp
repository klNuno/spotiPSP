// The chunks after the one being read must be on their way early, an answer
// that never comes must be asked for again before the sound runs out, and a
// seek near the start of a file must not ask for a position below zero.
#include "fake_mercury.h"
#include "ChunkedByteStream.h"
#include "BellLogger.h"
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <unistd.h>

static void check(bool ok, const char *message) { if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); } }

int main() {
    alarm(40);   // a lost chunk must not hang the test either
    bell::setDefaultLogger();
    std::vector<uint8_t> id(20, 1), key(16, 0x42);
    auto manager = std::make_shared<MercuryManager>(MercuryManager::noise(10 * AUDIO_CHUNK_SIZE + 4321), key);
    ChunkedByteStream stream(manager);
    stream.setFileInfo(id, key);
    stream.fetchFileInformation(true);
    check(stream.size() == manager->plain.size(), "file size from the header chunk");
    stream.setEnableLoadAhead(true);
    // Chunk 5 gets no answer the first time.
    manager->loseStart = 5 * AUDIO_CHUNK_SIZE;
    std::vector<uint8_t> out;
    uint8_t block[1024];
    stream.seek(0);
    double worst = 0;
    // The link is never silent: only a later chunk tells that this one is lost.
    std::atomic<bool> busy{true};
    std::thread others([&] { while (busy) { AudioChunk::linkHeardAt = AudioChunk::clockMs(); std::this_thread::sleep_for(std::chrono::milliseconds(5)); } });
    while (out.size() < manager->plain.size()) {
        auto began = std::chrono::steady_clock::now();
        size_t n = stream.read(block, sizeof(block));
        worst = std::max(worst, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count());
        check(n > 0, "a read must return data");
        out.insert(out.end(), block, block + n);
        // The player reads a chunk far slower than the link brings one.
        std::this_thread::sleep_for(std::chrono::microseconds(700));
        check(manager->inFlight() <= 2, "two requests at most on the way");
    }
    busy = false;
    others.join();
    check(out == manager->plain, "the audio must arrive whole and in order");
    check(manager->lost == 1 && manager->requests(5 * AUDIO_CHUNK_SIZE) == 2, "the lost chunk must be asked for again");
    std::printf("longest read %.1f ms, most chunks ahead %d\n", worst, manager->mostAhead);
    check(worst < 100, "the lost chunk must be recovered before the reader needs it");
    check(manager->mostAhead >= 4, "four chunks must be ready ahead");

    // Chunk 0 is gone by now; only the first 64 KB stay in memory.
    auto began = std::chrono::steady_clock::now();
    stream.seek(100 * 1024);
    size_t n = stream.read(block, sizeof(block));
    check(n == sizeof(block) && std::equal(block, block + n, manager->plain.begin() + 100 * 1024), "seek back to the first chunk");
    check(std::chrono::steady_clock::now() - began < std::chrono::milliseconds(100), "seeking near the start must not wait for a lost request");

    // A link that brings a chunk in 3/4 of the time after which silence means a
    // lost answer: the second of two requests takes longer than that to come.
    auto slow = std::make_shared<MercuryManager>(MercuryManager::noise(6 * AUDIO_CHUNK_SIZE), key);
    slow->slowMs = 150;
    auto play = [&](size_t bytes) {
        ChunkedByteStream song(slow);
        song.setFileInfo(id, key);
        song.fetchFileInformation(true);
        check(song.size() == slow->plain.size(), "file size over a slow link");
        song.setEnableLoadAhead(true);
        song.seek(0);
        for (size_t at = 0; at < bytes; at += n) {
            n = song.read(block, sizeof(block));
            check(n > 0 && std::equal(block, block + n, slow->plain.begin() + at), "the audio over a slow link");
            std::this_thread::sleep_for(std::chrono::microseconds(1200));   // a little slower than the link
        }
    };
    play(slow->plain.size());
    for (int i = 0; i < 6; i++) check(slow->requests(i * AUDIO_CHUNK_SIZE) == 1, "a slow answer must not be asked for again");
    // A skip: the next song waits behind what the last one had asked for.
    play(AUDIO_CHUNK_SIZE + 1024);
    play(1024);
    check(slow->requests(0) == 3, "nor the start of the next song");
    // A jump still under way when the song is skipped steps back through it.
    {
        auto left = std::make_shared<MercuryManager>(MercuryManager::noise(10 * AUDIO_CHUNK_SIZE), key);
        ChunkedByteStream skipped(left);
        skipped.setFileInfo(id, key);
        skipped.fetchFileInformation(false);
        skipped.abort();
        for (int at = 9; at > 0; at--) skipped.seek(at * AUDIO_CHUNK_SIZE);
        for (int at = 9; at > 0; at--) check(!left->requests(at * AUDIO_CHUNK_SIZE), "a skipped song asks for nothing more");
    }
    // A Wi-Fi that goes away for half a minute: what is ahead plays on.
    {
        auto weak = std::make_shared<MercuryManager>(MercuryManager::noise(30 * AUDIO_CHUNK_SIZE), key);
        ChunkedByteStream song(weak);
        song.setFileInfo(id, key);
        song.fetchFileInformation(false);
        song.setEnableLoadAhead(true);
        song.seek(0);
        size_t at = 0;
        auto next = [&] {
            size_t n = song.read(block, sizeof(block));
            check(n > 0 && std::equal(block, block + n, weak->plain.begin() + at), "the audio of a song far ahead");
            at += n;
        };
        auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        bool early = false;
        while (weak->mostAhead < ChunkedByteStream::chunksMost) {
            check(std::chrono::steady_clock::now() < limit, "half a minute must be ready ahead");
            next();
            int waiting = weak->inFlight();
            check(waiting <= 2 && (weak->mostAhead < ChunkedByteStream::chunksAhead + 1 || waiting <= 1), "one request at a time once the next ones are there");
            early |= song.settled && waiting;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        check(early, "the next song is prepared without waiting for all of it");
        weak->connected = false;
        std::atomic<bool> played{false};
        std::thread decoder([&] { for (size_t end = at + (ChunkedByteStream::chunksMost - 1) * AUDIO_CHUNK_SIZE; at < end;) next(); played = true; });
        for (auto end = std::chrono::steady_clock::now() + std::chrono::seconds(3); !played && std::chrono::steady_clock::now() < end;) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        check(played, "a link that is down must not hold what is already there");
        decoder.join();
        check(!song.settled, "nor let the next song be asked for");
        weak->connected = true;
        while (at < weak->plain.size()) next();
    }
    std::puts("PASS read-ahead: early requests, lost chunk, seek near the start, slow link, link down");
}
