#include "Art.h"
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

// Rounds the corners of a square picture: alpha from the distance to the edge.
void cut(uint32_t *pixels,int stride,int size,float radius){
    int n=int(ceilf(radius));
    for(int y=0;y<n;y++)for(int x=0;x<n;x++){
        float dx=radius-x-.5f,dy=radius-y-.5f;if(dx<=0||dy<=0)continue;
        int a=int(std::clamp(radius-sqrtf(dx*dx+dy*dy)+.5f,0.f,1.f)*255);
        for(int k=0;k<4;k++){auto &p=pixels[(k&2?size-1-y:y)*stride+(k&1?size-1-x:x)];p=(p&0xffffff)|uint32_t(a)<<24;}
    }
}
// Spotify's own picture for Liked Songs: a diagonal from violet to mint.
void liked(uint32_t *out,int stride,int size){
    static const int c[3][3]={{0x45,0x0a,0xf5},{0x8e,0x8e,0xe5},{0xc4,0xef,0xd9}};
    for(int y=0;y<size;y++)for(int x=0;x<size;x++){
        int t=(x+y)*512/(2*size-2),k=std::min(t>>8,1),f=t-k*256;uint32_t p=0xff000000;
        for(int i=0;i<3;i++)p|=uint32_t((c[k][i]*(256-f)+c[k+1][i]*f)>>8)<<(i*8);
        out[y*stride+x]=p;
    }
}
constexpr uint32_t LikedColor=0xffa03850;       // #5038a0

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
    std::vector<uint32_t> big(Big*Big),small(Small*Small),plain(256*256);
    shrink(rgba,w,h,Big,big.data());stbi_image_free(rgba);
    shrink(reinterpret_cast<const uint8_t*>(big.data()),Big,Big,Small,small.data());out.color=Tint::of(small.data(),Small*Small);
    for(int y=0;y<Big;y++)memcpy(&plain[y*256],&big[y*Big],Big*4);
    for(int y=0;y<Small;y++)memcpy(&plain[y*256+SmallU],&small[y*Small],Small*4);
    cut(plain.data(),256,Big,8);cut(plain.data()+SmallU,256,Small,4);
    out.pixels.resize(256*256);Draw::swizzle(out.pixels.data(),plain.data(),1024,256);
    return true;
}
bool Art::preparePage(const uint8_t *data,int size,Ready &out){
    int w,h;auto rgba=decode(data,size,w,h);if(!rgba)return false;
    std::vector<uint32_t> page(Page*Page);shrink(rgba,w,h,Page,page.data());stbi_image_free(rgba);
    out.color=Tint::of(page.data(),Page*Page);out.pixels.resize(128*128);
    for(int y=0;y<Page;y++)memcpy(&out.pixels[y*128],&page[y*Page],Page*4);
    cut(out.pixels.data(),128,Page,4);return true;
}
bool Art::prepareThumb(const uint8_t *data,int size,uint32_t *out){
    int w,h;auto rgba=decode(data,size,w,h);if(!rgba)return false;
    shrink(rgba,w,h,ThumbSize,out);stbi_image_free(rgba);return true;
}

