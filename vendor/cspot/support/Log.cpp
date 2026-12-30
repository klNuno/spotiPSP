#include "Log.h"
#include <cstdio>
#include <cstring>

LogOutput logOutput;

void logToScreen(char level, const char *file, int line, const char *format, va_list args) {
    const char *folder = std::strrchr(file, '/');
    std::printf("%c %s:%d: ", level, folder ? folder + 1 : file, line);
    std::vprintf(format, args);
    std::putchar('\n');
}

void writeLog(char level, const char *file, int line, const char *format, ...) {
    if (!logOutput) return;
    va_list args;
    va_start(args, format);
    logOutput(level, file, line, format, args);
    va_end(args);
}
