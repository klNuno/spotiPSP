#pragma once
#include "Art.h"
#include "Browser.h"
#include <functional>
// What is on screen and what the buttons do. GUI thread only.
//
// Spotify's desktop window on 480x272: the sections at the left, one panel that
// takes the colour of the cover it shows, and the bar with the playing song.
// The full player slides over them from the bottom.
class Ui {
public:
    enum Section { Home, Search, Library, Queue, Settings, Sections };
    struct Pad { unsigned pressed=0,held=0; int stick=0; };   // stick: -127 up, 127 down
    std::function<std::string()> keyboard;
    std::function<void()> hardwareTest;
    Ui(Runtime &r,Browser &b,Art &a):runtime(r),browser(b),art(a){}
    // True if the screen has to be drawn again.
    bool step(const Pad&,float dt);
    void draw();
    void draw(const Playing&);
    void show(Section);
    int section() const {return at;}
    int tileIndex() const {return tile;}
    bool playerOpen() const {return player;}
    bool menuOpen() const {return menu;}
    bool onButton() const {return button;}
private:
    Runtime &runtime;Browser &browser;Art &art;
    Playing now;                                    // refreshed by draw()
    Section at=Home;
    bool player=false,menu=false,button=false;      // `button`: the green one of a list is chosen
    float open=0,wide=0;                            // 0 to 1: the player, the menu
    float scroll=0;int target=0,setting=0,tile=0;unsigned page=~0u;
    float angle=0,rested=0,stickRows=0;bool slides=false;   // a title is too long and slides
    uint64_t repeatAt=0,seekAt=0;int repeats=0,seekTo=-1;std::string seekFor;     // the song the jump is for
    uint32_t washFrom=0,washTo=0;float washed=1;    // the panel's colour, from one page to the next
    std::string notice,slid;float noticeAge=0;bool alert=false;
    std::vector<int> tiles;uint64_t tilesOf=~0ull;std::string tilesFirst,tileUri;    // tileUri: the chosen one
    void chosenTile();
    struct TileLines { int room=0,count=0; std::string name,text[2]; } tileLines[8];
    bool nested() const;
    bool onHome() const {return at==Home&&!nested();}
    bool buffering();
    int head() const;                               // from the top of a page to its first row
    int entries() const;
    uint32_t pageColor() const;
    uint32_t wash() const;
    void select(int);
    void lists(const Pad&,unsigned pressed);
    void home(unsigned pressed);
    void transportKeys(unsigned pressed);
    void ask();
    void change();
    void seek(int by);
    void findTiles();
    int slide(int wide,int room);
    void picture(const std::string &url,const CatalogItem&,int x,int y);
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
    void settings();
    void message();
    void bar();
    void track();
};
