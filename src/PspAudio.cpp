#include "PspAudio.h"
#include "Utils.h"
#include <TaskPriority.h>
#include <pspthreadman.h>
#include <pspaudio.h>
#include <cmath>
#include <cstring>
#include <algorithm>

namespace {
constexpr int FadeFrames=256;
using Block=int16_t[PspAudio::Frames][2];

// A stream cut at full swing clicks. Slide from the last frame to silence.
void fadeOut(Block &pcm,const int16_t last[2]){
    memset(pcm,0,sizeof(pcm));
    for(int i=0;i<FadeFrames;i++)for(int c=0;c<2;c++)pcm[i][c]=int16_t(last[c]*(FadeFrames-1-i)/FadeFrames);
}
void fadeIn(Block &pcm){
    for(int i=0;i<FadeFrames;i++)for(int c=0;c<2;c++)pcm[i][c]=int16_t(pcm[i][c]*i/FadeFrames);
}
// From one curve to another within a block: at once, it would click. The new one
// has nothing to give before it has seen what comes.
void turn(Block &pcm,Equalizer &before,Equalizer &after,float volume){
    constexpr int Late=Equalizer::Ahead,Frames=PspAudio::Frames;
    Block old;memcpy(old,pcm,sizeof(old));before.run(old,Frames,volume);after.run(pcm,Frames,volume);
    for(int i=0;i<Frames;i++)for(int c=0;c<2;c++)pcm[i][c]=int16_t(old[i][c]+(pcm[i][c]-old[i][c])*std::max(0,i-Late)/(Frames-Late));
}
}

