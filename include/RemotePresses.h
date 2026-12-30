#pragma once
#include <algorithm>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>

// Buttons pressed for a song that plays on another device. Each one is a
// request that takes a second or more; they piled up and were carried out one
// after the other, long after the thumb had given up.
class RemotePresses {
public:
    // `to`: the device that played when the button was pressed. `late`: it waited
    // too long to be carried out, and what the screen shows is to be undone.
    struct Press { std::string action; int value; std::string to; uint64_t at; bool late=false; };
    static constexpr uint64_t TooOld=8000000;
    static constexpr size_t Skips=5;
    // True: nobody carries them out yet, the caller does with next().
    bool press(const std::string &action,int value,const std::string &to,uint64_t now){
        std::lock_guard<std::mutex> g(mutex);
        auto drop=[&](auto gone){auto end=std::remove_if(waiting.begin(),waiting.end(),gone);bool some=end!=waiting.end();waiting.erase(end,waiting.end());return some;};
        bool skip=action.compare(0,5,"skip_")==0;
        if(action=="pause"||action=="resume"){
            // Two presses before the first one left: nothing to say.
            if(drop([&](const Press &p){return p.action==(action=="pause"?"resume":"pause");}))return false;
            drop([&](const Press &p){return p.action==action;});
        }else drop([](const Press &p){return p.action=="seek_to";});
        if(skip&&size_t(std::count_if(waiting.begin(),waiting.end(),[](const Press &p){return p.action.compare(0,5,"skip_")==0;}))>=Skips)return false;
        waiting.push_back({action,value,to,now});
        if(running)return false;
        return running=true;
    }
    bool next(Press &out,uint64_t now){
        std::lock_guard<std::mutex> g(mutex);
        if(waiting.empty())return running=false;
        out=std::move(waiting.front());waiting.pop_front();
        // Signed: a press may come between the reading of the clock and the lock.
        out.late=int64_t(now-out.at)>int64_t(TooOld);return true;
    }
    // Whoever carried them out is gone: the next press finds another.
    void lost(){std::lock_guard<std::mutex> g(mutex);running=false;}
private:
    std::mutex mutex;
    std::deque<Press> waiting;
    bool running=false;
};
