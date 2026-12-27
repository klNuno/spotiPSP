// Joining the Wi-Fi when the firmware gives up, which it does after 3 s.
#include "WifiJoin.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
static void check(bool ok,const char *message){if(!ok){std::fprintf(stderr,"FAIL: %s\n",message);std::_Exit(1);}}
struct Firmware {
    uint64_t clock=5000000,askedAt=0;unsigned given=0;int fails,refused;bool asked=false,joined=false;
    std::vector<uint64_t> tries;
    Firmware(int fails,int refused=0):fails(fails),refused(refused){}
    void pass(){
        if(!asked||joined)return;
        if(clock-askedAt<2900000)return;
        if(fails>0){fails--;given++;asked=false;}else joined=true;
    }
    uint64_t now(){return clock;}
    bool up(){pass();return joined;}
    unsigned errors(){pass();return given;}
    void leave(){asked=false;}
    int join(){
        check(!asked,"asked only once at a time");
        if(refused>0){refused--;return -1;}
        asked=true;askedAt=clock;tries.push_back(clock);return 0;
    }
    void wait(unsigned us){clock+=us;}
};
int main(){
    Firmware good(0);check(joinWifi(good,30000000)&&good.tries.size()==1,"joined at the first try");
    Firmware third(2);check(joinWifi(third,30000000)&&third.tries.size()==3&&third.clock-5000000<13000000,"two failures cost seconds, not half a minute each");
    Firmware closing(0,3);check(joinWifi(closing,30000000)&&closing.tries.size()==1,"asked again while the last connection closes");
    Firmware none(1000);check(!joinWifi(none,30000000)&&none.clock-5000000<32000000&&none.tries.size()>=7&&none.tries.size()<=10,"without a network it gives up after 30 s");
    Firmware back(0);back.given=4;check(joinWifi(back,30000000)&&back.tries.size()==1,"an old failure does not count");
    std::puts("PASS wifi: joined at once, again after a failure, refused while closing, gives up in time");
}
