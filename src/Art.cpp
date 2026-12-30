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

// Shrinks the centred square of a picture by averaging what each pixel covers,
// streaming one source row at a time through L1-resident stack buffers.
template<int Ch>
void shrinkImpl(const uint8_t *in,int inStrideBytes,int w,int h,int size,uint32_t *out,int outStride){
    int side=std::min(w,h);
    in+=size_t((h-side)/2)*inStrideBytes+size_t((w-side)/2)*Ch;
    struct Span { int first,count; unsigned start,end; uint32_t hRecip,vRecip; };
    Span spans[256];
    for(int i=0;i<size;i++){
        int a=i*side*256/size,b=std::max((i+1)*side*256/size,a+256);b=std::min(b,side*256);a=std::min(a,b-1);
        int first=a>>8,count=((b-1)>>8)-first+1;
        unsigned start=256-(a&255),end=((b-1)&255)+1;
        unsigned n=count==1?256u:start+end+unsigned(count-2)*256u;
        uint32_t hRecip=uint32_t(((64ULL<<32)+n-1)/n);
        uint32_t vRecip=uint32_t(((1ULL<<32)+n-1)/n);
        spans[i]={first,count,start,end,hRecip,vRecip};
    }
    uint16_t line[256*3];
    uint32_t acc[256*3];
    int cachedRow=-1;
    auto shrinkRow=[&](int sy){
        const uint8_t *rowIn=in+size_t(sy)*inStrideBytes;
        uint16_t *dst=line;
        for(int x=0;x<size;x++,dst+=3){
            const auto &s=spans[x];
            const uint8_t *p=rowIn+size_t(s.first)*Ch;
            if(s.count==1){
                dst[0]=uint16_t(p[0]<<6);dst[1]=uint16_t(p[1]<<6);dst[2]=uint16_t(p[2]<<6);
            }else if(s.count==2){
                unsigned r=p[0]*s.start+p[Ch]*s.end;
                unsigned g=p[1]*s.start+p[Ch+1]*s.end;
                unsigned b=p[2]*s.start+p[Ch+2]*s.end;
                uint32_t hr=s.hRecip;
                dst[0]=uint16_t((uint64_t(r)*hr+(1ULL<<31))>>32);
                dst[1]=uint16_t((uint64_t(g)*hr+(1ULL<<31))>>32);
                dst[2]=uint16_t((uint64_t(b)*hr+(1ULL<<31))>>32);
            }else{
                unsigned r=p[0]*s.start,g=p[1]*s.start,b=p[2]*s.start;
                p+=Ch;
                unsigned mr=0,mg=0,mb=0;
                for(int k=s.count-2;k>0;k--,p+=Ch){mr+=p[0];mg+=p[1];mb+=p[2];}
                r+=(mr<<8)+p[0]*s.end;g+=(mg<<8)+p[1]*s.end;b+=(mb<<8)+p[2]*s.end;
                uint32_t hr=s.hRecip;
                dst[0]=uint16_t((uint64_t(r)*hr+(1ULL<<31))>>32);
                dst[1]=uint16_t((uint64_t(g)*hr+(1ULL<<31))>>32);
                dst[2]=uint16_t((uint64_t(b)*hr+(1ULL<<31))>>32);
            }
        }
        cachedRow=sy;
    };
    int len=size*3;
    for(int y=0;y<size;y++){
        const auto &s=spans[y];
        uint32_t *dst=out+size_t(y)*outStride;
        if(s.count==1){
            if(s.first!=cachedRow)shrinkRow(s.first);
            const uint16_t *p=line;
            for(int x=0;x<size;x++,p+=3){
                unsigned r=std::min(255u,unsigned(p[0]+32)>>6);
                unsigned g=std::min(255u,unsigned(p[1]+32)>>6);
                unsigned b=std::min(255u,unsigned(p[2]+32)>>6);
                dst[x]=0xff000000u|r|(g<<8)|(b<<16);
            }
            continue;
        }
        if(s.first!=cachedRow)shrinkRow(s.first);
        unsigned st=s.start;
        for(int i=0;i<len;i++)acc[i]=line[i]*st;
        for(int k=1;k<s.count-1;k++){
            shrinkRow(s.first+k);
            for(int i=0;i<len;i++)acc[i]+=uint32_t(line[i])<<8;
        }
        shrinkRow(s.first+s.count-1);
        unsigned en=s.end;
        uint32_t vr=s.vRecip;
        const uint16_t *p=line;
        const uint32_t *a=acc;
        for(int x=0;x<size;x++,p+=3,a+=3){
            unsigned r=std::min<unsigned>(255u,(uint32_t((uint64_t(a[0]+p[0]*en)*vr)>>32)+32)>>6);
            unsigned g=std::min<unsigned>(255u,(uint32_t((uint64_t(a[1]+p[1]*en)*vr)>>32)+32)>>6);
            unsigned b=std::min<unsigned>(255u,(uint32_t((uint64_t(a[2]+p[2]*en)*vr)>>32)+32)>>6);
            dst[x]=0xff000000u|r|(g<<8)|(b<<16);
        }
    }
}
uint8_t *decode(const uint8_t *data,int size,int &w,int &h){
    int n=0;if(size<=0||!stbi_info_from_memory(data,size,&w,&h,&n)||w<8||h<8||w>1024||h>1024)return nullptr;
    return stbi_load_from_memory(data,size,&w,&h,&n,3);
}
}

