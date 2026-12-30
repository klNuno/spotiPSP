#include "PspAudio.h"
#include <pspthreadman.h>
#include <algorithm>
#include <cmath>
#include <functional>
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
static int decoderPriority=0;
int sceKernelChangeThreadPriority(int thread,int priority){if(thread==7)decoderPriority=priority;return 0;}
int sceKernelGetThreadId(){return 7;}
int sceAudioChReserve(int,int,int){return 0;}
static std::vector<int16_t> *recorded=nullptr;
static std::function<void(size_t)> changes;
static std::vector<int> *mixed=nullptr;   // what is heard: samples at the output volume
int sceAudioOutputBlocking(int,int volume,void *data){
    if(mixed){
        for(int i=0;i<2048;i++)mixed->push_back(static_cast<int16_t*>(data)[i]*volume>>15);
        if(changes)changes(mixed->size()/2048);
        if(mixed->size()==20*2048)throw Finished{};
        return 0;
    }
    if(recorded){
        auto pcm=static_cast<int16_t*>(data);recorded->insert(recorded->end(),pcm,pcm+2048);
        if(recorded->size()==5*2048)throw Finished{};
        return 0;
    }
    auto pcm=static_cast<uint8_t*>(data);
    bool real=pcm[4095]!=0;   // the fade to silence ends in zeros
    outputs++;
    if(real){
        realOutputs++;
        if(gaps)check(gaps>=3,"Starved stream resumed with a third of a second: the next hole is right behind");
        if(realOutputs==17)throw Finished{};
    }else{
        gaps++;
        std::vector<uint8_t> refill(gaps==1?4096:gaps==2?61440:PspAudio::Restart-65536,1);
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
    check(realOutputs==17&&gaps==3,"Buffering must resume after a complete refill");
    check(audio.rebufferings==1&&audio.underruns==3,"Rebuffer diagnostics must count the episode and silent output blocks");
    check(audio.sounded(),"music came out");
    audio.flush();
    check(!audio.sounded(),"none since the skip");
    std::vector<uint8_t> full(PspAudio::Capacity,1),block(4096,1);
    audio.feedPCMFrames(full.data(),full.size());
    check(decoderPriority==0x24,"A full buffer must let the interface pass in front of the decoder");
    auto blocked=std::async(std::launch::async,[&]{audio.feedPCMFrames(block.data(),block.size());});
    check(blocked.wait_for(std::chrono::milliseconds(30))==std::future_status::timeout,"Producer must wait on a full ring");
    audio.flush();blocked.get();check(decoderPriority==0x1c,"An empty buffer must put the decoder back in front");check(audio.buffered()==0,"Flush must discard a blocked producer's obsolete PCM");
    // Next, pressed while the end of a song still plays and the start of the
    // following one is already buffered: that start must be heard.
    std::vector<int16_t> old(20*2048,1000),fresh(30*2048,500),heard;
    audio.feedPCMFrames(reinterpret_cast<uint8_t*>(old.data()),old.size()*2);
    uint32_t mark=audio.mark();
    audio.feedPCMFrames(reinterpret_cast<uint8_t*>(fresh.data()),fresh.size()*2);
    recorded=&heard;PspAudio *playing=&audio;
    check(!audio.reached(mark),"the next song is not there yet");
    playing->dropUntil(mark);
    check(audio.reached(mark)&&audio.buffered()==fresh.size()*2,"only the old song is dropped");
    try{worker(argument);}catch(const Finished&){}
    size_t loud=0;for(auto v:heard){check(v>=0&&v<=500,"nothing of the old song is played");loud+=v==500;}
    check(loud>4*2048-600,"the next song plays from its first block");
    // Each song at its own volume, from its first sample on, quieter or louder.
    recorded=nullptr;
    PspAudio songs;std::vector<int> out;mixed=&out;
    const int lengths[]={5000,3000,700,20000,12260},levels[]={0x8000,0x4000,0x6000,0x2000,0x7000};
    std::vector<int> expected;
    for(int i=0;i<5;i++){
        std::vector<int16_t> pcm(lengths[i]*2,8000);
        songs.songStarts(levels[i]);songs.feedPCMFrames(reinterpret_cast<uint8_t*>(pcm.data()),pcm.size()*2);
        expected.insert(expected.end(),pcm.size(),8000*levels[i]>>15);
    }
    songs.setPaused(false);
    try{worker(argument);}catch(const Finished&){}
    for(size_t i=512;i<out.size();i++)check(std::abs(out[i]-expected[i])<=1,"each song is heard at its own volume, to the sample");
    // The equalizer changed in the middle of a low tone, from its loudest to
    // nothing and back: no step a flat curve would not have.
    PspAudio tuned;std::vector<int> tone;mixed=&tone;
    std::vector<int16_t> wave(24*2048);for(size_t i=0;i<wave.size();i++)wave[i]=int16_t(12000*sinf(2*float(M_PI)*100*(i/2)/44100));
    tuned.feedPCMFrames(reinterpret_cast<uint8_t*>(wave.data()),wave.size()*2);tuned.setPaused(false);
    changes=[&](size_t block){if(block==5)tuned.equalize({12,6,0,0,0});if(block==10)tuned.equalize({});if(block==15)tuned.equalize({-12,-12,0,0,12});};
    try{worker(argument);}catch(const Finished&){}
    int step=0;for(size_t i=1026;i<tone.size();i++)step=std::max(step,std::abs(tone[i]-tone[i-2]));
    check(step<12000*2*3.1416f*100/44100*1.4f,"a curve that changes does not click");
    auto loudest=[&](int from,int to){int m=0;for(int i=from*2048;i<to*2048;i++)m=std::max(m,std::abs(tone[i]));return m;};
    check(loudest(3,5)>11900&&loudest(12,15)>11900&&loudest(18,20)<7000,"each curve is heard, and flat again gives the sound untouched");
    std::puts("PASS audio: an equalizer that does not click, a volume for each song, starvation rebuffering, diagnostics and blocked-producer flush");
}
