#pragma once
#include <cstdint>
#include <string>
namespace Draw {
struct Texture { void *pixels=nullptr; int w=0,h=0,stride=0,height=0; };
void init();
void begin();
void end();
void rect(float x,float y,float w,float h,uint32_t color);
void text(float x,float y,const std::string &value,uint32_t color=0xffffffff,float maxWidth=460);
Texture *image(const unsigned char *data,int size,int maxSide=128);
void image(Texture *tex,float x,float y,float w,float h);
void free(Texture *tex);
bool capture(const char *path);
#ifdef SPOTIPSP_DEVKIT
struct Profile { unsigned calls=0; uint64_t cpuUs=0; };
Profile profile();
#endif
}
