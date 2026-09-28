#include "Utils.h"
#include <ivorbisfile.h>
#include <cstdio>
#include <cstdint>
void benchmark(){
    FILE *report=fopen("benchmark.json","wb");if(!report)return;fputs("[",report);
    for(int rate:{96,160}){
        char path[64];snprintf(path,sizeof(path),"bench-%d.ogg",rate);FILE *f=fopen(path,"rb");
        if(!f){logLine("benchmark missing %s",path);continue;}
        OggVorbis_File vf{};int rc=ov_open(f,&vf,nullptr,0);if(rc<0){fclose(f);logLine("benchmark open failed=%d",rc);continue;}
        auto info=ov_info(&vf,-1);int channels=info->channels,hz=info->rate;uint64_t bytes=0,begin=nowMicros();int holes=0,section=0;char pcm[8192];long n=0;
        uint32_t hash=2166136261u;
        while((n=ov_read(&vf,pcm,sizeof(pcm),&section))!=0){if(n<0){if(n==OV_HOLE){holes++;continue;}break;}bytes+=n;for(long i=0;i<n;i++)hash=(hash^static_cast<unsigned char>(pcm[i]))*16777619u;}
        uint64_t elapsed=nowMicros()-begin;ov_clear(&vf);
        double seconds=double(bytes)/(channels*hz*2);
        logLine("benchmark rate=%d pcm=%llu duration=%.3f decode_ms=%llu holes=%d result=%ld checksum=%08x",rate,(unsigned long long)bytes,seconds,(unsigned long long)(elapsed/1000),holes,n,hash);
        fprintf(report,"%s{\"rate\":%d,\"pcm_bytes\":%llu,\"audio_seconds\":%.3f,\"decode_ms\":%llu,\"holes\":%d,\"result\":%ld,\"checksum\":%u}",rate==96?"":",",rate,(unsigned long long)bytes,seconds,(unsigned long long)(elapsed/1000),holes,n,hash);
    }
    fputs("]",report);fclose(report);
}
