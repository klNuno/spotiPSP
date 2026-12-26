#pragma once
#include "Draw.h"
#include <array>
#include <cstdint>
#include <string>
#include <vector>
class Runtime;
// Covers: the disc's label and the wash behind it for the playing track, small
// ones for the lists. Downloads and decoding run on the network worker, one at
// a time, and only while the sound buffer is comfortable.
class Art {
public:
    static constexpr int Label=218,ThumbSize=24;    // pixels
    struct Cover { bool picture=false; Draw::Texture label,wash; };
    explicit Art(Runtime &r):runtime(r){}
    void init();
    void show(const std::string &url);              // "" for the blank disc
    // GUI thread, before each frame. True while something is moving.
    bool step(float dt);
    const Cover &back() const {return covers[front^1];}
    const Cover &shown() const {return covers[front];}
    const Draw::Texture &still() const {return dusk;}
    float fade() const {return mix;}                // of shown() over back()
    // Texel origin of a small cover, or false when it is not here yet.
    bool thumb(const std::string &url,int &u,int &v);
    const Draw::Texture &thumbs() const {return atlas;}
    void hold(bool scrolling){held=scrolling;}      // no requests while a list flies by
    // Decodes a picture and turns it into a label and a wash. Any thread.
    struct Ready { std::vector<uint32_t> label,wash; };
    static bool prepare(const uint8_t *data,int size,Ready &out);
    static bool prepareThumb(const uint8_t *data,int size,uint32_t *out);
private:
    static constexpr int Columns=8,Slots=64;
    struct Slot { uint32_t key=0; unsigned used=0; };
    Runtime &runtime;
    Draw::Texture dusk;                             // behind the blank disc
    Cover covers[2];int front=0;float mix=1;
    std::string wanted,current;
    bool busy=false,held=false;
    std::array<Slot,Slots> slots;unsigned now=1;
    Draw::Texture atlas;uint32_t *pixels=nullptr;
    std::string next;                               // small cover to fetch
    uint32_t failed[16]={};int failures=0;
    void put(uint32_t key,const uint32_t *image);
    void fetchThumb();
    void fetchCover();
    void blank();                                   // fades to the blank disc
};
