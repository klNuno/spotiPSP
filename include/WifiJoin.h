#pragma once
#include <cstdint>
// Joins the Wi-Fi within `limit` microseconds. The firmware tries for about 3 s,
// then gives up with an error and waits to be asked again: it was not, and the
// rest of the half minute went by for nothing. `Net` is the firmware, or a test's.
template<class Net> bool joinWifi(Net &net,uint64_t limit){
    int r=-1;unsigned errors=0;uint64_t begin=net.now();
    while(net.now()-begin<limit){
        if(r>=0&&net.errors()!=errors){net.leave();net.wait(500000);r=-1;}
        // Refused while the last connection is still closing.
        if(r<0){errors=net.errors();r=net.join();}
        if(net.up())return true;
        net.wait(r<0?1000000:100000);
    }
    return false;
}
