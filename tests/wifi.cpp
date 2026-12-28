// Joining the Wi-Fi when the firmware gives up, which it does after 3 s.
#include "WifiJoin.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
static void check(bool ok,const char *message){if(!ok){std::fprintf(stderr,"FAIL: %s\n",message);std::_Exit(1);}}
struct Firmware {
    uint64_t clock=5000000,askedAt=0;unsigned given=0;int fails,refused;bool asked=false,joined=false;
    std::vector<uint64_t> tries;std::vector<unsigned> attempts;
    // What it does without a word: for each attempt, states and when they come.
    struct Step{uint64_t after;int state;};std::vector<std::vector<Step>> silent;uint64_t offAt=~0ULL;
    Firmware(int fails,int refused=0):fails(fails),refused(refused){}
    void pass(){
        if(!asked||joined)return;
        size_t n=tries.size()-1;
        if(n<silent.size()){joined=!silent[n].empty()&&silent[n].back().state==4&&clock-askedAt>=silent[n].back().after;return;}
        if(clock-askedAt<2900000)return;
        if(fails>0){fails--;given++;asked=false;}else joined=true;
    }
    uint64_t now(){return clock;}
    bool up(){pass();return joined;}
    unsigned errors(){pass();return given;}
    int state(){
        pass();if(joined)return 4;if(!asked)return 0;
        size_t n=tries.size()-1;if(n>=silent.size())return clock==askedAt?0:2;
        int s=0;for(auto &step:silent[n])if(clock-askedAt>=step.after)s=step.state;return s;
    }
    bool off(){return clock>=offAt;}
    void leave(){asked=false;}
    int join(unsigned attempt){
        check(!asked,"asked only once at a time");
        if(refused>0){refused--;return -1;}
        asked=true;askedAt=clock;tries.push_back(clock);attempts.push_back(attempt);return 0;
    }
    void wait(unsigned us){clock+=us;}
};
int main(){
    Firmware good(0);check(joinWifi(good,30000000)&&good.tries.size()==1,"joined at the first try");
    Firmware third(2);check(joinWifi(third,30000000)&&third.tries.size()==3&&third.clock-5000000<13000000,"two failures cost seconds, not half a minute each");
    Firmware closing(0,3);check(joinWifi(closing,30000000)&&closing.tries.size()==1,"asked again while the last connection closes");
    Firmware none(1000);check(!joinWifi(none,30000000)&&none.clock-5000000<32000000&&none.tries.size()>=7&&none.tries.size()<=10,"without a network it gives up after 30 s");
    Firmware back(0);back.given=4;check(joinWifi(back,30000000)&&back.tries.size()==1,"an old failure does not count");
    // Seconds between the first two attempts when the first gets stuck there.
    auto stuck=[](std::vector<Firmware::Step> steps){
        Firmware f(0);f.silent={steps};check(joinWifi(f,30000000)&&f.tries.size()==2,"a stuck attempt is given up and made again");
        return double(f.tries[1]-f.tries[0])/1e6;
    };
    double t=stuck({});check(t>5&&t<6.5,"nothing began");
    t=stuck({{200000,2},{4000000,0}});check(t>5&&t<6,"back to the start after 4 s, without an error");
    t=stuck({{200000,2},{1000000,6}});check(t>11&&t<12,"the keys never come");
    t=stuck({{200000,2},{1000000,6},{3000000,3}});check(t>18&&t<19,"no address");
    Firmware slow(0);slow.silent={{{200000,2},{8000000,6},{16000000,3},{28000000,4}}};
    check(joinWifi(slow,30000000)&&slow.tries.size()==1,"a slow one that moves on is left alone");
    Firmware dip(0);dip.silent={{{200000,2},{1000000,0},{1500000,2},{4000000,4}}};
    check(joinWifi(dip,30000000)&&dip.tries.size()==1,"half a second at the start is no failure");
    Firmware off(1000);off.offAt=9000000;check(!joinWifi(off,30000000)&&off.clock<9200000,"nothing more once the switch is off");
    Firmware next(3);check(joinWifi(next,45000000)&&next.attempts==std::vector<unsigned>({0,1,2,3}),"each failure moves on to the next attempt");
    Firmware shut(0,12);check(joinWifi(shut,45000000)&&shut.attempts==std::vector<unsigned>({2}),"and so do five refusals");
    std::puts("PASS wifi: joined at once, again after a failure or a silent stop, refused while closing, switch off, gives up in time");
}
