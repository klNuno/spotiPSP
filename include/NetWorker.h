#pragma once

#include <atomic>
#include <condition_variable>  // NOLINT
#include <cstddef>
#include <deque>
#include <functional>
#include <mutex>  // NOLINT

// A background thread for the blocking HTTP calls of the interface: one for the
// lists and the account, one for the pictures.
//
// The GUI thread never waits on the network: it posts a job, keeps rendering,
// and gets the outcome back as a closure that runs on the GUI thread between
// frames (drainResults). GPU textures and screen state are only touched by the
// GUI thread, so a network timeout does not stop input or rendering.
class NetWorker {
 public:
    using Job = std::function<void()>;

    void start(size_t stack = 512 * 1024);

    // Queue work for the worker thread. Urgent jobs (a tap on play/seek) jump
    // ahead of background fetches, preserving order among urgent jobs. `lost`
    // runs on the GUI thread if the job ends without an answer, for lack of memory.
    void post(Job job, bool urgent = false, Job lost = nullptr);

    // Called FROM a job: run `done` on the GUI thread at the next drain.
    void deliver(Job done);

    // What the interface does after each job that was lost.
    Job failed;

    // GUI thread, before drawing. Returns true if a result was delivered.
    bool drainResults();

    // Jobs queued or running. Cheap, lock-free, for spinners.
    bool busy() const { return pending_.load() > 0; }

 private:
    static void *threadMain(void *arg);
    void loop();

    std::mutex mutex_;
    std::condition_variable cv_;
    struct Work { Job job, lost; };
    std::deque<Work> jobs_;
    std::deque<Work> urgent_;
    std::mutex resultsMutex_;
    std::deque<Job> results_;
    std::atomic<int> pending_{0};
};