bool Art::prepare(const uint8_t *data,int size,Ready &out){
    int w,h;auto rgb=decode(data,size,w,h);if(!rgb)return false;
    std::vector<uint32_t> plain(Big*256);
    shrinkImpl<3>(rgb,w*3,w,h,Big,plain.data(),256);stbi_image_free(rgb);
    uint32_t small[Small*Small];
    shrinkImpl<4>(reinterpret_cast<const uint8_t*>(plain.data()),256*4,Big,Big,Small,small,Small);
    out.color=Tint::of(small,Small*Small);
    for(int y=0;y<Small;y++)memcpy(&plain[y*256+SmallU],&small[y*Small],Small*4);
    cut(plain.data(),256,Big,8);cut(plain.data()+SmallU,256,Small,4);
    out.pixels.resize(256*256);Draw::swizzle(out.pixels.data(),plain.data(),1024,Big);
    return true;
}
bool Art::preparePage(const uint8_t *data,int size,Ready &out){
    int w,h;auto rgb=decode(data,size,w,h);if(!rgb)return false;
    std::vector<uint32_t> page(Page*Page);shrinkImpl<3>(rgb,w*3,w,h,Page,page.data(),Page);stbi_image_free(rgb);
    out.color=Tint::of(page.data(),Page*Page);out.pixels.resize(128*128);
    for(int y=0;y<Page;y++)memcpy(&out.pixels[y*128],&page[y*Page],Page*4);
    cut(out.pixels.data(),128,Page,4);return true;
}
bool Art::prepareThumb(const uint8_t *data,int size,uint32_t *out){
    int w,h;auto rgb=decode(data,size,w,h);if(!rgb)return false;
    shrinkImpl<3>(rgb,w*3,w,h,ThumbSize,out,ThumbSize);stbi_image_free(rgb);return true;
}

