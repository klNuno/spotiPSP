// The header that says how long to wait after a refusal.
#include "RetryAfter.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
static void check(bool ok, const char *message) { if (!ok) { std::fprintf(stderr, "FAIL: %s\n", message); std::_Exit(1); } }
static int read(const std::string &text) { std::vector<char> exact(text.begin(), text.end()); return retryAfterOf(exact.data(), exact.size()); }
int main() {
    check(read("Retry-After: 67926\r\n") == 67926, "seconds, almost 19 hours of them");
    check(read("retry-after:\t 5") == 5, "small letters, no end of line");
    check(read("Retry-After: Wed, 21 Oct 2026 07:28:00 GMT\r\n") == 0, "a date is not read");
    check(read("Retry-After:") == 0 && read("Retry-After: \r\n") == 0, "nothing in it");
    check(read("Retry-After: 99999999999999999999\r\n") > 0, "a number too long for an int");
    check(read("Retry") == -1 && read("") == -1 && read("X-Retry-After: 5\r\n") == -1, "other headers");
    std::puts("PASS headers: Retry-After in seconds, dates and other headers left out");
}
