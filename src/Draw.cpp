#include "Draw.h"
#include "SystemFont.h"
#include "Utils.h"
#include <pspgu.h>
#include <pspge.h>
#include <pspdisplay.h>
#include <pspkernel.h>
#include <malloc.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace Draw {
namespace {
struct Sprite { int16_t u,v; uint32_t color; int16_t x,y,z,pad; };          // two per rectangle
struct Corner { float u,v; uint32_t color; float x,y,z; };                  // four per gradient
struct Batch { const Texture *texture; uint16_t first,count; int16_t top,bottom,shaded,opaque; };
constexpr int MaxSprites=4096,MaxCorners=64,MaxBatches=160;
constexpr unsigned FrameBytes=512*272*4;

alignas(64) unsigned list[8*1024];
alignas(64) Sprite sprites[MaxSprites];
alignas(64) Corner corners[MaxCorners];
alignas(16) uint32_t ramp[16];
Batch batches[MaxBatches];
int spriteCount=0,cornerCount=0,batchCount=0,clipTop=0,clipBottom=272;
uint32_t shown=0,version=0;
int layerAlpha=256,layerY=0;
unsigned vramUsed=2*FrameBytes;
Profile stats;
uint64_t started=0;

struct Glyph { uint16_t code,u,v,advance; int8_t dx,dy; uint8_t w,h; };
struct Kern { uint16_t left,right; int16_t k,pad; };
struct Header { char magic[4]; uint16_t width,height,glyphs,kerns; uint8_t px,cap,xheight,descent; };
struct Face {
    Texture texture;
    uint8_t *data=nullptr;const Glyph *glyphs=nullptr;const Kern *kerns=nullptr;
    int glyphCount=0,kernCount=0,px=0;
    uint16_t latin[0x180]={};                // index + 1
} faces[int(Font::Count)];
Texture icons;

uint8_t *load(const char *path,long *size){
    FILE *f=fopen(path,"rb");if(!f){logLine("missing %s",path);return nullptr;}
    fseek(f,0,SEEK_END);*size=ftell(f);rewind(f);
    auto data=static_cast<uint8_t*>(memalign(16,*size));
    if(data&&fread(data,1,*size,f)!=size_t(*size)){::free(data);data=nullptr;}
    fclose(f);return data;
}
const void *place(const void *pixels,unsigned bytes){
    void *p=memory(bytes);if(!p)return nullptr;
    memcpy(p,pixels,bytes);return p;
}
void loadFace(Face &f,const char *path){
    long size=0;f.data=load(path,&size);if(!f.data)return;
    auto h=reinterpret_cast<const Header*>(f.data);
    f.glyphs=reinterpret_cast<const Glyph*>(h+1);f.glyphCount=h->glyphs;
    f.kerns=reinterpret_cast<const Kern*>(f.glyphs+h->glyphs);f.kernCount=h->kerns;f.px=h->px;
    for(int i=0;i<f.glyphCount;i++)if(f.glyphs[i].code<0x180)f.latin[f.glyphs[i].code]=i+1;
    // Rows below the last glyph are not in the file.
    unsigned head=(sizeof(Header)+h->glyphs*sizeof(Glyph)+h->kerns*sizeof(Kern)+15)&~15u,texels=unsigned(size)-head;
    f.texture={place(f.data+size-texels,texels),int16_t(h->width),int16_t(h->height),int16_t(h->width),GU_PSM_T4,false,false,nullptr};
}
const Glyph *find(const Face &f,unsigned code){
    if(code<0x180)return f.latin[code]?&f.glyphs[f.latin[code]-1]:nullptr;
    auto g=std::lower_bound(f.glyphs,f.glyphs+f.glyphCount,code,[](const Glyph &a,unsigned c){return a.code<c;});
    return g<f.glyphs+f.glyphCount&&g->code==code?g:nullptr;
}
int kern(const Face &f,unsigned a,unsigned b){
    int lo=0,hi=f.kernCount-1;uint32_t want=a<<16|b;
    while(lo<=hi){
        int mid=(lo+hi)>>1;uint32_t at=uint32_t(f.kerns[mid].left)<<16|f.kerns[mid].right;
        if(at==want)return f.kerns[mid].k;
        if(at<want)lo=mid+1;else hi=mid-1;
    }
    return 0;
}
unsigned next(const unsigned char *&p){
    unsigned c=*p++;
    if(c<0x80)return c;
    int more=c>=0xf0?3:c>=0xe0?2:c>=0xc0?1:0;c&=0x3f>>more;
    while(more--&&(*p&0xc0)==0x80)c=c<<6|(*p++&0x3f);
    return c;
}
// One glyph, from the interface's font or the console's own.
struct Shape { const Texture *texture; int u,v,uw,vh; int dx,dy,w,h; int advance; };
bool shape(const Face &f,unsigned code,Shape &s){
    if(auto g=find(f,code)){s={&f.texture,g->u,g->v,g->w,g->h,g->dx,g->dy,g->w,g->h,g->advance};return true;}
    SystemFont::Glyph g;
    if(!SystemFont::glyph(code,g)){
        auto q=find(f,'?');if(!q)return false;
        s={&f.texture,q->u,q->v,q->w,q->h,q->dx,q->dy,q->w,q->h,q->advance};return true;
    }
    // The console's faces are drawn at one size; an em of theirs fills an em of ours.
    int k=f.px*256/SystemFont::Size;
    s={&SystemFont::texture(),g.u,g.v,g.w,g.h,(g.dx*k)>>8,(g.dy*k-128)>>8,(g.w*k+128)>>8,(g.h*k+128)>>8,g.advance*k>>8};
    return true;
}
template<class Emit> int walk(const Face &f,const std::string &value,Emit emit){
    auto p=reinterpret_cast<const unsigned char*>(value.c_str());
    int pen=0;unsigned before=0;Shape s;
    while(*p){
        unsigned c=next(p);
        if(c<32||(c>=0x200b&&c<=0x200f)||c==0xfe0f||c==0xfeff)continue;     // marks without a shape
        if(!shape(f,c,s))continue;
        if(before>32&&c>32&&before<0x2100&&c<0x2100)pen+=kern(f,before,c);
        emit(s,(pen+32)>>6);
        pen+=s.advance;before=c;
    }
    return (pen+63)>>6;
}

uint32_t faded(uint32_t color,int of256){return (color&0xffffff)|((color>>24)*unsigned(std::clamp(of256,0,256))>>8)<<24;}
Batch *batch(const Texture *t,bool shaded,bool opaque){
    if(batchCount){
        auto &b=batches[batchCount-1];
        if(b.texture==t&&b.shaded==shaded&&b.opaque==opaque&&b.top==clipTop&&b.bottom==clipBottom)return &b;
    }
    if(batchCount==MaxBatches)return nullptr;
    auto &b=batches[batchCount++];
    b={t,uint16_t(shaded?cornerCount:spriteCount),0,int16_t(clipTop),int16_t(clipBottom),shaded,opaque};
    return &b;
}
void put(const Texture *t,int x,int y,int w,int h,int u,int v,int uw,int vh,uint32_t color,bool opaque=false){
    y+=layerY;
    if(!t->pixels||w<=0||h<=0||y>=clipBottom||y+h<=clipTop||spriteCount+2>MaxSprites)return;
    color=faded(color,layerAlpha);if(!(color>>24))return;
    auto b=batch(t,false,opaque);if(!b)return;
    auto s=sprites+spriteCount;spriteCount+=2;b->count+=2;
    s[0]={int16_t(u),int16_t(v),color,int16_t(x),int16_t(y),0,0};
    s[1]={int16_t(u+uw),int16_t(v+vh),color,int16_t(x+w),int16_t(y+h),0,0};
}
uint32_t mix(uint32_t hash,const void *data,size_t bytes){
    auto p=static_cast<const uint32_t*>(data);
    for(size_t n=bytes/4;n;n--)hash=(hash^*p++)*16777619u;
    return hash;
}
void bind(const Texture &t){
    sceGuTexMode(t.format,0,0,t.plain?0:1);
    if(t.format==GU_PSM_T4){sceGuClutMode(GU_PSM_8888,0,0xff,0);sceGuClutLoad(2,ramp);}
    if(t.format==GU_PSM_T8){sceGuClutMode(GU_PSM_8888,0,0xff,0);sceGuClutLoad(32,t.palette);}
    sceGuTexImage(0,t.width,t.height,t.stride,t.pixels);
    int filter=t.smooth?GU_LINEAR:GU_NEAREST;sceGuTexFilter(filter,filter);
}
void submit(){
    SystemFont::commit();
    sceKernelDcacheWritebackRange(sprites,spriteCount*sizeof(Sprite));
    sceKernelDcacheWritebackRange(corners,cornerCount*sizeof(Corner));
    sceGuStart(GU_DIRECT,list);
    const Texture *bound=nullptr;int top=0,bottom=272;bool opaque=false;
    for(int i=0;i<batchCount;i++){
        auto &b=batches[i];
        if(b.texture!=bound){bind(*b.texture);bound=b.texture;}
        if(b.top!=top||b.bottom!=bottom){top=b.top;bottom=b.bottom;sceGuScissor(0,top,480,bottom);}
        if(b.opaque!=opaque){opaque=b.opaque;if(opaque)sceGuDisable(GU_BLEND);else sceGuEnable(GU_BLEND);}
        if(b.shaded)for(int k=0;k<b.count;k+=4)sceGuDrawArray(GU_TRIANGLE_STRIP,GU_TEXTURE_32BITF|GU_COLOR_8888|GU_VERTEX_32BITF|GU_TRANSFORM_2D,4,nullptr,corners+b.first+k);
        else sceGuDrawArray(GU_SPRITES,GU_TEXTURE_16BIT|GU_COLOR_8888|GU_VERTEX_16BIT|GU_TRANSFORM_2D,b.count,nullptr,sprites+b.first);
    }
    if(top!=0||bottom!=272)sceGuScissor(0,0,480,272);
    if(opaque)sceGuEnable(GU_BLEND);
    sceGuFinish();
}
}

