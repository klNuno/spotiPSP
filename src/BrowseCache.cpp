#include "BrowseCache.h"
#include <algorithm>
#include <utility>

namespace {
std::string fold(const std::string &name) {
    std::string key;
    for(size_t i=0;i<name.size();i++){
        unsigned char c=name[i];
        if(c==0xc3&&i+1<name.size()){
            unsigned char next=name[i+1];
            if(next>=0x80&&next<=0xbf){
                unsigned lower=next|0x20;char folded=0;
                if(lower<=0xa5)folded='a';
                else if(lower==0xa7)folded='c';
                else if(lower>=0xa8&&lower<=0xab)folded='e';
                else if(lower>=0xac&&lower<=0xaf)folded='i';
                else if(lower==0xb1)folded='n';
                else if((lower>=0xb2&&lower<=0xb6)||lower==0xb8)folded='o';
                else if(lower>=0xb9&&lower<=0xbc)folded='u';
                else if(lower==0xbd||next==0xbf)folded='y';
                if(folded){key+=folded;i++;continue;}
            }
        }
        key+=c>='A'&&c<='Z'?char(c+'a'-'A'):char(c);
    }
    return key;
}
size_t textBytes(const std::string &s) { return sizeof(std::string)+s.size()+17; }
size_t metadataSize(const std::string &uri,const TrackMeta &m){
    size_t n=sizeof(TrackMeta)+textBytes(uri)+textBytes(m.name)+textBytes(m.artist)+textBytes(m.album)+textBytes(m.coverUrl)+128;
    n+=textBytes(m.albumLink.uri)+textBytes(m.albumLink.name);
    for(auto &a:m.artists)n+=sizeof(Link)+textBytes(a.uri)+textBytes(a.name);
    return n;
}
}
const char *librarySortLabel(LibrarySort mode){
    switch(mode){case LibrarySort::Ascending:return "A-Z";case LibrarySort::Descending:return "Z-A";case LibrarySort::Folder:return "Folder";default:return "Spotify order";}
}
void sortLibrary(std::vector<CatalogItem> &rows,LibrarySort mode){
    if(mode==LibrarySort::Spotify||rows.size()<2)return;
    size_t first=rows[0].uri=="spotify:collection:tracks"?1:0;
    std::vector<std::pair<std::string,size_t>> order;
    for(size_t i=first;i<rows.size();i++){
        std::string key=mode==LibrarySort::Folder?fold(rows[i].subtitle)+"\n":"";
        order.emplace_back(key+fold(rows[i].name),i);
    }
    std::stable_sort(order.begin(),order.end(),[mode](auto &a,auto &b){return mode==LibrarySort::Descending?a.first>b.first:a.first<b.first;});
    std::vector<CatalogItem> sorted;sorted.reserve(rows.size());
    if(first)sorted.push_back(std::move(rows[0]));
    for(auto &key:order)sorted.push_back(std::move(rows[key.second]));
    rows=std::move(sorted);
}
const std::vector<std::string> *BrowseCache::list(const std::string &uri,uint64_t now){
    for(auto it=lists_.begin();it!=lists_.end();++it)if(it->uri==uri){
        if(now>=it->until){listBytes_-=it->bytes;lists_.erase(it);return nullptr;}
        return &it->tracks;
    }
    return nullptr;
}
void BrowseCache::rememberList(const std::string &uri,const std::vector<std::string> &tracks,uint64_t now){
    for(auto it=lists_.begin();it!=lists_.end();++it)if(it->uri==uri){listBytes_-=it->bytes;lists_.erase(it);break;}
    size_t size=sizeof(List)+textBytes(uri);for(auto &track:tracks)size+=textBytes(track);
    if(size>ListLimit)return;
    while(!lists_.empty()&&(listBytes_+size>ListLimit||lists_.size()>=3)){listBytes_-=lists_.front().bytes;lists_.pop_front();}
    lists_.push_back({uri,tracks,now+120000000ULL,size});listBytes_+=size;
}
const TrackMeta *BrowseCache::metadata(const std::string &uri,uint64_t now){
    auto it=metadata_.find(uri);
    return it!=metadata_.end()&&now<it->second.until?&it->second.value:nullptr;
}
void BrowseCache::rememberMetadata(const std::string &uri,TrackMeta value,uint64_t now){
    size_t size=metadataSize(uri,value);if(size>MetadataLimit)return;
    auto it=metadata_.find(uri);
    if(it!=metadata_.end()){metadataBytes_-=it->second.bytes;it->second={std::move(value),now+300000000ULL,size};metadataBytes_+=size;}
    else{metadata_.emplace(uri,Metadata{std::move(value),now+300000000ULL,size});metadataOrder_.push_back(uri);metadataBytes_+=size;}
    while(metadataBytes_>MetadataLimit||metadata_.size()>256){
        auto oldest=metadata_.find(metadataOrder_.front());metadataBytes_-=oldest->second.bytes;metadata_.erase(oldest);metadataOrder_.pop_front();
    }
}
void BrowseCache::clear(){lists_.clear();metadata_.clear();metadataOrder_.clear();listBytes_=metadataBytes_=0;}
