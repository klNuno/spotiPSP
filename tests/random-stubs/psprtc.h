#pragma once
#include <cstdint>
using u64 = std::uint64_t;
extern "C" int sceRtcGetCurrentTick(u64 *tick);
