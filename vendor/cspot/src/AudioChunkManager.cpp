#include "AudioChunkManager.h"
#include "BellUtils.h"
#include "Logger.h"
#include "TaskPriority.h"

#ifdef SPOTIPSP_DEVKIT
#include <atomic>
// Fault injection: the Nth chunk registered after arming gets no reply, as
// the end chunk of the next track did on a PSP-3000.
static std::atomic<int> testDropNth{0};
static std::atomic<int> testDroppedSeq{-1};
void spotipsp_test_drop_chunk(int nth) { testDropNth = nth < 0 ? 0 : nth > 8 ? 8 : nth; testDroppedSeq = -1; }
#endif

AudioChunkManager::AudioChunkManager()
    : bell::Task("AudioChunkManager", 4 * 1024, 0, 1) {
    this->chunks = std::vector<std::shared_ptr<AudioChunk>>();
    startTask();
}

std::shared_ptr<AudioChunk>
AudioChunkManager::registerNewChunk(uint16_t seqId,
                                    std::vector<uint8_t> &audioKey,
                                    uint32_t startPos, uint32_t endPos) {
    std::scoped_lock lock(chunkMutex);
    auto chunk =
        std::make_shared<AudioChunk>(seqId, audioKey, startPos * 4, endPos * 4);
    this->chunks.push_back(chunk);
    CSPOT_LOG(info, "Chunk requested %d", seqId);
#ifdef SPOTIPSP_DEVKIT
    if (testDropNth.load() > 0 && --testDropNth == 0) {
        testDroppedSeq = seqId;
        CSPOT_LOG(info, "test: reply to chunk %d will be dropped", seqId);
    }
#endif

    return chunk;
}
void AudioChunkManager::handleChunkData(std::vector<uint8_t> &data,
                                        bool failed) {
    AudioChunk::linkHeardAt = AudioChunk::clockMs();
    audioChunkDataQueue.push(std::make_pair(data, failed));
}

void AudioChunkManager::handleChunkData(std::vector<uint8_t> &&data,
                                        bool failed) {
    AudioChunk::linkHeardAt = AudioChunk::clockMs();
    audioChunkDataQueue.push(std::make_pair(std::move(data), failed));
}

void AudioChunkManager::failAllChunks(bool linkLost) {
    std::scoped_lock lock(chunkMutex);
    // Enumerate all the chunks and mark em all failed
    for (auto const &chunk : this->chunks) {
        if (!chunk->isLoaded) {
            // In this order: a reader between the two took it for a good one.
            chunk->linkLost = linkLost;
            chunk->isFailed = true;
            chunk->isLoaded = true;
            chunk->isHeaderFileSizeLoadedSemaphore->give();
            chunk->isLoadedSemaphore->give();
        }
    }
}

bool AudioChunkManager::isSilent(uint32_t ms) {
    std::scoped_lock lock(chunkMutex);
    // Read before the clock, which could otherwise be behind them.
    uint32_t linkHeard = AudioChunk::linkHeardAt;
    return std::any_of(chunks.begin(), chunks.end(), [&](const std::shared_ptr<AudioChunk> &chunk) {
        if (chunk->isLoaded || chunk->isFailed || chunk.use_count() == 1) return false;
        uint32_t heard = chunk->heardAt, now = AudioChunk::clockMs();
        return now - heard > ms && now - linkHeard > ms;
    });
}

void AudioChunkManager::close() {
    this->isRunning = false;
    this->failAllChunks();
    this->audioChunkDataQueue.clear();
    std::scoped_lock lock(this->runningMutex);
}

void AudioChunkManager::runTask() {
    setTaskPriority(TaskPriority::Chunks);
    std::scoped_lock lock(this->runningMutex);
    this->isRunning = true;
    std::pair<std::vector<uint8_t>, bool> audioPair;
    while (isRunning) {
        if (this->audioChunkDataQueue.wpop(audioPair)) {
            std::scoped_lock lock(this->chunkMutex);
            const auto &data = audioPair.first;
            if (data.size() < 2) continue;
            auto failed = audioPair.second;
            uint16_t seqId = ntohs(extract<uint16_t>(data, 0));
#ifdef SPOTIPSP_DEVKIT
            if (testDroppedSeq.load() == seqId) continue;
#endif

            // Erase all chunks that are not referenced elsewhere anymore
            chunks.erase(
                std::remove_if(chunks.begin(), chunks.end(),
                               [](std::shared_ptr<AudioChunk>& chunk) {
                                   return chunk.use_count() == 1;
                               }),
                chunks.end());

            try {
                for (auto const &chunk : this->chunks) {
                    // Found the right chunk
                    if (chunk != nullptr && chunk->seqId == seqId) {
                        if (failed) {
                            chunk->isFailed = true;
                            chunk->startPosition = 0;
                            chunk->endPosition = 0;
                            chunk->isHeaderFileSizeLoadedSemaphore->give();
                            chunk->isLoadedSemaphore->give();
                            break;
                        }

                        switch (data.size()) {
                        case DATA_SIZE_HEADER: {
                            CSPOT_LOG(debug, "ID: %d: header finalize!", seqId);
                            auto headerSize = ntohs(extract<uint16_t>(data, 2));
                            // Got file size!
                            chunk->headerFileSize =
                                ntohl(extract<uint32_t>(data, 5)) * 4;
                            chunk->isHeaderFileSizeLoadedSemaphore->give();
                            break;
                        }
                        case DATA_SIZE_FOOTER:
                            if (chunk->endPosition > chunk->headerFileSize) {
                                chunk->endPosition = chunk->headerFileSize;
                            }
                            CSPOT_LOG(info, "Chunk %d is here", seqId);
                                chunk->finalize();
                            chunk->isLoadedSemaphore->give();
                            break;

                        default:
                            if (data.size() > 2)
                                chunk->appendData(data.data() + 2, data.size() - 2);
                            break;
                        }
                    }
                }

            } catch (...) {
            }
        }
    }

    // Playback finished
}
