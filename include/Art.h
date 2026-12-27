#pragma once
#include "Draw.h"
#include "Tint.h"
#include <array>
#include <cstdint>
#include <string>
#include <vector>
class Runtime;
// Covers: the playing one, large for the player and small for the bar, the one of
// the open list, and a set of small ones for the rows. Downloads and decoding
// run on the network worker, one at a time, and only while the sound buffer is
// comfortable. Each cover gives its page a colour.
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
    float fade() const {return mix;}                // of shown() over back()
    const Cover &page() const {return list;}
    float pageFade() const {return listMix;}
    // Texel origin of a small cover, or false when it is not here yet.
    bool thumb(const std::string &url,int &u,int &v,bool round=false);
    uint32_t thumbColor(const std::string &url) const;      // 0 when it is not here
    const Draw::Texture &thumbs() const {return atlas;}     // at their own size
    const Draw::Texture &scaled() const {return smooth;}    // at any other
    void hold(bool scrolling){held=scrolling;}      // no requests while a list flies by
    // Decodes a picture, cuts it to size and finds its colour. Any thread.
    struct Ready { std::vector<uint32_t> pixels; uint32_t color=Tint::Plain; };
    static bool prepare(const uint8_t *data,int size,Ready &out);
    static bool preparePage(const uint8_t *data,int size,Ready &out);
    static bool prepareThumb(const uint8_t *data,int size,uint32_t *out);
private:
    static constexpr int Columns=8,Slots=64;        // the first one is Liked Songs, for good
    struct Slot { uint32_t key=0,color=0; unsigned used=0; };
    Runtime &runtime;
    Cover covers[2],list;int front=0;float mix=1,listMix=1;
    std::string wanted,current,listWanted,listCurrent;
    bool busy=false,held=false,offline=false;unsigned links=0;   // times the link came back
    std::array<Slot,Slots> slots;unsigned now=1;
    Draw::Texture atlas,smooth;uint32_t *pixels=nullptr;
    std::string next;bool nextRound=false;          // small cover to fetch
    uint32_t failed[16]={};int failures=0;
    bool quiet();
    void linkBack();
    void put(int slot,uint32_t key,const uint32_t *image,float radius);
    void fetchThumb();
    void fetchCover();
    void fetchPage();
};
