#include "AudioChunk.h"
#include <cassert>
#include <cstdio>
#include <stdexcept>

int main() {
    std::vector<uint8_t> key(16, 0x42);
    std::vector<uint8_t> plain(36);
    for (size_t i = 0; i < plain.size(); ++i) plain[i] = static_cast<uint8_t>(i);
    auto encrypted = plain;
    std::vector<uint8_t> iv{0x72,0xe0,0x67,0xfb,0xdd,0xcb,0xcf,0x77,0xeb,0xe8,0xbc,0x64,0x3f,0x63,0x0d,0x93};
    Crypto crypto;
    crypto.aesCTRXcrypt(key, iv, encrypted.data(), encrypted.size());
    AudioChunk chunk(1, key, 0, encrypted.size());
    chunk.appendData(encrypted);
    chunk.finalize();
    chunk.decryptedData.reserve(64);
    // A fence inside the allocation also catches writes by an uninstrumented
    // system mbedTLS library beyond the vector's logical end.
    std::fill(chunk.decryptedData.data() + plain.size(), chunk.decryptedData.data() + 64, 0xab);
    std::vector<uint8_t> actual(plain.size());
    chunk.readData(actual.data(), 0, 17);
    chunk.readData(actual.data() + 17, 17, actual.size() - 17);
    assert(actual == plain);
    assert(std::all_of(chunk.decryptedData.data() + plain.size(), chunk.decryptedData.data() + 64,
                       [](uint8_t byte) { return byte == 0xab; }) && "AES wrote past the encrypted chunk");
    bool rejected = false;
    try { chunk.readData(actual.data(), plain.size() + 1, 1); }
    catch (const std::out_of_range &) { rejected = true; }
    assert(rejected);
    // Half of what was asked for: filed at the end of its range, it was read
    // from below its start, and as the wrong part of the song.
    AudioChunk torn(2, key, 64, 64 + 2 * encrypted.size());
    torn.appendData(encrypted);
    torn.finalize();
    assert(torn.isLoaded && torn.isFailed && torn.startPosition == 64 && "a chunk cut short is one to ask for again");
    assert(!chunk.isFailed);
    // The size of a file comes in words: its last chunk may miss up to three bytes.
    for (int missing = 1; missing <= 4; missing++) {
        AudioChunk last(3, key, 0, encrypted.size());
        last.appendData(encrypted.data(), encrypted.size() - missing);
        last.finalize();
        assert(last.isFailed == (missing == 4));
    }
    puts("PASS audio chunk: partial AES block, split reads, bounds rejection, chunk cut short");
}
