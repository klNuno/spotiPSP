#pragma once
#include <queue>
#include <mutex>
#include <condition_variable>
#include <chrono>
namespace bell {
template<class T> class Queue {
    std::queue<T> q;
    mutable std::mutex mutex;
    std::condition_variable cv;
    bool stopped=false;
public:
    void push(const T &v) {std::lock_guard<std::mutex> g(mutex);stopped=false;q.push(v);cv.notify_one();}
    void push(T &&v) {std::lock_guard<std::mutex> g(mutex);stopped=false;q.push(std::move(v));cv.notify_one();}
    bool isEmpty() const {std::lock_guard<std::mutex> g(mutex);return q.empty();}
    bool isExit() const {std::lock_guard<std::mutex> g(mutex);return stopped;}
    int size() {std::lock_guard<std::mutex> g(mutex);return q.size();}
    bool pop(T &v) {std::lock_guard<std::mutex> g(mutex);if(q.empty())return false;v=std::move(q.front());q.pop();return true;}
    bool wpop(T &v) {std::unique_lock<std::mutex> g(mutex);cv.wait(g,[this]{return stopped||!q.empty();});if(stopped)return false;v=std::move(q.front());q.pop();return true;}
    bool wtpop(T &v,long ms=1000) {std::unique_lock<std::mutex> g(mutex);if(!cv.wait_for(g,std::chrono::milliseconds(ms),[this]{return stopped||!q.empty();})||stopped)return false;v=std::move(q.front());q.pop();return true;}
    void clear() {std::lock_guard<std::mutex> g(mutex);stopped=true;while(!q.empty())q.pop();cv.notify_all();}
};
}
