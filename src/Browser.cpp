#include "Browser.h"
#include "ListStore.h"
#include "Proto.h"
#include "Utils.h"
#include <SpircController.h>
#include <curl/curl.h>
#include <cJSON.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

static PbField field(const std::string &s){return {reinterpret_cast<const uint8_t*>(s.data()),s.size()};}
static std::string stringField(PbField p,int n){
    std::string out;
    pbForEach(p,[&](int f,int wt,uint64_t,PbField b){if(f==n&&wt==2){out.assign(reinterpret_cast<const char*>(b.first),b.second);return false;}return true;});
    return out;
}
// Its name, and the addresses of its own picture, the small and the large one.
static void describe(PbField attributes,CatalogItem &r){
    bool hasName=false;std::string plain;
    pbForEach(attributes,[&](int f,int wt,uint64_t,PbField b){
        if(wt!=2)return;
        if(f==1&&!hasName){r.name.assign(reinterpret_cast<const char*>(b.first),b.second);hasName=true;}
        else if(f==3&&b.second==20){plain="https://i.scdn.co/image/";char hex[3];for(size_t i=0;i<20;i++){snprintf(hex,sizeof(hex),"%02x",b.first[i]);plain+=hex;}}
        else if(f==13){
            PbField u{nullptr,0},sz{nullptr,0};
            pbForEach(b,[&](int pf,int pwt,uint64_t,PbField pb){
                if(pf==1&&pwt==2&&!sz.first)sz=pb;
                else if(pf==2&&pwt==2&&!u.first)u=pb;
                return !sz.first||!u.first;
            });
            bool isSmall=sz.second==5&&memcmp(sz.first,"small",5)==0;
            bool isXlarge=sz.second==6&&memcmp(sz.first,"xlarge",6)==0;
            if(r.imageUrl.empty()||isSmall){if(u.first)r.imageUrl.assign(reinterpret_cast<const char*>(u.first),u.second);else r.imageUrl.clear();}
            if(!isSmall&&!isXlarge){if(u.first)r.largeUrl.assign(reinterpret_cast<const char*>(u.first),u.second);else r.largeUrl.clear();}
        }
    });
    if(r.imageUrl.empty())r.imageUrl=plain;
}
static CatalogItem item(std::string uri,std::string name,CatalogItem::Kind kind=CatalogItem::TRACK){CatalogItem i;i.uri=std::move(uri);i.name=std::move(name);i.kind=kind;return i;}
static std::vector<Song> songsOf(const std::vector<std::string> &uris){
    std::vector<Song> out;out.reserve(uris.size());
    for(auto &u:uris){Song s;if(songId(u,s.id))out.push_back(s);}
    return out;
}
static std::vector<Song> songsOf(const std::vector<SongId> &ids){std::vector<Song> out(ids.size());for(size_t i=0;i<ids.size();i++)out[i].id=ids[i];return out;}
static std::vector<SongId> idsOf(const std::vector<Song> &songs){std::vector<SongId> out(songs.size());for(size_t i=0;i<songs.size();i++)out[i]=songs[i].id;return out;}
// The list as Spotify has it now, with the order it had here. Worker thread.
static TrackOrder keep(const std::string &file,const std::vector<Song> &songs){
    TrackOrder order;std::vector<Song> old;
    if(!ListStore::read(file,old,order)||old!=songs)ListStore::write(file,songs,order);
    return order;
}
// Liked Songs come in pages of 200. Between two of them other requests pass.
struct LikedPages { std::vector<Song> songs;std::string next;uint64_t began=0;bool shown=false; };

