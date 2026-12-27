#pragma once
#include "Catalog.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <vector>

enum class LibrarySort { Spotify, Ascending, Descending, Folder, Count };
const char *librarySortLabel(LibrarySort mode);
void sortLibrary(std::vector<CatalogItem> &rows, LibrarySort mode);
enum class TrackSort { Spotify, TitleAscending, TitleDescending, Artist, Count };
const char *trackSortLabel(TrackSort mode);
void sortTracks(std::vector<CatalogItem> &rows,TrackSort mode);

// Session-only data. Bounds leave room for audio on a 32 MiB application heap.
class BrowseCache {
    struct List { std::string uri; std::vector<std::string> tracks; uint64_t until; size_t bytes; };
    struct Metadata { TrackMeta value; uint64_t until; size_t bytes; };
    std::deque<List> lists_;
    std::map<std::string,Metadata> metadata_;
    std::deque<std::string> metadataOrder_;
    // A cover is kept as the 20 bytes of its name: in full, those of a long list
    // take a quarter of a megabyte. All zeros: none.
    using Cover=std::array<uint8_t,20>;
    static bool pack(const std::string &url,Cover &out);
    static std::string unpack(const Cover &cover);
    struct Title {std::string uri,name,artist;Cover cover;size_t index;int durationMs;bool unavailable;};
    std::string titlesUri_;
    std::vector<Title> titles_;
    uint64_t titlesUntil_=0;
    size_t titleBytes_=0;
    size_t listBytes_=0,metadataBytes_=0;
public:
    static constexpr size_t ListLimit=512*1024, MetadataLimit=128*1024;
    static constexpr size_t TitleLimit=1024*1024;
    const std::vector<std::string> *list(const std::string &uri,uint64_t now);
    void rememberList(const std::string &uri,const std::vector<std::string> &tracks,uint64_t now);
    const TrackMeta *metadata(const std::string &uri,uint64_t now);
    void rememberMetadata(const std::string &uri,TrackMeta value,uint64_t now);
    bool restoreTitles(const std::string &uri,std::vector<CatalogItem> &rows,uint64_t now);
    void rememberTitles(const std::string &uri,const std::vector<CatalogItem> &rows,uint64_t now);
    void clear();
    size_t bytes() const { return listBytes_+metadataBytes_+titleBytes_; }
};
