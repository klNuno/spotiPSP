#include "Draw.h"
#include <pspgu.h>
#include <pspdisplay.h>
#include <pspkernel.h>
#include <malloc.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <algorithm>
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_MAX_DIMENSIONS 2048
#include "stb_image.h"
namespace Draw {
static unsigned int list[128*1024] __attribute__((aligned(16)));
static stbtt_bakedchar glyphs[224];
static Texture font;
#ifdef SPOTIPSP_DEVKIT
static Profile frameProfile;
static uint64_t frameStart;
Profile profile() { return frameProfile; }
#endif
struct Vertex {float u,v;uint32_t color;float x,y,z;};
void init() {
    sceGuInit(); sceGuStart(GU_DIRECT,list);
    sceGuDrawBuffer(GU_PSM_8888,(void*)0,512);
    sceGuDispBuffer(480,272,(void*)(512*272*4),512);
    sceGuOffset(2048-240,2048-136);sceGuViewport(2048,2048,480,272);
    sceGuScissor(0,0,480,272);sceGuEnable(GU_SCISSOR_TEST);
    sceGuDisable(GU_DEPTH_TEST);sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD,GU_SRC_ALPHA,GU_ONE_MINUS_SRC_ALPHA,0,0);
    sceGuFinish();sceGuSync(0,0);sceDisplayWaitVblankStart();sceGuDisplay(GU_TRUE);
    FILE *f=fopen("assets/PlusJakartaSans-Regular.ttf","rb");
    if(!f) return;
    fseek(f,0,SEEK_END);auto size=ftell(f);rewind(f);std::vector<unsigned char> ttf(size);
    fread(ttf.data(),1,size,f);fclose(f);
    std::vector<unsigned char> alpha(512*256);
    stbtt_BakeFontBitmap(ttf.data(),0,16,alpha.data(),512,256,32,224,glyphs);
    font={memalign(16,512*256*4),512,256,512,256};
    auto p=static_cast<uint32_t*>(font.pixels);
    for(size_t i=0;i<alpha.size();i++) p[i]=0xffffff|(uint32_t(alpha[i])<<24);
    sceKernelDcacheWritebackAll();
}
void begin() {
#ifdef SPOTIPSP_DEVKIT
    frameProfile.calls=0;frameStart=sceKernelGetSystemTimeWide();
#endif
    sceGuStart(GU_DIRECT,list);sceGuClearColor(0xff000000);sceGuClear(GU_COLOR_BUFFER_BIT);
}
void end() {
#ifdef SPOTIPSP_DEVKIT
    frameProfile.cpuUs=sceKernelGetSystemTimeWide()-frameStart;
#endif
    sceGuFinish();sceGuSync(0,0);sceDisplayWaitVblankStart();sceGuSwapBuffers();
}
static void texture(Texture *t) {
    if(t&&t->pixels) {
        sceGuEnable(GU_TEXTURE_2D);sceGuTexMode(GU_PSM_8888,0,0,0);
        sceGuTexImage(0,t->stride,t->height,t->stride,t->pixels);
        sceGuTexFunc(GU_TFX_MODULATE,GU_TCC_RGBA);sceGuTexFilter(GU_LINEAR,GU_LINEAR);
        sceGuTexWrap(GU_CLAMP,GU_CLAMP);
    } else sceGuDisable(GU_TEXTURE_2D);
}
static void quad(Texture *t,float x,float y,float w,float h,float u0,float v0,float u1,float v1,uint32_t color) {
    texture(t);
    auto v=static_cast<Vertex*>(sceGuGetMemory(2*sizeof(Vertex)));
    v[0]={u0,v0,color,x,y,0};v[1]={u1,v1,color,x+w,y+h,0};
    sceGuDrawArray(GU_SPRITES,GU_TEXTURE_32BITF|GU_COLOR_8888|GU_VERTEX_32BITF|GU_TRANSFORM_2D,2,0,v);
#ifdef SPOTIPSP_DEVKIT
    frameProfile.calls++;
#endif
}
void rect(float x,float y,float w,float h,uint32_t color) {quad(nullptr,x,y,w,h,0,0,0,0,color);}
void text(float x,float y,const std::string &s,uint32_t color,float maxWidth) {
    if(!font.pixels)return;
    unsigned char codes[256];int count=0;
    float origin=x;const unsigned char *p=(const unsigned char*)s.c_str();
    while(*p&&count<int(sizeof(codes))) {
        unsigned c=*p++;
        if(c>=0xc0 && c<0xe0 && *p) {c=((c&31)<<6)|(*p++&63);}
        else if(c>=0xe0) {while((*p&0xc0)==0x80)++p;continue;}
        if(c<32||c>255) continue;
        if(x-origin+glyphs[c-32].xadvance>maxWidth) break;
        codes[count++]=c;x+=glyphs[c-32].xadvance;
    }
    if(!count)return;
    texture(&font);x=origin;
    auto v=static_cast<Vertex*>(sceGuGetMemory(count*2*sizeof(Vertex)));
    for(int i=0;i<count;i++){
        stbtt_aligned_quad q;stbtt_GetBakedQuad(glyphs,512,256,codes[i]-32,&x,&y,&q,1);
        v[i*2]={q.s0*512,q.t0*256,color,q.x0,q.y0,0};
        v[i*2+1]={q.s1*512,q.t1*256,color,q.x1,q.y1,0};
    }
    sceGuDrawArray(GU_SPRITES,GU_TEXTURE_32BITF|GU_COLOR_8888|GU_VERTEX_32BITF|GU_TRANSFORM_2D,count*2,0,v);
#ifdef SPOTIPSP_DEVKIT
    frameProfile.calls++;
#endif
}
Texture *image(const unsigned char *data,int size,int maxSide) {
    int w,h,n;
    if(!stbi_info_from_memory(data,size,&w,&h,&n)||w>1024||h>1024) return nullptr;
    auto src=stbi_load_from_memory(data,size,&w,&h,&n,4);if(!src)return nullptr;
    int scale=1;while(w/scale>maxSide||h/scale>maxSide)scale++;
    auto t=new Texture;t->w=std::max(1,w/scale);t->h=std::max(1,h/scale);
    t->stride=1;while(t->stride<t->w)t->stride*=2;t->height=1;while(t->height<t->h)t->height*=2;
    t->pixels=memalign(16,t->stride*t->height*4);
    if(!t->pixels){delete t;stbi_image_free(src);return nullptr;}
    memset(t->pixels,0,t->stride*t->height*4);
    for(int y=0;y<t->h;y++)for(int x=0;x<t->w;x++)static_cast<uint32_t*>(t->pixels)[y*t->stride+x]=reinterpret_cast<uint32_t*>(src)[y*scale*w+x*scale];
    stbi_image_free(src);sceKernelDcacheWritebackAll();return t;
}
void image(Texture *t,float x,float y,float w,float h) {if(t)quad(t,x,y,w,h,0,0,t->w,t->h,0xffffffff);}
void free(Texture *t) {if(!t)return;sceGuSync(0,0);::free(t->pixels);delete t;}
bool capture(const char *path){
    void *buffer=nullptr;int stride=0,format=0;
    sceGuSync(0,0);sceDisplayWaitVblankStart();
    sceDisplayGetFrameBuf(&buffer,&stride,&format,PSP_DISPLAY_SETBUF_IMMEDIATE);
    if(!buffer||format!=PSP_DISPLAY_PIXEL_FORMAT_8888)return false;
    FILE *f=fopen(path,"wb");if(!f)return false;fprintf(f,"P6\n480 272\n255\n");
    auto pixels=static_cast<const uint32_t*>(buffer);unsigned char row[480*3];
    for(int y=0;y<272;y++){for(int x=0;x<480;x++){auto c=pixels[y*stride+x];row[x*3]=c;row[x*3+1]=c>>8;row[x*3+2]=c>>16;}fwrite(row,1,sizeof(row),f);}
    return fclose(f)==0;
}
}