Browser::Browser(Runtime &r):runtime(r){
    r.queueMoves=[this](int by){moveQueue(by);};
    r.queueTaken=[this](std::vector<std::string> uris,int index){
        std::vector<SongId> ids;int at=0;
        for(int i=0;i<int(uris.size());i++){SongId id;if(!songId(uris[i],id))continue;if(i<=index)at=int(ids.size());ids.push_back(id);}
        playingQueue=std::move(ids);playingOrder=playingQueue;playingContext.clear();playingTitle.clear();queueOffset=0;lastIndex=at;addedFrom=addedEnd=0;asked=false;
        if(isQueue)showQueue();
    };
}
// Every change of list goes through here: what was asked for the old one is dropped.
unsigned Browser::leave(Past past){
    View v;v.title=title;v.context=context;v.about=about;v.query=query;v.file=file;v.order=order;v.selected=selected;v.searchKind=searchKind;v.total=total;v.isSearch=isSearch;v.isArtist=isArtist;
    if(isLibrary&&selected>=0&&selected<int(rows.size()))librarySelection=rows[selected].uri;
    if(past==Past::Add&&!isLibrary&&!isQueue&&!busy){v.rows=std::move(rows);history.push_back(std::move(v));}
    else if(isSearch&&!busy&&!rows.empty()){v.rows=std::move(rows);search_=std::move(v);}
    if(past==Past::Forget){
        // Results left with an artist or an album open stay available too.
        for(auto &h:history)if(h.isSearch)search_=std::move(h);
        history.clear();
    }
    busy=titlesBusy=isLibrary=isSearch=isQueue=isArtist=chosen=scanned=false;selected=total=moved=0;page++;
    rows=Rows();context.clear();error.clear();file.clear();order={};titled=cursor=0;titleFailures=0;nextTitles=0;
    return ++generation;
}
void Browser::show(View v){
    title=std::move(v.title);context=std::move(v.context);about=std::move(v.about);query=std::move(v.query);file=std::move(v.file);rows=std::move(v.rows);order=v.order;
    selected=v.selected;searchKind=v.searchKind;total=v.total;isSearch=v.isSearch;isArtist=v.isArtist;chosen=true;countTitles();
}
bool Browser::back(){
    if(history.empty()){if(isLibrary)return false;library();return true;}
    View v=std::move(history.back());history.pop_back();leave(Past::Keep);show(std::move(v));return true;
}
bool Browser::reopenSearch(){
    if(search_.rows.empty())return false;
    leave();View v=std::move(search_);search_=View();show(std::move(v));return true;
}
void Browser::loadSettings(){
    if(settingsLoaded)return;settingsLoaded=true;
    // The new file waits under its own name when the console goes off between the two.
    FILE *f=fopen("browser-settings.json","rb");if(!f)f=fopen("browser-settings.tmp","rb");if(!f)return;
    char buf[2048]={0};fread(buf,1,sizeof(buf)-1,f);fclose(f);
    auto json=cJSON_Parse(buf);auto mode=cJSON_GetObjectItem(json,"library_sort");
    if(cJSON_IsNumber(mode)&&mode->valueint>=0&&mode->valueint<int(LibrarySort::Count))
        librarySort=static_cast<LibrarySort>(mode->valueint);
    shuffled=cJSON_IsTrue(cJSON_GetObjectItem(json,"shuffle"));light=cJSON_IsTrue(cJSON_GetObjectItem(json,"light"));
    mode=cJSON_GetObjectItem(json,"repeat");
    if(cJSON_IsNumber(mode)&&mode->valueint>=RepeatOff&&mode->valueint<=RepeatTrack)repeat=mode->valueint;
    auto when=cJSON_GetObjectItem(json,"recent_at");
    cJSON *uri;cJSON_ArrayForEach(uri,cJSON_GetObjectItem(json,"recent"))if(cJSON_IsString(uri)&&recent.size()<RecentCount){
        auto at=cJSON_GetArrayItem(when,int(recent.size()));recent.push_back({uri->valuestring,at?uint32_t(at->valuedouble):0});
    }
    mode=cJSON_GetObjectItem(json,"sleep_after");if(cJSON_IsNumber(mode)&&mode->valueint>=0&&mode->valueint<=60)idleMinutes=mode->valueint;
    auto levels=cJSON_GetObjectItem(json,"equalizer");
    for(int i=0;i<Equalizer::Bands;i++)if(auto level=cJSON_GetArrayItem(levels,i))tones[i]=int8_t(std::clamp(level->valueint,-Equalizer::Most,Equalizer::Most));
    cJSON_Delete(json);
}
void Browser::saveSettings(){
    FILE *f=fopen("browser-settings.tmp","wb");bool saved=false;
    if(f){
        std::string played,at,levels;
        for(auto &p:recent){played+=(played.empty()?"\"":",\"")+p.uri+"\"";at+=(at.empty()?"":",")+std::to_string(p.at);}
        for(int level:tones)levels+=(levels.empty()?"":",")+std::to_string(level);
        bool written=fprintf(f,"{\"library_sort\":%d,\"shuffle\":%s,\"light\":%s,\"repeat\":%d,\"sleep_after\":%d,\"equalizer\":[%s],\"recent\":[%s],\"recent_at\":[%s]}\n",int(librarySort),shuffled?"true":"false",light?"true":"false",repeat,idleMinutes,levels.c_str(),played.c_str(),at.c_str())>0;
        saved=fclose(f)==0&&written;
        if(saved){remove("browser-settings.json");saved=rename("browser-settings.tmp","browser-settings.json")==0;}
    }
    if(!saved)error="Could not save your settings. Check the memory stick.";
}

// ---- The library

void Browser::showLibrary(){
    auto sorted=libraryRows;sortLibrary(sorted,librarySort);rows.show(std::move(sorted));selected=0;
    for(size_t i=0;i<rows.size();i++)if(rows[i].uri==librarySelection){selected=int(i);chosen=true;break;}
}
void Browser::sortLibraryBy(LibrarySort mode){
    if(!isLibrary||busy||mode==librarySort)return;
    if(selected>=0&&selected<int(rows.size()))librarySelection=rows[selected].uri;
    librarySort=mode;showLibrary();saveSettings();
}
void Browser::library(bool force){
    loadSettings();
    leave();title="Library";isLibrary=true;
    if(force){libraryRows.clear();libraryFetched=0;libraryVersion++;kept_.clear();}
    else if(libraryRows.empty()&&ListStore::readLibrary(runtime.api.user(),libraryRows)){ListStore::readLibrary(runtime.api.user(),homeRows,"home");libraryVersion++;}
    if(!libraryRows.empty())showLibrary();
    if(libraryFetched&&nowMicros()-libraryFetched<120000000ULL)return;
    // What the memory stick remembers stays on screen meanwhile.
    busy=libraryRows.empty();if(libraryBusy)return;
    libraryBusy=true;
    runtime.net.post([this]{
        auto res=runtime.api.get_rootlist();std::vector<CatalogItem> list;
        list.push_back(item(LIKED_SONGS_URI,"Liked Songs",CatalogItem::PLAYLIST));
        auto contents=pbLenFields(field(res.body),5);
        if(!contents.empty()){
            auto entries=pbLenFields(contents[0],3),meta=pbLenFields(contents[0],4);size_t pi=0;
            std::vector<std::string> folders;
            for(size_t j=0;j<entries.size()&&list.size()<5000;j++){
                auto uri=stringField(entries[j],1);
                if(uri.find("spotify:start-group:")==0){
                    auto pos=uri.find(':',20);std::string encoded=pos==std::string::npos?"Folder":uri.substr(pos+1);
                    std::replace(encoded.begin(),encoded.end(),'+',' ');int n=0;char *s=curl_easy_unescape(nullptr,encoded.c_str(),0,&n);
                    folders.push_back(s?std::string(s,n):encoded);curl_free(s);continue;
                }
                if(uri.find("spotify:end-group:")==0){if(!folders.empty())folders.pop_back();continue;}
                if(uri.find(SPOTIFY_PLAYLIST_HEADER)!=0)continue;
                size_t m=meta.size()==entries.size()?j:pi++;auto row=item(uri,"",CatalogItem::PLAYLIST);
                if(m<meta.size()){
                    bool hasSongs=false,hasAttrs=false;
                    pbForEach(meta[m],[&](int f,int wt,uint64_t v,PbField b){
                        if(f==3&&wt==0&&!hasSongs){row.size=int(v);hasSongs=true;}
                        else if(f==2&&wt==2&&!hasAttrs){hasAttrs=true;describe(b,row);}
                        return !hasSongs||!hasAttrs;
                    });
                }
                if(row.name.empty())row.name="Playlist "+std::to_string(list.size());
                for(auto &s:folders){if(!row.subtitle.empty())row.subtitle+=" / ";row.subtitle+=s;}
                list.push_back(std::move(row));
            }
        }
        logLine("library HTTP=%ld rows=%u",res.status,unsigned(list.size()));
        if(res.ok())ListStore::writeLibrary(runtime.api.user(),list);
        runtime.net.deliver([this,list=std::move(list),ok=res.ok()]()mutable{
            libraryBusy=false;
            if(ok){
                libraryRows=std::move(list);libraryFetched=nowMicros();libraryVersion++;
                if(!isLibrary)return;
                if(selected<int(rows.size()))librarySelection=rows[selected].uri;
                int before=selected;busy=false;showLibrary();moved+=chosen?selected-before:0;if(!chosen)selected=0;
            }else if(isLibrary){
                if(busy){busy=false;rows.show(std::move(list));}
                error="Your library did not arrive. Reload it in Settings.";
            }
        });
    });
}

