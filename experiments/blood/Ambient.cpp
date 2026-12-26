// Ambient::wash in Blood. One thread at a time: the retarget turns thread-locals into globals.
#include "Ambient.h"
#include "Utils.h"
extern "C" void ambient_wash_psp(const uint8_t *rgba,uint32_t bytes,uint32_t w,uint32_t h,uint32_t *out,uint32_t pixels);
void Ambient::wash(const uint8_t *rgba,int w,int h,uint32_t *out){
    uint64_t t=nowMicros();ambient_wash_psp(rgba,w*h*4,w,h,out,Width*Height);
    unsigned us=unsigned(nowMicros()-t);uint32_t sum=2166136261u;for(int i=0;i<Width*Height;i++)sum=(sum^out[i])*16777619u;
    logLine("wash blood %dx%d %u us sum=%08x",w,h,us,sum);
}
