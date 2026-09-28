#include "Browser.h"
#include "Proto.h"
#include "Utils.h"
#include <curl/curl.h>
#include <algorithm>
static PbField field(const std::string &s){return {reinterpret_cast<const uint8_t*>(s.data()),s.size()};}
static std::string stringField(PbField p,int n){auto f=pbLenFields(p,n);return f.empty()?"":pbString(f[0]);}
static CatalogItem item(std::string uri,std::string name,CatalogItem::Kind kind=CatalogItem::TRACK){CatalogItem i;i.uri=uri;i.name=name;i.kind=kind;return i;}
void Browser::library(){
    unsigned gen=++generation;busy=true;title="Library";isSearch=false;selected=0;tracks.clear();context.clear();error.clear();
    runtime.net.post([this,gen]{
        auto res=runtime.api.get_rootlist();std::vector<CatalogItem> list;
        list.push_back(item(LIKED_SONGS_URI,"Liked Songs",CatalogItem::PLAYLIST));
        auto contents=pbLenFields(field(res.body),5);
        if(!contents.empty()){
            auto entries=pbLenFields(contents[0],3),meta=pbLenFields(contents[0],4);size_t pi=0;
            std::vector<std::string> folders;
            for(size_t j=0;j<entries.size();j++){
                auto uri=stringField(entries[j],1);
                if(uri.find("spotify:start-group:")==0){
                    auto pos=uri.find(':',20);std::string encoded=pos==std::string::npos?"Folder":uri.substr(pos+1);
                    std::replace(encoded.begin(),encoded.end(),'+',' ');int n=0;char *s=curl_easy_unescape(nullptr,encoded.c_str(),0,&n);folders.push_back(s?std::string(s,n):encoded);curl_free(s);continue;
                }
                if(uri.find("spotify:end-group:")==0){if(!folders.empty())folders.pop_back();continue;}
                if(uri.find(SPOTIFY_PLAYLIST_HEADER)!=0)continue;
                size_t m=meta.size()==entries.size()?j:pi++;std::string name;
                if(m<meta.size()){auto attrs=pbLenFields(meta[m],2);if(!attrs.empty())name=stringField(attrs[0],1);}
                if(name.empty())name="Playlist "+std::to_string(list.size());
                auto row=item(uri,name,CatalogItem::PLAYLIST);for(auto &s:folders){if(!row.subtitle.empty())row.subtitle+=" / ";row.subtitle+=s;}
                list.push_back(std::move(row));
            }
        }
        logLine("library HTTP=%ld rows=%u",res.status,unsigned(list.size()));
        runtime.net.deliver([this,gen,list=std::move(list),ok=res.ok()]()mutable{if(gen!=generation)return;rows=std::move(list);busy=false;if(!ok)error="Library unavailable. Circle to retry.";});
    });
}
void Browser::open(CatalogItem entry){
    if(entry.kind==CatalogItem::TRACK){return;}
    unsigned gen=++generation;busy=true;isSearch=false;selected=0;title=entry.name;context=entry.uri;tracks.clear();rows.clear();error.clear();
    runtime.net.post([this,gen,entry]{
        std::vector<std::string> ids;std::vector<CatalogItem> list;bool ok=false;
        if(entry.uri==LIKED_SONGS_URI){
            std::string next;
            do{
                auto res=runtime.api.get_liked_page(next,200);logLine("liked page HTTP=%ld bytes=%u",res.status,unsigned(res.body.size()));if(!res.ok())break;ok=true;
                for(auto p:pbLenFields(field(res.body),1)){auto uri=stringField(p,1);if(!pbVarintField(p,3)&&uri.find(SPOTIFY_TRACK_HEADER)==0)ids.push_back(uri);}
                auto token=stringField(field(res.body),2);if(token==next)break;next=token;
            }while(!next.empty()&&ids.size()<10000);
        }else if(entry.kind==CatalogItem::PLAYLIST){
            auto res=runtime.api.get_playlist(entry.uri.substr(17));ok=res.ok();
            auto c=pbLenFields(field(res.body),5);if(!c.empty())for(auto p:pbLenFields(c[0],3)){auto uri=stringField(p,1);if(uri.find(SPOTIFY_TRACK_HEADER)==0)ids.push_back(uri);if(ids.size()>=10000)break;}
        }else if(entry.kind==CatalogItem::ALBUM){
            auto res=runtime.api.get_extended({entry.uri},EXT_ALBUM_V4);auto entities=parseExtendedEntities(res.body);AlbumMeta album;
            ok=res.ok()&&parseAlbumMeta(entities[entry.uri],&album);ids=std::move(album.trackUris);
        }else if(entry.kind==CatalogItem::ARTIST){
            auto res=runtime.api.artist_overview(entry.uri);ArtistInfo artist;ok=res.ok()&&parseArtistOverview(res.body,&artist);
            list=std::move(artist.sections[AS_POPULAR].items);
            for(auto &i:list)ids.push_back(i.uri);
        }
        if(list.empty())for(size_t j=0;j<ids.size();j++)list.push_back(item(ids[j],"Track "+std::to_string(j+1)));
        logLine("open list ok=%d tracks=%u",ok,unsigned(ids.size()));
        runtime.net.deliver([this,gen,ids=std::move(ids),list=std::move(list),ok]()mutable{if(gen!=generation)return;tracks=std::move(ids);rows=std::move(list);busy=false;if(!ok)error="Could not load this list";else metadata(0);});
    });
}
void Browser::metadata(int row){
    if(tracks.empty()||row<0||row>=int(tracks.size())||busy)return;
    int offset=row/50*50;std::vector<std::string> ids(tracks.begin()+offset,tracks.begin()+std::min(offset+50,int(tracks.size())));
    unsigned gen=generation;busy=true;
    runtime.net.post([this,gen,offset,ids]{
        auto res=runtime.api.get_tracks_metadata(ids);std::map<std::string,TrackMeta> meta;parseExtendedMetadata(res.body,&meta);
        runtime.net.deliver([this,gen,offset,ids,meta=std::move(meta)]{if(gen!=generation)return;busy=false;for(size_t k=0;k<ids.size();k++){auto it=meta.find(ids[k]);if(it==meta.end())continue;auto &r=rows[offset+k];r.name=it->second.name;r.subtitle=it->second.artist;r.imageUrl=it->second.coverUrl;r.durationMs=it->second.durationMs;}});
    });
}
void Browser::search(std::string q,int kind,int offset){
    if(q.empty())return;query=q;searchKind=kind;page=offset;unsigned gen=++generation;
    busy=true;isSearch=true;title="Search: "+q;selected=0;rows.clear();tracks.clear();context.clear();error.clear();
    runtime.net.post([this,gen,q,kind,offset]{
        auto res=runtime.api.search(kind,q,offset,30);ItemList list;bool ok=res.ok()&&parseSearch(static_cast<SearchKind>(kind),res.body,&list);
        logLine("search HTTP=%ld kind=%d rows=%u",res.status,kind,unsigned(list.items.size()));
        runtime.net.deliver([this,gen,list=std::move(list),ok]()mutable{if(gen!=generation)return;rows=std::move(list.items);busy=false;if(!ok)error="Search unavailable";});
    });
}
void Browser::activate(){if(selected<0||selected>=int(rows.size()))return;if(rows[selected].kind==CatalogItem::TRACK)play(selected);else open(rows[selected]);}
void Browser::play(int row){
    playingQueue.clear();playingContext=context;
    if(!tracks.empty())playingQueue=tracks;
    else for(auto &r:rows)if(r.kind==CatalogItem::TRACK)playingQueue.push_back(r.uri);
    if(row<0||row>=int(playingQueue.size()))return;
    queueOffset=row;int end=std::min(row+100,int(playingQueue.size()));
    runtime.play({playingQueue.begin()+row,playingQueue.begin()+end},playingContext,0,end<int(playingQueue.size()));
}
void Browser::continueQueue(){queueOffset+=100;if(queueOffset>=int(playingQueue.size()))return;int end=std::min(queueOffset+100,int(playingQueue.size()));runtime.play({playingQueue.begin()+queueOffset,playingQueue.begin()+end},playingContext,0,end<int(playingQueue.size()));}
