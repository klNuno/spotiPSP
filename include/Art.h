#pragma once
#include "Draw.h"
#include "NetWorker.h"
#include "Tint.h"
#include <array>
#include <cstdint>
#include <string>
#include <vector>
class Runtime;
// Covers: the playing one, large for the player and small for the bar, the one of
// the open list, and a set of small ones for the rows. Downloads and decoding
// have a thread of their own, so neither lists nor pictures wait for each other.
// They run one at a time, and only while the sound buffer is comfortable. Each
// cover gives its page a colour.
class Art {
public:
    static constexpr int Big=200,Small=36,Page=76,ThumbSize=32;    // pixels
    static constexpr int SmallU=208;                // the small one lies beside the large one
    struct Cover { bool picture=false; uint32_t color=Tint::Plain; Draw::Texture texture; };
    explicit Art(Runtime &r):runtime(r){}
    void init();
    void show(const std::string &url);              // the playing song's, "" for none
    void open(const std::string &url);              // the open list's; `Liked` for Liked Songs
    static constexpr const char *Liked="liked";
    // GUI thread, before each frame. True while something is moving.
    bool step(float dt);
    const Cover &back() const {return covers[front^1];}
    const Cover &shown() const {return covers[front];}
    // The same picture, for when it is shown smaller.
    const Draw::Texture &soft(const Cover &c) const {return softened[&c-covers];}
    float fade() const {return mix;}                // of shown() over back()
    const Cover &page() const {return list;}
    float pageFade() const {return listMix;}
    void frame(){wants.clear();}                    // before the small covers of a frame are drawn
    // A small cover, or -1 when it is not here yet. The nearest to the chosen
    // row is fetched first.
    int thumb(const std::string &url,bool round=false,int distance=0);
    static int slotU(int slot){return slot%Columns*ThumbSize;}
    static int slotV(int slot){return slot/Columns*ThumbSize;}
    float thumbFade(int slot) const;                // 0 to 1 as it appears
    bool idle() const {return !busy&&wants.empty();}
    uint32_t thumbColor(const std::string &url) const;      // 0 when it is not here
    const Draw::Texture &thumbs() const {return atlas;}     // at their own size
    const Draw::Texture &scaled() const {return smooth;}    // at any other
    void hold(bool scrolling){held=scrolling;}      // no requests while a list flies by
    // Decodes a picture, cuts it to size and finds its colour. Any thread.
    struct Ready { std::vector<uint32_t> pixels; uint32_t color=Tint::Plain; };
    static bool prepare(const uint8_t *data,int size,Ready &out);
    static bool preparePage(const uint8_t *data,int size,Ready &out);
    static bool prepareThumb(const uint8_t *data,int size,uint32_t *out);
    void jobLost();                                 // it ended without an answer, for lack of memory
    NetWorker &thread(){return worker;}             // for a request nobody waits for
    unsigned placed=0;                              // small covers since the start, for the checks
private:
    static constexpr int Columns=8,Slots=64;        // the first one is Liked Songs, for good
    struct Slot { uint32_t key=0,color=0; unsigned used=0; uint64_t at=0; };
    struct Want { std::string url; uint32_t key; bool round; int distance; };
    // What did not come is asked for again, later each time.
    struct Miss { uint32_t key=0; int tries=0; uint64_t until=0; };
    Runtime &runtime;
    NetWorker worker;
    Cover covers[2],list;Draw::Texture softened[2];int front=0;float mix=1,listMix=1;
    std::string wanted,current,listWanted,listCurrent;
    bool lost=false,listLost=false;                 // current is here, without its picture
    bool busy=false,held=false,offline=false;
    std::array<Slot,Slots> slots;unsigned now=1;uint64_t lastPut=0,rest=0;
    Draw::Texture atlas,smooth;uint32_t *pixels=nullptr;
    std::vector<Want> wants;
    std::array<Miss,32> misses;int nextMiss=0;
    bool later(uint32_t key) const;                 // failed a moment ago
    void missed(uint32_t key);
    bool quiet();
    void put(int slot,uint32_t key,const uint32_t *image,float radius);
    void place(uint32_t key,const uint32_t *image,bool round);
    void fetchThumbs();
    void fetchCover();
    void fetchPage();
};
