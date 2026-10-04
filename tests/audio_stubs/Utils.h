#pragma once
#include <cstddef>
bool start_pthread(void *(*)(void *),void *,size_t);
void logLine(const char *,...);
void spotipsp_diagnostic(const char *);
int sceKernelDelayThread(unsigned);
int sceKernelChangeThreadPriority(int,int);