void *memory(unsigned bytes){
    bytes=(bytes+63)&~63u;
    if(vramUsed+bytes>sceGeEdramGetSize()){
        void *p=memalign(64,bytes);logLine("%u bytes of textures in main memory",bytes);if(!p)return nullptr;
        sceKernelDcacheWritebackInvalidateRange(p,bytes);return reinterpret_cast<void*>(0x40000000u|uintptr_t(p));
    }
    // The uncached view: the GE must see what the CPU writes.
    void *p=reinterpret_cast<void*>(0x40000000u|(uintptr_t(sceGeEdramGetAddr())+vramUsed));
    vramUsed+=bytes;return p;
}
void swizzle(void *out,const void *in,int stride,int height){
    auto o=static_cast<uint32_t*>(out);
    for(int y=0;y<height;y+=8)for(int x=0;x<stride;x+=16)for(int k=0;k<8;k++){
        auto s=reinterpret_cast<const uint32_t*>(static_cast<const uint8_t*>(in)+(y+k)*stride+x);
        *o++=s[0];*o++=s[1];*o++=s[2];*o++=s[3];
    }
}
void init(){
    sceGuInit();sceGuStart(GU_DIRECT,list);
    sceGuDrawBuffer(GU_PSM_8888,nullptr,512);sceGuDispBuffer(480,272,reinterpret_cast<void*>(FrameBytes),512);
    sceGuOffset(2048-240,2048-136);sceGuViewport(2048,2048,480,272);
    sceGuScissor(0,0,480,272);sceGuEnable(GU_SCISSOR_TEST);sceGuDisable(GU_DEPTH_TEST);
    sceGuEnable(GU_BLEND);sceGuBlendFunc(GU_ADD,GU_SRC_ALPHA,GU_ONE_MINUS_SRC_ALPHA,0,0);
    sceGuEnable(GU_TEXTURE_2D);sceGuTexFunc(GU_TFX_MODULATE,GU_TCC_RGBA);sceGuTexWrap(GU_CLAMP,GU_CLAMP);
    sceGuShadeModel(GU_SMOOTH);sceGuClearColor(0xff000000);sceGuClear(GU_COLOR_BUFFER_BIT);
    sceGuFinish();sceGuSync(0,0);sceDisplayWaitVblankStart();sceGuSwapBuffers();sceGuDisplay(GU_TRUE);

    for(int i=0;i<16;i++)ramp[i]=uint32_t(i*17)<<24|0xffffff;
    const char *names[]={"title","head","strong","body","small"};
    char path[40];long size=0;
    for(int i=0;i<int(Font::Count);i++){snprintf(path,sizeof(path),"assets/ui/%s.fnt",names[i]);loadFace(faces[i],path);}
    if(auto data=load("assets/ui/icons.t4",&size)){icons={place(data,size),256,SheetHeight,256,GU_PSM_T4,false,false,nullptr};::free(data);}
    sceKernelDcacheWritebackAll();
}
void begin(){started=sceKernelGetSystemTimeWide();spriteCount=cornerCount=batchCount=0;clipTop=0;clipBottom=272;layer(1);SystemFont::frame();}
static bool finish(bool force){
    uint32_t hash=mix(2166136261u^version,sprites,spriteCount*sizeof(Sprite));
    hash=mix(hash,corners,cornerCount*sizeof(Corner));hash=mix(hash,batches,batchCount*sizeof(Batch));
    bool draw=force||hash!=shown;shown=hash;
    if(draw)submit();
    stats.cpuUs=uint32_t(sceKernelGetSystemTimeWide()-started);stats.built++;
    if(draw){
        uint64_t t=sceKernelGetSystemTimeWide();sceGuSync(0,0);stats.geUs=uint32_t(sceKernelGetSystemTimeWide()-t);
        stats.drawn++;stats.batches=batchCount;stats.sprites=spriteCount/2;
    }
    return draw;
}
void swap(){sceDisplayWaitVblankStart();sceGuSwapBuffers();}
bool end(){
    bool draw=finish(false);
    if(draw)swap();else sceDisplayWaitVblankStart();
    return draw;
}
void under(){finish(true);shown=0;}
void layer(float alpha,int dy){layerAlpha=int(alpha*256);layerY=dy;}
#ifdef SPOTIPSP_DEVKIT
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
#endif
void changed(){version+=0x9e3779b9u;}
Profile profile(){return stats;}