void Art::init(){
    for(auto &c:covers)c.texture={Draw::memory(256*256*4),256,256,256,GU_PSM_8888,false,false,nullptr};
    list.texture={Draw::memory(128*128*4),128,128,128,GU_PSM_8888,false,true,nullptr};
    pixels=static_cast<uint32_t*>(memalign(64,256*256*4));
    if(pixels){memset(pixels,0,256*256*4);sceKernelDcacheWritebackRange(pixels,256*256*4);}
    atlas=smooth={pixels,256,256,256,GU_PSM_8888,false,true,nullptr};smooth.smooth=true;
    uint32_t image[ThumbSize*ThumbSize];liked(image,ThumbSize,ThumbSize);
    put(0,keyOf(Liked),image,3);slots[0].color=LikedColor;
}
void Art::show(const std::string &url){
    wanted=url;
    if(url.empty()&&!current.empty()){current.clear();front^=1;covers[front].picture=false;covers[front].color=Tint::Plain;mix=0;}
}
void Art::open(const std::string &url){
    if(url==listWanted)return;
    listWanted=url;listCurrent.clear();list.picture=false;list.color=Tint::Plain;
    if(url!=Liked)return;
    std::vector<uint32_t> page(128*128);liked(page.data(),128,Page);cut(page.data(),128,Page,4);
    if(list.texture.pixels)memcpy(const_cast<void*>(list.texture.pixels),page.data(),page.size()*4);
    listCurrent=url;list.picture=true;list.color=LikedColor;listMix=1;Draw::changed();
}
// A download costs the Wi-Fi time the next seconds of sound may need.
bool Art::quiet(){return !runtime.audio||runtime.model.snapshot().paused||runtime.audio->buffered()>=160*1024;}
bool Art::step(float dt){
    now++;
    if(!busy&&runtime.status==3){
        if(!wanted.empty()&&wanted!=current)fetchCover();
        else if(!listWanted.empty()&&listWanted!=listCurrent&&quiet())fetchPage();
        else if(!next.empty()&&!held&&quiet())fetchThumb();
    }
    if(!held)next.clear();
    if(mix>=1&&listMix>=1)return false;
    mix=std::min(1.f,mix+dt/.35f);listMix=std::min(1.f,listMix+dt/.25f);return true;
}
void Art::fetchCover(){
    busy=true;
    runtime.net.post([this,url=wanted]{
        uint8_t *data=nullptr;int n=image_get(url.c_str(),&data);auto ready=std::make_shared<Ready>();
        bool ok=prepare(data,n,*ready);free(data);
        runtime.net.deliver([this,url,ready,ok]{
            busy=false;if(wanted!=url)return;          // skipped meanwhile
            current=url;front^=1;auto &c=covers[front];c.picture=ok;c.color=ready->color;mix=0;
            if(ok&&c.texture.pixels)memcpy(const_cast<void*>(c.texture.pixels),ready->pixels.data(),ready->pixels.size()*4);
            Draw::changed();
        });
    });
}
void Art::fetchPage(){
    busy=true;
    runtime.net.post([this,url=listWanted]{
        // The rows' address, in the size of 300 or 320 pixels.
        auto large=url;
        for(auto &size:{std::make_pair("ab67616d00004851","ab67616d00001e02"),std::make_pair("ab6761610000f178","ab67616100005174")}){
            auto at=large.find(size.first);if(at!=std::string::npos)large.replace(at,16,size.second);
        }
        uint8_t *data=nullptr;int n=image_get(large.c_str(),&data);auto ready=std::make_shared<Ready>();
        bool ok=preparePage(data,n,*ready);free(data);
        runtime.net.deliver([this,url,ready,ok]{
            busy=false;if(listWanted!=url)return;
            listCurrent=url;list.picture=ok;list.color=ready->color;if(!ok)return;
            if(list.texture.pixels)memcpy(const_cast<void*>(list.texture.pixels),ready->pixels.data(),ready->pixels.size()*4);
            listMix=0;Draw::changed();
        });
    });
}

void Art::put(int slot,uint32_t key,const uint32_t *image,float radius){
    slots[slot]={key,Tint::of(image,ThumbSize*ThumbSize),now};
    if(!pixels)return;
    auto to=pixels+slot/Columns*ThumbSize*256+slot%Columns*ThumbSize;
    for(int y=0;y<ThumbSize;y++)for(int x=0;x<ThumbSize;x++)to[y*256+x]=image[y*ThumbSize+x]|0xff000000;
    cut(to,256,ThumbSize,radius);
    sceKernelDcacheWritebackRange(pixels+slot/Columns*ThumbSize*256,ThumbSize*1024);Draw::changed();
}
bool Art::thumb(const std::string &url,int &u,int &v,bool round){
    if(url.empty())return false;
    uint32_t key=keyOf(url);
    for(int i=0;i<Slots;i++)if(slots[i].key==key){slots[i].used=now;u=i%Columns*ThumbSize;v=i/Columns*ThumbSize;return true;}
    if(next.empty()&&std::find(failed,failed+16,key)==failed+16){next=url;nextRound=round;}
    return false;
}
uint32_t Art::thumbColor(const std::string &url) const {
    if(!url.empty()){uint32_t key=keyOf(url);for(auto &s:slots)if(s.key==key)return s.color;}
    return 0;
}
void Art::fetchThumb(){
    busy=true;
    runtime.net.post([this,url=next,round=nextRound]{
        uint32_t key=keyOf(url);auto image=std::make_shared<std::array<uint32_t,ThumbSize*ThumbSize>>();
        bool ok=ThumbCache::read(key,image->data());
        if(!ok){
            // Spotify keeps every cover at 64 pixels too, a tenth of the bytes.
            auto small=url;auto at=small.find("ab67616d00001e02");if(at!=std::string::npos)small.replace(at,16,"ab67616d00004851");
            uint8_t *data=nullptr;int n=image_get(small.c_str(),&data);
            ok=prepareThumb(data,n,image->data());free(data);
            if(ok)ThumbCache::write(key,image->data());
        }
        runtime.net.deliver([this,key,image,ok,round]{
            busy=false;
            if(!ok){failed[failures++%16]=key;return;}
            int old=1;for(int i=2;i<Slots;i++)if(slots[i].used<slots[old].used)old=i;
            // The link works again: covers it lost get another chance.
            put(old,key,image->data(),round?ThumbSize/2.f:3);memset(failed,0,sizeof(failed));
        });
    });
}
