#pragma once
#include "Sheet.h"
#include <cstdint>
#include <string>
// The renderer: one frame is a list of sprites handed to the GE in a few
// batches. A frame equal to the one on screen is not drawn again.
// Colours are 0xAABBGGRR. Coordinates are pixels, the origin at the top left.
namespace Draw {
struct Texture {
    const void *pixels=nullptr;
    int16_t width=0,height=0,stride=0;       // powers of two, stride in texels
    uint8_t format=0;                        // GU_PSM_*, swizzled unless 8888 `plain`
    bool smooth=false,plain=false;
    const uint32_t *palette=nullptr;         // 256 colours for T8, null for the T4 coverage ramp
};
enum class Font { Title, Head, Strong, Body, Small, Count };

void init();
void begin();
// Shows the frame at the next vertical blank. Returns false when nothing had changed.
bool end();
// The same for a system dialog: the frame is drawn, then the caller adds the
// dialog and calls swap().
void under();
void swap();

void clip(int top,int bottom);               // rows drawn from here on
void layer(float alpha,int dy=0);            // applies to all that follows, until the next frame
void rect(int x,int y,int w,int h,uint32_t color);
void round(int x,int y,int w,int h,int radius,uint32_t color);   // the nearest radius of `discCells`
inline void circle(int cx,int cy,int radius,uint32_t color){round(cx-radius,cy-radius,2*radius,2*radius,radius,color);}
void gradient(int x,int y,int w,int h,uint32_t top,uint32_t bottom);
void icon(Icon,int cx,int cy,uint32_t color);    // centred on a point
void logo(int cx,int cy);                    // 128 by 72
void mark(int cx,int cy);                    // the same on a tile, 35 by 26
void circleConfirms(bool);                   // the icons of Cross and Circle change places
// A part of a texture, stretched. Opaque ones skip blending.
void image(const Texture&,int x,int y,int w,int h,int u,int v,int uw,int vh,uint32_t color=0xffffffff,bool opaque=false);

int width(Font,const char*);
int width(Font,const std::string&);
int lineHeight(Font);
// Draws from x on a baseline. Text wider than `room` ends with three dots, or
// fades at both ends once `scroll` moves it to the left. Returns its full width.
int text(Font,int x,int baseline,const char*,uint32_t color,int room=480,int scroll=0);
int text(Font,int x,int baseline,const std::string&,uint32_t color,int room=480,int scroll=0);
int textCenter(Font,int cx,int baseline,const char*,uint32_t color,int room=480);
int textCenter(Font,int cx,int baseline,const std::string&,uint32_t color,int room=480);
int textRight(Font,int right,int baseline,const char*,uint32_t color);
int textRight(Font,int right,int baseline,const std::string&,uint32_t color);
void time(Font,int x,int baseline,int ms,uint32_t color,bool right);   // digits of equal width
// Breaks text at spaces. Returns the baseline after the last line.
int paragraph(Font,int x,int baseline,int w,const char*,uint32_t color,int lines=6);
int paragraph(Font,int x,int baseline,int w,const std::string&,uint32_t color,int lines=6);
// The start of each line, at most `lines`; the last one takes the rest.
int wrap(Font,const std::string&,int w,std::string *out,int lines);

// Uncached memory for textures: next to the GE while there is room, else main
// memory, which it reads more slowly.
void *memory(unsigned bytes);
void swizzle(void *out,const void *in,int strideBytes,int height);
void changed();                              // a texture's pixels were replaced

#ifdef SPOTIPSP_DEVKIT
bool capture(const char *path);
std::string written();                       // the texts of the last frame, one per line
#endif
struct Profile { uint32_t built=0,drawn=0,batches=0,sprites=0,cpuUs=0,geUs=0; };
Profile profile();                           // of the last frame, and counts since the start
}
