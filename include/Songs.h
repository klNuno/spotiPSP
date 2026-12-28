#pragma once
#include "Catalog.h"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
// Songs in as little memory as they need: a list of 10,000 is 200 KB, and its
// titles, artists, albums and covers one megabyte. As CatalogItems they took
// six, which a PSP-1000 does not have.

// The 128 bits a "spotify:track:" address spells in 22 characters.
struct SongId {
    uint32_t w[4]={};
    bool operator==(const SongId &o) const {return w[0]==o.w[0]&&w[1]==o.w[1]&&w[2]==o.w[2]&&w[3]==o.w[3];}
    bool operator!=(const SongId &o) const {return !(*this==o);}
    bool operator<(const SongId &o) const {for(int i=0;i<4;i++)if(w[i]!=o.w[i])return w[i]<o.w[i];return false;}
    explicit operator bool() const {return w[0]||w[1]||w[2]||w[3];}
};
bool songId(const char *uri,size_t size,SongId &out);       // false for anything but a song
inline bool songId(const std::string &uri,SongId &out){return songId(uri.data(),uri.size(),out);}
std::string songUri(const SongId&);
struct Song { SongId id; uint32_t added=0; bool operator==(const Song &o) const {return id==o.id&&added==o.added;} };

// What a row shows of a song. The same bytes in memory and on the memory stick:
// this head, then the three texts, then zeros up to a multiple of four.
struct TitleHead {
    enum { Gone=1 };                            // Spotify no longer has it
    SongId id;int32_t ms;uint8_t cover[20],name,artist,album,flags;
    const char *text() const {return reinterpret_cast<const char*>(this+1);}
    size_t bytes() const {return (sizeof(TitleHead)+name+artist+album+3)&~size_t(3);}
};
void appendTitle(std::string &out,const SongId&,const TrackMeta&);
void appendGone(std::string &out,const SongId&);
std::string coverOf(const TitleHead&);           // "" for none

class Titles {
    static constexpr size_t Block=16*1024;
    std::vector<std::unique_ptr<char[]>> blocks_;size_t used_=Block;
    std::vector<const TitleHead*> table_;size_t count_=0;       // open addressing, a power of two
    const TitleHead **place(const SongId&);
public:
    size_t limit=1536*1024;
    unsigned version=1;                         // changes with the content
    void add(const char *data,size_t size);     // whole records, one after another
    const TitleHead *find(const SongId&) const;
    size_t count() const {return count_;}
    size_t bytes() const {return blocks_.size()*Block+table_.size()*sizeof(void*);}
    bool full() const {return bytes()+Block>limit;}
    void clear();
};

enum class TrackSort { Custom, Title, Artist, Album, Added, Count };     // saved: add at the end
struct TrackOrder {
    TrackSort by=TrackSort::Custom;bool reversed=false;
    bool needsTitles() const {return by==TrackSort::Title||by==TrackSort::Artist||by==TrackSort::Album;}
    bool operator==(const TrackOrder &o) const {return by==o.by&&reversed==o.reversed;}
};
const char *trackSortLabel(TrackSort mode);
enum class LibrarySort { Spotify, Ascending, Descending, Folder, Count };
const char *librarySortLabel(LibrarySort mode);
void sortLibrary(std::vector<CatalogItem> &rows,LibrarySort mode);
// Lower case without accents, for a comparison: the next letter of a UTF-8 text.
unsigned foldNext(const unsigned char *&p,const unsigned char *end);
int foldCompare(const char *a,size_t an,const char *b,size_t bn);
// Songs whose title is not known yet go last, in the order of the list.
std::vector<uint16_t> sortSongs(const std::vector<Song>&,const Titles&,TrackOrder);

// The rows of a page: whole items, or the songs of a list, which become items
// only while they are looked at.
class Rows {
    std::vector<CatalogItem> items_;
    std::vector<Song> songs_;std::vector<uint16_t> order_;
    const Titles *titles_=nullptr;
    struct Seen { uint32_t row=~0u;unsigned titles=0;CatalogItem item; };
    mutable std::vector<Seen> seen_;
public:
    static constexpr size_t Most=10000;
    size_t size() const {return titles_?songs_.size():items_.size();}
    bool empty() const {return !size();}
    bool songs() const {return titles_!=nullptr;}
    const CatalogItem &operator[](size_t) const;
    void clear();
    void show(std::vector<CatalogItem> items){clear();items_=std::move(items);}
    void add(std::vector<CatalogItem> items);
    void show(std::vector<Song>,const Titles&,TrackOrder);
    void append(const std::vector<Song>&,TrackOrder);
    void sort(TrackOrder);
    const Song &song(size_t row) const {return songs_[order_[row]];}
    size_t source(size_t row) const {return titles_?order_[row]:row;}
    size_t rowOf(size_t source) const;
    // In a list shown in its own order.
    void move(size_t from,size_t to);
    void remove(size_t row);
    const std::vector<Song> &list() const {return songs_;}
    const TitleHead *title(size_t row) const {return titles_?titles_->find(song(row).id):nullptr;}
    // The songs from the first row on, for the player: those of the list, or the
    // first ones of an artist or of results.
    std::vector<SongId> ids() const;
};
