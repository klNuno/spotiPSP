#include "Art.h"
#include "Ambient.h"
#include "Runtime.h"
#include "ThumbCache.h"
#include "Utils.h"
#include <pspgu.h>
#include <pspkernel.h>
#include <malloc.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_MAX_DIMENSIONS 1024
#include "stb_image.h"

namespace {
uint32_t keyOf(const std::string &s){uint32_t h=2166136261u;for(unsigned char c:s)h=(h^c)*16777619u;return h?h:1;}

// Coverage of a rounded edge, 0..256, from a distance to it in pixels.
int coverage(float d){return int(std::clamp(.5f-d,0.f,1.f)*256);}

// Shrinks the centred square of a picture by averaging what each pixel covers.
void shrink(const uint8_t *in,int w,int h,int size,uint32_t *out){
    int side=std::min(w,h);in+=((h-side)/2*w+(w-side)/2)*4;
    // Columns first, into 8.6 values; then rows.
    struct Span { int first,count,start,end; };
    std::vector<Span> spans(size);
    for(int i=0;i<size;i++){
        int a=i*side*256/size,b=std::max((i+1)*side*256/size,a+256);b=std::min(b,side*256);a=std::min(a,b-1);
        spans[i]={a>>8,((b-1)>>8)-(a>>8)+1,256-(a&255),((b-1)&255)+1};
    }
    auto weight=[](const Span &s,int k){return s.count==1?256:k==0?s.start:k==s.count-1?s.end:256;};
    std::vector<uint16_t> rows(size_t(size)*side*3);
    for(int y=0;y<side;y++)for(int x=0;x<size;x++){
        auto &s=spans[x];auto p=in+(y*w+s.first)*4;unsigned sum[3]={},n=0;
        for(int k=0;k<s.count;k++,p+=4){unsigned t=weight(s,k);n+=t;for(int c=0;c<3;c++)sum[c]+=p[c]*t;}
        for(int c=0;c<3;c++)rows[(size_t(y)*size+x)*3+c]=uint16_t((sum[c]*64+n/2)/n);
    }
    for(int y=0;y<size;y++){
        auto &s=spans[y];unsigned n=0;for(int k=0;k<s.count;k++)n+=weight(s,k);
        for(int x=0;x<size;x++){
            uint32_t pixel=0xff000000;
            for(int c=0;c<3;c++){
                unsigned sum=0;for(int k=0;k<s.count;k++)sum+=rows[(size_t(s.first+k)*size+x)*3+c]*weight(s,k);
                pixel|=std::min(255u,(sum/n+32)>>6)<<(c*8);
            }
            out[y*size+x]=pixel;
        }
    }
}
uint8_t *decode(const uint8_t *data,int size,int &w,int &h){
    int n=0;if(size<=0||!stbi_info_from_memory(data,size,&w,&h,&n)||w<8||h<8||w>1024||h>1024)return nullptr;
    return stbi_load_from_memory(data,size,&w,&h,&n,4);
}
}

bool Art::prepare(const uint8_t *data,int size,Ready &out){
    int w,h;auto rgba=decode(data,size,w,h);if(!rgba)return false;
    out.wash.resize(Ambient::Width*Ambient::Height);Ambient::wash(rgba,w,h,out.wash.data());
    std::vector<uint32_t> small(Label*Label);shrink(rgba,w,h,Label,small.data());stbi_image_free(rgba);
    std::vector<uint32_t> plain(256*256);
    constexpr int Border=(256-Label)/2;
    for(int y=0;y<Label;y++)for(int x=0;x<Label;x++){
        // The gloss drawn above hides the label's rim, at 108 texels.
        float dx=x-Label/2+.5f,dy=y-Label/2+.5f,d=dx*dx+dy*dy;
        if(d>110*110)continue;
        int a=d<106*106?256:coverage(sqrtf(d)-108.5f);
        plain[(y+Border)*256+x+Border]=(small[y*Label+x]&0xffffff)|uint32_t(std::min(255,a))<<24;
    }
    out.label.resize(256*256);Draw::swizzle(out.label.data(),plain.data(),1024,256);
    return true;
}
bool Art::prepareThumb(const uint8_t *data,int size,uint32_t *out){
    int w,h;auto rgba=decode(data,size,w,h);if(!rgba)return false;
    shrink(rgba,w,h,ThumbSize,out);stbi_image_free(rgba);return true;
}

