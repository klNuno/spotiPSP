// Passes things from one thread to another, in order.
#pragma once
#include <condition_variable>
#include <deque>
#include <mutex>

template <class T> class Queue {
    std::deque<T> waiting;
    std::mutex mutex;
    std::condition_variable changed;
    bool closed = false;

public:
    // Also opens the queue again after clear().
    void push(T item) {
        {
            std::lock_guard<std::mutex> lock(mutex);
            closed = false;
            waiting.push_back(std::move(item));
        }
        changed.notify_one();
    }

    // Waits for the next one. False when clear() came first.
    bool wpop(T &item) {
        std::unique_lock<std::mutex> lock(mutex);
        changed.wait(lock, [this] { return closed || !waiting.empty(); });
        if (closed) return false;
        item = std::move(waiting.front());
        waiting.pop_front();
        return true;
    }

    // Drops what waits, and frees whoever waits for more.
    void clear() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            closed = true;
            waiting.clear();
        }
        changed.notify_all();
    }
};
