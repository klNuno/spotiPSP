#pragma once
#include <AudioSink.h>
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <array>
class PspAudio : public AudioSink {
    static constexpr size_t Capacity=256*1024;
    std::array<uint8_t,Capacity> ring{};
    size_t readAt=0,writeAt=0,used=0;
    std::mutex mutex;
    std::condition_variable cv;
    std::atomic<bool> paused{true};
    std::atomic<unsigned> generation{0};
    static void *run(void*);
public:
    std::atomic<uint32_t> blocks{0},underruns{0},bytes{0};
    std::atomic<uint32_t> nonzeroBlocks{0},rebufferings{0};
    std::atomic<bool> buffering{false};
    PspAudio();
    void feedPCMFrames(const uint8_t*,size_t) override;
    void setPaused(bool);
    void flush();
    size_t buffered(){std::lock_guard<std::mutex> g(mutex);return used;}
};