void Art::init(){
    for(auto &c:covers){
        c.label={Draw::memory(256*256*4),256,256,256,GU_PSM_8888,true,false,nullptr};
        c.wash={Draw::memory(128*Ambient::Height*4),128,128,128,GU_PSM_8888,true,true,nullptr};
    }
    if(auto wash=static_cast<uint32_t*>(memalign(64,128*Ambient::Height*4))){
        uint32_t scene[16*16];
        for(int y=0;y<16;y++)for(int x=0;x<16;x++)scene[y*16+x]=0xff000000|(118-y*3)<<16|(70+x)<<8|(92+x*4);
        Ambient::wash(reinterpret_cast<const uint8_t*>(scene),16,16,wash);
        sceKernelDcacheWritebackRange(wash,128*Ambient::Height*4);dusk={wash,128,128,128,GU_PSM_8888,true,true,nullptr};
    }
    pixels=static_cast<uint32_t*>(memalign(64,256*256*4));
    if(pixels){memset(pixels,0,256*256*4);sceKernelDcacheWritebackRange(pixels,256*256*4);}
    atlas={pixels,256,256,256,GU_PSM_8888,false,true,nullptr};
}
void Art::show(const std::string &url){
    wanted=url;
    if(url.empty()&&!current.empty()){current.clear();blank();}
}
void Art::blank(){front^=1;covers[front].picture=false;mix=0;}
bool Art::step(float dt){
    now++;
    if(!busy&&runtime.status==3){
        if(!wanted.empty()&&wanted!=current)fetchCover();
        else if(!next.empty()&&!held)fetchThumb();
    }
    if(!held)next.clear();
    if(mix>=1)return false;
    mix=std::min(1.f,mix+dt/.35f);return true;
}
void Art::fetchCover(){
    busy=true;
    runtime.net.post([this,url=wanted]{
        uint8_t *data=nullptr;int n=image_get(url.c_str(),&data);auto ready=std::make_shared<Ready>();
        bool ok=prepare(data,n,*ready);free(data);
        runtime.net.deliver([this,url,ready,ok]{
            busy=false;if(wanted!=url)return;          // skipped meanwhile
            current=url;if(!ok){blank();return;}
            front^=1;auto &c=covers[front];c.picture=true;
            if(c.label.pixels)memcpy(const_cast<void*>(c.label.pixels),ready->label.data(),256*256*4);
            if(c.wash.pixels)memcpy(const_cast<void*>(c.wash.pixels),ready->wash.data(),ready->wash.size()*4);
            mix=0;Draw::changed();
        });
    });
}

void Art::put(uint32_t key,const uint32_t *image){
    int old=0;for(int i=1;i<Slots;i++)if(slots[i].used<slots[old].used)old=i;
    slots[old]={key,now};
    if(!pixels)return;
    for(int y=0;y<ThumbSize;y++)for(int x=0;x<ThumbSize;x++){
        // Corners rounded over 3 pixels.
        int ex=std::max(0,2-std::min(x,ThumbSize-1-x)),ey=std::max(0,2-std::min(y,ThumbSize-1-y));
        int a=ex&&ey?coverage(sqrtf(float(ex*ex+ey*ey))-2.2f):256;
        pixels[(old/Columns*32+y)*256+old%Columns*32+x]=(image[y*ThumbSize+x]&0xffffff)|uint32_t(std::min(255,a))<<24;
    }
    sceKernelDcacheWritebackRange(pixels+old/Columns*32*256,32*1024);Draw::changed();
}
bool Art::thumb(const std::string &url,int &u,int &v){
    if(url.empty())return false;
    uint32_t key=keyOf(url);
    for(int i=0;i<Slots;i++)if(slots[i].key==key){slots[i].used=now;u=i%Columns*32;v=i/Columns*32;return true;}
    if(next.empty()&&std::find(failed,failed+16,key)==failed+16)next=url;
    return false;
}
void Art::fetchThumb(){
    // A download costs the Wi-Fi time the next seconds of sound may need.
    if(runtime.audio&&!runtime.model.snapshot().paused&&runtime.audio->buffered()<160*1024)return;
    busy=true;
    runtime.net.post([this,url=next]{
        uint32_t key=keyOf(url);auto image=std::make_shared<std::array<uint32_t,ThumbSize*ThumbSize>>();
        bool ok=ThumbCache::read(key,image->data());
        if(!ok){
            // Spotify keeps every cover at 64 pixels too, a tenth of the bytes.
            auto small=url;auto at=small.find("ab67616d00001e02");if(at!=std::string::npos)small.replace(at,16,"ab67616d00004851");
            uint8_t *data=nullptr;int n=image_get(small.c_str(),&data);
            ok=prepareThumb(data,n,image->data());free(data);
            if(ok)ThumbCache::write(key,image->data());
        }
        runtime.net.deliver([this,key,image,ok]{
            busy=false;
            // The link works again: covers it lost get another chance.
            if(ok){put(key,image->data());memset(failed,0,sizeof(failed));}else failed[failures++%16]=key;
        });
    });
}
