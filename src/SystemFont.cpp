#include "SystemFont.h"
#include "Draw.h"
#include "Utils.h"
#include <pspgu.h>
#include <pspiofilemgr.h>
#include <pspkernel.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace SystemFont {
namespace {
constexpr int Width=512,Height=256,Cell=24,Columns=Width/Cell,Cells=Columns*(Height/Cell),PerFrame=20;
alignas(16) uint8_t texels[Width*Height/2];
Draw::Texture atlas{texels,Width,Height,Width,GU_PSM_T4,true,false,nullptr};
struct Entry { unsigned code=0,used=0; bool missing=false; Glyph glyph{}; } entries[Cells];
constexpr unsigned TableSize=512;
int16_t table[TableSize];
bool tableInit=false;
unsigned now=1;int loaded=0;bool left=false;

unsigned hashCode(unsigned code){return (code*2654435761u)>>23;}
void rebuildTable(){
    for(auto &s:table)s=-1;
    for(int i=0;i<Cells;i++){
        if(!entries[i].used)continue;
        unsigned h=hashCode(entries[i].code);
        while(table[h]>=0)h=(h+1)&(TableSize-1);
        table[h]=int16_t(i);
    }
    tableInit=true;
}

// Fields of any width, least significant bit first.
unsigned bits(const uint8_t *p,unsigned at,int n){
    uint64_t v=0;p+=at>>3;for(int i=0;i<5;i++)v|=uint64_t(p[i])<<(i*8);
    return unsigned(v>>(at&7))&((1u<<n)-1);
}

struct File {
    const char *path;
    SceUID fd=-1;bool tried=false;
    int firstGlyph=0,mapLength=0,pointers=0,mapBits=0,pointerBits=0,ranges=0;
    unsigned map=0,pointer=0,data=0;
    uint16_t range[64][2];
    int32_t advances[256][2];
    int advanceCount=0;

