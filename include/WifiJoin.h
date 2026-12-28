#pragma once
#include <cstdint>
// Joins the Wi-Fi within `limit` microseconds. The firmware tries for about 3 s,
// then gives up with an error and waits to be asked again: it was not, and the
// rest of the half minute went by for nothing. It can also stay in one state, or
// fall back to the first, without a word. `Net` is the firmware, or a test's:
// join(n) starts attempt n, which may be for another saved connection.
template<class Net> bool joinWifi(Net &net,uint64_t limit){
    int r=-1,state=0,refused=0;unsigned errors=0,attempt=0;bool moved=false;uint64_t begin=net.now(),since=begin;
    while(net.now()-begin<limit&&!net.off()){
        if(r>=0){
            int now=net.state();if(now!=state){state=now;since=net.now();moved|=now!=0;}
            // A healthy one takes 3 s for the keys and 1.3 s for its address.
            uint64_t patience=state==0?(moved?1000000:5000000):state==3?15000000:10000000;
            if(net.errors()!=errors||(state!=4&&net.now()-since>=patience)){net.leave();net.wait(500000);r=-1;attempt++;}
        }
        // Refused while the last connection is still closing.
        if(r<0){
            errors=net.errors();r=net.join(attempt);state=net.state();since=net.now();moved=false;
            if(r>=0)refused=0;else if(++refused==5){refused=0;attempt++;}
        }
        if(net.up())return true;
        net.wait(r<0?1000000:100000);
    }
    return false;
}
