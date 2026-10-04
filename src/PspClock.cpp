#include <psprtc.h>
#include <pspkernel.h>
#include <cerrno>
#include <ctime>
#include <sys/time.h>

// Kernel libc time can report a 1970 date on hardware. TLS needs the UTC RTC epoch.
extern "C" int _gettimeofday(timeval *out, void *zone) {
    if (!out) { errno = EINVAL; return -1; }
    ScePspDateTime unixEpoch{};
    unixEpoch.year = 1970;
    unixEpoch.month = 1;
    unixEpoch.day = 1;
    u64 tick = 0, epoch = 0;
    u32 resolution = sceRtcGetTickResolution();
    if (!resolution || sceRtcGetTick(&unixEpoch, &epoch) < 0 ||
        sceRtcGetCurrentTick(&tick) < 0 || tick < epoch) {
        errno = EIO;
        return -1;
    }
    u64 elapsed = tick - epoch;
    out->tv_sec = elapsed / resolution;
    out->tv_usec = (elapsed % resolution) * 1000000ULL / resolution;
    if (zone) *static_cast<struct timezone *>(zone) = {};
    return 0;
}

extern "C" int clock_gettime(clockid_t clock, timespec *out)
#ifndef PSP
    noexcept
#endif
{
    if (clock == CLOCK_REALTIME) {
        timeval current{};
        if (_gettimeofday(&current, nullptr) < 0) return -1;
        out->tv_sec = current.tv_sec;
        out->tv_nsec = current.tv_usec * 1000;
        return 0;
    }
    if (clock == CLOCK_MONOTONIC) {
        u64 elapsed = sceKernelGetSystemTimeWide();
        out->tv_sec = elapsed / 1000000ULL;
        out->tv_nsec = (elapsed % 1000000ULL) * 1000;
        return 0;
    }
    errno = EINVAL;
    return -1;
}
