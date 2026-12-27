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
    switch(mode){case LibrarySort::Ascending:return "Alphabetical";case LibrarySort::Descending:return "Z to A";case LibrarySort::Folder:return "Folder";default:return "Custom order";}
}
void sortLibrary(std::vector<CatalogItem> &rows,LibrarySort mode){
    if(mode==LibrarySort::Spotify||rows.size()<2)return;
    size_t first=rows[0].uri=="spotify:collection:tracks"?1:0;
    std::vector<std::pair<std::string,size_t>> order;
    for(size_t i=first;i<rows.size();i++){
        std::string key=mode==LibrarySort::Folder?fold(rows[i].subtitle)+"\n":"";
        order.emplace_back(key+fold(rows[i].name),i);
    }
    std::sort(order.begin(),order.end(),[mode](auto &a,auto &b){
        if(a.first!=b.first)return mode==LibrarySort::Descending?a.first>b.first:a.first<b.first;
        return a.second<b.second;
    });
    std::vector<CatalogItem> sorted;sorted.reserve(rows.size());
    if(first)sorted.push_back(std::move(rows[0]));
    for(auto &key:order)sorted.push_back(std::move(rows[key.second]));
    rows=std::move(sorted);
}
const char *trackSortLabel(TrackSort mode){
    switch(mode){case TrackSort::TitleAscending:return "Title";case TrackSort::TitleDescending:return "Title, Z to A";case TrackSort::Artist:return "Artist";default:return "Custom order";}
}
void sortTracks(std::vector<CatalogItem> &rows,TrackSort mode){
    if(mode==TrackSort::Spotify){
        if(rows.size()<2)return;
        std::vector<size_t> order(rows.size());
        for(size_t i=0;i<rows.size();i++)order[i]=i;
        std::sort(order.begin(),order.end(),[&](size_t a,size_t b){
            return rows[a].sourceIndex!=rows[b].sourceIndex?rows[a].sourceIndex<rows[b].sourceIndex:a<b;
        });
        std::vector<CatalogItem> sorted;sorted.reserve(rows.size());
        for(size_t i:order)sorted.push_back(std::move(rows[i]));
        rows=std::move(sorted);
        return;
    }
    struct Key {std::string artist,title;size_t index;bool missing;};
    std::vector<Key> order;order.reserve(rows.size());
    for(size_t i=0;i<rows.size();i++)order.push_back({mode==TrackSort::Artist?fold(rows[i].subtitle):"",fold(rows[i].name),i,!rows[i].metadataReady||rows[i].metadataUnavailable});
    std::sort(order.begin(),order.end(),[&](auto &a,auto &b){
        if(a.missing!=b.missing)return !a.missing;
        if(a.artist!=b.artist)return a.artist<b.artist;
        if(a.title!=b.title)return mode==TrackSort::TitleDescending?a.title>b.title:a.title<b.title;
        return rows[a.index].sourceIndex<rows[b.index].sourceIndex;
    });
    std::vector<CatalogItem> sorted;sorted.reserve(rows.size());
    for(auto &key:order)sorted.push_back(std::move(rows[key.index]));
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
static const std::string CoverBase="https://i.scdn.co/image/";
bool BrowseCache::pack(const std::string &url,Cover &out){
    out={};if(url.empty())return true;
    if(url.size()!=CoverBase.size()+2*out.size()||url.compare(0,CoverBase.size(),CoverBase)!=0)return false;
    for(size_t i=0;i<2*out.size();i++){
        char c=url[CoverBase.size()+i];int v=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;if(v<0)return false;
        out[i/2]=uint8_t(out[i/2]<<4|v);
    }
    return true;
}
std::string BrowseCache::unpack(const Cover &cover){
    if(cover==Cover{})return "";
    std::string url=CoverBase;for(uint8_t b:cover){url+="0123456789abcdef"[b>>4];url+="0123456789abcdef"[b&15];}
    return url;
}
bool BrowseCache::restoreTitles(const std::string &uri,std::vector<CatalogItem> &rows,uint64_t now){
    if(uri!=titlesUri_||now>=titlesUntil_||rows.size()!=titles_.size())return false;
    for(auto &t:titles_)if(t.index>=rows.size()||rows[t.index].uri!=t.uri)return false;
    for(auto &t:titles_){auto &r=rows[t.index];r.name=t.name;r.subtitle=t.artist;r.imageUrl=unpack(t.cover);r.durationMs=t.durationMs;r.metadataReady=true;r.metadataUnavailable=t.unavailable;}
    return true;
}
void BrowseCache::rememberTitles(const std::string &uri,const std::vector<CatalogItem> &rows,uint64_t now){
    if(uri.empty())return;
    size_t bytes=textBytes(uri);
    for(auto &r:rows){if(!r.metadataReady)return;bytes+=sizeof(Title)+textBytes(r.uri)+textBytes(r.name)+textBytes(r.subtitle)-3*sizeof(std::string);}
    if(bytes>TitleLimit)return;
    std::vector<Title> fresh;fresh.reserve(rows.size());
    for(auto &r:rows){
        Cover cover;if(!pack(r.imageUrl,cover))return;          // it could not be given back
        fresh.push_back({r.uri,r.name,r.subtitle,cover,r.sourceIndex,r.durationMs,r.metadataUnavailable});
    }
    titles_=std::move(fresh);
    titlesUri_=uri;titlesUntil_=now+300000000ULL;titleBytes_=bytes;
}
void BrowseCache::clear(){lists_.clear();metadata_.clear();metadataOrder_.clear();std::vector<Title>().swap(titles_);titlesUri_.clear();listBytes_=metadataBytes_=titleBytes_=0;}
