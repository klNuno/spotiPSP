// Lists of songs: their addresses, the memory they take, their orders, and what
// the memory stick gives back, a file cut short included.
#include "Likes.h"
#include "ListStore.h"
#include "API.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <unistd.h>

static std::string uriOf(int n){char s[64];snprintf(s,sizeof(s),"spotify:track:4uLU6hMCjMI75M1A%06d",n);return s;}
static Song song(int n,uint32_t added=0){Song s;assert(songId(uriOf(n),s.id));s.added=added;return s;}
static void title(std::string &out,int n,const char *name,const char *artist,const char *album="Album"){
    TrackMeta m;m.name=name;m.artist=artist;m.album=album;m.durationMs=1000*n;
    m.coverUrl="https://i.scdn.co/image/ab67616d00001e02ff9ca10b55ce82ae553c8228";appendTitle(out,song(n).id,m);
}
static std::string order(const std::vector<Song> &songs,const Titles &t,TrackOrder o){std::string s;for(auto i:sortSongs(songs,t,o))s+=char('a'+i);return s;}

// A song that changes place in a list, or leaves it.
static void moves(){
    Titles titles;Rows rows;std::vector<Song> list;for(int i=0;i<40;i++)list.push_back(song(i));
    rows.show(list,titles,{});auto at=[&](int row){for(int i=0;i<40;i++)if(rows[row].uri==uriOf(i))return i;return -1;};
    for(int i=0;i<40;i++)assert(at(i)==i);
    rows.move(3,7);assert(at(3)==4&&at(6)==7&&at(7)==3&&at(8)==8);
    rows.move(7,3);for(int i=0;i<40;i++)assert(at(i)==i);
    rows.move(39,0);assert(at(0)==39&&at(39)==38);rows.move(0,39);
    rows.remove(39);rows.remove(5);assert(rows.size()==38&&at(5)==6&&at(37)==38&&rows.ids().size()==38);
}

