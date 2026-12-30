#include "ChunkedAudioStream.h"
#include "Logger.h"
#include "BellUtils.h"
#include <cerrno>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <string>
#ifdef __PSP__
#include <pspkernel.h>
extern void spotipsp_diagnostic(const char *stage);
extern void spotipsp_decode_sample(uint32_t micros, uint32_t bytes);
#endif

// The header holds, in floats, the gain of the song in dB and its highest
// sample. Only ever turned down, as librespot does without a pregain: a louder
// song would need a limiter. The bits are looked at first, since a float that
// is not finite ends the app on a PSP.
static int songLevel(ChunkedByteStream &file)
{
    float header[2];
    uint32_t bits[2];
    file.seek(144);
    size_t got = file.read(reinterpret_cast<uint8_t *>(header), sizeof(header));
    file.seek(SPOTIFY_HEADER_SIZE);
    memcpy(bits, header, sizeof(bits));
    if (got != sizeof(header) || (bits[0] >> 23 & 255) == 255 || (bits[1] >> 23 & 255) == 255) return 0x8000;
    float gain = header[0], peak = header[1];
    float level = gain < 0 && gain > -40 ? powf(10, gain / 20) : 1;
    if (peak > 1 && level > 1 / peak) level = 1 / peak;
    return int(level * 0x8000);
}

// The decoder is C, without unwind tables: an exception that reached it, no
// memory for a chunk for one, ended the program.
static size_t vorbisReadCb(void *ptr, size_t size, size_t nmemb, ChunkedAudioStream *self)
{
    size_t readSize = 0;
    while (readSize < nmemb * size && self->byteStream->position() < self->byteStream->size()) {
        size_t n = 0;
        try {
            n = self->byteStream->read((uint8_t *) ptr + readSize, (size * nmemb) - readSize);
        } catch (const std::exception &e) {
            CSPOT_LOG(error, "Reading the song: %s", e.what());
        }
        if (n == 0) {
            errno = EIO;   // lost for good or skipped: the decoder would take a short read for the end of the file
            break;
        }
        readSize += n;
    }
    return readSize;
}
static int vorbisCloseCb(ChunkedAudioStream *self)
{
    return 0;
}

static int vorbisSeekCb(ChunkedAudioStream *self, int64_t offset, int whence)
{
    if (whence == 0)
    {
        offset += SPOTIFY_HEADER_SIZE;
    }

    static constexpr std::array<Whence, 3> seekDirections{
        Whence::START, Whence::CURRENT, Whence::END};

    try {
        self->seek(offset, seekDirections.at(static_cast<size_t>(whence)));
    } catch (const std::exception &e) {
        CSPOT_LOG(error, "Moving in the song: %s", e.what());
        return -1;
    }
    return 0;
}

static long vorbisTellCb(ChunkedAudioStream *self)
{
    return static_cast<long>(self->byteStream->position());
}

ChunkedAudioStream::~ChunkedAudioStream()
{
}

ChunkedAudioStream::ChunkedAudioStream(std::vector<uint8_t> fileId, std::vector<uint8_t> audioKey, uint32_t duration, std::shared_ptr<MercuryManager> manager, uint32_t startPositionMs, bool isPaused)
{
    this->duration = duration;
    if (startPositionMs) seekTo = startPositionMs;
    this->isPaused = isPaused;

//    auto beginChunk = manager->fetchAudioChunk(fileId, audioKey, 0, 0x4000);
//    beginChunk->keepInMemory = true;
//    while(beginChunk->isHeaderFileSizeLoadedSemaphore->twait() != 0);
//    this->fileSize = beginChunk->headerFileSize;
//    chunks.push_back(beginChunk);
//
//    // File size is required for this packet to be downloaded
//    this->fetchTraillingPacket();

    this->byteStream = std::make_shared<ChunkedByteStream>(manager);
    this->byteStream->setFileInfo(fileId, audioKey);
    // Only asks. The answer is awaited in the playback loop, as is the link if
    // it is down: this constructor runs on the thread that handles the buttons
    // and Connect.
    if (manager->isConnected()) this->byteStream->requestFileInformation();
    vorbisFile = { };
    vorbisCallbacks =
        {
            (decltype(ov_callbacks::read_func)) & vorbisReadCb,
            (decltype(ov_callbacks::seek_func)) & vorbisSeekCb,
            (decltype(ov_callbacks::close_func)) & vorbisCloseCb,
            (decltype(ov_callbacks::tell_func)) & vorbisTellCb,
        };
}

void ChunkedAudioStream::setPaused(bool paused)
{
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        isPaused = paused;
    }
    stateCv.notify_all();
}

// In this order: the loop checks for an abort after it sets isRunning, so a
// cancel is never lost, even one that arrives before the loop starts.
void ChunkedAudioStream::cancel()
{
    byteStream->abort();
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        isRunning = false;
    }
    stateCv.notify_all();
}

// The playback loop makes the jump. The decoder may still be opening the file,
// and a jump waits for its chunk, which must not hold the buttons.
void ChunkedAudioStream::seekMs(uint32_t positionMs)
{
    {
        std::lock_guard<std::mutex> lock(stateMutex);
        seekTo = positionMs;
    }
    stateCv.notify_all();
}

