#pragma once
#include <AudioSink.h>
#include "Equalizer.h"
#include <array>
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <vector>
class PspAudio : public AudioSink {
public:
    // 512 KiB: about three seconds of 44.1 kHz stereo between the decoder and
    // the output, enough to ride out a Wi-Fi stall or a list being parsed.
    // Read when the object is made: playerMemory() makes it smaller.
    static inline size_t Capacity=512*1024;
    static constexpr size_t Start=64*1024;
    // After a gap. With as little as at the start of a song a weak Wi-Fi gave
    // half a second of music, a hole, half a second more.
    static inline size_t Restart=256*1024;
    static constexpr size_t Frames=1024, Block=Frames*4;
private:
    std::vector<uint8_t> ring=std::vector<uint8_t>(Capacity);
    size_t readAt=0,writeAt=0,used=0;
    std::mutex mutex;
    std::condition_variable cv;
    std::atomic<bool> paused{true};
    std::atomic<unsigned> generation{0};
    std::atomic<int> gain{0x8000};
    std::atomic<uint32_t> fed{0},heard{0};      // bytes, wrapping
    struct Level { uint32_t mark; int level; };
    // Of the songs not heard yet. No memory is asked for on the output thread.
    std::array<Level,16> levels;size_t waiting=0;
    int level=0x8000;                           // of the one heard
    int nextLevel(uint32_t at,int16_t (*block)[2]);
    std::atomic<bool> ending{false};
    std::atomic<unsigned> soundedIn{~0u};       // the generation of the last block with music
    bool cut=false;                             // sound was taken out: fade before the rest
    Equalizer tones;bool retuned=false;         // for the next block
    // Filling three seconds takes the CPU about half a second at 320 kbit/s.
    // With Comfort buffered the decoder yields to the interface; under Low it
    // passes in front again. The output thread decides, since a decoder that
    // gets no time could not raise itself.
    static constexpr size_t Comfort=192*1024, Low=96*1024;
    int decoder=-1;bool ahead=false;
    void decoderAhead(bool);
    static void *run(void*);
public:
    std::atomic<uint32_t> blocks{0},underruns{0},bytes{0};
    std::atomic<uint32_t> nonzeroBlocks{0},rebufferings{0};
    std::atomic<bool> buffering{false};
    PspAudio();
    void feedPCMFrames(const uint8_t*,size_t) override;
    // Spotify's 0..65535 volume, applied by the console's mixer: the decoder's
    // samples stay untouched.
    void volumeChanged(uint16_t) override;
    void songStarts(int level) override;
    void setPaused(bool);
    // Heard from the next block on, without a click.
    void equalize(const Equalizer::Levels&);
    void flush();
    // Drops what is buffered before this position and keeps what follows.
    void dropUntil(uint32_t mark);
    // Nothing follows what is buffered: play it to the end without waiting for more.
    void finish(){ending=true;}
    // Position in the stream of the next byte to be buffered, and whether the
    // listener has got there.
    uint32_t mark() const {return fed;}
    bool reached(uint32_t mark) const {return int32_t(mark-heard)<int32_t(Block);}
    // Whether any music came out since the last flush.
    bool sounded() const {return soundedIn==generation;}
    size_t buffered(){std::lock_guard<std::mutex> g(mutex);return used;}
};