void clip(int top,int bottom){clipTop=std::max(0,top);clipBottom=std::min(272,bottom);}
void rect(int x,int y,int w,int h,uint32_t color){put(&icons,x,y,w,h,WhiteU,WhiteV,4,4,color);}
void round(int x,int y,int w,int h,int r,uint32_t color){
    r=std::min(r,std::min(w,h)/2);const DiscCell *d=nullptr;
    for(auto &c:discCells)if(c.radius<=r)d=&c;
    if(!d){rect(x,y,w,h,color);return;}
    r=d->radius;int u=d->cell.u,v=d->cell.v;
    if(w==2*r&&h==2*r){put(&icons,x,y,w,h,u,v,w,h,color);return;}
    put(&icons,x,y,r,r,u,v,r,r,color);put(&icons,x+w-r,y,r,r,u+r,v,r,r,color);
    put(&icons,x,y+h-r,r,r,u,v+r,r,r,color);put(&icons,x+w-r,y+h-r,r,r,u+r,v+r,r,r,color);
    rect(x+r,y,w-2*r,h,color);rect(x,y+r,r,h-2*r,color);rect(x+w-r,y+r,r,h-2*r,color);
}
void gradient(int x,int y,int w,int h,uint32_t top,uint32_t bottom){
    y+=layerY;top=faded(top,layerAlpha);bottom=faded(bottom,layerAlpha);
    if(!icons.pixels||cornerCount+4>MaxCorners||y>=clipBottom||y+h<=clipTop)return;
    auto b=batch(&icons,true,false);if(!b)return;
    auto k=corners+cornerCount;cornerCount+=4;b->count+=4;
    constexpr float u=WhiteU+2,v=WhiteV+2;
    k[0]={u,v,top,float(x),float(y),0};k[1]={u,v,top,float(x+w),float(y),0};
    k[2]={u,v,bottom,float(x),float(y+h),0};k[3]={u,v,bottom,float(x+w),float(y+h),0};
}
void icon(Icon i,int cx,int cy,uint32_t color){auto &c=iconCells[i];put(&icons,cx-c.w/2,cy-c.h/2,c.w,c.h,c.u,c.v,c.w,c.h,color);}
void image(const Texture &t,int x,int y,int w,int h,int u,int v,int uw,int vh,uint32_t color,bool opaque){put(&t,x,y,w,h,u,v,uw,vh,color,opaque);}

