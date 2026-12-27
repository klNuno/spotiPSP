#include "BrowseCache.h"
#include <cstdio>
#include <cstdlib>
static void check(bool ok,const char *message){if(!ok){std::fprintf(stderr,"%s\n",message);std::exit(1);}}
static CatalogItem row(const char *uri,const char *name,const char *folder=""){CatalogItem r;r.uri=uri;r.name=name;r.subtitle=folder;return r;}
int main(){
    std::vector<CatalogItem> original={row("spotify:collection:tracks","Liked Songs"),row("z","Zulu","B"),row("e","\xc3\x89vasion","A"),row("a","alpha","B"),row("a2","Alpha","A")};
    auto items=original;sortLibrary(items,LibrarySort::Ascending);
    check(items[0].uri==original[0].uri&&items[1].uri=="a"&&items[2].uri=="a2"&&items[3].uri=="e"&&items[4].uri=="z","A-Z must pin Liked Songs and sort case/accents stably");
    items=original;sortLibrary(items,LibrarySort::Descending);check(items[1].uri=="z"&&items.back().uri=="a2","Z-A order must be stable");
    items=original;sortLibrary(items,LibrarySort::Folder);check(items[1].uri=="a2"&&items[2].uri=="e"&&items[3].uri=="a","Folder order must group paths and names");
    items=original;sortLibrary(items,LibrarySort::Spotify);check(items[1].uri=="z","Spotify order must be preserved");
    std::vector<CatalogItem> songs={row("duplicate","Zulu","Bravo"),row("accent","\xc3\x89vasion","Alpha"),row("a","alpha","Bravo"),row("duplicate","Zulu","Bravo"),row("missing","Track 5")};
    for(size_t i=0;i<songs.size();i++){songs[i].sourceIndex=i;songs[i].metadataReady=i!=4;}
    sortTracks(songs,TrackSort::TitleAscending);
    check(songs[0].uri=="a"&&songs[1].uri=="accent"&&songs[2].sourceIndex==0&&songs[3].sourceIndex==3&&songs[4].uri=="missing","Title sorting must fold accents, preserve duplicate occurrences and put unknown names last");
    sortTracks(songs,TrackSort::TitleDescending);check(songs[0].sourceIndex==0&&songs[1].sourceIndex==3&&songs[3].uri=="a"&&songs[4].uri=="missing","Descending titles must retain stable ties and unknown names last");
    sortTracks(songs,TrackSort::Artist);check(songs[0].uri=="accent"&&songs[1].uri=="a","Artist sorting must break artist ties by title");
    sortTracks(songs,TrackSort::Spotify);for(size_t i=0;i<songs.size();i++)check(songs[i].sourceIndex==i,"Spotify order must restore every original occurrence");
    BrowseCache cache;std::vector<std::string> tracks={"one","two"};
    cache.rememberList("playlist",tracks,100);
    check(cache.list("playlist",101)&&*cache.list("playlist",101)==tracks,"List cache must return playlist order");
    check(!cache.list("playlist",120000100),"Playlist cache must expire");
    std::vector<std::string> large(3730,"spotify:track:1234567890123456789012");cache.rememberList("large",large,0);
    check(cache.list("large",1)&&cache.list("large",1)->size()==3730&&cache.bytes()<=BrowseCache::ListLimit,"A 3730-track playlist must fit the bounded cache");
    std::vector<std::string> huge(10000,std::string(100,'a'));cache.rememberList("huge",huge,0);
    check(!cache.list("huge",1)&&cache.bytes()<=BrowseCache::ListLimit,"Oversized lists must not consume the cache budget");
    for(int i=0;i<5;i++)cache.rememberList(std::to_string(i),tracks,0);
    check(!cache.list("0",1)&&cache.list("4",1),"List cache must evict old entries");
    TrackMeta meta;meta.name="Name";meta.artist="Artist";
    cache.rememberMetadata("track",meta,0);check(cache.metadata("track",1)&&cache.metadata("track",1)->name=="Name","Metadata cache must retain display data");
    check(!cache.metadata("track",300000000),"Metadata cache must expire");
    for(int i=0;i<1000;i++)cache.rememberMetadata(std::to_string(i),meta,0);
    check(!cache.metadata("0",1)&&cache.metadata("999",1)&&cache.bytes()<=BrowseCache::ListLimit+BrowseCache::MetadataLimit,"Metadata memory must be bounded");
    cache.clear();check(cache.bytes()==0&&!cache.list("4",1)&&!cache.metadata("999",1),"Refresh must clear session caches");
    std::vector<CatalogItem> titleRows;
    for(size_t i=0;i<3730;i++){auto r=row(("track"+std::to_string(i)).c_str(),"Song title","Artist");r.sourceIndex=i;r.metadataReady=true;if(i!=7)r.imageUrl="https://i.scdn.co/image/ab67616d00004851c0ffee"+std::string(14,'d')+std::to_string(1000+i/12);r.durationMs=1000+i;titleRows.push_back(std::move(r));}
    cache.rememberTitles("large",titleRows,0);
    auto placeholders=titleRows;for(auto &r:placeholders){r.name="Track";r.subtitle.clear();r.imageUrl.clear();r.durationMs=0;r.metadataReady=false;}
    check(cache.restoreTitles("large",placeholders,1)&&placeholders[2000].name=="Song title"&&cache.bytes()<=BrowseCache::TitleLimit,"Complete title cache must restore a large list within its budget");
    check(placeholders[2000].imageUrl==titleRows[2000].imageUrl&&placeholders[2000].durationMs==3000&&placeholders[7].imageUrl.empty(),"A sorted list opened again must keep its covers and durations");
    check(!cache.restoreTitles("large",placeholders,300000000),"Full title cache must expire");
    placeholders[1].uri="changed";check(!cache.restoreTitles("large",placeholders,1),"Changed playlist occurrence must invalidate its title snapshot");
    for(auto &r:titleRows)r.name="New name";titleRows[5].imageUrl="https://elsewhere/5.jpg";
    cache.clear();cache.rememberTitles("large",titleRows,0);
    for(size_t i=0;i<placeholders.size();i++)placeholders[i].uri=titleRows[i].uri;
    check(!cache.restoreTitles("large",placeholders,1),"A cover that cannot be kept must be fetched again, not lost");
    cache.clear();check(cache.bytes()==0,"Refresh must clear complete titles too");
    std::puts("PASS browsing: stable playlist sorts, cache hits, expiry, memory bounds, refresh");
}