// What was played on the phone comes first here too, when it was the last.
void Browser::loadHome(bool idle){
    if(runtime.status<3||!libraryFetched||homeBusy||(!unnamed&&nowMicros()<homeNext)||!spare(idle))return;
    if(unnamed){nameHome();return;}
    homeBusy=true;
    runtime.net.post([this]{
        auto res=runtime.api.get_recently_played();auto lists=parseRecentlyPlayed(res.body);
        logLine("recently played HTTP=%ld lists=%u",res.status,unsigned(lists.size()));
        runtime.net.deliver([this,lists=std::move(lists),ok=res.ok()]{
            homeBusy=false;unnamed=true;homeNext=nowMicros()+(ok?600:120)*1000000ULL;
            auto now=mergePlayed(recent,lists,RecentCount);
            if(!std::equal(now.begin(),now.end(),recent.begin(),recent.end(),[](const Played &a,const Played &b){return a.uri==b.uri;})){recent=std::move(now);libraryVersion++;saveSettings();}
        });
    });
}
static const CatalogItem *among(const std::vector<CatalogItem> &rows,const std::string &uri){
    auto at=std::find_if(rows.begin(),rows.end(),[&](const CatalogItem &r){return r.uri==uri;});return at==rows.end()?nullptr:&*at;
}
// The names and the pictures of those the library does not have. The albums and
// the artists come together, a playlist with all of its songs: one at a time.
void Browser::nameHome(){
    std::vector<CatalogItem> wanted;unnamed=false;
    for(auto &p:recent)if(!among(libraryRows,p.uri)&&!among(homeRows,p.uri)&&std::find(nameless.begin(),nameless.end(),p.uri)==nameless.end())
        wanted.push_back(item(p.uri,"",p.uri.find(":album:")!=std::string::npos?CatalogItem::ALBUM:p.uri.find(":artist:")!=std::string::npos?CatalogItem::ARTIST:CatalogItem::PLAYLIST));
    if(wanted.empty())return;
    auto lists=std::stable_partition(wanted.begin(),wanted.end(),[](const CatalogItem &r){return r.kind!=CatalogItem::PLAYLIST;});
    wanted.erase(lists==wanted.begin()?lists+1:lists,wanted.end());homeBusy=true;
    std::vector<std::string> asked;for(auto &r:wanted)asked.push_back(r.uri);
    runtime.net.post([this,wanted=std::move(wanted)]()mutable{
        bool answered=true;
        for(auto kind:{CatalogItem::ALBUM,CatalogItem::ARTIST}){
            std::vector<std::string> uris;for(auto &r:wanted)if(r.kind==kind)uris.push_back(r.uri);
            if(uris.empty())continue;
            auto res=runtime.api.get_extended(uris,kind==CatalogItem::ALBUM?EXT_ALBUM_V4:EXT_ARTIST_V4);answered&=res.ok();
            auto entities=parseExtendedEntities(res.body);
            for(auto &r:wanted){
                AlbumMeta m;if(r.kind!=kind||!parseAlbumMeta(entities[r.uri],&m))continue;
                r.name=m.name;r.imageUrl=m.coverUrl;r.subtitle=kind==CatalogItem::ARTIST?"Artist":m.artists.empty()?"":m.artists[0].name;
            }
        }
        if(auto &r=wanted[0];r.kind==CatalogItem::PLAYLIST){
            auto res=runtime.api.get_playlist(r.uri.substr(17));answered&=res.ok()||res.status==403||res.status==404;
            pbForEach(field(res.body),[&](int f,int wt,uint64_t v,PbField b){
                if(f==2&&wt==0)r.size=int(v);
                if(f==3&&wt==2)::describe(b,r);
                return f<3;
            });
        }
        runtime.net.deliver([this,answered,wanted=std::move(wanted)]()mutable{
            homeBusy=false;bool any=false;unnamed=answered;
            for(auto &r:wanted){
                if(r.name.empty()){if(answered)nameless.push_back(r.uri);}
                else if(!among(homeRows,r.uri)){homeRows.push_back(std::move(r));any=true;}
            }
            if(any){libraryVersion++;saveHome();}
        });
    },false,[this,asked=std::move(asked)]{
        // One too large for this console must not hold back the others.
        homeBusy=false;unnamed=true;nameless.insert(nameless.end(),asked.begin(),asked.end());
    });
}
void Browser::saveHome(){
    homeRows.erase(std::remove_if(homeRows.begin(),homeRows.end(),[&](const CatalogItem &r){return std::none_of(recent.begin(),recent.end(),[&](const Played &p){return p.uri==r.uri;});}),homeRows.end());
    runtime.net.post([this,rows=homeRows]{ListStore::writeLibrary(runtime.api.user(),rows,"home");});
}
void Browser::jobLost(){
    titlesBusy=libraryBusy=likedBusy=homeBusy=false;liked_.reset();likedNext=homeNext=nowMicros()+60000000;nextTitles=nowMicros()+10000000;
    if(busy){busy=false;error="Not enough memory for this list.";}
}

