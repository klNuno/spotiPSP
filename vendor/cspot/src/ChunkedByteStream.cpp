#include "ChunkedByteStream.h"
#include <algorithm>

// Requests per read before giving up on a chunk that keeps failing.
#define CHUNK_RETRIES 4
// A chunk request can go unanswered (seen on a PSP-3000: the end chunk of the
// next track never arrived and the player waited forever, then the console
// froze). Wait in slices so cancellation is noticed, then ask again.
#define CHUNK_WAIT_SLICE_MS 200
#define CHUNK_WAIT_SLICES 40

ChunkedByteStream::ChunkedByteStream(std::shared_ptr<MercuryManager> manager) {
    this->mercuryManager = manager;
    this->pos = 167; // spotify header size
}

void ChunkedByteStream::setFileInfo(std::vector<uint8_t> &fileId, std::vector<uint8_t> &audioKey) {
    this->audioKey = audioKey;
    this->fileId = fileId;
}

void ChunkedByteStream::setEnableLoadAhead(bool loadAhead) {
    this->loadAheadEnabled = loadAhead;
}

void ChunkedByteStream::abort() {
    this->aborted = true;
}

bool ChunkedByteStream::waitForChunk(const std::shared_ptr<AudioChunk> &chunk) {
    for (int slice = 0; slice < CHUNK_WAIT_SLICES; slice++) {
        if (chunk->isLoaded || chunk->isFailed) return true;
        if (aborted) return false;
        chunk->isLoadedSemaphore->twait(CHUNK_WAIT_SLICE_MS);
    }
    return chunk->isLoaded || chunk->isFailed;
}

void ChunkedByteStream::fetchFileInformation() {
    // A reconnect fails the header chunk too; ask again on the new link
    // rather than reading a zero file size (the stream then never opened).
    std::shared_ptr<AudioChunk> beginChunk;
    bool headerLoaded = false;
    for (int attempt = 0; attempt < CHUNK_RETRIES && !aborted; attempt++) {
        beginChunk = mercuryManager->fetchAudioChunk(fileId, audioKey, 0, 0x4000);
        beginChunk->keepInMemory = true;
        for (int slice = 0; slice < CHUNK_WAIT_SLICES && !aborted; slice++) {
            if (beginChunk->isHeaderFileSizeLoadedSemaphore->twait(CHUNK_WAIT_SLICE_MS) == 0) {
                headerLoaded = true;
                break;
            }
        }
        if (headerLoaded && !beginChunk->isFailed) break;
        headerLoaded = false;
        BELL_LOG(error, "cspot", "Header chunk failed or timed out, retrying");
    }
    if (!headerLoaded) {
        // An empty stream makes the decoder open fail, which ends the track
        // and lets the queue continue instead of hanging the player.
        this->fileSize = 0;
        BELL_LOG(error, "cspot", "Header chunk unavailable, skipping track");
        return;
    }
    this->fileSize = beginChunk->headerFileSize;
    chunks.push_back(beginChunk);

    auto startPosition = (this->fileSize / 4) - 0x1000;

    // AES block size is 16, so the index must be divisible by it
    while ((startPosition * 4) % 16 != 0)
        startPosition++; // ik, ugly lol

    auto endChunk = mercuryManager->fetchAudioChunk(fileId, audioKey, startPosition, fileSize / 4);
    endChunk->keepInMemory = true;

    chunks.push_back(endChunk);
    requestChunk(0);
}

std::shared_ptr<AudioChunk> ChunkedByteStream::getChunkForPosition(size_t position) {
    // Find chunks that fit in requested position
    for (auto chunk: chunks) {
        if (chunk->startPosition <= position && chunk->endPosition > position) {
            return chunk;
        }
    }

    return nullptr;
}

std::shared_ptr<AudioChunk> ChunkedByteStream::requestChunk(uint16_t position) {
    auto chunk = this->mercuryManager->fetchAudioChunk(this->fileId, this->audioKey, position);

    // Store a reference internally
    chunks.push_back(chunk);
    return chunk;
}


