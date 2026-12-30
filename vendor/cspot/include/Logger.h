#ifndef LOGGER_H
#define LOGGER_H

#include "Log.h"

// A release keeps neither the names of the files nor the lines of debug.
#ifdef SPOTIPSP_NO_DEBUG_LOG
#define CSPOT_LOG_FILE ""
#define CSPOT_LOG_debug(...) do {} while (0)
#else
#define CSPOT_LOG_FILE __FILE__
#define CSPOT_LOG_debug(...) writeLog('D', CSPOT_LOG_FILE, __LINE__, __VA_ARGS__)
#endif
#define CSPOT_LOG_info(...) writeLog('I', CSPOT_LOG_FILE, __LINE__, __VA_ARGS__)
#define CSPOT_LOG_error(...) writeLog('E', CSPOT_LOG_FILE, __LINE__, __VA_ARGS__)
#define CSPOT_LOG(type, ...) CSPOT_LOG_##type(__VA_ARGS__)

#endif
