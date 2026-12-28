#include "Tint.h"
#include <algorithm>

uint32_t Tint::of(const uint32_t *pixels,int count){
    // Twelve hues. Vivid pixels weigh more: a small red sun beats a grey sky.
    constexpr int Hues=12;
    uint64_t weight[Hues]={},sum[Hues][3]={},all=0;
    for(int i=0;i<count;i++){
        int r=pixels[i]&255,g=pixels[i]>>8&255,b=pixels[i]>>16&255;
        int top=std::max({r,g,b}),low=std::min({r,g,b}),chroma=top-low;
        if(chroma<24)continue;
        int hue=top==r?(g-b)*256/chroma:top==g?512+(b-r)*256/chroma:1024+(r-g)*256/chroma;
        int k=((hue+1536+64)%1536)*Hues/1536;unsigned w=unsigned(chroma*chroma)/16;
        weight[k]+=w;all+=w;sum[k][0]+=uint64_t(r)*w;sum[k][1]+=uint64_t(g)*w;sum[k][2]+=uint64_t(b)*w;
    }
    if(all<uint64_t(count)*24)return Plain;
    int best=int(std::max_element(weight,weight+Hues)-weight);
    int c[3];for(int k=0;k<3;k++)c[k]=int(sum[best][k]/weight[best]);
    // One brightness for all: white text reads at 5:1 or better.
    int luma=std::max(1,(c[0]*77+c[1]*150+c[2]*29)>>8),top=std::max({c[0],c[1],c[2],1});
    int scale=std::min(92*256/luma,216*256/top);
    uint32_t out=0xff000000;for(int k=0;k<3;k++)out|=uint32_t(std::min(255,c[k]*scale>>8))<<(k*8);
    return out;
}
