// WrappedSemaphore::twait must wait the full timeout, including whole seconds,
// and never fail at once. Chunk waits rely on it to notice lost replies.
#include "platform/WrappedSemaphore.h"
#include <chrono>
#include <cstdio>
#include <thread>

static long elapsedMs(WrappedSemaphore &s, long timeout, int *result) {
    auto begin = std::chrono::steady_clock::now();
    *result = s.twait(timeout);
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begin).count();
}

int main() {
    WrappedSemaphore empty(1);
    int result = 0;
    for (int i = 0; i < 12; i++) {
        long ms = elapsedMs(empty, 300, &result);
        if (result == 0 || ms < 280) {
            std::printf("FAIL semaphore: twait(300) returned %d after %ld ms\n", result, ms);
            return 1;
        }
    }
    long ms = elapsedMs(empty, 1200, &result);
    if (result == 0 || ms < 1150) {
        std::printf("FAIL semaphore: twait(1200) returned %d after %ld ms\n", result, ms);
        return 1;
    }
    WrappedSemaphore given(1);
    std::thread giver([&] { std::this_thread::sleep_for(std::chrono::milliseconds(100)); given.give(); });
    ms = elapsedMs(given, 2000, &result);
    giver.join();
    if (result != 0 || ms > 1000) {
        std::printf("FAIL semaphore: given semaphore returned %d after %ld ms\n", result, ms);
        return 1;
    }
    std::printf("PASS semaphore: timeouts wait their full length, a give wakes the waiter\n");
    return 0;
}
