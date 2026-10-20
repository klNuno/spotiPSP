#include "Browser.h"
#include "Proto.h"
#include "Utils.h"
#include <curl/curl.h>
#include <cJSON.h>
#include <algorithm>
#include <cstdio>
#include <cstring>

static PbField field(const std::string &s){return {reinterpret_cast<const uint8_t*>(s.data()),s.size()};}
static std::string stringField(PbField p,int n){auto f=pbLenFields(p,n);return f.empty()?"":pbString(f[0]);}
static CatalogItem item(std::string uri,std::string name,CatalogItem::Kind kind=CatalogItem::TRACK){CatalogItem i;i.uri=uri;i.name=name;i.kind=kind;return i;}
static void applyMetadata(CatalogItem &row,const TrackMeta &meta){
    row.name=meta.name;row.subtitle=meta.artist;row.imageUrl=meta.coverUrl;
    row.durationMs=meta.durationMs;row.album=meta.albumLink;row.artists=meta.artists;row.metadataReady=true;row.metadataUnavailable=false;
}
void Browser::loadSettings(){
    if(settingsLoaded)return;settingsLoaded=true;
    FILE *f=fopen("browser-settings.json","rb");if(!f)return;
    char buf[256]={0};fread(buf,1,sizeof(buf)-1,f);fclose(f);
    auto json=cJSON_Parse(buf);auto mode=cJSON_GetObjectItem(json,"library_sort");
    if(cJSON_IsNumber(mode)&&mode->valueint>=0&&mode->valueint<int(LibrarySort::Count))
        librarySort=static_cast<LibrarySort>(mode->valueint);
    mode=cJSON_GetObjectItem(json,"track_sort");
    if(cJSON_IsNumber(mode)&&mode->valueint>=0&&mode->valueint<int(TrackSort::Count))
        trackSort=static_cast<TrackSort>(mode->valueint);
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
        bool written=fprintf(f,"{\"library_sort\":%d,\"track_sort\":%d}\n",int(librarySort),int(trackSort))>0;
        saved=fclose(f)==0&&written;
        if(saved){remove("browser-settings.json");saved=rename("browser-settings.tmp","browser-settings.json")==0;}
    }
    if(!saved)error="Could not save sort order";
}
void Browser::cycleTrackSort(){
    if(tracks.empty()||busy||isSearch)return;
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
    if(trackSort!=TrackSort::Spotify&&std::any_of(rows.begin(),rows.end(),[](auto &r){return r.metadataUnavailable;}))error="Unavailable titles placed last.";
}
void Browser::continueSort(){
    if(!sorting||metadataBusy||busy||nowMicros()<nextSortRequest)return;
    // Give decoding/output time to refill before another bulk HTTPS request.
    if(runtime.audio&&!runtime.model.snapshot().paused&&runtime.audio->buffered()<128*1024)return;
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
    if(isLibrary&&selected>=0&&selected<int(rows.size()))librarySelection=rows[selected].uri;
    unsigned gen=++generation;busy=false;metadataBusy=false;sorting=false;title="Library";isLibrary=true;isSearch=false;
    tracks.clear();context.clear();error.clear();
    if(force){libraryRows.clear();libraryFetched=0;cache.clear();}
    if(!libraryRows.empty()&&nowMicros()-libraryFetched<120000000ULL){showLibrary();return;}
    busy=true;selected=0;rows.clear();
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
                if(m<meta.size()){auto attrs=pbLenFields(meta[m],2);if(!attrs.empty())name=stringField(attrs[0],1);}
                if(name.empty())name="Playlist "+std::to_string(list.size());
                auto row=item(uri,name,CatalogItem::PLAYLIST);
                for(auto &s:folders){if(!row.subtitle.empty())row.subtitle+=" / ";row.subtitle+=s;}
                list.push_back(std::move(row));
            }
        }
        logLine("library HTTP=%ld rows=%u",res.status,unsigned(list.size()));
        runtime.net.deliver([this,gen,list=std::move(list),ok=res.ok()]()mutable{
            if(gen!=generation.load())return;busy=false;
            if(ok){libraryRows=std::move(list);libraryFetched=nowMicros();showLibrary();}
            else{rows=std::move(list);error="Library unavailable. Circle to retry.";}
        });
    });
}
void Browser::showTracks(const std::vector<std::string> &ids){
    tracks=ids;rows.clear();rows.reserve(ids.size());
    for(size_t j=0;j<ids.size();j++){auto r=item(ids[j],"Track "+std::to_string(j+1));r.sourceIndex=j;rows.push_back(std::move(r));}
    cache.restoreTitles(context,rows,nowMicros());
    busy=false;sorting=trackSort!=TrackSort::Spotify;sortReady=0;nextSortRequest=0;
    metadata(0);continueSort();
}
void Browser::open(CatalogItem entry){
    if(entry.kind==CatalogItem::TRACK)return;
    if(isLibrary)librarySelection=entry.uri;
    unsigned gen=++generation;busy=true;metadataBusy=false;sorting=false;isLibrary=false;isSearch=false;selected=0;
    title=entry.name;context=entry.uri;tracks.clear();rows.clear();error.clear();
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
                for(auto p:pbLenFields(field(res.body),1)){
                    auto uri=stringField(p,1);
                    if(!pbVarintField(p,3)&&uri.find(SPOTIFY_TRACK_HEADER)==0)ids.push_back(uri);
                    if(ids.size()>=10000)break;
                }
                auto token=stringField(field(res.body),2);if(token==next)break;next=token;
            }while(!next.empty()&&ids.size()<10000);
        }else if(entry.kind==CatalogItem::PLAYLIST){
            auto res=runtime.api.get_playlist(entry.uri.substr(17));ok=res.ok();
            auto c=pbLenFields(field(res.body),5);
            if(!c.empty())for(auto p:pbLenFields(c[0],3)){auto uri=stringField(p,1);if(uri.find(SPOTIFY_TRACK_HEADER)==0)ids.push_back(uri);if(ids.size()>=10000)break;}
        }else if(entry.kind==CatalogItem::ALBUM){
            auto res=runtime.api.get_extended({entry.uri},EXT_ALBUM_V4);auto entities=parseExtendedEntities(res.body);AlbumMeta album;
            ok=res.ok()&&parseAlbumMeta(entities[entry.uri],&album);ids=std::move(album.trackUris);
        }else if(entry.kind==CatalogItem::ARTIST){
            auto res=runtime.api.artist_overview(entry.uri);ArtistInfo artist;ok=res.ok()&&parseArtistOverview(res.body,&artist);
            list=std::move(artist.sections[AS_POPULAR].items);for(auto &i:list)ids.push_back(i.uri);
        }
        logLine("open list ok=%d tracks=%u",ok,unsigned(ids.size()));
        runtime.net.deliver([this,gen,uri=entry.uri,ids=std::move(ids),list=std::move(list),ok]()mutable{
            if(gen!=generation.load())return;
            if(ok&&list.empty())cache.rememberList(uri,ids,nowMicros());
            if(list.empty())showTracks(ids);else{
                tracks=std::move(ids);rows=std::move(list);for(size_t i=0;i<rows.size();i++)rows[i].sourceIndex=i;
                busy=false;sorting=trackSort!=TrackSort::Spotify;sortReady=0;nextSortRequest=0;metadata(0);continueSort();
            }
            if(!ok)error="Could not load this list";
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
        if(k<=row)visibleMissing=true;
        ids.push_back(r.uri);
    }
    if(ids.empty()||!visibleMissing||metadataBusy)return;
    fetchMetadata(std::move(ids),false);
}
void Browser::fetchMetadata(std::vector<std::string> ids,bool forSort){
    if(ids.empty())return;
    unsigned gen=generation.load();metadataBusy=true;
    runtime.net.post([this,gen,ids=std::move(ids),forSort]{
        if(gen!=generation.load())return;
        uint64_t started=nowMicros();
        auto res=runtime.api.get_tracks_metadata(ids);std::map<std::string,TrackMeta> meta;parseExtendedMetadata(res.body,&meta);
        logLine("titles HTTP=%ld requested=%u resolved=%u ms=%u",res.status,unsigned(ids.size()),unsigned(meta.size()),unsigned((nowMicros()-started)/1000));
        runtime.net.deliver([this,gen,ids,forSort,meta=std::move(meta),ok=res.ok()]{
            if(gen!=generation.load())return;metadataBusy=false;
            for(auto &m:meta)cache.rememberMetadata(m.first,m.second,nowMicros());
            for(auto &row:rows){
                auto found=meta.find(row.uri);
                if(found!=meta.end()&&!found->second.name.empty())applyMetadata(row,found->second);
                else if(ok&&std::find(ids.begin(),ids.end(),row.uri)!=ids.end()){row.metadataReady=true;row.metadataUnavailable=true;}
            }
            if(!ok){
                error="Titles unavailable. Square retries sort.";
                if(sorting){trackSort=TrackSort::Spotify;finishTrackSort();saveSettings();}
            }else{
                if(forSort)nextSortRequest=nowMicros()+250000;
                metadata(selected);continueSort();
            }
        });
    });
}
void Browser::search(std::string q,int kind,int offset){
    if(q.empty())return;query=q;searchKind=kind;page=offset;unsigned gen=++generation;
    busy=true;metadataBusy=false;sorting=false;isLibrary=false;isSearch=true;title="Search: "+q;selected=0;
    rows.clear();tracks.clear();context.clear();error.clear();
    runtime.net.post([this,gen,q,kind,offset]{
        if(gen!=generation.load())return;
        auto res=runtime.api.search(kind,q,offset,30);ItemList list;bool ok=res.ok()&&parseSearch(static_cast<SearchKind>(kind),res.body,&list);
        logLine("search HTTP=%ld kind=%d rows=%u",res.status,kind,unsigned(list.items.size()));
        runtime.net.deliver([this,gen,list=std::move(list),ok]()mutable{
            if(gen!=generation.load())return;rows=std::move(list.items);busy=false;if(!ok)error="Search unavailable";
        });
    });
}
void Browser::activate(){
    if(busy||selected<0||selected>=int(rows.size()))return;
    if(rows[selected].kind==CatalogItem::TRACK)play(selected);else open(rows[selected]);
}
void Browser::play(int row){
    if(runtime.browsingOnly){error="Audio disabled by network-only.flag";return;}
    if(busy)return;
    playingQueue.clear();playingContext=context;
    if(!tracks.empty())playingQueue=tracks;
    else for(auto &r:rows)if(r.kind==CatalogItem::TRACK)playingQueue.push_back(r.uri);
    if(row<0||row>=int(playingQueue.size()))return;
    error.clear();queueOffset=row;int end=std::min(row+100,int(playingQueue.size()));
    runtime.play({playingQueue.begin()+row,playingQueue.begin()+end},playingContext,0,end<int(playingQueue.size()));
}
void Browser::continueQueue(){
    queueOffset+=100;if(queueOffset>=int(playingQueue.size()))return;
    int end=std::min(queueOffset+100,int(playingQueue.size()));
    runtime.play({playingQueue.begin()+queueOffset,playingQueue.begin()+end},playingContext,0,end<int(playingQueue.size()));
}