size_t ChunkedByteStream::read(uint8_t *buf, size_t nbytes) {
    std::scoped_lock lock(this->readMutex);
    uint16_t chunkIndex = this->pos / AUDIO_CHUNK_SIZE;

    if (loadAheadEnabled) {
        for (auto it = chunks.begin(); it != chunks.end();) {
            if (((*it)->endPosition<pos || (*it)->startPosition>(pos + 2 * AUDIO_CHUNK_SIZE)) && !(*it)->keepInMemory) {
                it = chunks.erase(it);
            } else {
                it++;
            }
        }
    }

    // A reconnect marks every pending chunk failed. Upstream kept the failed
    // chunk and returned 0 on every read, and the Vorbis read callback spun on
    // it: silence, and the spinning thread starved the player controls. Drop
    // it and request it again (the request waits for the reconnect to finish).
    for (int attempt = 0; attempt < CHUNK_RETRIES; attempt++) {
        if (aborted) return 0;
        auto chunk = getChunkForPosition(pos);
        if (chunk != nullptr && chunk->isFailed) {
            chunks.erase(std::remove(chunks.begin(), chunks.end(), chunk), chunks.end());
            chunk = nullptr;
        }

        // Request chunk if does not exist
        if (chunk == nullptr) {
            BELL_LOG(info, "cspot", "Chunk not found, requesting %d", chunkIndex);
            chunk = this->requestChunk(chunkIndex);
        }

        // Wait for chunk if not loaded yet
        if (!chunk->isLoaded && !chunk->isFailed) {
            BELL_LOG(info, "cspot", "Chunk not loaded, waiting for %d", chunkIndex);
            if (!waitForChunk(chunk)) {
                if (aborted) return 0;
                // Drop the unanswered request; the next pass asks for the
                // regular chunk covering this position.
                BELL_LOG(error, "cspot", "Chunk %d timed out, requesting it again", chunkIndex);
                chunks.erase(std::remove(chunks.begin(), chunks.end(), chunk), chunks.end());
                continue;
            }
        }

        if (chunk->isFailed) {
            BELL_LOG(error, "cspot", "Chunk %d failed, requesting it again", chunkIndex);
            continue;
        }

        // Attempt to read from chunk
        auto read = attemptRead(buf, nbytes, chunk);
        pos += read;

        auto nextChunkPos = ((chunkIndex + 1) * AUDIO_CHUNK_SIZE) + 1;
        if (loadAheadEnabled && nextChunkPos  < fileSize) {
            auto nextChunk = getChunkForPosition(nextChunkPos);

            if (nextChunk == nullptr) {
                // Request next chunk
                this->requestChunk(chunkIndex + 1);
            }
        }

        return read;
    }
    BELL_LOG(error, "cspot", "Chunk %d kept failing, giving up", chunkIndex);
    return 0;
}

size_t ChunkedByteStream::attemptRead(uint8_t *buffer, size_t bytes, std::shared_ptr<AudioChunk> chunk) {
    //if (!chunk->isLoaded || chunk->isFailed || chunk->startPosition >= pos || chunk->endPosition < pos) return 0;

    // Calculate how many bytes we can read from chunk
    auto offset = pos - chunk->startPosition;
    auto toRead = bytes;
    if (toRead > chunk->decryptedData.size() - offset) {
        toRead = chunk->decryptedData.size() - offset;
    }

    chunk->readData(buffer, offset, toRead);
    return toRead;
}

void ChunkedByteStream::seek(size_t nbytes) {
    std::scoped_lock lock(this->readMutex);
    pos = nbytes;


    if (getChunkForPosition(this->pos) == nullptr) {
        // Seeking might look back - therefore we preload some past data
        auto startPosition = (this->pos / 4) - (AUDIO_CHUNK_SIZE / 4);

        // AES block size is 16, so the index must be divisible by it
        while ((startPosition * 4) % 16 != 0)
            startPosition++; // ik, ugly lol

        this->chunks.push_back(mercuryManager->fetchAudioChunk(fileId, audioKey, startPosition,
                                                               startPosition + (AUDIO_CHUNK_SIZE / 4)));
    }
}

size_t ChunkedByteStream::skip(size_t nbytes) {
    std::scoped_lock lock(this->readMutex);
    pos += nbytes;
    return pos;
}

size_t ChunkedByteStream::position() {
    return pos;
}

size_t ChunkedByteStream::size() {
    return fileSize;
}

void ChunkedByteStream::close() {

}