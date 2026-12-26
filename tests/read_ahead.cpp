// The chunks after the one being read must be on their way early, an answer
// that never comes must be asked for again before the sound runs out, and a
// seek near the start of a file must not ask for a position below zero.
#include "fake_mercury.h"
#include "ChunkedByteStream.h"
#include "BellLogger.h"
#include <cstdio>
#include <cstdlib>

static void check(bool ok, const char *message) { if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); } }

int main() {
    bell::setDefaultLogger();
    std::vector<uint8_t> id(20, 1), key(16, 0x42);
    auto manager = std::make_shared<MercuryManager>(MercuryManager::noise(10 * AUDIO_CHUNK_SIZE + 4321), key);
    ChunkedByteStream stream(manager);
    stream.setFileInfo(id, key);
    stream.fetchFileInformation();
    check(stream.size() == manager->plain.size(), "file size from the header chunk");
    stream.setEnableLoadAhead(true);
    // Chunk 5 gets no answer the first time.
    manager->loseStart = 5 * AUDIO_CHUNK_SIZE;
    std::vector<uint8_t> out;
    uint8_t block[1024];
    stream.seek(0);
    double worst = 0;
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
    std::puts("PASS read-ahead: early requests, lost chunk, seek near the start");
}
