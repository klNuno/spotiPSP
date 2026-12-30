#include "NetWorker.h"
#include "Utils.h"
#include <Logger.h>
#include <TaskPriority.h>
#include <deque>
#include <exception>
#include <utility>

void NetWorker::start(size_t stack) {
    // A pthread, not sceKernelCreateThread: loop() waits on cv_ (see Utils.h).
    if (!start_pthread(threadMain, this, stack)) {
        CSPOT_LOG(error, "net worker: thread creation failed");
    }
}

void *NetWorker::threadMain(void *arg) {
    static_cast<NetWorker *>(arg)->loop();
    return nullptr;
}

void NetWorker::post(Job job, bool urgent, Job lost) {
    {
        std::lock_guard<std::mutex> g(mutex_);
        (urgent ? urgent_ : jobs_).push_back({std::move(job), std::move(lost)});
        pending_++;
    }
    cv_.notify_one();
}

void NetWorker::deliver(Job done) {
    std::lock_guard<std::mutex> g(resultsMutex_);
    results_.push_back(std::move(done));
}

bool NetWorker::drainResults() {
    std::deque<Job> ready;
    {
        std::lock_guard<std::mutex> g(resultsMutex_);
        ready.swap(results_);
    }
    for (auto &r : ready) {
        // Here too memory can run out, and the interface must go on.
        try {
            r();
        } catch (const std::exception &e) {
            CSPOT_LOG(error, "result dropped: %s", e.what());
            if (failed) failed();
        }
    }
    return !ready.empty();
}

void NetWorker::loop() {
    setTaskPriority(TaskPriority::Network);
    for (;;) {
        Work work;
        {
            std::unique_lock<std::mutex> lk(mutex_);
            cv_.wait(lk, [this] { return !urgent_.empty() || !jobs_.empty(); });
            auto &queue = urgent_.empty() ? jobs_ : urgent_;
            work = std::move(queue.front());
            queue.pop_front();
        }
        // A job that throws must not take the process down with it, nor leave
        // the interface waiting for its answer.
        bool done = false;
        try {
            work.job();
            done = true;
        } catch (const std::exception &e) {
            CSPOT_LOG(error, "net job failed: %s", e.what());
        } catch (...) {
            CSPOT_LOG(error, "net job failed (unknown exception)");
        }
        if (!done) {
            work.job = nullptr;   // and its memory with it
            for (auto *tell : {&work.lost, &failed}) {
                try { if (*tell) deliver(*tell); } catch (const std::exception &) {}   // no memory to copy it
            }
        }
        pending_--;
    }
}