int width(Font font,const std::string &value){return walk(faces[int(font)],value,[](const Shape&,int){});}
int lineHeight(Font font){static const int h[]={31,22,18,18,16};return h[int(font)];}
int text(Font font,int x,int baseline,const std::string &value,uint32_t color,int room,int scroll){
    auto &f=faces[int(font)];int full=width(font,value);
    constexpr int Fade=16;
    bool cut=full-scroll>room;
    auto dot=find(f,'.');
    int dots=cut&&!scroll&&dot?(3*dot->advance+63)>>6:0,end=0;
    walk(f,value,[&](const Shape &s,int pen){
        int gx=pen+s.dx-scroll,alpha=256;
        if(gx+s.w<=0||gx>=room)return;
        if(dots){
            // Nothing after the first glyph that leaves no room for the dots.
            if(end<0||gx+s.w>room-dots){if(end>=0)end=-end-1;return;}
            if(s.w)end=gx+s.w+1;
        }else{
            if(cut&&gx+s.w>room-Fade)alpha=(room-gx-s.w/2)*256/Fade;
            if(scroll&&gx<Fade)alpha=std::min(alpha,(gx+s.w/2)*256/Fade);
        }
        if(alpha>0)put(s.texture,x+gx,baseline+s.dy,s.w,s.h,s.u,s.v,s.uw,s.vh,faded(color,alpha));
    });
    if(dots)for(int i=0,at=end<0?-end-1:end;i<3;i++)put(&f.texture,x+at+((i*dot->advance+32)>>6)+dot->dx,baseline+dot->dy,dot->w,dot->h,dot->u,dot->v,dot->w,dot->h,color);
    return full;
}
int textCenter(Font font,int cx,int baseline,const std::string &value,uint32_t color,int room){
    int w=std::min(room,width(font,value));text(font,cx-w/2,baseline,value,color,room);return w;
}
int textRight(Font font,int right,int baseline,const std::string &value,uint32_t color){
    int w=width(font,value);text(font,right-w,baseline,value,color);return w;
}
void time(Font font,int x,int baseline,int ms,uint32_t color,bool right){
    auto &f=faces[int(font)];auto digit=find(f,'6'),colon=find(f,':');if(!digit||!colon)return;
    char s[16];snprintf(s,sizeof(s),"%d:%02d",ms/60000,ms/1000%60);
    auto step=[&](char c){return c==':'?colon->advance:digit->advance;};
    int pen=0;if(right){for(char *p=s;*p;p++)pen-=step(*p);}
    for(char *p=s;*p;p++){
        auto g=find(f,*p);int slack=(step(*p)-g->advance)/2;
        put(&f.texture,x+((pen+slack+32)>>6)+g->dx,baseline+g->dy,g->w,g->h,g->u,g->v,g->w,g->h,color);
        pen+=step(*p);
    }
}
int wrap(Font font,const std::string &value,int w,std::string *out,int lines){
    int n=0;size_t start=0;
    while(n<lines&&start<value.size()){
        size_t end=value.size();
        if(n+1<lines&&width(font,value.substr(start))>w){
            // The last space that fits. A word longer than the line is left whole.
            size_t at=value.find(' ',start),fits=std::string::npos;
            while(at!=std::string::npos&&width(font,value.substr(start,at-start))<=w){fits=at;at=value.find(' ',at+1);}
            end=fits!=std::string::npos?fits:at!=std::string::npos?at:value.size();
        }
        out[n++]=value.substr(start,end-start);start=end+1;
    }
    return n;
}
int paragraph(Font font,int x,int baseline,int w,const std::string &value,uint32_t color,int lines){
    std::string line[8];int n=wrap(font,value,w,line,std::min(lines,8));
    for(int i=0;i<n;i++,baseline+=lineHeight(font))text(font,x,baseline,line[i],color,w);
    return baseline;
}
}