// ---- A list of songs

const Browser::Kept *Browser::kept(const std::string &uri){
    for(auto &k:kept_)if(k.uri==uri&&nowMicros()-k.at<120000000ULL)return &k;
    return nullptr;
}
void Browser::remember(const std::string &uri,std::vector<Song> songs,TrackOrder with){
    for(auto k=kept_.begin();k!=kept_.end();++k)if(k->uri==uri){kept_.erase(k);break;}
    size_t all=songs.size();for(auto &k:kept_)all+=k.songs.size();
    while(!kept_.empty()&&(kept_.size()>=4||all>12000)){all-=kept_.front().songs.size();kept_.pop_front();}
    kept_.push_back({uri,std::move(songs),with,nowMicros()});
}
void Browser::countTitles(){titled=0;cursor=0;for(size_t i=0;i<rows.size();i++)titled+=rows.title(i)!=nullptr;}
void Browser::showSongs(std::vector<Song> songs){
    rows.show(std::move(songs),titles,order);busy=false;countTitles();
}
// The list on screen came from the memory stick, or grows as pages arrive.
void Browser::refresh(std::vector<Song> songs){
    if(songs==rows.list())return;
    SongId here;if(selected<int(rows.size()))here=rows.song(selected).id;
    int before=selected;
    rows.show(std::move(songs),titles,order);countTitles();selected=0;
    if(!chosen)return;
    // The chosen song, the nearest one where it appears twice.
    int best=-1;for(int i=0;i<int(rows.size());i++)if(rows.song(i).id==here&&(best<0||abs(i-before)<abs(best-before)))best=i;
    selected=best>=0?best:std::min(before,std::max(0,int(rows.size())-1));moved+=selected-before;
}
void Browser::sortRows(){
    size_t source=selected<int(rows.size())?rows.source(selected):0;int before=selected;
    rows.sort(order);cursor=0;if(!chosen)return;
    selected=int(rows.rowOf(source));moved+=selected-before;
}
std::vector<TrackSort> Browser::orders() const {
    // Liked Songs have no order of their own: the last added first.
    if(context==LIKED_SONGS_URI)return {TrackSort::Added,TrackSort::Title,TrackSort::Artist,TrackSort::Album};
    if(about.kind==CatalogItem::ALBUM)return {TrackSort::Custom,TrackSort::Title,TrackSort::Artist};
    return {TrackSort::Custom,TrackSort::Added,TrackSort::Title,TrackSort::Artist,TrackSort::Album};
}
TrackSort Browser::orderShown() const {return context==LIKED_SONGS_URI&&order.by==TrackSort::Custom?TrackSort::Added:order.by;}
void Browser::sortBy(TrackSort by){
    if(!sorts())return;
    order={by,by==orderShown()&&by!=TrackSort::Custom&&!order.reversed};error.clear();
    selected=0;chosen=false;rows.sort(order);cursor=0;nextTitles=0;page++;
    ListStore::setOrder(file,order);
    for(auto &k:kept_)if(k.uri==context)k.order=order;
}
void Browser::failed(){
    if(rows.empty()){busy=false;error="This list did not arrive. Go back and open it again.";}
    else error="No answer. This is the list as you last saw it.";
}
// One page of Liked Songs. loadLikes() asks for the next one: whoever left the
// list meanwhile does not wait behind it.
void Browser::readLiked(){
    // A list on screen stays until this one is whole.
    if(!liked_){liked_=std::make_shared<LikedPages>();liked_->began=nowMicros();liked_->shown=context==LIKED_SONGS_URI&&!rows.empty();}
    likedBusy=true;
    runtime.net.post([this,pages=liked_]{
        auto res=runtime.api.get_liked_page(pages->next,200);logLine("liked page HTTP=%ld bytes=%u",res.status,unsigned(res.body.size()));
        if(!res.ok()){
            runtime.net.deliver([this]{likedBusy=false;liked_.reset();likedNext=nowMicros()+60000000;if(context==LIKED_SONGS_URI)failed();});return;
        }
        std::vector<Song> fresh;std::string token;
        pbForEach(field(res.body),[&](int f,int wt,uint64_t,PbField b){
            if(f==2&&wt==2&&token.empty())token=pbString(b);
            if(f!=1||wt!=2)return;
            Song s;bool removed=false,song=false;
            pbForEach(b,[&](int ef,int ewt,uint64_t v,PbField e){
                if(ef==1&&ewt==2)song=songId(reinterpret_cast<const char*>(e.first),e.second,s.id);
                else if(ef==2&&ewt==0)s.added=uint32_t(v);
                else if(ef==3&&ewt==0)removed=v;
            });
            if(song&&!removed)fresh.push_back(s);
        });
        runtime.net.deliver([this,pages,fresh=std::move(fresh),token=std::move(token)]()mutable{
            likedBusy=false;auto &songs=pages->songs;songs.insert(songs.end(),fresh.begin(),fresh.end());
            bool more=!token.empty()&&token!=pages->next&&songs.size()<Rows::Most,here=context==LIKED_SONGS_URI;
            if(songs.size()>Rows::Most)songs.resize(Rows::Most);
            pages->next=std::move(token);
            if(more){
                // Nothing was on screen: the first songs are, the others join them.
                if(here&&!pages->shown){refresh(songs);busy=false;}
                return;
            }
            likedRead=true;liked_.reset();likes.correct(songs,pages->began);likes.set(songs);
            if(here){refresh(songs);busy=false;}
            runtime.net.post([this,pages]{
                auto order=keep(ListStore::fileOf(LIKED_SONGS_URI,runtime.api.user()),pages->songs);
                runtime.net.deliver([this,pages,order]{
                    // An order chosen meanwhile had no file to go to.
                    bool here=context==LIKED_SONGS_URI;if(here)ListStore::setOrder(file,this->order);
                    // A heart pressed since went to the file before this list did.
                    if(likes.correct(pages->songs,pages->began))runtime.net.post([this,songs=pages->songs]{keep(ListStore::fileOf(LIKED_SONGS_URI,runtime.api.user()),songs);});
                    remember(LIKED_SONGS_URI,std::move(pages->songs),here?this->order:order);
                });
            });
        });
    });
}
bool Browser::spare(bool idle){
    return idle&&!busy&&!titlesBusy&&!libraryBusy&&(!runtime.audio||runtime.model.isPaused()||runtime.audio->buffered()>=128*1024);
}
void Browser::loadLikes(bool idle){
    if(runtime.status<3)return;
    if(!likedOnStick){
        likedOnStick=true;
        runtime.net.post([this]{
            std::vector<Song> songs;TrackOrder order;bool ok=ListStore::read(ListStore::fileOf(LIKED_SONGS_URI,runtime.api.user()),songs,order);
            runtime.net.deliver([this,ok,songs=std::move(songs)]{if(ok&&!likes.known())likes.set(songs);});
        });
    }
    // The library first, but whoever looks at the songs does not wait for it.
    bool here=liked_&&context==LIKED_SONGS_URI;if(likedBusy||(!libraryFetched&&!here))return;
    if(liked_?here||spare(idle):!likedRead&&nowMicros()>=likedNext&&spare(idle))readLiked();
}
void Browser::like(const std::string &uri){
    SongId id;if(!songId(uri,id))return;
    if(!likes.known()){if(tell)tell("Your Liked Songs are still on their way.");return;}
    bool on=!likes.has(id);
    if(likes.press(id,on,uint32_t(time(nullptr))))sendLike(id,on);
    if(tell)tell(on?"Added to Liked Songs":"Removed from Liked Songs");
}
void Browser::sendLike(const SongId &id,bool on){
    uint32_t added=uint32_t(time(nullptr));
    auto answered=[this,id,on,added](bool ok){
        auto outcome=likes.answer(id,ok,nowMicros());
        if(outcome==Likes::Again)sendLike(id,!on);
        if(outcome==Likes::Failed&&tell)tell(on?"No answer: this song was not added.":"No answer: this song was not removed.");
        if(!ok)return;
        for(auto &k:kept_)if(k.uri==LIKED_SONGS_URI)Likes::change(k.songs,id,on,added);
        if(context==LIKED_SONGS_URI&&!busy){auto songs=rows.list();Likes::change(songs,id,on,added);refresh(std::move(songs));}
    };
    runtime.net.post([this,id,on,added,answered]{
        auto res=runtime.api.set_liked(songUri(id),on,added);logLine("like=%d HTTP=%ld",on,res.status);
        if(res.ok())try{
            std::vector<Song> songs;TrackOrder order;auto file=ListStore::fileOf(LIKED_SONGS_URI,runtime.api.user());
            if(ListStore::read(file,songs,order)){Likes::change(songs,id,on,added);ListStore::write(file,songs,order);}
        }catch(const std::exception &e){logLine("like not kept here: %s",e.what());}      // Spotify has it all the same
        runtime.net.deliver([answered,ok=res.ok()]{answered(ok);});
    },true,[answered]{answered(false);});
}
void Browser::open(CatalogItem entry){
    if(entry.kind==CatalogItem::TRACK)return;
    unsigned gen=leave(Past::Add);busy=true;isArtist=entry.kind==CatalogItem::ARTIST;
    title=entry.name;context=entry.uri;about=entry;
    if(titles.bytes()>titles.limit/2)titles.clear();
    if(!isArtist){
        file=ListStore::fileOf(context,runtime.api.user());
        std::vector<Song> songs;
        if(auto k=kept(context)){order=k->order;showSongs(k->songs);return;}
        if(ListStore::read(file,songs,order))showSongs(std::move(songs));
    }
    if(context==LIKED_SONGS_URI){
        // Some of it may have been read already, for the hearts.
        if(!liked_)readLiked();
        liked_->shown=!busy;if(busy&&!liked_->songs.empty())showSongs(liked_->songs);
        return;
    }
    runtime.net.post([this,gen,entry,file=file]{
        if(gen!=generation.load())return;
        std::vector<Song> songs;std::vector<CatalogItem> list;bool ok=false;uint64_t began=nowMicros();size_t bytes=0;
        if(entry.kind==CatalogItem::PLAYLIST){
            auto res=runtime.api.get_playlist(entry.uri.substr(17));ok=res.ok();bytes=res.body.size();
            pbForEach(field(res.body),[&](int f,int wt,uint64_t,PbField c){
                if(f!=5||wt!=2)return true;
                pbForEach(c,[&](int ef,int ewt,uint64_t,PbField p){
                    if(ef!=3||ewt!=2)return true;
                    Song s;bool song=false;
                    pbForEach(p,[&](int uf,int uwt,uint64_t,PbField b){
                        if(uf==1&&uwt==2)song=songId(reinterpret_cast<const char*>(b.first),b.second,s.id);
                        // When it was added, in milliseconds.
                        else if(uf==2&&uwt==2)pbForEach(b,[&](int af,int awt,uint64_t v,PbField){if(af==2&&awt==0)s.added=uint32_t(v/1000);return af!=2;});
                    });
                    if(song)songs.push_back(s);
                    return songs.size()<Rows::Most;
                });
                return false;
            });
            if(ok)keep(file,songs);
        }else if(entry.kind==CatalogItem::ALBUM){
            auto res=runtime.api.get_extended({entry.uri},EXT_ALBUM_V4);auto entities=parseExtendedEntities(res.body);AlbumMeta album;
            ok=res.ok()&&parseAlbumMeta(entities[entry.uri],&album);songs=songsOf(album.trackUris);
        }else{
            auto res=runtime.api.artist_overview(entry.uri);ArtistInfo artist;ok=res.ok()&&parseArtistOverview(res.body,&artist);
            list=std::move(artist.sections[AS_POPULAR].items);
            for(int s:{AS_ALBUMS,AS_SINGLES})for(auto &i:artist.sections[s].items)list.push_back(std::move(i));
        }
        logLine("open list ok=%d songs=%u bytes=%u ms=%u",ok,unsigned(songs.size()),unsigned(bytes),unsigned((nowMicros()-began)/1000));
        runtime.net.deliver([this,gen,uri=entry.uri,songs=std::move(songs),list=std::move(list),ok]()mutable{
            if(gen!=generation.load())return;
            if(!ok){failed();return;}
            if(!list.empty()){busy=false;rows.show(std::move(list));return;}
            remember(uri,songs,order);
            if(busy)showSongs(std::move(songs));else refresh(std::move(songs));
        });
    });
}
void Browser::openFrom(const std::string &uri,CatalogItem::Kind kind){
    if(busy)return;
    runtime.net.post([this,gen=generation.load(),uri,kind]{
        auto res=runtime.api.get_tracks_metadata({uri});std::map<std::string,TrackMeta> meta;parseExtendedMetadata(res.body,&meta);
        auto &m=meta[uri];CatalogItem to;to.kind=kind;to.imageUrl=kind==CatalogItem::ALBUM?m.coverUrl:"";
        if(kind==CatalogItem::ALBUM){to.uri=m.albumLink.uri;to.name=m.album;to.subtitle=m.artist;}
        else if(!m.artists.empty()){to.uri=m.artists[0].uri;to.name=m.artists[0].name;to.subtitle="Artist";}
        runtime.net.deliver([this,gen,to=std::move(to)]{
            if(gen!=generation.load())return;
            if(to.uri.empty())error="No answer. Try it again.";else open(to);
        });
    },true);
}

