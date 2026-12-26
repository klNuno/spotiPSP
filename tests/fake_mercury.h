// Stands in for vendor/cspot/include/MercuryManager.h: serves one encrypted
// file from memory, 10 ms per chunk, and can lose an answer.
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
    int lost = 0, mostAhead = 0;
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
        std::lock_guard<std::mutex> guard(mutex);
        auto chunk = std::make_shared<AudioChunk>(sequence++, key, start * 4, end * 4);
        asked.push_back(chunk);
        counts[start * 4]++;
        if (int64_t(start) * 4 == loseStart) { if (!loseForever) loseStart = -1; lost++; return chunk; }
        if (size_t(start) * 4 >= encrypted.size()) return chunk;   // the server does not answer either
        replies.emplace_back([this, chunk, start] {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            chunk->headerFileSize = encrypted.size();
            chunk->isHeaderFileSizeLoadedSemaphore->give();
            if (chunk->endPosition > encrypted.size()) chunk->endPosition = encrypted.size();
            chunk->appendData(std::vector<uint8_t>(encrypted.begin() + start * 4, encrypted.begin() + chunk->endPosition));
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
