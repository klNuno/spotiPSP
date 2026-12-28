#pragma once
#include "Art.h"
#include "Browser.h"
#include "LyricsView.h"
#include "Sleep.h"
#include "Update.h"
#include <functional>
// What is on screen and what the buttons do. GUI thread only.
//
// Spotify's desktop window on 480x272: the sections at the left, one panel that
// takes the colour of the cover it shows, and the bar with the playing song.
// The full player slides over them from the bottom, and Triangle opens a menu
// at the right, as everywhere on the console.
class Ui {
public:
    enum Section { Home, Search, Library, Queue, Settings, Sections };
    struct Pad { unsigned pressed=0,held=0; int stick=0; };   // stick: -127 up, 127 down
    std::function<std::string()> keyboard;
    std::function<void()> hardwareTest;
    std::function<bool()> wifi;                     // the console's window of networks; false if it could not open
    Ui(Runtime &r,Browser &b,Art &a):lyrics(r),update(a.thread()),runtime(r),browser(b),art(a){b.tell=[this](std::string text){say(std::move(text));};}
    // True if the screen has to be drawn again.
    bool step(const Pad&,float dt);
    void draw();
    void draw(const Playing&);
    void show(Section);
    int section() const {return at;}
    int tileIndex() const {return tile;}
    int tileCount() const {return int(tiles.size());}
    bool playerOpen() const {return player;}
    bool lyricsOpen() const {return player&&words;}
    bool menuOpen() const {return menu;}
    int menuIndex() const {return menuAt;}
    bool onButton() const {return button;}
    const std::string &saying() const {return said;}
    int choiceIndex() const {return choices.empty()?-1:choice;}     // in the open list of choices
    std::vector<std::string> choiceNames() const;
    std::vector<std::string> tileNames() const {std::vector<std::string> n;for(auto &t:tiles)n.push_back(t.name);return n;}
    LyricsView lyrics;
    Update update;
    Sleep sleep;
    bool tuningOpen() const {return tuning;}
    int bandIndex() const {return band;}
    int settingIndex() const {return setting;}
    bool carrying() const {return carried>=0;}
private:
    Runtime &runtime;Browser &browser;Art &art;
    Playing now;                                    // refreshed by draw()
    Section at=Home;
    bool player=false,words=false,menu=false,button=false;     // `button`: the green one of a list is chosen
    int menuAt=0;
    float open=0,wide=0,verse=0,enter=1;            // 0 to 1: the player, the menu, the lyrics, a new page
    float scroll=0,cursor=0;int target=0,setting=0,tile=0;unsigned page=~0u;Section pageAt=Sections;
    float angle=0,rested=0,stickRows=0,leaned=0,pushed=0,flight=0,beat=0;bool waited=false;bool slides=false;   // a title is too long and slides
    uint64_t repeatAt=0,seekAt=0;int repeats=0,seekTo=-1;std::string seekFor;     // the song the jump is for
    uint32_t washFrom=0,washTo=0;float washed=1;    // the panel's colour, from one page to the next
    std::string notice,slid,said;float noticeAge=0,saidAge=0;bool alert=false,told=false;   // `said`: what a press just did
    std::vector<CatalogItem> tiles;unsigned tilesOf=~0u;std::string tileUri;    // tileUri: the chosen one
    void chosenTile();
    struct TileLines { int room=0,count=0; std::string name,text[2]; } tileLines[8];
    // A list of choices over the page: the orders of a list under their button,
    // or what can be done with a song, at the right.
    struct Choice { std::string name; int id=0,arrow=0; bool on=false; Draw::Icon icon=Draw::Check; };
    enum Offer { Orders, Song, Timer };             // what the choices are
    std::vector<Choice> choices;int choice=0;Offer offer=Song;float unfold=0;
    std::vector<Choice> folding;int foldingAt=0;Offer folded=Song;    // still drawn while it closes
    CatalogItem chosen;                             // the song they are for
    enum { AddToQueue, Like, ToArtist, ToAlbum, NewSearch, Move, Remove };
    enum Setting { Quality, Look, Tones, SleepTimer, Idle, Here, Network, Reload, Release, Hardware, SettingCount };
    bool tuning=false;int band=0;float tune=0;      // the equalizer over the page
    void tones(unsigned pressed);
    void tonesPage();
    void openTimer();
    void network();
    int carried=-1;uint64_t dropAt=0;               // the place of the song that moves in the queue; when to tell the player
    void carry(unsigned pressed);
    void putDown();
    void openSort();
    void openSong(const CatalogItem&);
    void closeChoices(){choices.clear();}
    void choose(const Choice&);
    void overlay(unsigned pressed);
    const CatalogItem *song() const;                // the chosen row, when it is one
    void say(std::string text){said=std::move(text);saidAge=0;}
    bool nested() const;
    bool onHome() const {return at==Home&&!nested();}
    bool sortable() const;
    bool buffering();
    int head() const;                               // from the top of a page to its first row
    int entries() const;
    uint32_t pageColor() const;
    uint32_t wash() const;
    uint32_t shade(uint32_t,float) const;
    void select(int);
    void lists(const Pad&,unsigned pressed);
    void home(unsigned pressed);
    void playerKeys(const Pad&,unsigned pressed);
    void transportKeys(unsigned pressed);
    void ask();
    void change();
    void seek(int by);
    void findTiles();
    int slide(int wide,int room);
    void picture(const std::string &url,const CatalogItem&,int x,int y,int size,int distance);
    void dots(int cx,int cy,uint32_t color);
    void bars(int x,int y);
    void signIn();
    void sidebar();
    void panel();
    void homePage();
    void listHead();
    void searchHead();
    void sticky();
    void rows();
    void row(const CatalogItem&,int index,int y,bool selected);
    void skeleton(int y,unsigned seed,float light);
    void settings();
    void choicesPage();
    void message();
    void bar();
    void track(int dy);
};