// ---- Titles

void Browser::askTitles(std::vector<SongId> ids){
    titlesBusy=true;
    runtime.net.post([this,gen=generation.load(),ids=std::move(ids)]{
        if(gen!=generation.load())return;
        uint64_t began=nowMicros();std::vector<std::string> uris;for(auto &id:ids)uris.push_back(songUri(id));
        auto res=runtime.api.get_tracks_metadata(uris);std::map<std::string,TrackMeta> meta;parseExtendedMetadata(res.body,&meta);
        logLine("titles HTTP=%ld requested=%u resolved=%u bytes=%u ms=%u",res.status,unsigned(ids.size()),unsigned(meta.size()),unsigned(res.body.size()),unsigned((nowMicros()-began)/1000));
        // Too many requests: Spotify says when to come back.
        uint64_t rest=std::min(retryAfter(),300)*1000000ULL;
        std::string(std::move(res.body)).clear();
        std::string known,gone;
        for(size_t i=0;i<ids.size();i++){
            auto m=meta.find(uris[i]);
            if(m!=meta.end()&&!m->second.name.empty())appendTitle(known,ids[i],m->second);else if(res.ok())appendGone(gone,ids[i]);
        }
        ListStore::addTitles(known);known+=gone;
        runtime.net.deliver([this,gen,known=std::move(known),ok=res.ok(),rest]{
            if(gen!=generation.load())return;
            titlesBusy=false;
            if(!ok){
                cursor=0;nextTitles=nowMicros()+std::max<uint64_t>(rest,1000000ULL<<std::min(titleFailures,5u));
                if(++titleFailures==2)error="Some of the titles did not arrive. Trying again.";
                return;
            }
            if(titleFailures>1)error.clear();
            titleFailures=0;nextTitles=order.needsTitles()?0:nowMicros()+200000;
            titles.add(known.data(),known.size());
            size_t next=cursor;countTitles();
            // Thousands of songs: a sort costs a few pictures of the screen.
            if(order.needsTitles()&&(titled==rows.size()||titles.full()||nowMicros()-sortedAt>2000000)){sortRows();sortedAt=nowMicros();}else cursor=next;
        });
    });
}
void Browser::loadTitles(bool idle){
    if(!rows.songs()||busy||titlesBusy||titled>=rows.size())return;
    if(!scanned){
        scanned=titlesBusy=true;std::vector<SongId> wanted;
        for(size_t i=0;i<rows.size();i++)if(!rows.title(i))wanted.push_back(rows.song(i).id);
        runtime.net.post([this,gen=generation.load(),wanted=std::move(wanted)]()mutable{
            if(gen!=generation.load())return;
            uint64_t began=nowMicros();size_t count=wanted.size(),bytes=0;
            ListStore::findTitles(std::move(wanted),[&](std::string found){
                bytes+=found.size();
                runtime.net.deliver([this,gen,found=std::move(found)]{if(gen==generation.load()&&!titles.full())titles.add(found.data(),found.size());});
            });
            logLine("titles from the memory stick: %u wanted, %u KB in %u ms",unsigned(count),unsigned(bytes/1024),unsigned((nowMicros()-began)/1000));
            runtime.net.deliver([this,gen]{if(gen!=generation.load())return;titlesBusy=false;countTitles();if(order.needsTitles())sortRows();});
        });
        return;
    }
    if(nowMicros()<nextTitles)return;
    std::vector<SongId> ids;bool visible=false;int size=int(rows.size());
    auto want=[&](int row){if(!rows.title(row)&&std::find(ids.begin(),ids.end(),rows.song(row).id)==ids.end())ids.push_back(rows.song(row).id);};
    for(int row=std::max(0,selected-5);row<std::min(size,selected+20);row++){size_t before=ids.size();want(row);visible|=ids.size()>before&&row<=selected+6;}
    if(!visible){
        // The rest of the list, for the day it is sorted: when nothing else needs
        // the network, and the sound has some in reserve.
        if(titles.full()||(!order.needsTitles()&&!idle)||(runtime.audio&&!runtime.model.isPaused()&&runtime.audio->buffered()<128*1024))return;
        for(ids.clear();int(cursor)<size&&ids.size()<100;cursor++)want(int(cursor));
        if(ids.empty())return;
    }else if(titles.full())titles.clear();
    askTitles(std::move(ids));
}

