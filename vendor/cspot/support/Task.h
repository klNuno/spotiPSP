// An object with a thread of its own, which runs runTask() once.
#pragma once
#include <pthread.h>
#include "Floats.h"

class Task {
public:
    // The decoder and TLS both need most of it.
    static constexpr size_t StackSize = 128 * 1024;
    virtual ~Task() = default;

    bool startTask() {
        pthread_attr_t options;
        pthread_attr_init(&options);
        pthread_attr_setstacksize(&options, StackSize);
        auto body = [](void *self) -> void * {
            calmFloats();
            static_cast<Task *>(self)->runTask();
            return nullptr;
        };
        pthread_t thread;
        bool started = pthread_create(&thread, &options, body, this) == 0;
        pthread_attr_destroy(&options);
        return started;
    }

protected:
    virtual void runTask() = 0;
};
