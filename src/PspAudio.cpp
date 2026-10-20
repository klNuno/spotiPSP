#include "PspAudio.h"
#include "Utils.h"
#include <pspaudio.h>
#include <cstring>
#include <algorithm>
PspAudio::PspAudio(){start_pthread(run,this,64*1024);}
void PspAudio::setPaused(bool v){paused=v;cv.notify_all();}
void PspAudio::flush(){std::lock_guard<std::mutex> g(mutex);used=readAt=writeAt=0;generation++;cv.notify_all();}
void PspAudio::feedPCMFrames(const uint8_t *p,size_t n){
    std::unique_lock<std::mutex> g(mutex);
    unsigned token=generation;
    while(n){
        cv.wait(g,[this,token]{return used<Capacity||generation!=token;});
        if(generation!=token)return;
        size_t chunk=std::min(n,std::min(Capacity-used,Capacity-writeAt));
        memcpy(ring.data()+writeAt,p,chunk);writeAt=(writeAt+chunk)%Capacity;used+=chunk;p+=chunk;n-=chunk;
        cv.notify_all();
    }
}
void *PspAudio::run(void *arg){
    auto &s=*static_cast<PspAudio*>(arg);
    int priority=sceKernelChangeThreadPriority(0,0x18);
    logLine("audio priority result=%08x",priority);
    int ch=sceAudioChReserve(-1,1024,PSP_AUDIO_FORMAT_STEREO);
    logLine("audio channel=%d",ch);
    if(ch<0)return nullptr;
    alignas(16) uint8_t pcm[4096];bool started=false,starved=false;unsigned generation=0;
    while(true){
        if(s.paused){started=false;starved=false;s.buffering=false;sceKernelDelayThread(10000);continue;}
        bool real=false;
        {
            std::lock_guard<std::mutex> g(s.mutex);
            if(generation!=s.generation){generation=s.generation;started=false;starved=false;}
            if(!started && s.used>=65536){started=true;starved=false;}
            if(started && s.used>=sizeof(pcm)){
                size_t a=std::min(sizeof(pcm),Capacity-s.readAt);
                memcpy(pcm,s.ring.data()+s.readAt,a);memcpy(pcm+a,s.ring.data(),sizeof(pcm)-a);
                s.readAt=(s.readAt+sizeof(pcm))%Capacity;s.used-=sizeof(pcm);s.cv.notify_all();
                real=true;
            }else{
                memset(pcm,0,sizeof(pcm));
                if(started){started=false;starved=true;s.rebufferings++;}
                if(starved)s.underruns++;
            }
            s.buffering=!started;
        }
        if(s.paused){memset(pcm,0,sizeof(pcm));real=false;}
        int r=sceAudioOutputBlocking(ch,PSP_AUDIO_VOLUME_MAX,pcm);
        if(r<0){logLine("audio output error=%08x",r);sceKernelDelayThread(10000);}
        else if(real){if(s.blocks++==0)spotipsp_diagnostic("first PCM output");s.bytes+=sizeof(pcm);for(auto sample:pcm)if(sample){s.nonzeroBlocks++;break;}}
    }
}