// ---- Search, and what plays

void Browser::search(std::string q,int kind){
    if(q.empty())return;
    unsigned gen=leave();query=q;searchKind=kind;search_=View();
    busy=true;isSearch=true;title=q;
    runtime.net.post([this,gen,q,kind]{
        if(gen!=generation.load())return;
        auto res=runtime.api.search(kind,q,0,30);ItemList list;bool ok=res.ok()&&parseSearch(static_cast<SearchKind>(kind),res.body,&list);
        logLine("search HTTP=%ld kind=%d rows=%u",res.status,kind,unsigned(list.items.size()));
        runtime.net.deliver([this,gen,list=std::move(list),ok]()mutable{
            if(gen!=generation.load())return;
            rows.show(std::move(list.items));total=list.total;busy=false;if(!ok)error="No answer to this search. Try it again.";
        });
    });
}
// The next results join the list as its end comes near.
void Browser::searchMore(){
    if(!isSearch||busy||titlesBusy||selected+8<int(rows.size())||int(rows.size())>=std::min(total,300))return;
    unsigned gen=generation.load();titlesBusy=true;
    runtime.net.post([this,gen,q=query,kind=searchKind,offset=int(rows.size())]{
        if(gen!=generation.load())return;
        auto res=runtime.api.search(kind,q,offset,30);ItemList list;bool ok=res.ok()&&parseSearch(static_cast<SearchKind>(kind),res.body,&list);
        runtime.net.deliver([this,gen,list=std::move(list),ok]()mutable{
            if(gen!=generation.load())return;titlesBusy=false;
            if(!ok||list.items.empty()){total=int(rows.size());return;}
            rows.add(std::move(list.items));
        });
    });
}
void Browser::activate(){
    if(busy||selected<0||selected>=int(rows.size()))return;
    if(rows[selected].kind==CatalogItem::TRACK)play(selected);else open(rows[selected]);
}
void Browser::showQueue(){
    int at=playingIndex();
    leave();title="Queue";isQueue=true;
    if(playingQueue.empty())return;
    if(titles.bytes()>titles.limit/2)titles.clear();
    showSongs(songsOf(playingQueue));selected=std::max(0,at);chosen=true;
}
int Browser::playingIndex() const {
    SongId now;int n=int(playingQueue.size());auto uri=runtime.model.currentUri();
    // Asked for, and not heard yet: the one before may be in this list too.
    if(asked&&runtime.model.tracks()==heardBefore&&lastIndex<n)return lastIndex;
    asked=false;if(!songId(uri,now))return -1;
    for(int k=0;k<n;k++)if(playingQueue[(lastIndex+k)%n]==now)return lastIndex=(lastIndex+k)%n;
    return -1;
}
// The controller holds 100 tracks at a time and asks for the rest.
void Browser::sendQueue(Send how){
    int size=int(playingQueue.size()),end=std::min(queueOffset+100,size);if(queueOffset>=end)return;
    std::vector<std::string> part;for(int i=queueOffset;i<end;i++)part.push_back(songUri(playingQueue[i]));
    bool more=end<size||repeat==RepeatAll,before=queueOffset>0;
    if(how==Send::Now){asked=true;heardBefore=runtime.model.tracks();}
    if(how==Send::Around)runtime.requeue(std::move(part),playingContext,more,before);else runtime.play(std::move(part),playingContext,more,how==Send::After,before);
}
void Browser::setShuffle(bool on){
    shuffled=on;saveSettings();
    int at=playingIndex();if(at<0)return;
    SongId now=playingQueue[at];addedFrom=addedEnd=0;
    if(on){
        // At the end of a song the player already holds the next one: it stays
        // next, or the player would go on from wherever it lands.
        uint32_t end;size_t first=at+1<int(playingQueue.size())&&runtime.tail(end)?2:1;
        std::swap(playingQueue[0],playingQueue[at]);
        if(first==2)std::swap(playingQueue[1],playingQueue[at+1]);
        for(size_t i=playingQueue.size()-1;i>first;i--)std::swap(playingQueue[i],playingQueue[first+rand()%(i-first+1)]);
        lastIndex=queueOffset=0;
    }else{
        playingQueue=playingOrder;
        auto i=std::find(playingQueue.begin(),playingQueue.end(),now);lastIndex=queueOffset=i==playingQueue.end()?0:int(i-playingQueue.begin());
    }
    sendQueue(Send::Around);
    if(isQueue)showQueue();
}
void Browser::cycleRepeat(){
    repeat=(repeat+1)%3;saveSettings();
    runtime.command([mode=repeat==RepeatTrack?2:0](SpircController &p){p.setRepeat(mode);});
    int at=playingIndex();if(at<0)return;
    queueOffset=at;sendQueue(Send::Around);
}
void Browser::play(int row){
    if(runtime.browsingOnly){error="This build only browses: remove network-only.flag to play.";return;}
    if(busy)return;
    auto list=rows.ids();
    if(row<0||row>=int(list.size()))return;
    error.clear();addedFrom=addedEnd=0;
    if(!isQueue){playingContext=context;playingTitle=title;playingOrder=list;}
    playingQueue=std::move(list);queueOffset=lastIndex=row;
    if(shuffled&&!isQueue){
        std::swap(playingQueue[0],playingQueue[row]);queueOffset=lastIndex=0;
        for(size_t i=playingQueue.size()-1;i>1;i--)std::swap(playingQueue[i],playingQueue[1+rand()%i]);
    }
    if(repeat==RepeatTrack)runtime.command([](SpircController &p){p.setRepeat(2);});
    sendQueue(Send::Now);
    if(!isQueue)rememberPlayed();                           // writes to the card: after the song is asked for
}
int Browser::firstToCome() const {
    int at=playingIndex(),size=int(playingQueue.size());if(at<0)return size;
    // At the end of a song the player already holds the next one, which stays next.
    uint32_t end;return std::min(size,at+1+(at+1<size&&runtime.tail(end)?1:0));
}
int Browser::moveQueued(int from,int to){
    if(!canMove(from))return -1;
    to=std::clamp(to,firstToCome(),int(playingQueue.size())-1);if(to==from)return to;
    auto q=playingQueue.begin();
    if(from<to)std::rotate(q+from,q+from+1,q+to+1);else std::rotate(q+to,q+from,q+from+1);
    // Among the songs added by hand, or out of them.
    bool in=to>=addedFrom&&to<addedEnd;if(from<addedFrom)addedFrom--,addedEnd--;else if(from<addedEnd)addedEnd--;
    if(to<addedFrom||(to==addedFrom&&!in))addedFrom++,addedEnd++;else if(in)addedEnd++;
    rows.move(from,to);if(!shuffled)playingOrder=playingQueue;
    // Now: the song that plays may be over in a moment.
    sendMoved();return to;
}
void Browser::removeQueued(int row){
    if(!canMove(row))return;
    auto id=playingQueue[row];playingQueue.erase(playingQueue.begin()+row);rows.remove(row);
    if(row<addedFrom)addedFrom--,addedEnd--;else if(row<addedEnd)addedEnd--;
    auto at=std::find(playingOrder.begin(),playingOrder.end(),id);if(!shuffled)playingOrder=playingQueue;else if(at!=playingOrder.end())playingOrder.erase(at);
    selected=std::min(row,int(rows.size())-1);countTitles();sendMoved();
}
void Browser::sendMoved(){int at=playingIndex();if(at<0)return;queueOffset=at;sendQueue(Send::Around);}
void Browser::enqueue(const std::string &uri){
    SongId id;if(runtime.browsingOnly||!songId(uri,id))return;
    int at=playingIndex();
    if(at<0){
        playingQueue=playingOrder={id};playingContext.clear();playingTitle.clear();queueOffset=lastIndex=0;sendQueue(Send::Now);
    }else{
        int first=firstToCome();
        // Songs added one after another play in that order.
        if(first<addedFrom||first>addedEnd)addedFrom=addedEnd=first;
        auto before=std::find(playingOrder.begin(),playingOrder.end(),playingQueue[addedEnd-1]);
        playingOrder.insert(before==playingOrder.end()?before:before+1,id);
        playingQueue.insert(playingQueue.begin()+addedEnd++,id);
        // Over: it starts with the added song.
        if(runtime.ended){queueOffset=lastIndex=at+1;sendQueue(Send::Now);}
        else{queueOffset=at;sendQueue(Send::Around);}
    }
    if(isQueue)showQueue();
}
// Home shows these first.
void Browser::rememberPlayed(){
    if(context.empty()||!std::all_of(context.begin(),context.end(),[](unsigned char c){return isalnum(c)||c==':';}))return;
    // First, even on a console whose clock is years behind.
    uint32_t at=uint32_t(time(nullptr));if(!recent.empty())at=std::max(at,recent[0].at+1);
    bool other=recent.empty()||recent[0].uri!=context;
    recent=mergePlayed({{context,at}},recent,RecentCount);if(!other)return;
    if(!among(libraryRows,context)&&!among(homeRows,context)&&!about.name.empty()){homeRows.push_back(about);saveHome();}
    libraryVersion++;saveSettings();
}
void Browser::continueQueue(){
    int next=queueOffset+100;
    if(next>=int(playingQueue.size())){
        // The player waits for an answer, be it no.
        if(repeat!=RepeatAll||runtime.lastRound){runtime.command([](SpircController &p){p.endQueue();});return;}
        next=0;
    }
    lastIndex=queueOffset=next;sendQueue(Send::After);
}
// The player holds the songs from queueOffset on: only it knows that the song
// left is the first of them, after skips whose titles are not shown yet.
void Browser::moveQueue(int by){
    if(playingQueue.empty())return;
    queueOffset=lastIndex=std::clamp(queueOffset+by,0,int(playingQueue.size())-1);sendQueue(Send::Now);
}
void Browser::restartQueue(){queueOffset=lastIndex=0;sendQueue(Send::Now);}
