#include "NetWorker.h"
#include <cstdio>
#include <cstdlib>
#include <future>
#include <new>
#include <thread>
#include <vector>

bool start_pthread(void *(*fn)(void *), void *arg, std::size_t) {
    std::thread([=] { fn(arg); }).detach();
    return true;
}

int main() {
    // The application worker has process lifetime and no shutdown operation.
    // Exit the process after observing its public scheduling behavior.
    auto worker = new NetWorker;
    std::promise<void> started, gate, done;
    auto ready = started.get_future();
    auto released = gate.get_future();
    auto finished = done.get_future();
    std::vector<int> observed;
    worker->post([&] { started.set_value(); released.wait(); });
    worker->start();
    ready.wait();
    auto add = [&](int value) {
        return [&, value] { observed.push_back(value); if (observed.size() == 4) done.set_value(); };
    };
    worker->post(add(1));
    worker->post(add(2));
    worker->post(add(3), true);
    worker->post(add(4), true);
    gate.set_value();
    bool completed = finished.wait_for(std::chrono::seconds(3)) == std::future_status::ready;
    bool correct = completed && observed == std::vector<int>({3, 4, 1, 2});
    if (completed) {
        std::printf("Job order: %d %d %d %d\n", observed[0], observed[1], observed[2], observed[3]);
    }
    // A job without memory: its own answer first, then what the interface does each time.
    std::vector<int> told;
    worker->failed = [&] { told.push_back(0); };
    worker->post([] { throw std::bad_alloc(); }, false, [&] { told.push_back(1); });
    worker->post([] { throw std::bad_alloc(); });
    worker->post([&] { worker->deliver([&] { told.push_back(2); }); }, false, [&] { told.push_back(3); });
    for (int i = 0; i < 300 && told.size() < 4; i++) { std::this_thread::sleep_for(std::chrono::milliseconds(10)); worker->drainResults(); }
    bool lost = told == std::vector<int>({1, 0, 0, 2});
    if (!lost) std::puts("FAIL: a lost job is not told as it should");
    correct = correct && lost;
    std::puts(correct ? "PASS: urgent jobs preserve FIFO and precede background jobs, a lost one is told" : "FAIL: job order or worker deadline");
    std::fflush(stdout);
    std::quick_exit(correct ? 0 : 1);
}
