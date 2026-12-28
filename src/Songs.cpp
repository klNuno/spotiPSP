#include "Songs.h"
#include "API.h"
#include <algorithm>
#include <cstring>

namespace {
const char Digits[]="0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
int digit(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='z'?c-'a'+10:c>='A'&&c<='Z'?c-'A'+36:-1;}
const char CoverBase[]="https://i.scdn.co/image/";
#ifdef SPOTIPSP_DEVKIT
const char DemoCover[]="demo:";                 // pictures beside the program
#endif
constexpr size_t CoverHead=sizeof(CoverBase)-1;
void packCover(const std::string &url,uint8_t *out){
    memset(out,0,20);
#ifdef SPOTIPSP_DEVKIT
    if(!url.compare(0,5,DemoCover)&&url.size()==10){out[0]=0xff;memcpy(out+1,url.data()+5,5);return;}
#endif
    if(url.size()!=CoverHead+40||url.compare(0,CoverHead,CoverBase)!=0)return;
    uint8_t bytes[20];
    for(size_t i=0;i<40;i++){
        char c=url[CoverHead+i];int v=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;if(v<0)return;
        bytes[i/2]=uint8_t(bytes[i/2]<<4|v);
    }
    memcpy(out,bytes,20);
}
// At most 255 bytes, never half a letter.
size_t cut(const std::string &s){
    size_t n=std::min<size_t>(s.size(),255);
    if(n<s.size())while(n&&(uint8_t(s[n])&0xc0)==0x80)n--;
    return n;
}
size_t slot(const SongId &id,size_t mask){return (id.w[0]^id.w[1]*2654435761u^id.w[3]>>7^id.w[3]*40503u)&mask;}
}
bool songId(const char *uri,size_t size,SongId &out){
    constexpr size_t Head=sizeof(SPOTIFY_TRACK_HEADER)-1;
    if(size!=Head+22||memcmp(uri,SPOTIFY_TRACK_HEADER,Head)!=0)return false;
    SongId id;
    for(size_t i=Head;i<size;i++){
        int d=digit(uri[i]);if(d<0)return false;
        uint64_t carry=unsigned(d);
        for(int k=3;k>=0;k--){carry+=uint64_t(id.w[k])*62;id.w[k]=uint32_t(carry);carry>>=32;}
        if(carry)return false;
    }
    out=id;return true;
}
std::string songUri(const SongId &id){
    char text[22];uint16_t half[8];
    for(int i=0;i<4;i++){half[2*i]=uint16_t(id.w[i]>>16);half[2*i+1]=uint16_t(id.w[i]);}
    for(int i=21;i>=0;i--){
        uint32_t rest=0;
        for(auto &h:half){uint32_t v=rest<<16|h;h=uint16_t(v/62);rest=v%62;}
        text[i]=Digits[rest];
    }
    std::string s;s.reserve(sizeof(SPOTIFY_TRACK_HEADER)+22);s=SPOTIFY_TRACK_HEADER;s.append(text,22);return s;
}
std::string coverOf(const TitleHead &title){
    auto cover=title.cover;
#ifdef SPOTIPSP_DEVKIT
    if(cover[0]==0xff&&!cover[6])return DemoCover+std::string(reinterpret_cast<const char*>(cover+1),5);
#endif
    if(std::all_of(cover,cover+20,[](uint8_t b){return !b;}))return "";
    std::string url;url.reserve(CoverHead+40);url=CoverBase;
    for(int i=0;i<20;i++){url+="0123456789abcdef"[cover[i]>>4];url+="0123456789abcdef"[cover[i]&15];}
    return url;
}
void appendTitle(std::string &out,const SongId &id,const TrackMeta &m){
    size_t n=cut(m.name),a=cut(m.artist),l=cut(m.album);
    TitleHead h{};h.id=id;h.ms=m.durationMs;packCover(m.coverUrl,h.cover);h.name=uint8_t(n);h.artist=uint8_t(a);h.album=uint8_t(l);
    size_t end=out.size()+h.bytes();
    out.append(reinterpret_cast<const char*>(&h),sizeof(h));out.append(m.name,0,n);out.append(m.artist,0,a);out.append(m.album,0,l);out.resize(end);
}
void appendGone(std::string &out,const SongId &id){
    TitleHead h{};h.id=id;h.flags=TitleHead::Gone;out.append(reinterpret_cast<const char*>(&h),sizeof(h));
}

