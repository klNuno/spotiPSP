#pragma once
#include <algorithm>
#include <cstdint>
// Spotify's colours, read from its web player. 0xAABBGGRR.
namespace Theme {
constexpr uint32_t rgb(uint32_t hex,uint32_t alpha=255){return alpha<<24|(hex&255)<<16|(hex&0xff00)|hex>>16;}
constexpr uint32_t White=rgb(0xffffff),Soft=rgb(0xffffff,178),Grey=rgb(0xb3b3b3),Faint=rgb(0x7c7c7c),Off=rgb(0x4d4d4d),
    Green=rgb(0x1ed760),Red=rgb(0xf3727f),Black=rgb(0x000000),Base=rgb(0x121212),Raised=rgb(0x1f1f1f),High=rgb(0x2a2a2a),
    Empty=rgb(0x333333),Held=rgb(0xffffff,34),Groove=rgb(0xffffff,76);
inline uint32_t mix(uint32_t a,uint32_t b,float t){
    int k=int(std::clamp(t,0.f,1.f)*256);uint32_t out=0xff000000;
    for(int i=0;i<24;i+=8)out|=uint32_t((int(a>>i&255)*(256-k)+int(b>>i&255)*k)>>8)<<i;
    return out;
}
inline uint32_t alpha(uint32_t color,float a){return (color&0xffffff)|uint32_t((color>>24)*std::clamp(a,0.f,1.f))<<24;}
}