int main(){
    moves();
    // Addresses, there and back, and what is not a song.
    SongId id;
    for(auto s:{"spotify:track:7N3PAbqfTjSEU1edb2tY8j","spotify:track:0000000000000000000001","spotify:track:4uLU6hMCjMI75M1A2tKUQC"}){assert(songId(s,id));assert(songUri(id)==s);}
    assert(!songId("spotify:track:short",id)&&!songId("spotify:album:4uLU6hMCjMI75M1A2tKUQC",id)&&!songId("spotify:track:4uLU6hMCjMI75M1A2tKUQ-",id));
    assert(!songId("spotify:track:ZZZZZZZZZZZZZZZZZZZZZZ",id));   // over 128 bits

    // Titles: the texts, the picture, a very long name cut between two letters.
    Titles t;std::string blob;std::string lengthy(254,'x');lengthy+="\u00e9\u00e9";
    title(blob,1,"\u00c9toile","b");title(blob,2,lengthy.c_str(),"a");appendGone(blob,song(3).id);
    t.add(blob.data(),blob.size());assert(t.count()==3&&t.find(song(1).id)->ms==1000&&!t.find(song(9).id));
    assert(t.find(song(2).id)->name==254);
    assert(coverOf(*t.find(song(1).id))=="https://i.scdn.co/image/ab67616d00001e02ff9ca10b55ce82ae553c8228"&&coverOf(*t.find(song(3).id)).empty());
    blob.clear();title(blob,3,"Back again","c");t.add(blob.data(),blob.size());assert(t.count()==3&&!t.find(song(3).id)->flags);

    // Orders. Unknown titles go last, whichever way the others go.
    t.clear();blob.clear();
    title(blob,0,"b side","Zed","One");title(blob,1,"\u00c9cho","abel","Two");title(blob,2,"Echo","Abel","One");title(blob,4,"alto","m","Three");
    t.add(blob.data(),blob.size());
    std::vector<Song> list{song(0,50),song(1,90),song(2,90),song(3,10),song(4,70)};
    assert(order(list,t,{})=="abcde");
    assert(order(list,t,{TrackSort::Title})=="eabcd");
    assert(order(list,t,{TrackSort::Title,true})=="bcaed");
    assert(order(list,t,{TrackSort::Artist})=="bcead");
    assert(order(list,t,{TrackSort::Album})=="acebd");
    assert(order(list,t,{TrackSort::Added})=="bcead");
    assert(order(list,t,{TrackSort::Added,true})=="daebc");

    // Rows: the place in the list and in the order, an item only while looked at.
    Rows rows;rows.show(list,t,{TrackSort::Title});
    assert(rows.size()==5&&rows[0].name=="alto"&&rows[0].sourceIndex==4&&rows.rowOf(4)==0&&rows[4].name.empty()&&!rows[4].metadataReady);
    assert(rows[0].uri==uriOf(4)&&rows[0].durationMs==4000&&rows[2].album.name=="Two");
    blob.clear();title(blob,3,"zz","z");t.add(blob.data(),blob.size());assert(rows[4].name=="zz");
    rows.append({song(5,95)},{TrackSort::Added});assert(rows.size()==6&&rows[0].uri==uriOf(5)&&rows.ids()[1]==song(1).id);
    rows.sort({});assert(rows[1].sourceIndex==1);
    std::vector<CatalogItem> items(3);items[0].uri=uriOf(1);items[1].uri=uriOf(2);items[2].kind=CatalogItem::ALBUM;items[2].uri="spotify:album:x";
    rows.show(items);assert(!rows.songs()&&rows.size()==3&&rows.ids().size()==2);

    // Ten thousand songs with their titles.
    std::vector<Song> many;blob.clear();t.clear();
    for(int i=0;i<10000;i++){many.push_back(song(i,i));char n[40];snprintf(n,sizeof(n),"Song number %d of a list",i*7919%10000);title(blob,i,n,"Some artist","Some album");}
    t.add(blob.data(),blob.size());assert(t.count()==10000&&!t.full());
    rows.show(many,t,{TrackSort::Title});assert(rows[0].name=="Song number 0 of a list");
    printf("10,000 titles: %u KB, on the memory stick %u KB\n",unsigned(t.bytes()/1024),unsigned(blob.size()/1024));

    // The memory stick: a list and its order.
    auto file=ListStore::fileOf("spotify:playlist:37i9dQZF1DXcBWIGoYBM5M","");
    assert(file!=ListStore::fileOf("spotify:playlist:37i9dQZF1DXcBWIGoYBM5m",""));       // FAT has one case
    assert(ListStore::fileOf("spotify:album:1","").empty()&&ListStore::fileOf("spotify:playlist:../../x","").empty());
    assert(ListStore::fileOf(LIKED_SONGS_URI,"me")!=ListStore::fileOf(LIKED_SONGS_URI,"you"));
    std::vector<Song> back;TrackOrder o;
    assert(!ListStore::read(file,back,o));assert(ListStore::write(file,list,{}));
    ListStore::setOrder(file,{TrackSort::Artist,true});
    assert(ListStore::read(file,back,o)&&back==list&&(o==TrackOrder{TrackSort::Artist,true}));
    // No room left on the card: the list kept before is still there.
    auto fewer=list;fewer.pop_back();assert(symlink("/dev/full","lists/new.tmp")==0);
    assert(!ListStore::write(file,fewer,{}));assert(ListStore::read(file,back,o)&&back==list);
    assert(access("lists/new.tmp",F_OK)!=0&&ListStore::write(file,fewer,{})&&ListStore::read(file,back,o)&&back==fewer);
    assert(truncate(file.c_str(),40)==0);assert(!ListStore::read(file,back,o)&&back.empty());

    std::vector<CatalogItem> library(2),again;library[0].uri=LIKED_SONGS_URI;library[0].name="Liked Songs";library[1].uri="spotify:playlist:a";library[1].name="\u00c9t\u00e9";library[1].size=3764;library[1].largeUrl="large";
    ListStore::writeLibrary("me",library);assert(!ListStore::readLibrary("you",again));
    assert(ListStore::readLibrary("me",again)&&again.size()==2&&again[1].name==library[1].name&&again[1].size==3764&&again[1].largeUrl=="large");

    // Titles: only the wanted ones come back; a record cut by a loss of power
    // does not hide those written after it.
    auto found=[](std::vector<SongId> ids){Titles t;ListStore::findTitles(std::move(ids),[&](std::string s){t.add(s.data(),s.size());});return t.count();};
    ListStore::addTitles(blob);
    assert(found({song(1).id,song(9999).id,song(9999).id,song(20000).id})==2);
    long size=0;if(FILE *f=fopen("lists/titles.bin","rb")){fseek(f,0,SEEK_END);size=ftell(f);fclose(f);}
    assert(truncate("lists/titles.bin",size-3)==0);assert(found({song(9999).id})==0);
    std::string small;title(small,20001,"x","y","");ListStore::addTitles(small);small.clear();title(small,20002,"x","y","");ListStore::addTitles(small);
    assert(found({song(9998).id,song(20001).id,song(20002).id})==3);
    // Over 4 MB it starts again.
    for(int i=0;i<6;i++)ListStore::addTitles(blob);
    assert(found({song(5).id})==1&&found({song(20001).id})==0);

    std::vector<CatalogItem> l(4);l[0].uri=LIKED_SONGS_URI;l[0].name="Liked Songs";l[1].name="b";l[1].subtitle="Z";l[2].name="\u00c0";l[3].name="C";
    sortLibrary(l,LibrarySort::Ascending);assert(l[0].name=="Liked Songs"&&l[1].name=="\u00c0"&&l[3].name=="C");
    sortLibrary(l,LibrarySort::Descending);assert(l[1].name=="C");
    sortLibrary(l,LibrarySort::Folder);assert(l[3].name=="b");
    // Hearts: shown at once, one request at a time, taken back on a failure.
    {
        Likes likes;auto a=song(1).id,b=song(2).id,c=song(3).id;assert(!likes.known());
        std::vector<Song> all={song(3,30),song(2,20)};likes.set(all);assert(likes.known()&&!likes.has(a)&&likes.has(b)&&likes.has(c));
        assert(likes.press(a,true,40)&&likes.has(a));assert(likes.answer(a,true,1000)==Likes::Done&&likes.has(a));
        assert(likes.press(b,false,41)&&!likes.has(b));assert(likes.answer(b,false,2000)==Likes::Failed&&likes.has(b));
        // Pressed twice before the first answer, then three times.
        assert(likes.press(c,false,42)&&!likes.press(c,true,43));assert(likes.answer(c,true,3000)==Likes::Again&&likes.answer(c,true,4000)==Likes::Done&&likes.has(c));
        assert(likes.press(b,false,44)&&!likes.press(b,true,45)&&!likes.press(b,false,46)&&likes.answer(b,true,5000)==Likes::Done&&!likes.has(b));
        // Taken back before the answer, and the request failed: nothing to say.
        assert(likes.press(b,true,47)&&!likes.press(b,false,48)&&likes.answer(b,false,6000)==Likes::Done&&!likes.has(b));
        // Spotify's list was asked for just after, and does not know yet.
        likes.correct(all,7000);assert(all.size()==2&&all[0].id==a&&all[0].added==40&&all[1].id==c);likes.set(all);assert(likes.has(a)&&!likes.has(b));
        // Much later the list is right, whatever was pressed here before.
        std::vector<Song> later={song(2,20)};likes.correct(later,4000000000ull);assert(later.size()==1);likes.set(later);assert(!likes.has(a)&&likes.has(b));
        // The heart does not jump back when a list arrives before the answer.
        assert(likes.press(a,true,50));likes.set(later);assert(likes.has(a));assert(likes.answer(a,false,1)==Likes::Failed&&!likes.has(a));
    }
    puts("PASS songs: addresses, titles, orders, rows, hearts, memory stick");
}
