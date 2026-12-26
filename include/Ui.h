#pragma once
#include "Art.h"
#include "Browser.h"
#include <functional>
// What is on screen and what the buttons do. GUI thread only.
//
// The disc is the playing track. It waits at the right of the lists, cut by the
// edge of the screen, and slides to the middle when the player opens.
class Ui {
public:
    enum Section { Library, Search, Queue, Settings, Sections };
    struct Pad { unsigned pressed=0,held=0; int stick=0; };   // stick: -127 up, 127 down
    std::function<std::string()> keyboard;
    std::function<void()> hardwareTest;
    Ui(Runtime &r,Browser &b,Art &a):runtime(r),browser(b),art(a){}
    // True if the screen has to be drawn again.
    bool step(const Pad&,float dt);
    void draw();
    void show(Section);
    int section() const {return at;}
    bool playerOpen() const {return player;}
private:
    static constexpr int Top=29,Pitch=28,Rows=7;
    Runtime &runtime;Browser &browser;Art &art;
    Playing now;                                    // refreshed by draw()
    Section at=Library;
    bool player=false;
    float open=0;                                   // 0 the lists, 1 the player
    float scroll=0,bar=0;                           // pixels, on their way to `first` and `selected`
    int first=0,setting=0;unsigned page=~0u;
    float angle=0,rested=0,stickRows=0;bool slides=false;   // the selected title is too long and slides
    uint64_t repeatAt=0,seekAt=0;int repeats=0,seekTo=-1;
    bool nested() const;
    bool buffering();
    void select(int);
    void lists(const Pad&,unsigned pressed);
    void transportKeys(unsigned pressed);
    void ask();
    void change();
    void turnOver(int by);
    void seek(int by);
    void background();
    void disc(float x,float y,float r);
    void signIn();
    void header();
    void rows();
    void row(const CatalogItem&,int y,bool selected);
    void settings();
    void hints();
    void strip();
    void track();
    int key(Draw::Icon,int x,int baseline,const std::string&,uint32_t color);
    int keyText(const char*,int x,int baseline,const std::string&);
};