void ChunkedAudioStream::startPlaybackLoop(uint8_t *pcmOut, size_t pcmOut_len)
{
#ifdef __PSP__
    spotipsp_diagnostic("decoder open begin");
#endif
    try {
        {
            std::lock_guard<std::mutex> lock(stateMutex);
            isRunning = !byteStream->isAborted();
        }

        byteStream->setEnableLoadAhead(false);
        // The end of the file tells the decoder how long the song is, which
        // Spotify already said: it used to hold back the first note.
        bool known = duration > 1000;
        byteStream->fetchFileInformation(!known);
        int level = byteStream->size() > SPOTIFY_HEADER_SIZE ? songLevel(*byteStream) : 0x8000;
        int64_t size = int64_t(byteStream->size()) - SPOTIFY_HEADER_SIZE;
        int32_t r = known ? ov_open_known(this, &vorbisFile, size, duration, vorbisCallbacks)
                          : ov_open_callbacks(this, &vorbisFile, NULL, 0, vorbisCallbacks);
    #ifdef __PSP__
        spotipsp_diagnostic("decoder open end");
    #endif
        bool eof = false, mono = false;
        if (r != 0)
        {
            // Unreadable stream: end it like a finished track so the queue moves
            // on, instead of looping on ov_read errors forever.
            if (!byteStream->isAborted()) CSPOT_LOG(error, "Could not open the stream (%d)", r);
            eof = true;
        }
        else
        {
            CSPOT_LOG(info, "--- Loaded file");
            // The output is 44.1 kHz stereo. Nobody met another rate yet: better
            // the next song than one at the wrong speed.
            const vorbis_info *format = ov_info(&vorbisFile, -1);
            mono = format->channels == 1;
            if (format->rate != 44100 || format->channels > 2)
            {
                CSPOT_LOG(error, "a song of %ld Hz, %d channels", long(format->rate), format->channels);
                eof = true;
            }
        }
        int errors = 0;

        while (!eof && isRunning)
        {
            int32_t position = seekTo.exchange(-1);
            if (position >= 0)
            {
                byteStream->setEnableLoadAhead(false);
                // Once more after a failure: the link may be back. The decoder
                // cannot play from where a jump that failed leaves it, and past
                // its end the song is over.
                if (ov_time_seek(&vorbisFile, position) && !byteStream->isAborted() && ov_time_seek(&vorbisFile, position))
                {
                    CSPOT_LOG(error, "Could not jump to %d ms", int(position));
                    eof = seekTo < 0;
                    continue;
                }
            }
            byteStream->setEnableLoadAhead(true);
            if (!isPaused)
            {

#ifdef __PSP__
                uint32_t decodeStart = sceKernelGetSystemTimeLow();
#endif
                long ret = ov_read(&vorbisFile, (char *)&pcmOut[0], mono ? pcmOut_len / 2 : pcmOut_len, &currentSection);
                if (mono && ret > 0)
                {
                    int16_t *samples = reinterpret_cast<int16_t *>(pcmOut);
                    for (long i = ret / 2; i-- > 0;) samples[2 * i] = samples[2 * i + 1] = samples[i];
                    ret *= 2;
                }
#ifdef __PSP__
                if (ret > 0)
                    spotipsp_decode_sample(sceKernelGetSystemTimeLow() - decodeStart, uint32_t(ret));
#endif
                if (seekTo >= 0)
                {
                    continue;   // samples from before the jump
                }
                if (ret == 0)
                {
                    CSPOT_LOG(info, "EOL");
                    // and done :)
                    eof = true;
                }
                else if (ret == OV_EREAD)
                {
                    CSPOT_LOG(error, "The stream lost a part of the file");
                    eof = true;
                }
                else if (ret < 0)
                {
                    // A hole after a lost chunk is recoverable; a stream that
                    // only errors is not, so give up on it after a while.
                    CSPOT_LOG(error, "An error has occured in the stream (%ld)", ret);
                    if (++errors >= 50)
                    {
                        eof = true;
                    }
                }
                else
                {
                    errors = 0;
                    // Skipped meanwhile: the buffer was emptied for the next song.
                    // This block came before it, and R then dropped it, not the song.
                    if (!isRunning) break;
                    if (!sounded.exchange(true) && audioSink) audioSink->songStarts(level);
                    // Write the actual data
                    pcmCallback(pcmOut, ret);
                    // audioSink->feedPCMFrames(data);
                }
            }
            else
            {
                std::unique_lock<std::mutex> lock(stateMutex);
                stateCv.wait(lock, [this]() {
                    return !isPaused.load() || !isRunning.load() || seekTo.load() >= 0;
                });
            }
        }

        ov_clear(&vorbisFile);
        vorbisCallbacks = {};
        CSPOT_LOG(info, "Track finished");
        finished = true;

        // A read cut short by a skip looks like the end of the song.
        if (eof && !byteStream->isAborted())
        {
            this->streamFinishedCallback();
        }
    } catch (...) {
        ov_clear(&vorbisFile);
        isRunning = false;
        finished = true;
        throw;
    }
}
//
//void ChunkedAudioStream::fetchTraillingPacket()
//{
//    auto startPosition = (this->fileSize / 4) - 0x1000;
//
//    // AES block size is 16, so the index must be divisible by it
//    while ((startPosition * 4) % 16 != 0)
//        startPosition++; // ik, ugly lol
//
//    auto endChunk = manager->fetchAudioChunk(fileId, audioKey, startPosition, fileSize / 4);
//    endChunk->keepInMemory = true;
//
//    chunks.push_back(endChunk);
//    while (endChunk->isLoadedSemaphore->twait() != 0);
//}

void ChunkedAudioStream::seek(size_t dpos, Whence whence)
{
    auto seekPos = 0;
    switch (whence)
    {
    case Whence::START:
        seekPos = dpos;
        break;
    case Whence::CURRENT:
        seekPos = byteStream->position() + dpos;
        break;
    case Whence::END:
        seekPos = byteStream->size() + dpos;
        break;
    }
    byteStream->seek(seekPos);
}
