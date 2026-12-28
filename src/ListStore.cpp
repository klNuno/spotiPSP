#include "ListStore.h"
#include "API.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <sys/stat.h>
#include <unistd.h>

namespace {
constexpr uint32_t ListMagic=0x3154534c,LibraryMagic=0x3142494c,TitleMagic=0x314c5454;      // "LST1", "LIB1", "TTL1"
constexpr const char *TitlePath="lists/titles.bin";
constexpr long TitleMost=4*1024*1024;           // some 40,000 songs, read in under a second
struct ListHead { uint32_t magic,count;uint8_t by,reversed,zero[2]; };
std::mutex lists;                               // the interface changes an order while the worker writes
uint32_t hashOf(const std::string &s){uint32_t h=2166136261u;for(unsigned char c:s)h=(h^c)*16777619u;return h;}
std::string hashed(const char *name,const std::string &user){char s[64];snprintf(s,sizeof(s),"lists/%s-%08x.bin",name,unsigned(hashOf(user)));return s;}
FILE *create(const char *path){
    FILE *f=fopen(path,"wb");if(f)return f;
    mkdir("lists",0777);return fopen(path,"wb");
}
// Beside the one before, which a full card must not take away. In one write: a
// head of its own costs the memory stick a whole sector more.
bool keep(const std::string &file,const std::string &all){
    constexpr const char *Fresh="lists/new.tmp";
    FILE *f=create(Fresh);if(!f)return false;
    bool ok=fwrite(all.data(),1,all.size(),f)==all.size();ok=fclose(f)==0&&ok;
    if(ok){remove(file.c_str());ok=rename(Fresh,file.c_str())==0;}      // the console's rename replaces nothing
    if(!ok)remove(Fresh);
    return ok;
}
bool readHead(FILE *f,ListHead &h){
    return fread(&h,1,sizeof(h),f)==sizeof(h)&&h.magic==ListMagic&&h.count<=Rows::Most&&h.by<uint8_t(TrackSort::Count);
}
void put(std::string &out,const std::string &s){uint16_t n=uint16_t(std::min<size_t>(s.size(),65535));out.append(reinterpret_cast<const char*>(&n),2);out.append(s,0,n);}
bool take(const char *&p,const char *end,std::string &s){
    uint16_t n;if(end-p<2)return false;
    memcpy(&n,p,2);p+=2;if(end-p<n)return false;
    s.assign(p,n);p+=n;return true;
}
// Where the next title goes; -1 until the file was read once.
long titleEnd=-1;size_t titleTail=0;           // bytes of a record cut short after it
}
std::string ListStore::fileOf(const std::string &uri,const std::string &user){
    if(uri==LIKED_SONGS_URI)return hashed("liked",user);
    constexpr size_t Head=sizeof(SPOTIFY_PLAYLIST_HEADER)-1;
    if(uri.compare(0,Head,SPOTIFY_PLAYLIST_HEADER)!=0||uri.size()==Head||uri.size()>Head+32)return "";
    auto id=uri.substr(Head);
    if(!std::all_of(id.begin(),id.end(),[](unsigned char c){return isalnum(c);}))return "";
    // Two names the memory stick takes for one, which knows no lower case.
    char tail[16];snprintf(tail,sizeof(tail),"-%08x.bin",unsigned(hashOf(id)));
    return "lists/"+id+tail;
}
bool ListStore::read(const std::string &file,std::vector<Song> &songs,TrackOrder &order){
    if(file.empty())return false;
    std::lock_guard<std::mutex> g(lists);
    FILE *f=fopen(file.c_str(),"rb");if(!f)return false;
    ListHead h;bool ok=readHead(f,h);
    if(ok){songs.resize(h.count);ok=fread(songs.data(),sizeof(Song),h.count,f)==h.count;}
    fclose(f);if(!ok){songs.clear();return false;}
    order={TrackSort(h.by),h.reversed!=0};return true;
}
bool ListStore::write(const std::string &file,const std::vector<Song> &songs,TrackOrder order){
    if(file.empty())return false;
    std::lock_guard<std::mutex> g(lists);
    ListHead h{ListMagic,uint32_t(std::min(songs.size(),Rows::Most)),uint8_t(order.by),order.reversed,{}};
    std::string all(sizeof(h)+h.count*sizeof(Song),'\0');
    memcpy(&all[0],&h,sizeof(h));if(h.count)memcpy(&all[sizeof(h)],songs.data(),h.count*sizeof(Song));
    return keep(file,all);
}
void ListStore::setOrder(const std::string &file,TrackOrder order){
    if(file.empty())return;
    std::lock_guard<std::mutex> g(lists);
    FILE *f=fopen(file.c_str(),"r+b");if(!f)return;
    ListHead h;if(readHead(f,h)){h.by=uint8_t(order.by);h.reversed=order.reversed;rewind(f);fwrite(&h,1,sizeof(h),f);}
    fclose(f);
}
bool ListStore::readLibrary(const std::string &user,std::vector<CatalogItem> &rows,const char *which){
    FILE *f=fopen(hashed(which,user).c_str(),"rb");if(!f)return false;
    std::string all;char part[4096];size_t n;while((n=fread(part,1,sizeof(part),f))>0&&all.size()<2*1024*1024)all.append(part,n);
    fclose(f);
    uint32_t head[2];if(all.size()<sizeof(head))return false;
    memcpy(head,all.data(),sizeof(head));if(head[0]!=LibraryMagic||head[1]!=all.size())return false;
    const char *p=all.data()+sizeof(head),*end=all.data()+all.size();rows.clear();
    while(p<end){
        CatalogItem r;r.kind=CatalogItem::PLAYLIST;std::string size;
        if(!take(p,end,r.uri)||!take(p,end,r.name)||!take(p,end,r.subtitle)||!take(p,end,r.imageUrl)||!take(p,end,r.largeUrl)||!take(p,end,size))return false;
        if(r.uri.find("spotify:album:")==0)r.kind=CatalogItem::ALBUM;else if(r.uri.find("spotify:artist:")==0)r.kind=CatalogItem::ARTIST;
        r.size=atoi(size.c_str());rows.push_back(std::move(r));
    }
    return !rows.empty();
}
void ListStore::writeLibrary(const std::string &user,const std::vector<CatalogItem> &rows,const char *which){
    std::string all(8,'\0');
    for(auto &r:rows){put(all,r.uri);put(all,r.name);put(all,r.subtitle);put(all,r.imageUrl);put(all,r.largeUrl);put(all,std::to_string(r.size));}
    uint32_t head[2]={LibraryMagic,uint32_t(all.size())};memcpy(&all[0],head,sizeof(head));
    std::lock_guard<std::mutex> g(lists);keep(hashed(which,user),all);
}
void ListStore::findTitles(std::vector<SongId> wanted,const std::function<void(std::string)> &found){
    FILE *f=fopen(TitlePath,"rb");if(!f){titleEnd=0;return;}
    std::sort(wanted.begin(),wanted.end());wanted.erase(std::unique(wanted.begin(),wanted.end()),wanted.end());
    uint32_t magic=0;std::string out;
    if(fread(&magic,1,4,f)!=4||magic!=TitleMagic){fclose(f);titleEnd=0;return;}
    std::vector<char> buffer(64*1024);size_t have=0;long at=4;
    for(;;){
        size_t n=fread(buffer.data()+have,1,buffer.size()-have,f);have+=n;
        size_t used=0;
        while(have-used>=sizeof(TitleHead)){
            TitleHead h;memcpy(&h,buffer.data()+used,sizeof(h));size_t size=h.bytes();if(have-used<size)break;
            if(std::binary_search(wanted.begin(),wanted.end(),h.id)){out.append(buffer.data()+used,size);if(out.size()>48*1024){found(std::move(out));out=std::string();}}
            used+=size;
        }
        at+=long(used);have-=used;memmove(buffer.data(),buffer.data()+used,have);
        if(!n)break;
    }
    fclose(f);titleEnd=at;titleTail=have;
    if(!out.empty())found(std::move(out));
}
void ListStore::addTitles(const std::string &added){
    if(added.empty())return;
    if(titleEnd<0)findTitles({},[](std::string){});
    // Over what a loss of power cut short, with empty records up to its end.
    std::string records=added;while(records.size()<titleTail)records.append(sizeof(TitleHead),'\0');
    // Full: it starts again with what is looked at now.
    bool again=titleEnd<4||titleEnd+long(records.size())>TitleMost;
    FILE *f=again?create(TitlePath):fopen(TitlePath,"r+b");if(!f)return;
    bool ok=again?fwrite(&TitleMagic,1,4,f)==4:fseek(f,titleEnd,SEEK_SET)==0;if(again)titleEnd=4;
    ok=ok&&fwrite(records.data(),1,records.size(),f)==records.size();
    if(fclose(f)==0&&ok){titleEnd+=long(records.size());titleTail=0;}else titleEnd=-1;
}
