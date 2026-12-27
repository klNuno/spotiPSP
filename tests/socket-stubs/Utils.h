#pragma once
#include <chrono>
#include <cstdint>
inline uint64_t nowMicros() { return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
typedef unsigned SceUInt;
int sceKernelDelayThread(SceUInt micros);
bool network_up();
void logLine(const char *format, ...);
