#include "platform/WrappedSemaphore.h"
#include <cerrno>
#include <ctime>

WrappedSemaphore::WrappedSemaphore(int count)
{
    sem_init(&this->semaphoreHandle, 0, 0); // eek pointer
}

WrappedSemaphore::~WrappedSemaphore()
{
    sem_destroy(&this->semaphoreHandle);
}

int WrappedSemaphore::wait()
{
    sem_wait(&this->semaphoreHandle);
    return 0;
}

int WrappedSemaphore::twait(long milliseconds)
{
    // wait on semaphore with timeout
    // Upstream added only the sub-second part and never carried tv_nsec into
    // tv_sec: about one call in four failed with EINVAL at once, and waits of
    // a second or more were cut short.
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_sec += milliseconds / 1000;
    ts.tv_nsec += (milliseconds % 1000) * 1000000;
    if (ts.tv_nsec >= 1000000000) {
        ts.tv_sec += 1;
        ts.tv_nsec -= 1000000000;
    }
    int result;
    do {
        result = sem_timedwait(&this->semaphoreHandle, &ts);
    } while (result != 0 && errno == EINTR);
    return result;
}

void WrappedSemaphore::give()
{
    sem_post(&this->semaphoreHandle);
}