void Art::init(){
    for(auto &c:covers)c.texture={Draw::memory(256*256*4),256,256,256,GU_PSM_8888,false,false,nullptr};
    for(int i=0;i<2;i++){softened[i]=covers[i].texture;softened[i].smooth=true;}
    list.texture={Draw::memory(128*128*4),128,128,128,GU_PSM_8888,false,true,nullptr};
    pixels=static_cast<uint32_t*>(memalign(64,256*256*4));
    if(pixels){memset(pixels,0,256*256*4);sceKernelDcacheWritebackRange(pixels,256*256*4);}
    atlas=smooth={pixels,256,256,256,GU_PSM_8888,false,true,nullptr};smooth.smooth=true;
    uint32_t image[ThumbSize*ThumbSize];liked(image,ThumbSize,ThumbSize);
    put(0,keyOf(Liked),image,3);slots[0].color=LikedColor;
    worker.start(256*1024);
}
void Art::show(const std::string &url){
    wanted=url;
    if(url.empty()&&!current.empty()){current.clear();lost=false;front^=1;covers[front].picture=false;covers[front].color=Tint::Plain;mix=0;}
}
void Art::open(const std::string &url){
    if(url==listWanted)return;
    listWanted=url;listCurrent.clear();listLost=false;list.picture=false;list.color=Tint::Plain;
    if(url!=Liked)return;
    std::vector<uint32_t> page(128*128);liked(page.data(),128,Page);cut(page.data(),128,Page,4);
    if(list.texture.pixels)memcpy(const_cast<void*>(list.texture.pixels),page.data(),page.size()*4);
    listCurrent=url;list.picture=true;list.color=LikedColor;listMix=1;Draw::changed();
}
// A download costs the Wi-Fi time the next seconds of sound may need.
bool Art::quiet(){return !runtime.audio||runtime.model.isPaused()||runtime.audio->buffered()>=160*1024;}
bool Art::later(uint32_t key) const {
    for(auto &m:misses)if(m.key==key)return nowMicros()<m.until;
    return false;
}
void Art::missed(uint32_t key){
    auto m=std::find_if(misses.begin(),misses.end(),[&](const Miss &m){return m.key==key;});
    if(m==misses.end()){m=misses.begin()+nextMiss++%misses.size();*m={key,0,0};}
    m->until=nowMicros()+(2000000ULL<<std::min(m->tries++,7));
}
void Art::jobLost(){busy=false;rest=nowMicros()+10000000;}
bool Art::step(float dt){
    now++;
    bool moving=worker.drainResults();
    // What failed while the link was down is asked for at once when it is back.
    bool down=runtime.trouble!=Runtime::None;if(offline&&!down)misses.fill(Miss());offline=down;
    if(!busy&&runtime.status==3){
        if(!wanted.empty()&&(wanted!=current||lost)&&!later(keyOf(wanted)))fetchCover();
        else if(!listWanted.empty()&&(listWanted!=listCurrent||listLost)&&!later(keyOf(listWanted))&&quiet())fetchPage();
        else if(!wants.empty()&&!held&&nowMicros()>=rest)fetchThumbs();
    }
    if(mix<1||listMix<1){mix=std::min(1.f,mix+dt/.35f);listMix=std::min(1.f,listMix+dt/.25f);moving=true;}
    return moving||nowMicros()-lastPut<250000;
}
void Art::fetchCover(){
    busy=true;
    worker.post([this,url=wanted]{
        uint8_t *data=nullptr;int n=image_get(url.c_str(),&data);auto ready=std::make_shared<Ready>();
        bool ok=prepare(data,n,*ready);free(data);
        worker.deliver([this,url,ready,ok]{
            busy=false;if(!ok)missed(keyOf(url));
            if(wanted!=url||(!ok&&current==url))return;     // skipped meanwhile, or missing already
            current=url;lost=!ok;front^=1;auto &c=covers[front];c.picture=ok;c.color=ready->color;mix=0;
            if(ok&&c.texture.pixels)memcpy(const_cast<void*>(c.texture.pixels),ready->pixels.data(),ready->pixels.size()*4);
            Draw::changed();
        });
    });
}
// An address of Spotify's pictures in another of the sizes it keeps.
static std::string sized(std::string url,bool small){
    static const char *const sizes[][3]={{"ab67616d00001e02","ab67616d00001e02","ab67616d00004851"},{"ab67616d0000b273","ab67616d00001e02","ab67616d00004851"},
        {"ab67616d00004851","ab67616d00001e02","ab67616d00004851"},{"ab6761610000f178","ab67616100005174","ab6761610000f178"},{"ab6761610000e5eb","ab67616100005174","ab6761610000f178"},
        {"mosaic.scdn.co/640/","mosaic.scdn.co/300/","mosaic.scdn.co/60/"},{"mosaic.scdn.co/300/","mosaic.scdn.co/300/","mosaic.scdn.co/60/"}};
    for(auto &s:sizes){auto at=url.find(s[0]);if(at!=std::string::npos){url.replace(at,strlen(s[0]),s[small?2:1]);break;}}
    return url;
}
void Art::fetchPage(){
    busy=true;
    worker.post([this,url=listWanted]{
        auto ready=std::make_shared<Ready>();bool ok=false;auto large=sized(url,false);
        for(auto &from:{large,url}){
            uint8_t *data=nullptr;int n=image_get(from.c_str(),&data);ok=preparePage(data,n,*ready);free(data);
            if(ok||large==url)break;
        }
        worker.deliver([this,url,ready,ok]{
            busy=false;if(!ok)missed(keyOf(url));
            if(listWanted!=url||(!ok&&listCurrent==url))return;
            listCurrent=url;listLost=!ok;list.picture=ok;list.color=ready->color;if(!ok)return;
            if(list.texture.pixels)memcpy(const_cast<void*>(list.texture.pixels),ready->pixels.data(),ready->pixels.size()*4);
            listMix=0;Draw::changed();
        });
    });
}

