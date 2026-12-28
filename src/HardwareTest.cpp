#include "HardwareTest.h"
#include "Art.h"
#include "Draw.h"
#include "PspAudio.h"
#include "Theme.h"
#include "Utils.h"
#include <CryptoMbedTLS.h>
#include <TaskPriority.h>
#include <ivorbisfile.h>
#include <mbedtls/ecdh.h>
#include <pspctrl.h>
#include <pspdisplay.h>
#include <psppower.h>
#include <pspthreadman.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

using Draw::Font;
using namespace Theme;
namespace {
struct Line { std::string name,value; int verdict; };        // 1 good, -1 bad, 0 neither
std::vector<Line> lines;
std::string json,doing;
float angle=0;

std::vector<uint8_t> read(const char *path){
    std::vector<uint8_t> data;FILE *f=fopen(path,"rb");if(!f)return data;
    fseek(f,0,SEEK_END);data.resize(ftell(f));rewind(f);
    if(fread(data.data(),1,data.size(),f)!=data.size())data.clear();
    fclose(f);return data;
}
// Vorbis from memory, so the memory stick does not count.
struct Source { const std::vector<uint8_t> *data; size_t at; };
size_t pull(void *out,size_t size,size_t n,void *arg){
    auto s=static_cast<Source*>(arg);n=std::min(n*size,s->data->size()-s->at);
    memcpy(out,s->data->data()+s->at,n);s->at+=n;return n/size;
}
int seek(void *arg,ogg_int64_t to,int from){
    auto s=static_cast<Source*>(arg);int64_t at=from==SEEK_SET?to:from==SEEK_CUR?int64_t(s->at)+to:int64_t(s->data->size())+to;
    if(at<0||at>int64_t(s->data->size()))return -1;
    s->at=size_t(at);return 0;
}
long tell(void *arg){return long(static_cast<Source*>(arg)->at);}
int shut(void*){return 0;}
const ov_callbacks FromMemory={pull,seek,shut,tell};

uint32_t threadClocks(SceUID thread){
    SceKernelThreadInfo info{};info.size=sizeof(info);
    return sceKernelReferThreadStatus(thread,&info)<0?0:info.runClocks.low;
}
struct Decoded { double seconds=0; uint32_t micros=0,worst=0,checksum=2166136261u; int holes=0; };
Decoded decode(const std::vector<uint8_t> &data){
    Decoded r;Source s{&data,0};OggVorbis_File vf{};
    if(data.empty()||ov_open_callbacks(&s,&vf,nullptr,0,FromMemory)<0)return r;
    alignas(16) static char pcm[4096];int section=0;uint64_t bytes=0;
    for(;;){
        uint64_t t=nowMicros();long n=ov_read(&vf,pcm,sizeof(pcm),&section);uint32_t us=uint32_t(nowMicros()-t);
        r.micros+=us;r.worst=std::max(r.worst,us);
        if(n==OV_HOLE){r.holes++;continue;}
        if(n<=0)break;
        bytes+=n;for(long i=0;i<n/2;i++)r.checksum=(r.checksum^reinterpret_cast<uint16_t*>(pcm)[i])*16777619u;
    }
    ov_clear(&vf);r.seconds=bytes/(44100.*4);return r;
}

void frame(){
    Draw::begin();
    Draw::rect(0,0,480,272,Black);Draw::round(4,4,472,264,8,rgb(0x1e3264));Draw::gradient(4,16,472,150,rgb(0x1e3264),Base);Draw::rect(4,166,472,94,Base);Draw::round(4,244,472,24,8,Base);
    Draw::icon(Draw::Logo,28,26,White);Draw::text(Font::Head,46,32,"Hardware test",White);
    // While music plays the screen changes at every frame.
    if(angle>0)for(int i=0;i<3;i++)Draw::circle(440+i*9,26,3,alpha(White,.3f+.7f*std::max(0.f,sinf(angle-i*.9f))));
    int y=60,first=std::max(0,int(lines.size())-9);
    for(size_t i=first;i<lines.size();i++,y+=18){
        Draw::text(Font::Body,18,y,lines[i].name,Grey,220);
        Draw::text(Font::Body,250,y,lines[i].value,lines[i].verdict>0?Green:lines[i].verdict<0?Red:White,210);
    }
    if(!doing.empty())Draw::paragraph(Font::Body,18,std::min(y+10,240),440,doing,White,2);
    Draw::end();
}
void show(const std::string &text){doing=text;frame();frame();}
void result(const char *key,const std::string &name,const std::string &value,double number,int verdict=0){
    char b[96];snprintf(b,sizeof(b),"%s\n \"%s\": %.3f",json.empty()?"":",",key,number);json+=b;
    lines.push_back({name,value,verdict});logLine("hardware test %s=%.3f",key,number);frame();
}
std::string fmt(const char *f,double v){char b[48];snprintf(b,sizeof(b),f,v);return b;}

void decoding(){
    static const struct { int rate; const char *path; uint32_t sum; } files[]={
        {96,"assets/test/96.ogg",0x9187fe80},{160,"assets/test/160.ogg",0x634a4c6e},{320,"assets/test/320.ogg",0xcd5919c9}};
    for(auto &f:files){
        show("Decoding at "+std::to_string(f.rate)+" kbit/s");
        auto data=read(f.path);auto r=decode(data);if(r.seconds<=0){lines.push_back({f.path,"missing",-1});continue;}
        double load=r.micros/(r.seconds*1e4);char key[40];
        snprintf(key,sizeof(key),"decode_%d_percent",f.rate);
        result(key,"Decoding "+std::to_string(f.rate)+" kbit/s",fmt("%.1f %% of the CPU",load),load,load<50?1:-1);
        snprintf(key,sizeof(key),"decode_%d_worst_ms",f.rate);result(key,"  longest step",fmt("%.1f ms",r.worst/1000.),r.worst/1000.);
        if(r.checksum!=f.sum||r.holes){snprintf(key,sizeof(key),"decode_%d_checksum",f.rate);result(key,"  samples","not as expected",r.checksum,-1);}
    }
    show("Decoding at 222 MHz");
    // Would a slower clock do, and save the battery?
    scePowerSetClockFrequency(222,222,111);auto r=decode(read("assets/test/320.ogg"));scePowerSetClockFrequency(333,333,166);
    if(r.seconds>0){double load=r.micros/(r.seconds*1e4);result("decode_320_at_222_percent","320 kbit/s at 222 MHz",fmt("%.1f %% of the CPU",load),load);}
}
void other(){
    show("Decrypting, decoding a cover");
    {
        std::vector<uint8_t> data(128*1024,0x5a),key(16,7),iv(16,9);CryptoMbedTLS crypto;
        uint64_t t=nowMicros();crypto.aesCTRXcrypt(key,iv,data.data(),data.size());double ms=(nowMicros()-t)/1000.;
        // 40 KB of a 320 kbit/s song last one second.
        double load=ms/(data.size()/40000.)/10;
        result("decrypt_percent","Decrypting 320 kbit/s",fmt("%.1f %% of the CPU",load),load,load<10?1:-1);
    }
    {
        // Read once at launch, and paid by every new connection.
        uint64_t t=nowMicros();warm_tls();double ms=(nowMicros()-t)/1000.;result("certificates_ms","Reading certificates",fmt("%.0f ms",ms),ms);
        mbedtls_ecp_group g;mbedtls_ecp_point q;mbedtls_mpi d,z;mbedtls_ecp_group_init(&g);mbedtls_ecp_point_init(&q);mbedtls_mpi_init(&d);mbedtls_mpi_init(&z);
        auto random=[](void*,unsigned char *p,size_t n){while(n--)*p++=rand()>>8;return 0;};
        t=nowMicros();mbedtls_ecp_group_load(&g,MBEDTLS_ECP_DP_SECP256R1);
        mbedtls_ecdh_gen_public(&g,&d,&q,random,nullptr);mbedtls_ecdh_compute_shared(&g,&z,&q,&d,random,nullptr);
        ms=(nowMicros()-t)/1000.;result("key_exchange_ms","Opening a secure link",fmt("%.0f ms",ms),ms);
        mbedtls_ecp_group_free(&g);mbedtls_ecp_point_free(&q);mbedtls_mpi_free(&d);mbedtls_mpi_free(&z);
    }
    auto picture=read("assets/test/cover.jpg");
    if(!picture.empty()){
        Art::Ready ready;uint64_t t=nowMicros();Art::prepare(picture.data(),int(picture.size()),ready);
        double ms=(nowMicros()-t)/1000.;result("cover_ms","New cover",fmt("%.0f ms",ms),ms);
    }
    {
        std::vector<char> block(256*1024,1);uint64_t t=nowMicros();
        if(FILE *f=fopen("hardware-test.tmp","wb")){
            fwrite(block.data(),1,block.size(),f);fclose(f);remove("hardware-test.tmp");
            double speed=block.size()/1024./((nowMicros()-t)/1e6);result("memory_stick_kb_s","Writing the memory stick",fmt("%.0f KB/s",speed),speed);
        }
    }
    result("free_kb","Memory left",fmt("%.0f KB",sceKernelTotalFreeMemSize()/1024.),sceKernelTotalFreeMemSize()/1024.);
}

// The player's own path: decoder thread, buffer, output thread, and a screen
// that changes at every frame.
struct Playing { std::vector<uint8_t> data; std::shared_ptr<PspAudio> audio; volatile bool stop=false,done=false; volatile SceUID id=0; };
void *play(void *arg){
    auto &p=*static_cast<Playing*>(arg);setTaskPriority(TaskPriority::Decode);p.id=sceKernelGetThreadId();
    alignas(16) static uint8_t pcm[4096];
    while(!p.stop){
        Source s{&p.data,0};OggVorbis_File vf{};if(ov_open_callbacks(&s,&vf,nullptr,0,FromMemory)<0)break;
        int section=0;long n;while(!p.stop&&(n=ov_read(&vf,reinterpret_cast<char*>(pcm),sizeof(pcm),&section))!=0)if(n>0)p.audio->feedPCMFrames(pcm,size_t(n));
        ov_clear(&vf);
    }
    p.done=true;return nullptr;
}
void listening(bool ask){
    static std::shared_ptr<PspAudio> audio;if(!audio)audio=std::make_shared<PspAudio>();
    static Playing p;p.data=read("assets/test/320.ogg");if(p.data.empty())return;
    p.audio=audio;p.stop=p.done=false;p.id=0;audio->flush();audio->setPaused(false);
    uint32_t gaps=audio->underruns,refills=audio->rebufferings,before=audio->blocks;
    doing="Playing at 320 kbit/s. Listen for crackling.";
    if(!start_pthread(play,&p,128*1024))return;
    uint64_t start=nowMicros(),last=start;uint32_t worst=0,late=0,frames=0,cpu=0,ge=0;uint32_t lowest=~0u;
    constexpr unsigned Length=20;
    while(nowMicros()-start<Length*1000000ull){
        angle+=.08f;frame();scePowerTick(PSP_POWER_TICK_ALL);
        auto d=Draw::profile();cpu+=d.cpuUs;ge+=d.geUs;
        uint64_t t=nowMicros();uint32_t took=uint32_t(t-last);last=t;
        if(++frames>30){worst=std::max(worst,took);if(took>17500)late++;if(audio->bytes>Length*20000u)lowest=std::min(lowest,uint32_t(audio->buffered()));}
    }
    double busy=threadClocks(p.id)/double(Length*10000);
    p.stop=true;audio->flush();
    for(int i=0;i<200&&!p.done;i++)sceKernelDelayThread(10000);
    gaps=audio->underruns-gaps;refills=audio->rebufferings-refills;before=audio->blocks-before;
    audio->setPaused(true);angle=0;doing.clear();
    result("play_decoder_percent","Decoder while playing",fmt("%.1f %% of the CPU",busy),busy,busy<50?1:-1);
    result("play_gaps","Gaps in the sound",fmt("%.0f",gaps),gaps,gaps?-1:1);
    result("play_blocks","  blocks played",fmt("%.0f",before),before);
    result("play_lowest_buffer_ms","  smallest reserve",fmt("%.1f s",lowest/176400.),lowest/176.4);
    result("frame_cpu_ms","Building a frame",fmt("%.2f ms",cpu/1000./frames),cpu/1000./frames);
    result("frame_ge_ms","Drawing a frame",fmt("%.2f ms",ge/1000./frames),ge/1000./frames);
    result("frames_late","Late frames",fmt("%.0f",late)+" of "+std::to_string(frames),late,late*100<frames?1:-1);
    result("frame_worst_ms","  longest frame",fmt("%.1f ms",worst/1000.),worst/1000.);
    if(!ask)return;
    unsigned buttons=~0u;doing="Was the sound clean?  Cross: yes   Square: it crackled";
    for(;;){
        SceCtrlData pad{};sceCtrlPeekBufferPositive(&pad,1);unsigned pressed=pad.Buttons&~buttons;buttons=pad.Buttons;
        if(pressed&(PSP_CTRL_CROSS|PSP_CTRL_SQUARE)){
            bool clean=pressed&PSP_CTRL_CROSS;doing.clear();result("heard_clean","Sound, by ear",clean?"clean":"crackled",clean,clean?1:-1);break;
        }
        frame();
    }
}
}