const TitleHead **Titles::place(const SongId &id){
    size_t mask=table_.size()-1,i=slot(id,mask);
    while(table_[i]&&table_[i]->id!=id)i=(i+1)&mask;
    return &table_[i];
}
const TitleHead *Titles::find(const SongId &id) const {
    return table_.empty()?nullptr:*const_cast<Titles*>(this)->place(id);
}
void Titles::add(const char *data,size_t size){
    version++;
    while(size>=sizeof(TitleHead)){
        TitleHead h;memcpy(&h,data,sizeof(h));size_t n=h.bytes();if(n>size)return;
        if((count_+1)*4>table_.size()*3){
            std::vector<const TitleHead*> old(std::max<size_t>(256,table_.size()*2));old.swap(table_);
            for(auto t:old)if(t)*place(t->id)=t;
        }
        auto at=place(h.id);
        if(!*at||((*at)->flags&TitleHead::Gone&&!(h.flags&TitleHead::Gone))){
            if(used_+n>Block){blocks_.emplace_back(new char[Block]);used_=0;}
            char *to=blocks_.back().get()+used_;memcpy(to,data,n);used_+=n;
            if(!*at)count_++;
            *at=reinterpret_cast<const TitleHead*>(to);
        }
        data+=n;size-=n;
    }
}
void Titles::clear(){
    blocks_.clear();std::vector<const TitleHead*>().swap(table_);count_=0;used_=Block;version++;
}

const char *trackSortLabel(TrackSort mode){
    switch(mode){
    case TrackSort::Title:return "Title";
    case TrackSort::Artist:return "Artist";case TrackSort::Album:return "Album";
    case TrackSort::Added:return "Recently added";default:return "Custom order";
    }
}
unsigned foldNext(const unsigned char *&p,const unsigned char *end){
    unsigned c=*p++;
    if(c>='A'&&c<='Z')return c+32;
    if(c!=0xc3||p>=end||*p<0x80||*p>0xbf)return c;
    unsigned low=*p|0x20,out=0;
    if(low<=0xa5)out='a';else if(low==0xa7)out='c';else if(low>=0xa8&&low<=0xab)out='e';else if(low>=0xac&&low<=0xaf)out='i';
    else if(low==0xb1)out='n';else if((low>=0xb2&&low<=0xb6)||low==0xb8)out='o';else if(low>=0xb9&&low<=0xbc)out='u';
    else if(low==0xbd||*p==0xbf)out='y';
    if(!out)return c;
    p++;return out;
}
int foldCompare(const char *a,size_t an,const char *b,size_t bn){
    auto p=reinterpret_cast<const unsigned char*>(a),q=reinterpret_cast<const unsigned char*>(b);auto pe=p+an,qe=q+bn;
    while(p<pe&&q<qe){unsigned x=foldNext(p,pe),y=foldNext(q,qe);if(x!=y)return x<y?-1:1;}
    return p<pe?1:q<qe?-1:0;
}
const char *librarySortLabel(LibrarySort mode){
    switch(mode){case LibrarySort::Ascending:return "Alphabetical";case LibrarySort::Descending:return "Z to A";case LibrarySort::Folder:return "Folder";default:return "Custom order";}
}
void sortLibrary(std::vector<CatalogItem> &rows,LibrarySort mode){
    if(mode==LibrarySort::Spotify||rows.size()<2)return;
    auto compare=[](const std::string &a,const std::string &b){return foldCompare(a.data(),a.size(),b.data(),b.size());};
    std::stable_sort(rows.begin()+(rows[0].uri==LIKED_SONGS_URI?1:0),rows.end(),[&](const CatalogItem &a,const CatalogItem &b){
        if(mode==LibrarySort::Folder)if(int c=compare(a.subtitle,b.subtitle))return c<0;
        int c=compare(a.name,b.name);return mode==LibrarySort::Descending?c>0:c<0;
    });
}
std::vector<uint16_t> sortSongs(const std::vector<Song> &songs,const Titles &titles,TrackOrder order){
    std::vector<uint16_t> out(songs.size());
    for(size_t i=0;i<out.size();i++)out[i]=uint16_t(i);
    if(order.by==TrackSort::Added){
        std::sort(out.begin(),out.end(),[&](uint16_t a,uint16_t b){
            uint32_t x=songs[a].added,y=songs[b].added;if(x!=y)return order.reversed?x<y:x>y;
            return a<b;
        });
    }
    if(!order.needsTitles())return out;
    // The first four letters decide nearly every comparison without a look at the texts.
    struct Key { uint32_t start;uint16_t index;bool missing;const TitleHead *title; };
    auto text=[&](const TitleHead *t,size_t &n){
        const char *s=t->text();
        if(order.by==TrackSort::Title){n=t->name;return s;}
        s+=t->name;if(order.by==TrackSort::Artist){n=t->artist;return s;}
        n=t->album;return s+t->artist;
    };
    std::vector<Key> keys(songs.size());
    for(size_t i=0;i<keys.size();i++){
        auto t=titles.find(songs[i].id);Key &k=keys[i];k={0,uint16_t(i),!t||t->flags&TitleHead::Gone,t};if(k.missing)continue;
        size_t n;auto s=reinterpret_cast<const unsigned char*>(text(t,n));auto end=s+n;
        for(int c=0;c<4;c++)k.start=k.start<<8|(s<end?foldNext(s,end)&255:0);
    }
    std::sort(keys.begin(),keys.end(),[&](const Key &a,const Key &b){
        if(a.missing!=b.missing)return !a.missing;
        if(a.missing)return a.index<b.index;
        if(a.start!=b.start)return order.reversed?a.start>b.start:a.start<b.start;
        size_t an,bn;const char *x=text(a.title,an),*y=text(b.title,bn);
        if(int c=foldCompare(x,an,y,bn))return order.reversed?c>0:c<0;
        // Songs of one artist by title; those of one album keep their order.
        if(order.by==TrackSort::Artist)if(int c=foldCompare(a.title->text(),a.title->name,b.title->text(),b.title->name))return c<0;
        return a.index<b.index;
    });
    for(size_t i=0;i<out.size();i++)out[i]=keys[i].index;
    return out;
}

