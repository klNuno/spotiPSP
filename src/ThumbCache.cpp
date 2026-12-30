#include "ThumbCache.h"
#include "Utils.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

// Layout: magic, number written so far, one key per place, then the pictures.
// When it is full the oldest place is used again.
namespace ThumbCache {
namespace {
constexpr const char *Path="thumbs.bin";
constexpr uint32_t Magic=0x32424854;            // "THB2"
constexpr int Bytes=Pixels*3,Data=8+Count*4;
struct { uint32_t magic,written,keys[Count]; } head;
FILE *file=nullptr;bool opened=false;uint64_t again=0;
// Files opened before the console slept are dead after: read or write fails,
// and the next picture opens the cache again.
void close(){fclose(file);file=nullptr;opened=false;}
bool open(){
    // A memory stick that was out, or not ready after a sleep, may be back.
    if(opened&&(file||nowMicros()<again))return file!=nullptr;
    opened=true;file=fopen(Path,"r+b");
    if(file&&(fread(&head,1,sizeof(head),file)!=sizeof(head)||head.magic!=Magic)){fclose(file);file=nullptr;}
    if(!file){
        memset(&head,0,sizeof(head));head.magic=Magic;
        file=fopen(Path,"w+b");if(!file){logLine("no thumbnail cache");again=nowMicros()+30000000;return false;}
        fwrite(&head,1,sizeof(head),file);fflush(file);
    }
    return true;
}
}
bool read(uint32_t key,uint32_t *out){
    if(!open())return false;
    int n=int(std::min(head.written,uint32_t(Count)));
    auto end=head.keys+n,at=std::find(head.keys,end,key);if(at==end)return false;
    uint8_t rgb[Bytes];
    if(fseek(file,Data+long(at-head.keys)*Bytes,SEEK_SET)!=0||fread(rgb,1,Bytes,file)!=size_t(Bytes)){close();return false;}
    for(int i=0;i<Pixels;i++)out[i]=0xff000000u|rgb[i*3]|rgb[i*3+1]<<8|uint32_t(rgb[i*3+2])<<16;
    return true;
}
void write(uint32_t key,const uint32_t *image){
    if(!open())return;
    uint8_t rgb[Bytes];for(int i=0;i<Pixels;i++)for(int c=0;c<3;c++)rgb[i*3+c]=uint8_t(image[i]>>(c*8));
    int at=int(head.written%Count);
    // The picture first: a key must never point at half a picture.
    if(fseek(file,Data+long(at)*Bytes,SEEK_SET)!=0||fwrite(rgb,1,Bytes,file)!=size_t(Bytes)){close();return;}
    head.keys[at]=key;head.written=head.written+1>=2*Count?Count+(head.written+1)%Count:head.written+1;
    fseek(file,0,SEEK_SET);if(fwrite(&head,1,sizeof(head),file)!=sizeof(head)||fflush(file)!=0)close();
}
}
