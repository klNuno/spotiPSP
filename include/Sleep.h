#pragma once
#include <cstdint>
// When the music stops by itself, and when a console that nobody listens to nor
// touches goes to sleep. Microseconds; GUI thread only.
class Sleep {
public:
    enum What { Nothing, Stop, Suspend };
    static constexpr int EndOfList=-1;
    // The timer: minutes, EndOfList, or 0 for none.
    void set(int minutes,uint64_t now){timer_=minutes;until_=now+minutes*60000000ull;}
    int timer() const {return timer_;}
    // Whole minutes left, the one that runs included.
    int left(uint64_t now) const {return timer_>0&&until_>now?int((until_-now+59999999)/60000000):0;}
    int idleMinutes=10;                         // 0: never
    // Every frame. `sounds`: music comes out. `touched`: a button, a phone being
    // waited for, or the charger. `ended`: the list just played to its end.
    What step(uint64_t now,bool sounds,bool touched,bool ended){
        if(sounds||touched||!last_)last_=now;
        if(timer_&&(timer_>0?now>=until_:ended)){timer_=0;stopped_=true;last_=now;return Stop;}
        // After the timer nobody is awake to look: a minute, unless a button says otherwise.
        if(touched)stopped_=false;
        // A list that stopped before its end, on a console that never sleeps by itself, had a timer all the same.
        uint64_t patience=(stopped_?1:idleMinutes||timer_!=EndOfList?idleMinutes:10)*60000000ull;
        if(patience&&now-last_>=patience){last_=now;stopped_=false;return Suspend;}
        return Nothing;
    }
    // Awake again: the wait starts over.
    void woke(uint64_t now){last_=now;stopped_=false;if(timer_<0||now>=until_)timer_=0;}
private:
    int timer_=0;uint64_t until_=0,last_=0;bool stopped_=false;
};
