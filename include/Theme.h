#pragma once
#include <algorithm>
#include <cstdint>
// Spotify's colours, read from its web player. 0xAABBGGRR.
namespace Theme {
constexpr uint32_t rgb(uint32_t hex,uint32_t alpha=255){return alpha<<24|(hex&255)<<16|(hex&0xff00)|hex>>16;}
// The same day and night: what lies on a cover, on its colour or on green.
constexpr uint32_t White=rgb(0xffffff),Soft=rgb(0xffffff,178),Black=rgb(0x000000),Green=rgb(0x1ed760),Groove=rgb(0xffffff,76);
struct Mode { uint32_t ink,quiet,grey,faint,off,leaf,red,ground,base,high,empty,held,tile,veil; };
constexpr Mode Night={rgb(0xffffff),rgb(0xffffff,178),rgb(0xb3b3b3),rgb(0x7c7c7c),rgb(0x4d4d4d),rgb(0x1ed760),rgb(0xf3727f),
    rgb(0x000000),rgb(0x121212),rgb(0x2a2a2a),rgb(0x333333),rgb(0xffffff,34),rgb(0xffffff,23),rgb(0x000000,150)};
constexpr Mode Day={rgb(0x121212),rgb(0x121212,190),rgb(0x5e5e5e),rgb(0x878787),rgb(0xc4c4c4),rgb(0x117a37),rgb(0xc4182b),
    rgb(0xe4e4e4),rgb(0xffffff),rgb(0xe9e9e9),rgb(0xd9d9d9),rgb(0x000000,24),rgb(0xffffff,120),rgb(0x000000,70)};
inline Mode colors=Night;
inline bool day=false;
inline void setDay(bool on){day=on;colors=on?Day:Night;}
inline const uint32_t &Ink=colors.ink,&Quiet=colors.quiet,&Grey=colors.grey,&Faint=colors.faint,&Off=colors.off,&Leaf=colors.leaf,&Red=colors.red,
    &Ground=colors.ground,&Base=colors.base,&High=colors.high,&Empty=colors.empty,&Held=colors.held;
inline uint32_t mix(uint32_t a,uint32_t b,float t){
    int k=int(std::clamp(t,0.f,1.f)*256);uint32_t out=0xff000000;
    for(int i=0;i<24;i+=8)out|=uint32_t((int(a>>i&255)*(256-k)+int(b>>i&255)*k)>>8)<<i;
    return out;
}
inline uint32_t alpha(uint32_t color,float a){return (color&0xffffff)|uint32_t((color>>24)*std::clamp(a,0.f,1.f))<<24;}
}
