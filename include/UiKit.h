#pragma once
#include "Art.h"
#include "Catalog.h"
#include "Draw.h"
#include "Theme.h"
#include "Utils.h"
#include <cmath>
#include <cstdio>
#include <string>
// What the pages of the interface share: their measures, and small drawings.
namespace UiKit {
// The panel, and what is in it. The bar takes the rest of the height.
constexpr int X=48,Y=4,W=428,H=218,Pitch=36,Fixed=36,BarY=224;
constexpr int HeadHeight=92;                    // of a list
constexpr int Middle=256;                       // of the controls in the bar
constexpr const char *LikedUri="spotify:collection:tracks";

inline float ease(float t){return 1-(1-t)*(1-t)*(1-t);}
inline float toward(float from,float to,float dt,float speed){float v=from+(to-from)*std::min(1.f,dt*speed);return fabsf(to-v)<.5f?to:v;}
std::string count(size_t n,const char *what);
const std::string &pictureOf(const CatalogItem&);
const char *kindOf(const CatalogItem&);
std::string describe(const CatalogItem&);       // "Playlist, 185 songs" as Spotify writes it
// A key of the console beside what it does. Returns where it ends.
int hint(Draw::Icon key,int x,int baseline,const char *label,uint32_t color);
int hintWidth(const char *label);
void hintRight(Draw::Icon key,int right,int baseline,const char *label,uint32_t color);
int wordKey(const char *name,int x,int baseline);
// On or off, as Spotify marks shuffle and repeat: green, with a dot under it.
void mode(Draw::Icon icon,int cx,int cy,bool on,int drop,uint32_t off,uint32_t lit);
}