    bool read(unsigned at,void *out,int n){return sceIoLseek32(fd,at,PSP_SEEK_SET)==int(at)&&sceIoRead(fd,out,n)==n;}
    bool open(){
        if(tried)return fd>=0;
        tried=true;fd=sceIoOpen(path,PSP_O_RDONLY,0);
        uint8_t h[408]={};
        auto word=[&](int at){int32_t v;memcpy(&v,h+at,4);return int(v);};
        if(fd<0||sceIoRead(fd,h,sizeof(h))<392||memcmp(h+4,"PGF0",4)!=0){logLine("no system font %s (%08x)",path,unsigned(fd));close();return false;}
        bool packed=word(8)==3;
        mapLength=word(16);pointers=word(20);mapBits=word(24);pointerBits=word(28);firstGlyph=h[182]|h[183]<<8;
        unsigned at=392+(packed?16:0)+8*(h[258]+h[259]+h[260]);
        advanceCount=h[261];if(!read(at,advances,advanceCount*8)){close();return false;}
        at+=advanceCount*8;
        auto bytes=[](int n,int width){return unsigned((n*width+31)&~31)/8;};
        at+=bytes(word(364),word(368));
        if(packed){
            // The character map leaves out runs of unused codes.
            ranges=std::min(word(396)&0xffff,64);
            if(!read(at,range,ranges*4)){close();return false;}
            at+=((word(396)&0xffff)+(word(404)&0xffff))*4;
        }
        map=at;pointer=map+bytes(mapLength,mapBits);data=pointer+bytes(pointers,pointerBits);
        return true;
    }
    void close(){if(fd>=0)sceIoClose(fd);fd=-1;}
    unsigned entry(unsigned table,int index,int width){
        uint8_t b[8]={};unsigned at=unsigned(index)*width;
        return read(table+at/8,b,8)?bits(b,at&7,width):~0u;
    }
    bool find(unsigned code,unsigned &at){
        int index=-1;
        if(!ranges)index=int(code)-firstGlyph;
        else for(int i=0,before=0;i<ranges;before+=range[i++][1])
            if(code>=range[i][0]&&code<unsigned(range[i][0]+range[i][1])){index=before+int(code)-range[i][0];break;}
        if(index<0||index>=mapLength)return false;
        unsigned id=entry(map,index,mapBits);if(id>=unsigned(pointers))return false;
        unsigned p=entry(pointer,id,pointerBits);if(p==~0u)return false;
        at=data+p*4;return true;
    }
};
File latin{"flash0:/font/ltn0.pgf"},japanese{"flash0:/font/jpn0.pgf"},korean{"flash0:/font/kr0.pgf"};

void plot(int x,int y,unsigned value){
    // Swizzled: blocks of 16 bytes (32 texels) by 8 lines.
    auto &b=texels[(y/8*(Width/32)+x/32)*128+(y&7)*16+(x&31)/2];
    b=x&1?(b&0x0f)|value<<4:(b&0xf0)|value;
}
bool load(File &f,unsigned code,int cell,Glyph &g){
    unsigned at;if(!f.open()||!f.find(code,at))return false;
    // Raw 4-bit pixels of the largest cell, plus the metrics, fit in 400 bytes.
    // A run and a field may be read past them in a damaged font.
    constexpr unsigned Stored=400;uint8_t raw[Stored+16]={};
    if(sceIoLseek32(f.fd,at,PSP_SEEK_SET)!=int(at)||sceIoRead(f.fd,raw,Stored-8)<16)return false;
    int w=bits(raw,14,7),h=bits(raw,21,7),left=bits(raw,28,7),top=bits(raw,35,7),flags=bits(raw,42,6);
    if(left>=64)left-=128;
    if(top>=64)top-=128;
    unsigned p=64;
    for(int flag:{4,8,16})p+=flags&flag?8:64;            // size and bearings, given in whole pixels above
    int advance;
    if(flags&32){int i=bits(raw,p,8);advance=i<f.advanceCount?f.advances[i][0]:Size*64;p+=8;}
    else{advance=int(bits(raw,p,16));p+=64;}
    int ox=cell%Columns*Cell,oy=cell/Columns*Cell;
    for(int y=0;y<Cell;y++)for(int x=0;x<Cell;x++)plot(ox+x,oy+y,0);
    bool rows=(flags&3)==1;
    for(int i=0,n=w*h;i<n&&p+8<Stored*8;){
        unsigned head=bits(raw,p,4);p+=4;
        int count=head<8?head+1:16-head;unsigned value=0;
        if(head<8){value=bits(raw,p,4);p+=4;}
        while(count--&&i<n){
            if(head>=8){value=bits(raw,p,4);p+=4;}
            int x=rows?i%w:i/h,y=rows?i/w:i%h;i++;
            if(x<Cell-1&&y<Cell-1&&p<Stored*8)plot(ox+x,oy+y,value);
        }
    }
    g={int16_t(ox),int16_t(oy),uint8_t(std::min(w,Cell-1)),uint8_t(std::min(h,Cell-1)),int8_t(left),int8_t(-top),int16_t(advance)};
    return true;
}
}

const Draw::Texture &texture(){return atlas;}
void frame(){now++;loaded=0;left=false;}
bool waiting(){return left;}
void commit(){if(loaded)sceKernelDcacheWritebackRange(texels,sizeof(texels));}
bool glyph(unsigned code,Glyph &out){
    if(!tableInit)rebuildTable();
    unsigned h=hashCode(code);
    while(table[h]>=0){
        auto &e=entries[table[h]];
        if(e.code==code){e.used=now;out=e.glyph;return !e.missing;}
        h=(h+1)&(TableSize-1);
    }
    Entry *old=entries;
    for(auto &e:entries)if(e.used<old->used)old=&e;
    out={0,0,0,0,0,0,int16_t(code<0x1100?Size*32:Size*64)};
    if(old->used==now)return true;                       // no room left in this frame
    if(loaded>=PerFrame){left=true;return true;}
    loaded++;
    int cell=int(old-entries);
    bool evicted=old->used!=0;
    *old=Entry();old->code=code;old->used=now;
    if(evicted)rebuildTable();
    else table[h]=int16_t(cell);
    bool hangul=(code>=0xac00&&code<0xd7a4)||(code>=0x1100&&code<0x1200)||(code>=0x3130&&code<0x3190);
    File *order[3]={&japanese,&korean,&latin};
    if(hangul)std::swap(order[0],order[1]);
    else if(code<0x2000){std::swap(order[0],order[2]);std::swap(order[1],order[2]);}
    old->missing=true;
    for(auto f:order)if(load(*f,code,cell,old->glyph)){old->missing=false;break;}
    Draw::changed();out=old->glyph;return !old->missing;
}
}
