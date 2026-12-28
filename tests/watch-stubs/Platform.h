#pragma once
#include <cstdint>
// A clock that only the waits move.
struct Clock { static inline uint64_t now=1000000,end=0; struct Over {}; };
inline uint64_t nowMicros(){return Clock::now;}
using SceUInt=unsigned;
inline int sceKernelDelayThread(unsigned us){if((Clock::now+=us)>=Clock::end)throw Clock::Over{};return 0;}
