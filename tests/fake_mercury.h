// Stands in for vendor/cspot/include/MercuryManager.h: serves one encrypted
// file from memory, 10 ms per chunk or in order over a slow link, and can lose
// an answer.
#pragma once
#include "AudioChunk.h"
#include <chrono>
#include <map>
#include <thread>
#define AUDIO_CHUNK_SIZE 0x20000

class MercuryManager {
    std::vector<uint8_t> encrypted;
    std::mutex mutex;
    std::vector<std::shared_ptr<AudioChunk>> asked;
    std::map<uint32_t, int> counts;
    std::vector<std::thread> replies;
    uint16_t sequence = 0;
public:
    std::vector<uint8_t> plain;
    int64_t loseStart = -1;
    bool loseForever = false;
    int64_t tearStart = -1;   // half of that chunk comes, once
    std::atomic<bool> noMemory{false};
    std::atomic<int> lost{0};
    std::atomic<int64_t> refuseFrom{INT64_MAX};   // the server says no, at once, from there on
    std::atomic<int> refused{0};
    int refuseCount = INT32_MAX;   // then it says yes
    bool linkLost = false;   // it is the link that goes, each time
    std::atomic<bool> connected{true};
    bool isConnected() { return connected; }
    int mostAhead = 0;
    int slowMs = 0;   // per 128 KB; 0: every answer takes 10 ms
    std::chrono::steady_clock::time_point linkFree;
    static std::vector<uint8_t> noise(size_t size) {
        std::vector<uint8_t> bytes(size);
        for (size_t i = 0; i < size; i++) bytes[i] = uint8_t(i * 7 + i / 251);
        return bytes;
    }
    MercuryManager(std::vector<uint8_t> file, std::vector<uint8_t> &key) : plain(std::move(file)) {
        encrypted = plain;
        std::vector<uint8_t> iv{0x72,0xe0,0x67,0xfb,0xdd,0xcb,0xcf,0x77,0xeb,0xe8,0xbc,0x64,0x3f,0x63,0x0d,0x93};
        Crypto().aesCTRXcrypt(key, iv, encrypted.data(), encrypted.size());
    }
    ~MercuryManager() { for (auto &t : replies) t.join(); }
    std::shared_ptr<AudioChunk> fetchAudioChunk(std::vector<uint8_t> id, std::vector<uint8_t> &key, uint16_t index) {
        return fetchAudioChunk(id, key, index * AUDIO_CHUNK_SIZE / 4, (index + 1) * AUDIO_CHUNK_SIZE / 4);
    }
    std::shared_ptr<AudioChunk> fetchAudioChunk(std::vector<uint8_t>, std::vector<uint8_t> &key, uint32_t start, uint32_t end) {
        while (!connected) std::this_thread::yield();
        if (noMemory) throw std::bad_alloc();
        std::lock_guard<std::mutex> guard(mutex);
        auto chunk = std::make_shared<AudioChunk>(sequence++, key, start * 4, end * 4);
        asked.push_back(chunk);
        counts[start * 4]++;
        if (int64_t(start) * 4 == loseStart) { if (!loseForever) loseStart = -1; lost++; return chunk; }
        if (int64_t(start) * 4 >= refuseFrom && refused < refuseCount) { refused++; chunk->linkLost = linkLost; chunk->isFailed = true; return chunk; }
        if (size_t(start) * 4 >= encrypted.size()) return chunk;   // the server does not answer either
        auto begin = std::max(linkFree, std::chrono::steady_clock::now());
        size_t stop = std::min(size_t(end) * 4, encrypted.size());
        if (int64_t(start) * 4 == tearStart) { tearStart = -1; stop = (start * 4 + stop) / 2; }
        const int packets = 16;
        auto step = std::chrono::microseconds(slowMs ? int64_t(slowMs) * 1000 * (stop - start * 4) / AUDIO_CHUNK_SIZE / packets : 10000);
        if (slowMs) linkFree = begin + step * packets;
        replies.emplace_back([=] {
            std::this_thread::sleep_until(begin + step);
            chunk->headerFileSize = encrypted.size();
            chunk->isHeaderFileSizeLoadedSemaphore->give();
            if (chunk->endPosition > encrypted.size()) chunk->endPosition = encrypted.size();
            size_t from = start * 4, size = stop - from;
            for (int i = 0; i < packets; i++) {
                if (slowMs) std::this_thread::sleep_until(begin + step * (i + 1));
                AudioChunk::linkHeardAt = AudioChunk::clockMs();
                chunk->appendData(std::vector<uint8_t>(encrypted.begin() + from + size * i / packets, encrypted.begin() + from + size * (i + 1) / packets));
            }
            chunk->finalize();
            chunk->isLoadedSemaphore->give();
        });
        return chunk;
    }
    int requests(uint32_t start) { return counts[start]; }
    int inFlight() {
        std::lock_guard<std::mutex> guard(mutex);
        int waiting = 0, ready = 0;
        for (auto &chunk : asked) if (chunk.use_count() > 1) {
            if (!chunk->isLoaded) waiting++;
            else if (!chunk->keepInMemory) ready++;
        }
        mostAhead = std::max(mostAhead, ready - 1);
        return waiting;
    }
};
