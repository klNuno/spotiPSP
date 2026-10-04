#include "PspAudio.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <future>
#include <chrono>

static void *(*worker)(void *);
static void *argument;
static PspAudio *sink;
static int outputs=0,realOutputs=0,gaps=0;
struct Finished {};
static void check(bool ok,const char *message){if(!ok){std::fprintf(stderr,"%s\n",message);std::exit(1);}}
bool start_pthread(void *(*fn)(void *),void *arg,size_t){worker=fn;argument=arg;return true;}
void logLine(const char *,...){}
void spotipsp_diagnostic(const char *){}
int sceKernelDelayThread(unsigned){return 0;}
int sceKernelChangeThreadPriority(int,int){return 0;}
int sceAudioChReserve(int,int,int){return 0;}
int sceAudioOutputBlocking(int,int,void *data){
    auto pcm=static_cast<uint8_t*>(data);
    bool real=std::any_of(pcm,pcm+4096,[](uint8_t x){return x!=0;});
    outputs++;
    if(real){
        realOutputs++;
        if(gaps)check(gaps>=2,"Starved stream resumed on a single block instead of rebuffering");
        if(realOutputs==17)throw Finished{};
    }else{
        gaps++;
        std::vector<uint8_t> refill(gaps==1?4096:61440,1);
        sink->feedPCMFrames(refill.data(),refill.size());
    }
    check(outputs<25,"Rebuffered stream never resumed");
    return 0;
}
int main(){
    PspAudio audio;sink=&audio;
    std::vector<uint8_t> initial(65536,1);
    audio.feedPCMFrames(initial.data(),initial.size());audio.setPaused(false);
    try{worker(argument);}catch(const Finished&){}
    check(realOutputs==17&&gaps==2,"Buffering must resume after a complete refill");
    check(audio.rebufferings==1&&audio.underruns==2,"Rebuffer diagnostics must count the episode and silent output blocks");
    audio.flush();
    std::vector<uint8_t> full(256*1024,1),block(4096,1);
    audio.feedPCMFrames(full.data(),full.size());
    auto blocked=std::async(std::launch::async,[&]{audio.feedPCMFrames(block.data(),block.size());});
    check(blocked.wait_for(std::chrono::milliseconds(30))==std::future_status::timeout,"Producer must wait on a full ring");
    audio.flush();blocked.get();check(audio.buffered()==0,"Flush must discard a blocked producer's obsolete PCM");
    std::puts("PASS audio: starvation rebuffering, diagnostics and blocked-producer flush");
}
