#ifndef LOGGER_H
#define LOGGER_H

#include <BellLogger.h>

#ifdef SPOTIPSP_NO_DEBUG_LOG
#define CSPOT_LOG_debug(...) do {} while (0)
#define CSPOT_LOG_info(...)  do { bell::bellGlobalLogger->info("", __LINE__, "", __VA_ARGS__); } while (0)
#define CSPOT_LOG_error(...) do { bell::bellGlobalLogger->error("", __LINE__, "", __VA_ARGS__); } while (0)
#else
#define CSPOT_LOG_debug(...) do { bell::bellGlobalLogger->debug(__FILE__, __LINE__, "cspot", __VA_ARGS__); } while (0)
#define CSPOT_LOG_info(...)  do { bell::bellGlobalLogger->info(__FILE__, __LINE__, "cspot", __VA_ARGS__); } while (0)
#define CSPOT_LOG_error(...) do { bell::bellGlobalLogger->error(__FILE__, __LINE__, "cspot", __VA_ARGS__); } while (0)
#endif
#define CSPOT_LOG(type, ...) CSPOT_LOG_##type(__VA_ARGS__)

#endif
