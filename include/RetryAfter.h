#pragma once
#include <strings.h>
#include <cstddef>
// The seconds that a "Retry-After" header asks for, or -1 for any other header.
// Its other form, a date, counts as 0: Spotify gives seconds.
inline int retryAfterOf(const char *line, size_t size) {
    constexpr size_t Name = 12;
    if (size < Name || strncasecmp(line, "Retry-After:", Name)) return -1;
    size_t at = Name; int seconds = 0;
    while (at < size && (line[at] == ' ' || line[at] == '\t')) at++;
    for (; at < size && line[at] >= '0' && line[at] <= '9'; at++) seconds = seconds < 100000000 ? seconds * 10 + line[at] - '0' : seconds;
    return seconds;
}
