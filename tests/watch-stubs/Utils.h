#pragma once
#include "Platform.h"
#include <cstddef>
inline bool start_pthread(void *(*run)(void*),void *arg,size_t){try{run(arg);}catch(Clock::Over){}return true;}
inline void logLine(const char*,...){}
