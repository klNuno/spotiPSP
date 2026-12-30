#pragma once
#include "Lyrics.h"
#include "PlayerModel.h"
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
class Runtime;
// The words of the playing song: asked for once the full player shows it, then
// followed line by line. GUI thread only.
class LyricsView {
public:
    enum State { Waiting, Ready, None, Failed };
    explicit LyricsView(Runtime &r):runtime(r){}
    // `wanted`: the player is on screen. True while something moves.
    bool step(float dt,const PlayerModel::Snapshot &song,bool wanted,bool shown);
    void draw(int x,int y,int w,int h,float alpha);
    // Up and Down choose a line, or move the text of a song without times.
    void move(int lines);
    int chosen() const;                             // where the chosen line starts, -1 for none
    void follow(){picked=-1;}
    State state() const {return at;}
    int line() const {return active;}               // for the checks
    int height() const {return middles.empty()?-1:middles[std::max(0,active)]-int(scroll);}     // of that line, on screen
    int count() const {return int(words->lines.size());}
private:
    static constexpr int Pitch=24,Gap=10,Rows=3,Top=20;     // Top: clear of the fade
    struct Row { std::string text; int y,line; };
    Runtime &runtime;
    std::shared_ptr<const Lyrics> words=std::make_shared<Lyrics>();
    std::string uri;State at=Waiting;bool busy=false;
    int tries=0;uint64_t askAt=0,rest=0;
    std::vector<Row> rows;std::vector<int> middles;int width=0,tall=0,view=0;
    int active=-1,before=-1,picked=-1;float lit=1,scroll=0,target=0,angle=0;bool placed=false;     // `placed`: the text found its first place
    void fetch();
    void lay(int w);
};
