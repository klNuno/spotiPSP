#pragma once
#include <pspkernel.h>
#include <psprtc.h>
#include <cstdint>
inline uint64_t nowMicros() { return sceKernelGetSystemTimeWide(); }
