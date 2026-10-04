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
    std::puts("PASS browsing: stable playlist sorts, cache hits, expiry, memory bounds, refresh");
}
