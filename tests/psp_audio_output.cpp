// The PSP kernel mixes a block out of the caller's memory, 64 frames at a
// time, after sceAudioOutputBlocking has returned. A block may only be
// rewritten once the next call is accepted.
#include "PspAudio.h"
#include <pspthreadman.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

static void *(*worker)(void *);
static void *argument;
struct Finished {};
static void check(bool ok,const char *message){if(!ok){std::fprintf(stderr,"FAIL: %s\n",message);std::exit(1);}}
bool start_pthread(void *(*fn)(void *),void *arg,size_t){worker=fn;argument=arg;return true;}
void logLine(const char *,...){}
void spotipsp_diagnostic(const char *){}
int sceKernelDelayThread(unsigned){return 0;}
int sceKernelGetThreadId(){return 7;}
int sceKernelChangeThreadPriority(int thread,int priority){check(thread==7||priority<=0x12,"PCM output must outrank the network and decoder threads");return 0;}
int sceAudioChReserve(int,int,int){return 0;}

static constexpr size_t Block=4096;
static const uint8_t *playing=nullptr;
static uint8_t accepted[Block];
static unsigned calls=0;
int sceAudioOutputBlocking(int,int,void *data){
    // The mixer has been reading `playing` until this very call.
    if(playing)check(std::memcmp(playing,accepted,Block)==0,"the block being played was overwritten");
    playing=static_cast<const uint8_t*>(data);std::memcpy(accepted,data,Block);
    // The first block fades in over 256 frames.
    for(size_t i=calls?0:1024;i<Block;i++)check(accepted[i]==uint8_t(1+calls%250),"PCM reached the output out of order");
    if(++calls==40)throw Finished{};
    return 0;
}
int main(){
    PspAudio audio;std::vector<uint8_t> pcm(40*Block);
    for(size_t i=0;i<pcm.size();i++)pcm[i]=uint8_t(1+i/Block%250);
    audio.feedPCMFrames(pcm.data(),pcm.size());audio.setPaused(false);
    try{worker(argument);}catch(const Finished&){}
    check(calls==40,"every block must be played");
    std::puts("PASS audio output: a playing block is never rewritten");
}
