#pragma once
#include "Equalizer.h"
#include "Likes.h"
#include "Runtime.h"
#include "Songs.h"
#include <atomic>
#include <deque>
#include <functional>
#include <string>
#include <vector>
// The lists and the queue. GUI thread only.
struct Browser {
    // A page left behind, to come back to with Circle.
    struct View {
        Rows rows;
        std::string title,context,query,file;
        CatalogItem about;
        TrackOrder order;
        int selected=0,searchKind=0,total=0;
        bool isSearch=false,isArtist=false;
    };
    enum Repeat { RepeatOff, RepeatAll, RepeatTrack };
    Runtime &runtime;
    Rows rows;
    std::vector<SongId> playingQueue,playingOrder;     // the queue as it plays, and as the list had it
    std::string title="Library",context,playingContext,playingTitle,error,query;
    CatalogItem about;             // the playlist, album or artist on screen
    std::vector<Played> recent;    // lists played here or elsewhere, the last one first
    std::vector<CatalogItem> homeRows; // those of them the library does not have
    Equalizer::Levels tones{};
    int idleMinutes=10;            // without music nor a button before the console sleeps, 0 for never
    int selected=0,total=0,queueOffset=0,searchKind=0,repeat=RepeatOff;
    std::atomic<unsigned> generation{0};
    unsigned page=0;               // changes when another list is shown
    bool busy=false,isSearch=false,isLibrary=false,isQueue=false,isArtist=false,shuffled=false,light=false;
    LibrarySort librarySort=LibrarySort::Spotify;
    TrackOrder order;              // of the list on screen: each one keeps its own
    Titles titles;
    size_t titled=0;               // rows whose title is known
    bool titlesBusy=false;
    bool chosen=false;             // the user moved in this list: his row stays under his thumb
    int moved=0;                   // rows the chosen one was moved by, for the screen to follow
    std::vector<CatalogItem> libraryRows;
    uint64_t libraryFetched=0;     // 0: only what the memory stick remembers
    unsigned libraryVersion=0;     // changes with what Home shows
    bool libraryBusy=false;
    std::string librarySelection;
    std::vector<View> history;
    View search_;                  // the last results, for when the section is opened again
    bool settingsLoaded=false;
    explicit Browser(Runtime &r);
    void library(bool force=false);
    void sortLibraryBy(LibrarySort);
    // The orders this list offers, and the one in use. The same again turns it round.
    std::vector<TrackSort> orders() const;
    TrackSort orderShown() const;
    void sortBy(TrackSort);
    bool sorts() const {return rows.songs()&&!isQueue&&!busy;}
    bool sorting() const {return sorts()&&order.needsTitles()&&titled<rows.size()&&!titles.full();}
    // Every frame: asks for the titles of the rows on screen, then for the others.
    // `idle`: no picture waits for the network.
    void loadTitles(bool idle);
    void loadSettings();
    void saveSettings();
    void open(CatalogItem);
    // The album or the artist of a song.
    void openFrom(const std::string &uri,CatalogItem::Kind);
    void search(std::string,int=0);
    void searchMore();
    bool reopenSearch();
    void close(){leave();title.clear();}
    void showQueue();
    bool back();
    void play(int);
    // After the playing song, and after what was added before.
    void enqueue(const std::string &uri);
    // The songs still to come can change places, or leave.
    bool canMove(int row) const {return isQueue&&!busy&&row>=firstToCome()&&row<int(playingQueue.size());}
    int moveQueued(int from,int to);            // where it went, or -1: it plays already
    void removeQueued(int row);
    // The heart of a song, from anywhere.
    void like(const std::string &uri);
    // Every frame: Liked Songs is read once per start, a page at a time, when
    // nothing else needs the network. The hearts depend on it.
    void loadLikes(bool idle);
    // Every frame: what the account played last, for Home.
    void loadHome(bool idle);
    // A job ended without an answer, for lack of memory.
    void jobLost();
    Likes likes;
    std::function<void(std::string)> tell;      // what a press did, or could not do
    void activate();
    int playingIndex() const;
    bool playsHere() const {return !context.empty()&&context==playingContext&&!playingQueue.empty();}
    void setShuffle(bool);
    void cycleRepeat();
    void continueQueue();
    void moveQueue(int by);
    void restartQueue();
    // A list as if Spotify had just sent it.
    void remember(const std::string &uri,std::vector<Song>,TrackOrder);
private:
    enum class Past { Forget, Keep, Add };      // of `history`, when leaving a list
    unsigned leave(Past=Past::Forget);
    void show(View);
    void showLibrary();
    void showSongs(std::vector<Song>);
    void refresh(std::vector<Song>);            // the list as Spotify has it now
    void sortRows();
    std::shared_ptr<struct LikedPages> liked_;  // being read
    bool likedBusy=false,likedOnStick=false,likedRead=false;uint64_t likedNext=0;
    void readLiked();
    void sendLike(const SongId&,bool on);
    bool spare(bool idle);                      // nothing on screen, nor the sound, needs the network
    void failed();
    static constexpr size_t RecentCount=8;
    void rememberPlayed();
    int firstToCome() const;                    // in the queue; its size when nothing is
    bool homeBusy=false,unnamed=false;uint64_t homeNext=0;std::vector<std::string> nameless;   // unnamed: some may lack a name; nameless: Spotify has none for these
    void nameHome();
    void sendMoved();
    void saveHome();
    enum class Send { Now, After, Around };     // instead of the playing song, after it, around it
    void sendQueue(Send);
    mutable int lastIndex=0;
    mutable bool asked=false;unsigned heardBefore=0;       // the song at lastIndex, while the one before is still heard
    int addedFrom=0,addedEnd=0;                 // places of the songs added by hand
    // Lists read less than two minutes ago are not asked for again.
    struct Kept { std::string uri;std::vector<Song> songs;TrackOrder order;uint64_t at; };
    std::deque<Kept> kept_;
    const Kept *kept(const std::string &uri);
    std::string file;                           // of the list on screen, "" when it is not kept
    bool scanned=false;                         // the titles of the memory stick were looked through
    size_t cursor=0;unsigned titleFailures=0;uint64_t nextTitles=0,sortedAt=0;
    void countTitles();
    void askTitles(std::vector<SongId>);
};
