#ifndef CSPOT_CHUNKEDBYTESTREAM_H
#define CSPOT_CHUNKEDBYTESTREAM_H

#include "ByteStream.h"
#include "BellLogger.h"
#include <memory>
#include "MercuryManager.h"
#include "stdint.h"

class ChunkedByteStream : public bell::ByteStream {
private:
    // AES key used for data decryption
    std::vector<uint8_t> audioKey;

    // Spotify internal fileId
    std::vector<uint8_t> fileId;

    // The head of the file, on its way
    std::shared_ptr<AudioChunk> beginChunk;

    // Buffer for storing currently read chunks
    std::vector<std::shared_ptr<AudioChunk>> chunks;

    // Current position of the read pointer
    size_t pos = 0;

    size_t fileSize = -1;

    std::mutex readMutex;

    std::atomic<bool> loadAheadEnabled = false;

    // Set when the track is cancelled, so a read stuck on a missing chunk ends.
    std::atomic<bool> aborted = false;

    std::shared_ptr<MercuryManager> mercuryManager;

    /**
     * Whether the answer to this request will not come: silence, or a later one complete.
     */
    bool isLost(const AudioChunk &chunk);

    /**
     * Waits for a chunk to load or fail. Returns false when it is lost, or on abort.
     */
    bool waitForChunk(const std::shared_ptr<AudioChunk> &chunk);

    /**
     * Returns an audio chunk for given position.
     * @param position requested position
     * @return matching audio chunk, or nullptr if no chunk is available
     */
    std::shared_ptr<AudioChunk> getChunkForPosition(size_t position);

    /**
     * Requests a new audio chunk from mercury manager. Returns its structure immediately.
     * @param position index of a chunk to request
     * @return requested chunk
     */
    std::shared_ptr<AudioChunk> requestChunk(uint16_t position);

    /**
     * Keeps the chunks after the one being read on their way.
     */
    void requestAhead(size_t chunkIndex);

    /**
     * Tries to read data from a given audio chunk.
     * @param buffer destination buffer
     * @param bytes number of bytes to read
     * @param chunk `AudioChunk` to read from
     * @return number of bytes read
     */
    size_t attemptRead(uint8_t *buffer, size_t bytes, std::shared_ptr<AudioChunk> chunk);
public:
    /** Chunks fetched at once past the one being read. */
    static inline int chunksAhead = 4;
    /** And those kept in the end, one request at a time: a weak Wi-Fi stops for 18 s. */
    static inline int chunksMost = 16;
    /** The first ones are there: the next song may use the network. */
    std::atomic<bool> settled = false;

    ChunkedByteStream(std::shared_ptr<MercuryManager> manager);
    ~ChunkedByteStream() {};

    /**
     * Asks for the head of the file, which holds its size. Does not wait.
     */
    void requestFileInformation();

    /**
     * Waits for the head of the file, then asks for the rest of its first chunk
     * and, if the decoder needs it, its end.
     */
    void fetchFileInformation(bool withEnd);

    /**
     * Enables / disables load-ahead of chunks.
     * @param loadAhead true to enable load ahead
     */
    void setEnableLoadAhead(bool loadAhead);

    /**
     * Ends pending and future reads; used when the track is cancelled.
     */
    void abort();
    bool isAborted() const { return aborted; }

    /**
     * Sets information about given spotify file, necessary for chunk request
     * @param fileId id of given audio file
     * @param audioKey audio key used for decryption
     */
    void setFileInfo(std::vector<uint8_t>& fileId, std::vector<uint8_t>& audioKey);

    // ---- ByteStream methods ----
    /**
     * Reads given amount of bytes from stream. Data is OPUS encoded.
     * @param buffer buffer to read into
     * @param size amount of bytes to read
     * @return amount of bytes read
     */
    size_t read(uint8_t *buf, size_t nbytes);

    /**
     * Seeks to given position in stream
     * @param pos position to seek to
     */
    void seek(size_t pos);

    /**
     * skip given amount of bytes in stream.
     * @param nbytes amount of bytes to skip
     */
    size_t skip(size_t nbytes);

    /**
     * Returns current position in stream.
     * @return position
     */
    size_t position();

    /**
     * Returns size of the file
     * @return bytes in file
     */
    size_t size();

    /**
     * Close the reader
     */
    void close();
};

#endif //CSPOT_CHUNKEDBYTESTREAM_H