void Art::put(int slot,uint32_t key,const uint32_t *image,float radius){
    slots[slot]={key,Tint::of(image,ThumbSize*ThumbSize),now,lastPut=nowMicros()};
    if(!pixels)return;
    auto to=pixels+slot/Columns*ThumbSize*256+slot%Columns*ThumbSize;
    for(int y=0;y<ThumbSize;y++)for(int x=0;x<ThumbSize;x++)to[y*256+x]=image[y*ThumbSize+x]|0xff000000;
    cut(to,256,ThumbSize,radius);
    sceKernelDcacheWritebackRange(pixels+slot/Columns*ThumbSize*256,ThumbSize*1024);Draw::changed();
}
int Art::thumb(const std::string &url,bool round,int distance){
    if(url.empty())return -1;
    uint32_t key=keyOf(url);
    for(int i=0;i<Slots;i++)if(slots[i].key==key){slots[i].used=now;return i;}
    if(wants.size()<16&&!later(key)&&std::none_of(wants.begin(),wants.end(),[&](const Want &w){return w.key==key;}))wants.push_back({url,key,round,distance});
    return -1;
}
float Art::thumbFade(int slot) const {return std::min(1.f,float(nowMicros()-slots[slot].at)/200000.f);}
uint32_t Art::thumbColor(const std::string &url) const {
    if(!url.empty()){uint32_t key=keyOf(url);for(auto &s:slots)if(s.key==key)return s.color;}
    return 0;
}
void Art::place(uint32_t key,const uint32_t *image,bool round){
    placed++;int old=1;for(int i=2;i<Slots;i++)if(slots[i].used<slots[old].used)old=i;
    put(old,key,image,round?ThumbSize/2.f:3);
}
// All those the memory stick has, then the nearest of the others from Spotify.
void Art::fetchThumbs(){
    // Those that came since the last picture of the screen.
    wants.erase(std::remove_if(wants.begin(),wants.end(),[&](const Want &w){return std::any_of(slots.begin(),slots.end(),[&](const Slot &s){return s.key==w.key;});}),wants.end());
    if(wants.empty())return;
    busy=true;
    std::stable_sort(wants.begin(),wants.end(),[](const Want &a,const Want &b){return a.distance<b.distance;});
    worker.post([this,list=std::move(wants),online=quiet()&&!offline]{
        using Image=std::array<uint32_t,ThumbSize*ThumbSize>;const Want *first=nullptr;
        for(auto &w:list){
            auto image=std::make_shared<Image>();
            if(ThumbCache::read(w.key,image->data()))worker.deliver([this,image,key=w.key,round=w.round]{place(key,image->data(),round);});
            else if(!first)first=&w;
        }
        if(first&&online){
            // Spotify keeps every cover at 64 pixels too, a tenth of the bytes.
            auto image=std::make_shared<Image>();bool ok=false;auto small=sized(first->url,true);
            for(auto &from:{small,first->url}){
                uint8_t *data=nullptr;int n=image_get(from.c_str(),&data);ok=prepareThumb(data,n,image->data());free(data);
                if(ok||small==first->url)break;
            }
            if(ok)ThumbCache::write(first->key,image->data());
            worker.deliver([this,image,ok,key=first->key,round=first->round]{if(ok)place(key,image->data(),round);else missed(key);});
        }
        worker.deliver([this,online]{busy=false;if(!online)rest=nowMicros()+300000;});
    });
    wants.clear();
}