void Rows::clear(){
    std::vector<CatalogItem>().swap(items_);std::vector<Song>().swap(songs_);std::vector<uint16_t>().swap(order_);seen_.clear();titles_=nullptr;
}
void Rows::add(std::vector<CatalogItem> items){for(auto &i:items)items_.push_back(std::move(i));}
void Rows::show(std::vector<Song> songs,const Titles &titles,TrackOrder order){
    clear();if(songs.size()>Most)songs.resize(Most);
    songs_=std::move(songs);titles_=&titles;seen_.resize(16);sort(order);
}
void Rows::append(const std::vector<Song> &more,TrackOrder order){
    songs_.insert(songs_.end(),more.begin(),more.begin()+std::min(more.size(),Most-songs_.size()));sort(order);
}
void Rows::sort(TrackOrder order){if(titles_)order_=sortSongs(songs_,*titles_,order);for(auto &s:seen_)s.row=~0u;}
size_t Rows::rowOf(size_t source) const {
    if(!titles_)return source;
    auto at=std::find(order_.begin(),order_.end(),uint16_t(source));return at==order_.end()?0:size_t(at-order_.begin());
}
void Rows::move(size_t from,size_t to){
    if(from<to)std::rotate(songs_.begin()+from,songs_.begin()+from+1,songs_.begin()+to+1);
    else std::rotate(songs_.begin()+to,songs_.begin()+from,songs_.begin()+from+1);
    for(auto &s:seen_)s.row=~0u;
}
void Rows::remove(size_t row){
    songs_.erase(songs_.begin()+row);order_.pop_back();for(auto &s:seen_)s.row=~0u;
}
const CatalogItem &Rows::operator[](size_t row) const {
    if(!titles_)return items_[row];
    auto &s=seen_[row%seen_.size()];
    if(s.row==row&&(s.titles==titles_->version||(s.item.metadataReady&&!s.item.metadataUnavailable)))return s.item;
    auto &r=s.item;r=CatalogItem();s.row=uint32_t(row);s.titles=titles_->version;
    r.uri=songUri(song(row).id);r.sourceIndex=order_[row];
    if(auto t=titles_->find(song(row).id)){
        r.metadataReady=true;r.metadataUnavailable=t->flags&TitleHead::Gone;
        r.name.assign(t->text(),t->name);r.subtitle.assign(t->text()+t->name,t->artist);r.album.name.assign(t->text()+t->name+t->artist,t->album);
        r.imageUrl=coverOf(*t);r.durationMs=t->ms;
        if(r.metadataUnavailable)r.name="No longer available";
    }
    return r;
}
std::vector<SongId> Rows::ids() const {
    std::vector<SongId> out;
    if(titles_){out.reserve(order_.size());for(auto i:order_)out.push_back(songs_[i].id);return out;}
    for(auto &i:items_){SongId id;if(i.kind!=CatalogItem::TRACK||!songId(i.uri,id))break;out.push_back(id);}
    return out;
}
