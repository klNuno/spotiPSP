#pragma once
#include <cstdint>
using u32 = std::uint32_t;
using u64 = std::uint64_t;
struct ScePspDateTime {
    unsigned short year, month, day, hour, minute, second;
    unsigned int microsecond;
};
extern "C" {
u32 sceRtcGetTickResolution();
int sceRtcGetCurrentTick(u64 *tick);
int sceRtcGetTick(const ScePspDateTime *date, u64 *tick);
}
