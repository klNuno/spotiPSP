#pragma once
#include "Runtime.h"
#include "Catalog.h"
#include "BrowseCache.h"
#include <atomic>
#include <functional>
#include <string>
#include <vector>
// The lists and the queue. GUI thread only.
struct Browser {
    // A page left behind, to come back to with Circle.
    struct View {
        std::vector<CatalogItem> rows;
        std::vector<std::string> tracks;
        std::string title,context,query;
        CatalogItem about;
        int selected=0,searchKind=0,total=0;
        bool isSearch=false,isArtist=false;
    };
    enum Repeat { RepeatOff, RepeatAll, RepeatTrack };
    Runtime &runtime;
    std::vector<CatalogItem> rows;
    std::vector<std::string> tracks,playingQueue,playingOrder;   // the queue as it plays, and as the list had it
    std::string title="Library",context,playingContext,playingTitle,error,query;
    CatalogItem about;             // the playlist, album or artist on screen
    std::vector<std::string> recent;   // playlists played on this PSP, the last one first
    int selected=0,total=0,queueOffset=0,searchKind=0,repeat=RepeatOff;
    std::atomic<unsigned> generation{0};
    unsigned page=0;               // changes when another list is shown
    bool busy=false,metadataBusy=false,isSearch=false,isLibrary=false,isQueue=false,isArtist=false,sorting=false,shuffled=false;
    LibrarySort librarySort=LibrarySort::Spotify;
    TrackSort trackSort=TrackSort::Spotify;
    size_t sortReady=0;
    uint64_t nextSortRequest=0;
    BrowseCache cache;
    std::vector<CatalogItem> libraryRows;
    uint64_t libraryFetched=0;
    std::string librarySelection;
    std::vector<View> history;
    View search_;                  // the last results, for when the section is opened again
    bool settingsLoaded=false;
    explicit Browser(Runtime &r);
    void library(bool force=false);
    void cycleSort();
    void cycleTrackSort();
    void finishTrackSort();
    void continueSort();
    void fetchMetadata(std::vector<std::string>,bool);
    void loadSettings();
    void saveSettings();
    void showLibrary();
    void showTracks(const std::vector<std::string>&);
    void open(CatalogItem);
    void search(std::string,int=0);
    void searchMore();
    bool reopenSearch();
    void close(){leave();title.clear();}
    void showQueue();
    bool back();
    void metadata(int);
    void play(int);
    void activate();
    int playingIndex() const;
    bool playsHere() const {return !context.empty()&&context==playingContext&&!playingQueue.empty();}
    void setShuffle(bool);
    void cycleRepeat();
    void continueQueue();
    void restartQueue();
private:
    enum class Past { Forget, Keep, Add };      // of `history`, when leaving a list
    unsigned leave(Past=Past::Forget);
    void show(View);
    static constexpr size_t RecentCount=8;
    void remember();
    enum class Send { Now, After, Around };     // instead of the playing song, after it, around it
    void sendQueue(Send);
    mutable int lastIndex=0;
};