PspAudio::PspAudio(){softwareVolumeControl=false;start_pthread(run,this,64*1024);}
void PspAudio::setPaused(bool v){{std::lock_guard<std::mutex> g(mutex);paused=v;}cv.notify_all();}
void PspAudio::flush(){std::lock_guard<std::mutex> g(mutex);used=readAt=writeAt=0;heard=fed.load();generation++;decoderAhead(false);cv.notify_all();}
void PspAudio::dropUntil(uint32_t mark){
    std::lock_guard<std::mutex> g(mutex);
    int32_t left=int32_t(mark-heard);if(left<=0)return;
    size_t n=std::min(size_t(left),used);
    readAt=(readAt+n)%Capacity;used-=n;heard+=n;cut=true;
    if(used<Low)decoderAhead(false);
    cv.notify_all();
}
void PspAudio::equalize(const Equalizer::Levels &levels){
    Equalizer made(levels);
    std::lock_guard<std::mutex> g(mutex);tones=made;retuned=true;
}
void PspAudio::volumeChanged(uint16_t volume){
    // The logarithmic curve cspot applied to every sample, now once per change.
    float left=255-volume*255.f/65535;
    float level=log10f(255/(left+1))*105.54571334f;
    gain=level>=254?0x8000:std::max(0,int(level*128));
}
void PspAudio::songStarts(int v){
    std::lock_guard<std::mutex> g(mutex);
    if(waiting==levels.size())std::move(levels.begin()+1,levels.end(),levels.begin()),waiting--;
    levels[waiting++]={fed,v};
}
// The volume for a block that starts at this position. With two songs in it,
// the quieter one is turned down here and the mixer does the rest. Called with
// the mutex held.
int PspAudio::nextLevel(uint32_t at,int16_t (*block)[2]){
    int before=level,from=0;
    size_t n=0;
    for(;n<waiting;n++){
        int32_t in=int32_t(levels[n].mark-at);if(in>=int32_t(Block))break;
        if(in<=0)before=levels[n].level;else from=in/4;
        level=levels[n].level;
    }
    if(n)std::move(levels.begin()+n,levels.begin()+waiting,levels.begin()),waiting-=n;
    int loud=std::max(before,level);
    if(from&&before!=level)for(int i=before<level?0:from,end=before<level?from:int(Frames);i<end;i++)
        for(int c=0;c<2;c++)block[i][c]=int16_t(block[i][c]*std::min(before,level)/loud);
    return from?loud:level;
}
// Called with the mutex held.
void PspAudio::decoderAhead(bool yes){
    if(ahead==yes||decoder<0)return;
    ahead=yes;sceKernelChangeThreadPriority(decoder,int(yes?TaskPriority::DecodeAhead:TaskPriority::Decode));
}
void PspAudio::feedPCMFrames(const uint8_t *p,size_t n){
    std::unique_lock<std::mutex> g(mutex);
    unsigned token=generation;ending=false;
    decoder=sceKernelGetThreadId();
    while(n){
        cv.wait(g,[this,token]{return used<Capacity||generation!=token;});
        if(generation!=token)return;
        size_t chunk=std::min(n,std::min(Capacity-used,Capacity-writeAt));
        memcpy(ring.data()+writeAt,p,chunk);writeAt=(writeAt+chunk)%Capacity;used+=chunk;fed+=chunk;p+=chunk;n-=chunk;
        if(used>=Comfort)decoderAhead(true);
    }
}
void *PspAudio::run(void *arg){
    auto &s=*static_cast<PspAudio*>(arg);
    // Mixing happens in 64-frame slices, 1.45 ms each: this thread must run within
    // one of them when a block ends, before any network or decoder work.
    int priority=setTaskPriority(TaskPriority::Output);
    logLine("audio priority result=%08x",priority);
    int ch=sceAudioChReserve(-1,Frames,PSP_AUDIO_FORMAT_STEREO);
    logLine("audio channel=%d",ch);
    if(ch<0)return nullptr;
    // sceAudioOutputBlocking returns as soon as the block is accepted and the
    // kernel then mixes it straight out of this memory, so the block being
    // played must stay untouched while the next one is prepared.
    alignas(64) ::Block pcm[2];
    int next=0,level=0x8000,mixer=0;int16_t last[2]={};
    Equalizer sound,older;bool turning=false;
    bool started=false,starved=false,silent=true;unsigned generation=0;
    while(true){
        auto &block=pcm[next];auto raw=reinterpret_cast<uint8_t*>(block);
        bool real=false;
        if(s.paused){
            started=false;starved=false;s.buffering=false;
            if(silent){
                std::unique_lock<std::mutex> g(s.mutex);
                s.cv.wait(g,[&]{return !s.paused.load();});
                continue;
            }
        }else{
            std::lock_guard<std::mutex> g(s.mutex);
            if(generation!=s.generation){generation=s.generation;started=false;starved=false;}
            bool ending=s.ending;
            if(s.cut){s.cut=false;started=false;starved=false;}
            else if(!started && s.used>=(ending?Block:starved?Restart:Start)){started=true;starved=false;}
            if(started && s.used>=Block){
                size_t a=std::min(Block,Capacity-s.readAt);
                memcpy(raw,s.ring.data()+s.readAt,a);memcpy(raw+a,s.ring.data(),Block-a);
                level=s.nextLevel(s.heard,block);
                s.readAt=(s.readAt+Block)%Capacity;s.used-=Block;s.heard+=Block;s.cv.notify_all();
                if(s.used<Low)s.decoderAhead(false);
                if(s.retuned){s.retuned=false;older=sound;sound=s.tones;turning=true;}
                real=true;
            }else if(started){started=false;if(!ending){starved=true;s.rebufferings++;}}
            if(starved)s.underruns++;
            s.buffering=!started&&!ending;
        }
        if(real){
            // After a silence nothing is left of the song before.
            if(silent)sound.rest();
            // The equalizer needs the room the volume leaves: with one, the mixer has nothing to do.
            mixer=s.gain*level>>15;bool turns=turning&&!silent;float volume=mixer/32768.f;
            if(turns||sound.on())mixer=0x8000;
            if(turns)turn(block,older,sound,volume);else if(sound.on())sound.run(block,Frames,volume);
            turning=false;if(silent)fadeIn(block);
        }
        else if(silent)memset(raw,0,Block);
        else fadeOut(block,last);
        silent=!real;
        last[0]=block[Frames-1][0];last[1]=block[Frames-1][1];
        int r=sceAudioOutputBlocking(ch,mixer,raw);
        if(r<0){logLine("audio output error=%08x",r);sceKernelDelayThread(10000);continue;}
        next^=1;
        if(real){s.soundedIn=generation;if(s.blocks++==0)spotipsp_diagnostic("first PCM output");s.bytes+=Block;for(size_t i=0;i<Block;i++)if(raw[i]){s.nonzeroBlocks++;break;}}
    }
}
