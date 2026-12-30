// What the player says of itself, one line at a time. It goes nowhere until
// logOutput is set, once, before the first thread starts.
#pragma once
#include <cstdarg>

using LogOutput = void (*)(char level, const char *file, int line, const char *format, va_list args);
extern LogOutput logOutput;
void logToScreen(char level, const char *file, int line, const char *format, va_list args);
void writeLog(char level, const char *file, int line, const char *format, ...) __attribute__((format(printf, 4, 5)));