void HardwareTest::feed(std::shared_ptr<PspAudio> audio){
    static Playing p;p.data=read("assets/test/320.ogg");p.audio=std::move(audio);start_pthread(play,&p,128*1024);
}
void HardwareTest::run(bool ask){
    lines.clear();json.clear();angle=0;
    result("battery_percent","Battery",fmt("%.0f %%",scePowerGetBatteryLifePercent()),scePowerGetBatteryLifePercent());
    result("clock_mhz","Clock",fmt("%.0f MHz",scePowerGetCpuClockFrequencyInt()),scePowerGetCpuClockFrequencyInt());
    decoding();other();listening(ask);
    FILE *f=fopen("hardware-test.json","wb");bool saved=f&&fprintf(f,"{%s\n}\n",json.c_str())>0;if(f)saved=fclose(f)==0&&saved;
    logFlush();if(!ask){doing.clear();return;}
    doing=saved?"Saved in PSP/GAME/spotiPSP/hardware-test.json.  Circle: continue":"Could not write the results. Circle: continue";
    unsigned buttons=~0u;
    for(;;){
        SceCtrlData pad{};sceCtrlPeekBufferPositive(&pad,1);unsigned pressed=pad.Buttons&~buttons;buttons=pad.Buttons;
        if(pressed&PSP_CTRL_CIRCLE)break;
        frame();
    }
    doing.clear();
}
