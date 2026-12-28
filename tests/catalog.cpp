// What the account played last, as Spotify words it, and its place on Home.
#include "Catalog.h"
#include <cassert>
#include <cstdio>
#include <string>
int main(){
    auto lists=parseRecentlyPlayed(R"({"playContexts":[{"uri":"spotify:playlist:37i9dQZF1DX0000000000a","lastPlayedTime":1766000300000,"lastPlayedTrackUri":"spotify:track:x"},
        {"uri" : "spotify:user:some.one:collection","lastPlayedTime":"1766000200000"},{"uri":"spotify:album:1abc","lastPlayedTime":1766000100000},
        {"uri":"spotify:show:77","lastPlayedTime":1766000090000},{"uri":"spotify:artist:9xyz"},{"uri":"spotify:playlist:a\"b"},{"uri":"spotify:playlist:cut)");
    assert(lists.size()==4&&lists[0].uri=="spotify:playlist:37i9dQZF1DX0000000000a"&&lists[0].at==1766000300u);
    assert(lists[1].uri=="spotify:collection:tracks"&&lists[1].at==1766000200u);          // Liked Songs have two names
    assert(lists[2].at==1766000100u&&lists[3].uri=="spotify:artist:9xyz"&&lists[3].at==0);
    for(auto text:{"","{}","\"uri\"","\"uri\":","\"uri\":\"","null","[\"uri\",\"uri\",\"uri\"]"})assert(parseRecentlyPlayed(text).empty());
    // It would fill the settings, which are read up to 2 KB.
    assert(parseRecentlyPlayed("{\"uri\":\"spotify:playlist:"+std::string(3000,'a')+"\"}").empty());
    // Played here after the first one there; one list in both, at its last time.
    std::vector<Played> here={{"spotify:album:1abc",1766000400u},{"spotify:playlist:old",5}};
    auto all=mergePlayed(here,lists,4);
    assert(all.size()==4&&all[0].uri=="spotify:album:1abc"&&all[0].at==1766000400u&&all[1].uri==lists[0].uri&&all[2].uri==lists[1].uri&&all[3].uri=="spotify:playlist:old");
    // The same moment: the one of this console first.
    assert(mergePlayed({{"a",7}},{{"b",7}},8)[0].uri=="a"&&mergePlayed({},{},8).empty());
    puts("PASS catalog: what was played last, here and elsewhere");
}
