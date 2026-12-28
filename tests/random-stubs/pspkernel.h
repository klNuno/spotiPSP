#pragma once
#include "psprtc.h"
extern "C" {
u64 sceKernelGetSystemTimeWide();
int sceKernelDelayThread(unsigned microseconds);
}
