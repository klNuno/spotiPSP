#include "Ui.h"
#include "UiKit.h"
#include <algorithm>
#include <cstdio>
// The full player: Spotify's own, on its side. Down turns it into the lyrics:
// the cover shrinks into a corner and the words take the page.

using Draw::Font;
using namespace Theme;
using namespace UiKit;

void Ui::track(int dy){
    auto &s=now.song;float f=art.fade();
    uint32_t c=mix(art.back().color,art.shown().color,f);if(now.nothing())c=Tint::Plain;
    float v=words?ease(verse):1-ease(1-verse);          // 0: the cover, 1: the lyrics
    Draw::gradient(0,0,480,272,c,mix(c,rgb(0x121212),.82f-.4f*v));
    constexpr int CoverX=20,CoverY=36,Left=244,Right=460,Room=Right-Left,Center=(Left+Right)/2;
    int size=Art::Big-int((Art::Big-Art::Small)*v+.5f),x=CoverX,y=CoverY-int((CoverY-10)*v+.5f);bool moved=v>0;
    if(!art.shown().picture||f<1){Draw::round(x,y,size,size,moved?4:8,rgb(0x2a2a2a));if(!art.shown().picture&&f>=1)Draw::icon(v>.5f?Draw::Note:Draw::NoteBig,x+size/2,y+size/2,rgb(0x7c7c7c));}
    auto large=[&](const Art::Cover &c,float a){
        if(!c.picture)return;
        if(v>=1)Draw::image(c.texture,x,y,size,size,Art::SmallU,0,Art::Small,Art::Small,alpha(White,a));
        else Draw::image(moved?art.soft(c):c.texture,x,y,size,size,0,0,Art::Big,Art::Big,alpha(White,a));
    };
    if(f<1)large(art.back(),1);
    large(art.shown(),f);
    float page=std::clamp(1-2*v,0.f,1.f),text=std::clamp(2*v-1,0.f,1.f);
    int position=seekTo>=0?seekTo:s.positionMs;uint32_t quiet=rgb(0xffffff,120);
    auto progress=[&](int x,int y,int w){
        Draw::round(x,y-2,w,4,2,Groove);if(s.durationMs<=0)return;
        int done=int(int64_t(w)*std::min(position,s.durationMs)/s.durationMs);
        if(done>3)Draw::round(x,y-2,done,4,2,White);
        Draw::circle(x+std::clamp(done,4,w-4),y,seekTo>=0?6:4,White);
        Draw::time(Font::Small,x,y+19,position,seekTo>=0?White:Soft,false);Draw::time(Font::Small,x+w,y+19,s.durationMs,Soft,true);
    };
    if(text>0){
        // The title once the cover has left its place.
        Draw::layer(std::clamp(5*v-4,0.f,1.f),dy);
        Draw::text(Font::Strong,68,25,s.name,White,300);
        if(s.error.empty())Draw::text(Font::Small,68,41,s.artist,Soft,300);else Draw::text(Font::Small,68,41,s.error,rgb(0xff9aa5),390);
        Draw::layer(text,dy);
        lyrics.draw(CoverX,58,440,172,1);
        progress(CoverX,242,440);
        int from=lyrics.chosen();const char *does=from>=0?"Play from here":s.paused?"Play":"Pause";
        hint(Draw::Cross,240-hintWidth(does)/2,261,does,Soft);
        hintRight(Draw::Circle,Right,25,"Cover",Soft);
        if(now.elsewhere&&s.error.empty())Draw::textRight(Font::Small,Right,41,now.device,Green);
        Draw::layer(1,dy);
    }
    if(page<=0)return;
    Draw::layer(page,dy);
    Draw::icon(Draw::Down,28,18,White);Draw::icon(Draw::Circle,48,18,Soft);
    if(now.nothing()){Draw::text(Font::Title,Left,130,"Nothing is playing",White,Room);Draw::text(Font::Body,Left,152,"Choose a song in your library.",Soft,Room);Draw::layer(1,dy);return;}
    if(!now.elsewhere&&!browser.playingTitle.empty()){
        auto from=[&](const char *kind){return browser.playingContext.find(kind)!=std::string::npos;};
        Draw::textCenter(Font::Small,240,15,browser.playingContext.empty()?"Playing from search":from(":album:")?"Playing from album":from(":artist:")?"Playing from artist":"Playing from playlist",Soft,300);
        Draw::textCenter(Font::Small,240,29,browser.playingTitle,White,300);
    }
    int index=now.elsewhere?-1:browser.playingIndex();
    if(index>=0)Draw::textRight(Font::Small,Right,22,groupDigits(index+1)+" of "+groupDigits(browser.playingQueue.size()),Soft);
    // The heart beside the title, its key under it.
    SongId id;bool heart=browser.likes.known()&&songId(s.uri,id);int room=heart?Room-34:Room;
    if(heart){
        bool on=browser.likes.has(id);
        if(beat>0)Draw::circle(Right-11,82,20,rgb(0xffffff,uint32_t(70*beat)));
        Draw::icon(on?Draw::Liked:Draw::Unliked,Right-11,82,on?Green:White);Draw::icon(Draw::Up,Right-11,104,quiet);
    }
    int wideName=Draw::width(Font::Title,s.name);
    Draw::text(Font::Title,Left-1,76,s.name,White,room,slide(wideName,room));
    Draw::text(Font::Body,Left,96,s.artist,Soft,room);
    if(!s.album.empty()&&s.album!=s.name)Draw::text(Font::Small,Left,113,s.album,Soft,room);
    progress(Left,134,Room);
    y=184;
    if(now.elsewhere){Draw::icon(Draw::ShuffleBig,Left+11,y,rgb(0xffffff,60));Draw::icon(Draw::RepeatBig,Right-11,y,rgb(0xffffff,60));}
    else{mode(Draw::ShuffleBig,Left+11,y,browser.shuffled,14,White,Green);mode(browser.repeat==Browser::RepeatTrack?Draw::RepeatOneBig:Draw::RepeatBig,Right-11,y,browser.repeat!=0,14,White,Green);}
    Draw::icon(Draw::PreviousBig,Center-53,y,White);Draw::icon(Draw::NextBig,Center+53,y,White);
    if(pushed>0)Draw::circle(Center,y,25,rgb(0xffffff,uint32_t(110*pushed)));
    Draw::circle(Center,y,22,White);
    if(buffering())dots(Center,y,Black);else Draw::icon(s.paused?Draw::PlayBig:Draw::PauseBig,Center+(s.paused?1:0),y,Black);
    // The key of each control under it.
    if(!now.elsewhere){Draw::icon(Draw::Square,Left+11,y+34,quiet);Draw::icon(Draw::Triangle,Right-11,y+34,quiet);}
    Draw::icon(Draw::KeyL,Center-53,y+34,quiet);Draw::icon(Draw::Cross,Center,y+34,quiet);Draw::icon(Draw::KeyR,Center+53,y+34,quiet);
    if(!s.error.empty())Draw::textCenter(Font::Small,240,258,s.error,rgb(0xf3727f),440);
    else if(now.elsewhere){Draw::icon(Draw::Device,CoverX+8,254,Green);Draw::text(Font::Small,CoverX+22,258,now.device,Green,200);}
    else{char rate[24];snprintf(rate,sizeof(rate),"%d kbit/s",runtime.bitrate.load());Draw::text(Font::Small,CoverX,258,rate,rgb(0xffffff,150));}
    if(s.error.empty()){int w=Draw::textRight(Font::Small,Right,258,"Lyrics",Soft);Draw::icon(Draw::Down,Right-w-12,254,Soft);Draw::icon(Draw::Mic,Right-w-32,254,Soft);}
    Draw::layer(1,dy);
}
