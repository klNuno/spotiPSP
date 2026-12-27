#include "Browser.h"
#include "Proto.h"
#include "Utils.h"
#include <SpircController.h>
#include <curl/curl.h>
#include <cJSON.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

static PbField field(const std::string &s){return {reinterpret_cast<const uint8_t*>(s.data()),s.size()};}
static std::string stringField(PbField p,int n){
    std::string out;
    pbForEach(p,[&](int f,int wt,uint64_t,PbField b){if(f==n&&wt==2){out.assign(reinterpret_cast<const char*>(b.first),b.second);return false;}return true;});
    return out;
}
static bool hasPrefix(PbField b,const char *pre){size_t n=strlen(pre);return b.second>=n&&memcmp(b.first,pre,n)==0;}
static CatalogItem item(std::string uri,std::string name,CatalogItem::Kind kind=CatalogItem::TRACK){CatalogItem i;i.uri=std::move(uri);i.name=std::move(name);i.kind=kind;return i;}
static void applyMetadata(CatalogItem &row,const TrackMeta &meta){
    row.name=meta.name;row.subtitle=meta.artist;row.imageUrl=meta.coverUrl;
    row.durationMs=meta.durationMs;row.album=meta.albumLink;row.artists=meta.artists;row.metadataReady=true;row.metadataUnavailable=false;
}
Browser::Browser(Runtime &r):runtime(r){
    r.queueTaken=[this](std::vector<std::string> uris,int index){
        playingQueue=std::move(uris);playingOrder=playingQueue;playingContext.clear();playingTitle.clear();queueOffset=0;lastIndex=index;
        if(isQueue)showQueue();
    };
}
// Every change of list goes through here: what was asked for the old one is dropped.
unsigned Browser::leave(Past past){
    View v;v.title=title;v.context=context;v.about=about;v.query=query;v.selected=selected;v.searchKind=searchKind;v.total=total;v.isSearch=isSearch;v.isArtist=isArtist;
    if(isLibrary&&selected>=0&&selected<int(rows.size()))librarySelection=rows[selected].uri;
    if(past==Past::Add&&!isLibrary&&!isQueue&&!busy){v.rows=std::move(rows);v.tracks=std::move(tracks);history.push_back(std::move(v));}
    else if(isSearch&&!busy&&!rows.empty()){v.rows=std::move(rows);search_=std::move(v);}
    if(past==Past::Forget){
        // Results left with an artist or an album open stay available too.
        for(auto &h:history)if(h.isSearch)search_=std::move(h);
        history.clear();
    }
    busy=metadataBusy=sorting=isLibrary=isSearch=isQueue=isArtist=false;selected=total=0;page++;
    rows.clear();tracks.clear();context.clear();error.clear();
    return ++generation;
}
void Browser::show(View v){
    title=std::move(v.title);context=std::move(v.context);about=std::move(v.about);query=std::move(v.query);rows=std::move(v.rows);tracks=std::move(v.tracks);
    selected=v.selected;searchKind=v.searchKind;total=v.total;isSearch=v.isSearch;isArtist=v.isArtist;
    metadata(selected);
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
    FILE *f=fopen("browser-settings.json","rb");if(!f)return;
    char buf[1024]={0};fread(buf,1,sizeof(buf)-1,f);fclose(f);
    auto json=cJSON_Parse(buf);auto mode=cJSON_GetObjectItem(json,"library_sort");
    if(cJSON_IsNumber(mode)&&mode->valueint>=0&&mode->valueint<int(LibrarySort::Count))
        librarySort=static_cast<LibrarySort>(mode->valueint);
    mode=cJSON_GetObjectItem(json,"track_sort");
    if(cJSON_IsNumber(mode)&&mode->valueint>=0&&mode->valueint<int(TrackSort::Count))
        trackSort=static_cast<TrackSort>(mode->valueint);
    shuffled=cJSON_IsTrue(cJSON_GetObjectItem(json,"shuffle"));
    mode=cJSON_GetObjectItem(json,"repeat");
    if(cJSON_IsNumber(mode)&&mode->valueint>=RepeatOff&&mode->valueint<=RepeatTrack)repeat=mode->valueint;
    cJSON *uri;cJSON_ArrayForEach(uri,cJSON_GetObjectItem(json,"recent"))if(cJSON_IsString(uri)&&recent.size()<RecentCount)recent.push_back(uri->valuestring);
    cJSON_Delete(json);
}
void Browser::showLibrary(){
    rows=libraryRows;sortLibrary(rows,librarySort);selected=0;
    for(size_t i=0;i<rows.size();i++)if(rows[i].uri==librarySelection){selected=int(i);break;}
}
void Browser::cycleSort(){
    if(!isLibrary||busy)return;
    if(selected>=0&&selected<int(rows.size()))librarySelection=rows[selected].uri;
    librarySort=static_cast<LibrarySort>((int(librarySort)+1)%int(LibrarySort::Count));
    showLibrary();
    saveSettings();
}
void Browser::saveSettings(){
    FILE *f=fopen("browser-settings.tmp","wb");bool saved=false;
    if(f){
        std::string played;for(auto &uri:recent)played+=(played.empty()?"\"":",\"")+uri+"\"";
        bool written=fprintf(f,"{\"library_sort\":%d,\"track_sort\":%d,\"shuffle\":%s,\"repeat\":%d,\"recent\":[%s]}\n",int(librarySort),int(trackSort),shuffled?"true":"false",repeat,played.c_str())>0;
        saved=fclose(f)==0&&written;
        if(saved){remove("browser-settings.json");saved=rename("browser-settings.tmp","browser-settings.json")==0;}
    }
    if(!saved)error="Could not save your settings. Check the memory stick.";
}
void Browser::cycleTrackSort(){
    if(tracks.empty()||busy||isSearch||isArtist||isQueue)return;
    trackSort=static_cast<TrackSort>((int(trackSort)+1)%int(TrackSort::Count));
    error.clear();saveSettings();sorting=trackSort!=TrackSort::Spotify;nextSortRequest=0;
    if(sorting)continueSort();else finishTrackSort();
}
void Browser::finishTrackSort(){
    size_t occurrence=selected>=0&&selected<int(rows.size())?rows[selected].sourceIndex:0;
    sortTracks(rows,trackSort);tracks.clear();tracks.reserve(rows.size());selected=0;
    for(size_t i=0;i<rows.size();i++){tracks.push_back(rows[i].uri);if(rows[i].sourceIndex==occurrence)selected=int(i);}
    sorting=false;
    cache.rememberTitles(context,rows,nowMicros());
    if(trackSort!=TrackSort::Spotify&&std::any_of(rows.begin(),rows.end(),[](auto &r){return r.metadataUnavailable;}))error="Titles Spotify no longer has are at the end.";
}
void Browser::continueSort(){
    if(!sorting||metadataBusy||busy||nowMicros()<nextSortRequest)return;
    // Give decoding/output time to refill before another bulk HTTPS request.
    if(runtime.audio&&!runtime.model.isPaused()&&runtime.audio->buffered()<128*1024)return;
    std::vector<std::string> ids;sortReady=0;uint64_t now=nowMicros();
    for(auto &r:rows){
        if(!r.metadataReady)if(auto m=cache.metadata(r.uri,now))applyMetadata(r,*m);
        if(r.metadataReady){sortReady++;continue;}
        if(ids.size()<32&&std::find(ids.begin(),ids.end(),r.uri)==ids.end())ids.push_back(r.uri);
    }
    if(sortReady==rows.size()){finishTrackSort();return;}
    fetchMetadata(std::move(ids),true);
}
void Browser::library(bool force){
    loadSettings();
    unsigned gen=leave();title="Library";isLibrary=true;
    if(force){libraryRows.clear();libraryFetched=0;cache.clear();}
    if(!libraryRows.empty()&&nowMicros()-libraryFetched<120000000ULL){showLibrary();return;}
    busy=true;
    runtime.net.post([this,gen]{
        if(gen!=generation.load())return;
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
                size_t m=meta.size()==entries.size()?j:pi++;std::string name;
                std::string picture,large;int songs=0;
                if(m<meta.size()){
                    bool hasSongs=false,hasAttrs=false;
                    pbForEach(meta[m],[&](int f,int wt,uint64_t v,PbField b){
                        if(f==3&&wt==0&&!hasSongs){songs=int(v);hasSongs=true;}
                        else if(f==2&&wt==2&&!hasAttrs){
                            hasAttrs=true;bool hasName=false;
                            pbForEach(b,[&](int af,int awt,uint64_t,PbField ab){
                                if(af==1&&awt==2&&!hasName){name.assign(reinterpret_cast<const char*>(ab.first),ab.second);hasName=true;}
                                else if(af==13&&awt==2){
                                    // Sizes of the playlist's own picture, smallest first when named so.
                                    PbField u{nullptr,0},sz{nullptr,0};
                                    pbForEach(ab,[&](int pf,int pwt,uint64_t,PbField pb){
                                        if(pf==1&&pwt==2&&!sz.first)sz=pb;
                                        else if(pf==2&&pwt==2&&!u.first)u=pb;
                                        return !sz.first||!u.first;
                                    });
                                    bool isSmall=sz.second==5&&memcmp(sz.first,"small",5)==0;
                                    bool isXlarge=sz.second==6&&memcmp(sz.first,"xlarge",6)==0;
                                    if(picture.empty()||isSmall){if(u.first)picture.assign(reinterpret_cast<const char*>(u.first),u.second);else picture.clear();}
                                    if(!isSmall&&!isXlarge){if(u.first)large.assign(reinterpret_cast<const char*>(u.first),u.second);else large.clear();}
                                }
                            });
                        }
                        return !hasSongs||!hasAttrs;
                    });
                }
                if(name.empty())name="Playlist "+std::to_string(list.size());
                auto row=item(uri,name,CatalogItem::PLAYLIST);row.imageUrl=picture;row.largeUrl=large;row.size=songs;
                for(auto &s:folders){if(!row.subtitle.empty())row.subtitle+=" / ";row.subtitle+=s;}
                list.push_back(std::move(row));
            }
        }
        logLine("library HTTP=%ld rows=%u",res.status,unsigned(list.size()));
        runtime.net.deliver([this,gen,list=std::move(list),ok=res.ok()]()mutable{
            if(gen!=generation.load())return;busy=false;
            if(ok){libraryRows=std::move(list);libraryFetched=nowMicros();showLibrary();}
            else{rows=std::move(list);error="Spotify did not send your library. Refresh it in Settings.";}
        });
    });
}
void Browser::showTracks(const std::vector<std::string> &ids){
    tracks=ids;rows.clear();rows.reserve(ids.size());
    for(size_t j=0;j<ids.size();j++){auto r=item(ids[j],"");r.sourceIndex=j;rows.push_back(std::move(r));}
    cache.restoreTitles(context,rows,nowMicros());
    busy=false;sorting=trackSort!=TrackSort::Spotify&&!isQueue;sortReady=0;nextSortRequest=0;
    metadata(0);continueSort();
}
void Browser::open(CatalogItem entry){
    if(entry.kind==CatalogItem::TRACK)return;
    unsigned gen=leave(Past::Add);busy=true;isArtist=entry.kind==CatalogItem::ARTIST;
    title=entry.name;context=entry.uri;about=entry;
    if(entry.kind!=CatalogItem::ARTIST)if(auto ids=cache.list(entry.uri,nowMicros())){showTracks(*ids);return;}
    runtime.net.post([this,gen,entry]{
        if(gen!=generation.load())return;
        std::vector<std::string> ids;std::vector<CatalogItem> list;bool ok=false;
        if(entry.uri==LIKED_SONGS_URI){
            std::string next;
            do{
                if(gen!=generation.load())return;
                auto res=runtime.api.get_liked_page(next,200);logLine("liked page HTTP=%ld bytes=%u",res.status,unsigned(res.body.size()));
                if(!res.ok()){ok=false;break;}ok=true;
                PbField tok{nullptr,0};
                pbForEach(field(res.body),[&](int f,int wt,uint64_t,PbField b){
                    if(f==1&&wt==2){
                        if(ids.size()>=10000)return;
                        PbField uri{nullptr,0};uint64_t removed=0;bool hasRemoved=false;
                        pbForEach(b,[&](int ef,int ewt,uint64_t ev,PbField eb){
                            if(ef==1&&ewt==2&&!uri.first)uri=eb;
                            else if(ef==3&&ewt==0&&!hasRemoved){removed=ev;hasRemoved=true;}
                            return !uri.first||!hasRemoved;
                        });
                        if(!removed&&uri.first&&hasPrefix(uri,SPOTIFY_TRACK_HEADER))
                            ids.emplace_back(reinterpret_cast<const char*>(uri.first),uri.second);
                    }else if(f==2&&wt==2&&!tok.first){
                        tok=b;
                    }
                });
                std::string token=tok.first?pbString(tok):std::string();
                if(token==next)break;next=std::move(token);
            }while(!next.empty()&&ids.size()<10000);
        }else if(entry.kind==CatalogItem::PLAYLIST){
            auto res=runtime.api.get_playlist(entry.uri.substr(17));ok=res.ok();
            pbForEach(field(res.body),[&](int f,int wt,uint64_t,PbField c){
                if(f!=5||wt!=2)return true;
                pbForEach(c,[&](int ef,int ewt,uint64_t,PbField p){
                    if(ef!=3||ewt!=2)return true;
                    pbForEach(p,[&](int uf,int uwt,uint64_t,PbField uri){
                        if(uf==1&&uwt==2){
                            if(hasPrefix(uri,SPOTIFY_TRACK_HEADER))
                                ids.emplace_back(reinterpret_cast<const char*>(uri.first),uri.second);
                            return false;
                        }
                        return true;
                    });
                    return ids.size()<10000;
                });
                return false;
            });
        }else if(entry.kind==CatalogItem::ALBUM){
            auto res=runtime.api.get_extended({entry.uri},EXT_ALBUM_V4);auto entities=parseExtendedEntities(res.body);AlbumMeta album;
            ok=res.ok()&&parseAlbumMeta(entities[entry.uri],&album);ids=std::move(album.trackUris);
        }else if(entry.kind==CatalogItem::ARTIST){
            auto res=runtime.api.artist_overview(entry.uri);ArtistInfo artist;ok=res.ok()&&parseArtistOverview(res.body,&artist);
            list=std::move(artist.sections[AS_POPULAR].items);for(auto &i:list)ids.push_back(i.uri);
            for(int s:{AS_ALBUMS,AS_SINGLES})for(auto &i:artist.sections[s].items)list.push_back(std::move(i));
        }
        logLine("open list ok=%d tracks=%u",ok,unsigned(ids.size()));
        runtime.net.deliver([this,gen,uri=entry.uri,ids=std::move(ids),list=std::move(list),ok]()mutable{
            if(gen!=generation.load())return;
            if(ok&&list.empty())cache.rememberList(uri,ids,nowMicros());
            if(list.empty())showTracks(ids);else{
                tracks=std::move(ids);rows=std::move(list);for(size_t i=0;i<rows.size();i++)rows[i].sourceIndex=i;
                busy=false;metadata(0);
            }
            if(!ok)error="Spotify did not send this list. Go back and open it again.";
        });
    });
}
void Browser::metadata(int row){
    if(tracks.empty()||row<0||row>=int(tracks.size())||busy)return;
    int offset=std::max(0,row-4),end=std::min(offset+12,int(tracks.size()));std::vector<std::string> ids;
    bool visibleMissing=false;
    uint64_t now=nowMicros();
    for(int k=offset;k<end;k++){
        auto &r=rows[k];if(r.metadataReady)continue;
        if(auto meta=cache.metadata(r.uri,now)){applyMetadata(r,*meta);continue;}
        if(k<=row+1)visibleMissing=true;                // one row shows under the chosen one
        ids.push_back(r.uri);
    }
    if(ids.empty()||!visibleMissing||metadataBusy)return;
    fetchMetadata(std::move(ids),false);
}
void Browser::fetchMetadata(std::vector<std::string> ids,bool forSort){
    if(ids.empty())return;
    unsigned gen=generation.load();metadataBusy=true;
    runtime.net.post([this,gen,ids=std::move(ids),forSort]()mutable{
        if(gen!=generation.load())return;
        uint64_t started=nowMicros();
        auto res=runtime.api.get_tracks_metadata(ids);std::map<std::string,TrackMeta> meta;parseExtendedMetadata(res.body,&meta);
        logLine("titles HTTP=%ld requested=%u resolved=%u ms=%u",res.status,unsigned(ids.size()),unsigned(meta.size()),unsigned((nowMicros()-started)/1000));
        std::sort(ids.begin(),ids.end());
        runtime.net.deliver([this,gen,ids=std::move(ids),forSort,meta=std::move(meta),ok=res.ok()]{
            if(gen!=generation.load())return;metadataBusy=false;
            uint64_t now=nowMicros();
            for(auto &m:meta)cache.rememberMetadata(m.first,m.second,now);
            for(auto &row:rows){
                if(row.metadataReady)continue;
                auto found=meta.find(row.uri);
                if(found!=meta.end()&&!found->second.name.empty())applyMetadata(row,found->second);
                else if(ok&&std::binary_search(ids.begin(),ids.end(),row.uri)){row.metadataReady=true;row.metadataUnavailable=true;}
            }
            if(!ok){
                error=sorting?"Spotify did not send the titles. Press Square to sort again.":"Spotify did not send some of the titles.";
                if(sorting){trackSort=TrackSort::Spotify;finishTrackSort();saveSettings();}
            }else{
                if(forSort)nextSortRequest=nowMicros()+250000;
                metadata(selected);continueSort();
            }
        });
    });
}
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
            rows=std::move(list.items);total=list.total;busy=false;if(!ok)error="Spotify did not answer the search. Try it again.";
        });
    });
}
// The next results join the list as its end comes near.
void Browser::searchMore(){
    if(!isSearch||busy||metadataBusy||selected+8<int(rows.size())||int(rows.size())>=std::min(total,300))return;
    unsigned gen=generation.load();metadataBusy=true;
    runtime.net.post([this,gen,q=query,kind=searchKind,offset=int(rows.size())]{
        if(gen!=generation.load())return;
        auto res=runtime.api.search(kind,q,offset,30);ItemList list;bool ok=res.ok()&&parseSearch(static_cast<SearchKind>(kind),res.body,&list);
        runtime.net.deliver([this,gen,list=std::move(list),ok]()mutable{
            if(gen!=generation.load())return;metadataBusy=false;
            if(!ok||list.items.empty()){total=int(rows.size());return;}
            for(auto &i:list.items)rows.push_back(std::move(i));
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
    showTracks(playingQueue);selected=std::max(0,at);metadata(selected);
}
int Browser::playingIndex() const {
    auto uri=runtime.model.currentUri();int n=int(playingQueue.size());
    for(int k=0;k<n&&!uri.empty();k++)if(playingQueue[(lastIndex+k)%n]==uri)return lastIndex=(lastIndex+k)%n;
    return -1;
}
// The controller holds 100 tracks at a time and asks for the rest.
void Browser::sendQueue(Send how){
    int size=int(playingQueue.size()),end=std::min(queueOffset+100,size);if(queueOffset>=end)return;
    std::vector<std::string> part(playingQueue.begin()+queueOffset,playingQueue.begin()+end);
    bool more=end<size||repeat==RepeatAll;
    if(how==Send::Around)runtime.requeue(std::move(part),playingContext,more);else runtime.play(std::move(part),playingContext,more,how==Send::After);
}
void Browser::setShuffle(bool on){
    shuffled=on;saveSettings();
    int at=playingIndex();if(at<0)return;
    std::string now=playingQueue[at];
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
    std::vector<std::string> list=tracks;
    if(list.empty())for(auto &r:rows){if(r.kind!=CatalogItem::TRACK)break;list.push_back(r.uri);}
    if(row<0||row>=int(list.size()))return;
    error.clear();
    if(!isQueue){playingContext=context;playingTitle=title;playingOrder=list;}
    playingQueue=std::move(list);queueOffset=lastIndex=row;
    if(shuffled&&!isQueue){
        std::swap(playingQueue[0],playingQueue[row]);queueOffset=lastIndex=0;
        for(size_t i=playingQueue.size()-1;i>1;i--)std::swap(playingQueue[i],playingQueue[1+rand()%i]);
    }
    if(repeat==RepeatTrack)runtime.command([](SpircController &p){p.setRepeat(2);});
    sendQueue(Send::Now);
    if(!isQueue)remember();                             // writes to the card: after the song is asked for
}
// Home shows these first.
void Browser::remember(){
    if(context!=LIKED_SONGS_URI&&context.find(SPOTIFY_PLAYLIST_HEADER)!=0)return;
    if(!recent.empty()&&recent[0]==context)return;
    if(!std::all_of(context.begin(),context.end(),[](unsigned char c){return isalnum(c)||c==':';}))return;
    recent.erase(std::remove(recent.begin(),recent.end(),context),recent.end());recent.insert(recent.begin(),context);
    if(recent.size()>RecentCount)recent.resize(RecentCount);
    saveSettings();
}
void Browser::continueQueue(){
    queueOffset+=100;
    if(queueOffset>=int(playingQueue.size())){if(repeat!=RepeatAll)return;queueOffset=0;}
    lastIndex=queueOffset;sendQueue(Send::After);
}
void Browser::restartQueue(){queueOffset=lastIndex=0;sendQueue(Send::Now);}
