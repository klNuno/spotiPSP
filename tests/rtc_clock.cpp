#include <psprtc.h>
#include <pspkernel.h>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <sys/time.h>

extern "C" int _gettimeofday(timeval *, void *);
static constexpr u64 epoch = 62135596800000000ULL;
static u64 tick = epoch + 1791115089000123ULL;
static int currentError = 0, epochError = 0;
static u32 resolution = 1000000;

extern "C" u32 sceRtcGetTickResolution() { return resolution; }
extern "C" u64 sceKernelGetSystemTimeWide() { return 42940000123ULL; }
extern "C" int sceRtcGetCurrentTick(u64 *out) { *out = tick; return currentError; }
extern "C" int sceRtcGetTick(const ScePspDateTime *date, u64 *out) {
    if (date->year != 1970 || date->month != 1 || date->day != 1 ||
        date->hour || date->minute || date->second || date->microsecond) std::abort();
    *out = epoch;
    return epochError;
}

// Reproduce the physical journal's 1970 date in the legacy SDK clock fixture.
extern "C" __attribute__((weak)) int _gettimeofday(timeval *out, void *) {
    out->tv_sec = 42940;
    out->tv_usec = 123;
    return 0;
}
static void require(bool value, const char *message) {
    if (!value) { std::fprintf(stderr, "%s\n", message); std::exit(1); }
}
int main() {
    timeval tv{};
    require(_gettimeofday(&tv, nullptr) == 0 && tv.tv_sec == 1791115089 && tv.tv_usec == 123,
            "Wall clock must use the PSP RTC, not kernel uptime");
    tick = epoch + 2208988800000999ULL; // 2040, beyond a signed 32-bit epoch.
    require(_gettimeofday(&tv, nullptr) == 0 && tv.tv_sec == 2208988800LL && tv.tv_usec == 999,
            "RTC conversion must preserve 64-bit seconds and microseconds");
    timespec ts{};
    require(clock_gettime(CLOCK_REALTIME, &ts) == 0 && ts.tv_sec == tv.tv_sec && ts.tv_nsec == 999000,
            "Realtime condition waits must share the wall clock");
    require(clock_gettime(CLOCK_MONOTONIC, &ts) == 0 && ts.tv_sec == 42940 && ts.tv_nsec == 123000,
            "Monotonic timing must retain kernel uptime");
    currentError = -1; errno = 0;
    require(_gettimeofday(&tv, nullptr) == -1 && errno == EIO,
            "RTC failure must fail instead of supplying a fake date");
    currentError = 0; epochError = -1;
    require(_gettimeofday(&tv, nullptr) == -1, "Epoch conversion failure must be rejected");
    epochError = 0; tick = epoch - 1;
    require(_gettimeofday(&tv, nullptr) == -1, "RTC dates before Unix epoch must be rejected");
    tick = epoch; resolution = 0;
    require(_gettimeofday(&tv, nullptr) == -1, "Zero tick resolution must be rejected");
    require(_gettimeofday(nullptr, nullptr) == -1, "Null wall clock output must be rejected");
    require(clock_gettime(-1, &ts) == -1 && errno == EINVAL, "Unsupported clock must be rejected");
    std::puts("PASS PSP clock: RTC epoch, microseconds, realtime waits, monotonic uptime, error handling");
}
