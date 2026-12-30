#include "AudioChunk.h"
#include <chrono>
#include <stdexcept>

static constexpr uint8_t kAudioAESIV[16] = {
    0x72, 0xe0, 0x67, 0xfb, 0xdd, 0xcb, 0xcf, 0x77,
    0xeb, 0xe8, 0xbc, 0x64, 0x3f, 0x63, 0x0d, 0x93
};

AudioChunk::AudioChunk(uint16_t seqId, std::vector<uint8_t> &audioKey, uint32_t startPosition, uint32_t predictedEndPosition)
{
    this->crypto = std::make_unique<Crypto>();
    this->seqId = seqId;
    this->audioKey = audioKey;
    this->startPosition = startPosition;
    this->endPosition = predictedEndPosition;
    // Growing packet by packet copied each chunk about five times and left holes
    // in the heap of a 64 MB console.
    if (predictedEndPosition > startPosition && predictedEndPosition - startPosition <= 256 * 1024)
        this->decryptedData.reserve(predictedEndPosition - startPosition);
    this->isHeaderFileSizeLoadedSemaphore = std::make_unique<WrappedSemaphore>(5);
    this->isLoadedSemaphore = std::make_unique<WrappedSemaphore>(5);
    this->heardAt = clockMs();
}

std::atomic<uint32_t> AudioChunk::linkHeardAt{0};

uint32_t AudioChunk::clockMs()
{
    return uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}

AudioChunk::~AudioChunk()
{
}

void AudioChunk::appendData(const uint8_t *data, size_t len)
{
    this->heardAt = clockMs();
    this->decryptedData.insert(this->decryptedData.end(), data, data + len);
}

void AudioChunk::appendData(const std::vector<uint8_t> &data)
{
    appendData(data.data(), data.size());
}

void AudioChunk::readData(uint8_t *target, size_t offset, size_t nbytes) {
    if (offset > decryptedData.size() || nbytes > decryptedData.size() - offset)
        throw std::out_of_range("Audio chunk read outside received data");
    if (nbytes == 0) return;
    auto readPos = offset + nbytes;
    auto modulo = (readPos % 16);
    auto ivReadPos = readPos;
    if (modulo != 0) {
        ivReadPos += (16 - modulo);
    }
    // The last encrypted chunk can end in a partial AES block. CTR supports
    // that length; rounding beyond the received bytes corrupts the heap.
    ivReadPos = std::min(ivReadPos, decryptedData.size());
    if (ivReadPos > decryptedCount) {
        uint8_t iv[16];
        memcpy(iv, kAudioAESIV, 16);
        uint64_t carry = (oldStartPos + decryptedCount) / 16;
        for (int x = 15; x >= 0 && carry != 0; --x) {
            uint64_t res = iv[x] + carry;
            iv[x] = uint8_t(res & 0xff);
            carry = res >> 8;
        }

        crypto->aesCTRXcrypt(this->audioKey.data(), this->audioKey.size(), iv,
                             decryptedData.data() + decryptedCount,
                             ivReadPos - decryptedCount);

        decryptedCount = ivReadPos;
    }
    memcpy(target, this->decryptedData.data() + offset, nbytes);

}

void AudioChunk::finalize()
{
    this->oldStartPos = this->startPosition;
    // Upstream moved the start of a chunk cut short: it was read as another part
    // of the song, from below its first byte. It has to be asked for again.
    // The size of a file is told in words of four bytes: its last ones may miss.
    if (this->startPosition + this->decryptedData.size() + 4 <= this->endPosition) this->isFailed = true;
    this->isLoaded = true;
}
