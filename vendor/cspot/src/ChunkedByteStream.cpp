#include "ChunkedByteStream.h"
#include <algorithm>

// Requests per read before giving up on a chunk that keeps failing.
#define CHUNK_RETRIES 4
// A chunk request can go unanswered (seen on a PSP-3000: the end chunk of the
// next track never arrived and the player waited forever, then the console
// froze). Wait in slices so cancellation is noticed, then ask again.
#ifndef CHUNK_WAIT_SLICE_MS
#define CHUNK_WAIT_SLICE_MS 200
#endif
#define CHUNK_WAIT_SLICES 40
#define CHUNK_SILENCE_MS (CHUNK_WAIT_SLICE_MS * CHUNK_WAIT_SLICES)
// 128 KB is 3.3 s at 320 kbit/s: four chunks ahead ride out a 13 s Wi-Fi stall,
// and one of 18 s was heard on a PSP-3000 (2026-12-28), hence chunksMost. Two
// requests at most are on the way, which keeps the link busy without delaying a
// skip, then one, which leaves the processor to the screen.
#define CHUNKS_IN_FLIGHT 2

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

// Counting from the request threw away what a slow link was still bringing, and
// asked for it again behind the rest: two chunks take 13 s at 20 KB/s.
bool ChunkedByteStream::isLost(const AudioChunk &chunk) {
    // Read before the clock, which could otherwise be behind them.
    uint32_t heard = chunk.heardAt, linkHeard = AudioChunk::linkHeardAt, now = AudioChunk::clockMs();
    if (now - heard > CHUNK_SILENCE_MS && now - linkHeard > CHUNK_SILENCE_MS) return true;
    // Answers come in the order of the requests: a later one that is complete
    // means this one will not come. A quarter of the limit leaves room for doubt.
    if (now - heard <= CHUNK_SILENCE_MS / 4) return false;
    return std::any_of(chunks.begin(), chunks.end(), [&](const std::shared_ptr<AudioChunk> &other) {
        return other->isLoaded && int16_t(other->seqId - chunk.seqId) > 0;
    });
}

bool ChunkedByteStream::waitForChunk(const std::shared_ptr<AudioChunk> &chunk) {
    while (!chunk->isLoaded && !chunk->isFailed) {
        if (aborted || isLost(*chunk)) return false;
        chunk->isLoadedSemaphore->twait(CHUNK_WAIT_SLICE_MS);
    }
    return true;
}

void ChunkedByteStream::requestFileInformation() {
    beginChunk = mercuryManager->fetchAudioChunk(fileId, audioKey, 0, 0x4000);
    beginChunk->keepInMemory = true;
}

void ChunkedByteStream::fetchFileInformation(bool withEnd) {
    // A reconnect fails the header chunk too; ask again on the new link
    // rather than reading a zero file size (the stream then never opened).
    bool headerLoaded = false;
    for (int attempt = 0; attempt < CHUNK_RETRIES && !aborted; attempt++) {
        if (!beginChunk) requestFileInformation();
        // Looked at before its age: a song prepared a minute ago has it.
        while (!aborted && !(headerLoaded = beginChunk->isHeaderFileSizeLoadedSemaphore->twait(CHUNK_WAIT_SLICE_MS) == 0) &&
               !isLost(*beginChunk)) {}
        if (headerLoaded && !beginChunk->isFailed) break;
        headerLoaded = false;
        if (beginChunk->linkLost) attempt--;   // the next request waits for the link
        beginChunk = nullptr;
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

    if (withEnd) {
        auto startPosition = (this->fileSize / 4) - 0x1000;

        // AES block size is 16, so the index must be divisible by it
        while ((startPosition * 4) % 16 != 0)
            startPosition++; // ik, ugly lol

        auto endChunk = mercuryManager->fetchAudioChunk(fileId, audioKey, startPosition, fileSize / 4);
        endChunk->keepInMemory = true;

        chunks.push_back(endChunk);
    }

    // The rest of the first chunk; its head is already on the way.
    if (this->fileSize > 0x4000 * 4)
        chunks.push_back(mercuryManager->fetchAudioChunk(fileId, audioKey, 0x4000, AUDIO_CHUNK_SIZE / 4));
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
    // Not past the end of the file.
    uint32_t start = position * (AUDIO_CHUNK_SIZE / 4), end = start + AUDIO_CHUNK_SIZE / 4;
    if (start < fileSize / 4) end = std::min<uint32_t>(end, (fileSize + 3) / 4);
    auto chunk = this->mercuryManager->fetchAudioChunk(this->fileId, this->audioKey, start, end);

    // Store a reference internally
    chunks.push_back(chunk);
    return chunk;
}


size_t ChunkedByteStream::read(uint8_t *buf, size_t nbytes) {
    std::scoped_lock lock(this->readMutex);
    uint16_t chunkIndex = this->pos / AUDIO_CHUNK_SIZE;

    if (loadAheadEnabled) {
        for (auto it = chunks.begin(); it != chunks.end();) {
            if (((*it)->endPosition<pos || (*it)->startPosition>(pos + (chunksMost + 1) * AUDIO_CHUNK_SIZE)) && !(*it)->keepInMemory) {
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
            // Four links lost in a row on a weak Wi-Fi ended the song. The next
            // request waits for the link: this does not spin.
            if (chunk->linkLost) attempt--;
            continue;
        }

        // Attempt to read from chunk
        auto read = attemptRead(buf, nbytes, chunk);
        pos += read;

        if (loadAheadEnabled) requestAhead(chunkIndex);

        return read;
    }
    BELL_LOG(error, "cspot", "Chunk %d kept failing, giving up", chunkIndex);
    return 0;
}

void ChunkedByteStream::requestAhead(size_t chunkIndex) {
    // An answer that never comes, or that a reconnect failed, is asked for
    // again here, while the chunks before it still play.
    std::vector<std::shared_ptr<AudioChunk>> gone;
    for (auto &chunk : chunks)
        if (chunk->startPosition > pos && !chunk->keepInMemory && (chunk->isFailed || (!chunk->isLoaded && isLost(*chunk))))
            gone.push_back(chunk);
    for (auto &chunk : gone) chunks.erase(std::remove(chunks.begin(), chunks.end(), chunk), chunks.end());

    // A request waits for the link, and what is already here must play meanwhile.
    settled = false;
    if (!mercuryManager->isConnected()) return;

    size_t inFlight = std::count_if(chunks.begin(), chunks.end(), [](const std::shared_ptr<AudioChunk> &chunk) {
        return !chunk->isLoaded && !chunk->isFailed;
    });
    bool ready = true;
    for (int ahead = 1; ahead <= chunksMost; ahead++) {
        const bool soon = ahead <= chunksAhead;
        const size_t start = (chunkIndex + ahead) * AUDIO_CHUNK_SIZE;
        if (start + 1 >= fileSize) break;
        auto chunk = getChunkForPosition(start + 1);
        if (soon) ready &= chunk != nullptr && chunk->isLoaded;
        if (chunk != nullptr) continue;
        if (inFlight >= (soon ? CHUNKS_IN_FLIGHT : 1)) break;
        requestChunk(chunkIndex + ahead);
        inFlight++;
    }
    settled = ready;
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
    settled = false;

    // Upstream asked for the 128 KB before the target. Near the start of a file
    // that offset wrapped below zero, no answer came and the seek hung for 8 s.
    // The reader asks for an earlier chunk itself when it steps back.
    if (!aborted && this->pos < fileSize && getChunkForPosition(this->pos) == nullptr)
        requestChunk(this->pos / AUDIO_CHUNK_SIZE);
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