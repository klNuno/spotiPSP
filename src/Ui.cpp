#include "Ui.h"
#include "Utils.h"
#include "Config.h"
#include <SpircController.h>
#include <pspctrl.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

using Draw::Font;
namespace {
constexpr uint32_t rgb(uint32_t hex,uint32_t alpha=255){return alpha<<24|(hex&255)<<16|(hex&0xff00)|hex>>16;}
constexpr uint32_t Paper=rgb(0xf5f2f9),Muted=rgb(0xb3abc0),Dim=rgb(0x857d94),Lilac=rgb(0xd2bbff),Ink=rgb(0x1f1633),InkSoft=rgb(0x54437c),
    Alert=rgb(0xffb3a6),Line=rgb(0xffffff,30),Groove=rgb(0xffffff,56);
// The colours the console prints on its own buttons.
uint32_t keyColor(Draw::Icon i){
    return i==Draw::Cross?rgb(0x8fbdf0):i==Draw::Circle?rgb(0xff8585):i==Draw::Square?rgb(0xf09be0):i==Draw::Triangle?rgb(0x73dcb4):Paper;
}
constexpr int Left=14,Right=332,Text=50;
constexpr int StripLine=247,StripBase=263;
const char *kinds[]={"Songs","Artists","Albums","Playlists"};
const int settingCount=4;

float ease(float t){return t*t*(3-2*t);}
float toward(float from,float to,float dt,float speed){float v=from+(to-from)*std::min(1.f,dt*speed);return fabsf(to-v)<.4f?to:v;}
Draw::Icon iconOf(const CatalogItem &r){
    if(r.uri=="spotify:collection:tracks")return Draw::Heart;
    return r.kind==CatalogItem::ARTIST?Draw::Person:r.kind==CatalogItem::ALBUM?Draw::Disc:r.kind==CatalogItem::PLAYLIST?Draw::Queue:Draw::Note;
}
uint32_t tint(const std::string &uri){
    static const uint32_t set[]={rgb(0x4a3f6b),rgb(0x3b5169),rgb(0x5e4257),rgb(0x3d5a55),rgb(0x5c4c3e),rgb(0x47485f)};
    unsigned h=0;for(unsigned char c:uri)h=h*31+c;return set[h%6];
}
std::string count(size_t n,const char *what){return groupDigits(int64_t(n))+" "+what+(n==1?"":"s");}
}

// Inside a playlist, an album or an artist.
bool Ui::nested() const {return !browser.context.empty();}
bool Ui::buffering(){return !now.elsewhere&&(now.song.loading||(runtime.audio&&runtime.audio->buffering&&!now.song.paused));}

// ---- Buttons

void Ui::show(Section s){
    at=s;
    if(s==Library)browser.library();
    else if(s==Search){if(!browser.reopenSearch())browser.close();}
    else if(s==Queue)browser.showQueue();
}
void Ui::select(int row){
    row=std::clamp(row,0,std::max(0,int(browser.rows.size())-1));
    if(row==browser.selected)return;
    browser.selected=row;rested=0;browser.metadata(row);browser.searchMore();
}
void Ui::turnOver(int by){at=Section((at+by+Sections)%Sections);show(at);}
void Ui::ask(){
    auto words=keyboard?keyboard():std::string();if(words.empty())return;
    at=Search;browser.search(words,browser.searchKind);
}
void Ui::change(){
    if(setting==0)runtime.quality(runtime.bitrate==96?160:runtime.bitrate==160?320:96);
    else if(setting==1){if(!runtime.browsingOnly&&now.elsewhere)runtime.net.post([this]{runtime.connect.transfer(DEVICE_ID);},true);}
    else if(setting==2){at=Library;browser.library(true);}
    else if(hardwareTest){runtime.command([](SpircController &p){p.setPause(true);});hardwareTest();}
}
// Presses add up; the jump is made once the thumb rests.
void Ui::seek(int by){
    if(now.nothing()||now.song.durationMs<=0)return;
    if(seekTo<0)seekTo=now.song.positionMs;
    seekTo=std::clamp(seekTo+by,0,std::max(0,now.song.durationMs-1000));seekAt=nowMicros()+400000;
}
void Ui::transportKeys(unsigned pressed){
    if(now.nothing())return;
    if(pressed&PSP_CTRL_START){if(runtime.ended&&!now.elsewhere)browser.restartQueue();else runtime.transport("toggle");}
    if(pressed&(PSP_CTRL_RTRIGGER|PSP_CTRL_LTRIGGER)){seekTo=-1;runtime.transport(pressed&PSP_CTRL_RTRIGGER?"skip_next":"skip_prev");}
}
void Ui::lists(const Pad &pad,unsigned pressed){
    if(at==Settings){
        if(pressed&PSP_CTRL_UP)setting=std::max(0,setting-1);
        if(pressed&PSP_CTRL_DOWN)setting=std::min(settingCount-1,setting+1);
        if(pressed&PSP_CTRL_CROSS)change();
    }else{
        if(pressed&PSP_CTRL_UP)select(browser.selected-1);
        if(pressed&PSP_CTRL_DOWN)select(browser.selected+1);
        if(int whole=int(stickRows)){stickRows-=whole;select(browser.selected+whole);}
        if(pressed&PSP_CTRL_CROSS){int before=browser.page;browser.activate();if(int(browser.page)!=before)rested=0;}
        if(pressed&PSP_CTRL_SQUARE){
            if(at==Queue)browser.setShuffle(!browser.shuffled);
            else if(browser.isSearch)browser.search(browser.query,(browser.searchKind+1)%SEARCH_KINDS);
            else if(browser.isLibrary)browser.cycleSort();
            else browser.cycleTrackSort();
        }
    }
    if(pressed&PSP_CTRL_CIRCLE&&nested())browser.back();
    if(pressed&PSP_CTRL_TRIANGLE)ask();
    if(pressed&(PSP_CTRL_LEFT|PSP_CTRL_RIGHT)){
        int by=pressed&PSP_CTRL_RIGHT?1:-1;
        if(nested())select(browser.selected+by*(Rows-1));
        else if(!(pad.pressed&(PSP_CTRL_LEFT|PSP_CTRL_RIGHT)))return;      // sections do not repeat
        else turnOver(by);
    }
}
bool Ui::step(const Pad &pad,float dt){
    unsigned pressed=pad.pressed;
    constexpr unsigned Arrows=PSP_CTRL_UP|PSP_CTRL_DOWN|PSP_CTRL_LEFT|PSP_CTRL_RIGHT;
    uint64_t time=nowMicros();
    if(pressed&Arrows){repeatAt=time+320000;repeats=0;}
    else if(pad.held&Arrows&&time>repeatAt){pressed|=pad.held&Arrows;repeatAt=time+(++repeats>8?45000:85000);}
    stickRows=abs(pad.stick)<40?0:stickRows+(pad.stick>0?1:-1)*powf((abs(pad.stick)-40)/87.f,2)*45*dt+(pad.stick>0?1:-1)*3*dt;
    art.hold((pad.held&Arrows&&repeats>8)||fabsf(pad.stick)>90);
    int status=runtime.status;bool moving=pressed!=0||pad.stick>=40||pad.stick<=-40;
    if(status<0){
        if(pressed&PSP_CTRL_SQUARE)runtime.login(LoginAction::Pair);
        else if(pressed&PSP_CTRL_CROSS)runtime.login(LoginAction::Retry);
        else if(pressed&PSP_CTRL_CIRCLE)runtime.login(LoginAction::Saved);
    }else if(status==3&&moving){
        now=runtime.playing();
        if(pressed&PSP_CTRL_SELECT)player=!player;
        else if(player){
            if(pressed&PSP_CTRL_CIRCLE)player=false;
            if(pressed&PSP_CTRL_CROSS)transportKeys(PSP_CTRL_START);
            if(pressed&PSP_CTRL_LEFT)seek(-10000);
            if(pressed&PSP_CTRL_RIGHT)seek(10000);
            if(!now.elsewhere){
                if(pressed&PSP_CTRL_SQUARE)browser.setShuffle(!browser.shuffled);
                if(pressed&PSP_CTRL_TRIANGLE)browser.cycleRepeat();
            }
        }else lists(pad,pressed);
        transportKeys(pressed);
    }
    if(seekTo>=0&&time>seekAt&&!(pad.held&(PSP_CTRL_LEFT|PSP_CTRL_RIGHT))){runtime.transport("seek_to",seekTo);runtime.model.setPosition(seekTo);seekTo=-1;moving=true;}

    // Everything below moves by itself.
    float target=player?1:0;
    if(open!=target){float by=dt/.3f;open=target>open?std::min(1.f,open+by):std::max(0.f,open-by);moving=true;}
    int size=int(browser.rows.size()),last=std::max(0,size-Rows);
    if(page!=browser.page){page=browser.page;first=std::clamp(browser.selected-Rows/2,0,last);scroll=first*Pitch;bar=browser.selected*Pitch;rested=0;moving=true;}
    // One row stays visible beyond the selected one.
    first=std::clamp(first,std::min(browser.selected+2-Rows,last),std::max(0,browser.selected-1));first=std::clamp(first,0,last);
    float to=first*Pitch,far=Rows*Pitch;
    if(fabsf(to-scroll)>far)scroll=to+(to>scroll?-far:far);
    if(scroll!=to){scroll=toward(scroll,to,dt,20);moving=true;}
    to=(at==Settings?setting:browser.selected)*Pitch;
    if(fabsf(to-bar)>far)bar=to;
    if(bar!=to){bar=toward(bar,to,dt,26);moving=true;}
    bool turning=status>=0&&(status<3||buffering()||browser.busy);
    if(turning){angle+=dt*2.6f;if(angle>6.2832f)angle-=6.2832f;moving=true;}
    else if(angle>0){angle+=dt*std::max(1.f,(6.2832f-angle)*5);if(angle>=6.2832f)angle=0;moving=true;}
    // A long title slides once under the selection, then comes back.
    rested+=dt;moving|=slides&&rested>1;
    return moving;
}

// ---- Drawing

int Ui::key(Draw::Icon icon,int x,int baseline,const std::string &label,uint32_t color){
    Draw::icon(icon,x,baseline-12,keyColor(icon));
    return x+20+Draw::text(Font::Small,x+20,baseline,label,color);
}
int Ui::keyText(const char *name,int x,int baseline,const std::string &label){
    int w=Draw::width(Font::Small,name);
    Draw::round(x,baseline-11,w+10,14,4,rgb(0xffffff,44));Draw::text(Font::Small,x+5,baseline,name,Paper);
    return x+w+15+Draw::text(Font::Small,x+w+15,baseline,label,Muted);
}
void Ui::background(){
    auto wash=[&](const Art::Cover &c)->const Draw::Texture&{return c.picture&&c.wash.pixels?c.wash:art.still();};
    float f=art.fade();
    if(f<1)Draw::image(wash(art.back()),0,0,480,272,0,0,127,71,0xffffffff,true);
    Draw::image(wash(art.shown()),0,0,480,272,0,0,127,71,uint32_t(f*255)<<24|0xffffff,f>=1);
}
void Ui::disc(float x,float y,float r){
    float size=r*256/117.5f,f=art.fade();
    auto label=[&](const Art::Cover &c,float alpha){Draw::turned(c.picture?c.label:Draw::disc(2),x,y,size,angle,uint32_t(alpha*255)<<24|0xffffff);};
    Draw::turned(Draw::disc(0),x,y,size,0);
    if(f<1)label(art.back(),1);
    label(art.shown(),f);
    Draw::turned(Draw::disc(1),x,y,size,0);
}
void Ui::signIn(){
    int state=runtime.status;auto login=runtime.loginSnapshot();
    const char *title=state==0?"Connecting to Wi-Fi":state==1?"Signing in":state==2?"Loading your account":state==Runtime::Pairing?"Sign in with your phone":
        state==Runtime::SavedAccount?"Welcome back":state==-1?"No Wi-Fi":state==Runtime::PairingExpired?"Nobody signed in":state==Runtime::ApiFailed?"Spotify did not answer":
        state==Runtime::LoginFailed?"Spotify refused the account":"Something stopped";
    int y=96;
    y=Draw::paragraph(Font::Title,24,y,320,title,Paper,2)+2;
    if(state==Runtime::Pairing){
        const char *steps[]={"Join the same Wi-Fi with your phone.","Play a song in the Spotify app.","Open its list of devices and pick spotiPSP."};
        for(int i=0;i<3;i++,y+=22){Draw::text(Font::Body,24,y,std::to_string(i+1),Lilac);Draw::text(Font::Body,42,y,steps[i],Muted,300);}
        Draw::text(Font::Small,24,y+6,login.discoverable?"Waiting for your phone":"Your phone cannot see this PSP. Start again.",login.discoverable?Dim:Alert,320);
    }else{
        std::string text=state==0?"This takes a few seconds.":state==1||state==2?"Keep the PSP on.":state==Runtime::SavedAccount?"Connecting to Wi-Fi.":
            state==-1?"Turn the WLAN switch on, and check network 1 in the PSP's network settings.":state==Runtime::PairingExpired?"The PSP waited ten minutes for a phone.":
            state==Runtime::ApiFailed?login.error:state==Runtime::LoginFailed?"Try again, or sign in again with your phone.":
            state==Runtime::PairingFailed?"The PSP could not open its sign-in service. Check Wi-Fi.":"Close spotiPSP with the HOME button and start it again.";
        Draw::paragraph(Font::Body,24,y,300,text,Muted,4);
    }
    int x=24;
    if(state==Runtime::Pairing){x=key(Draw::Cross,x,StripBase-2,"Start again",Muted)+16;if(login.saved)key(Draw::Circle,x,StripBase-2,"Use the saved account",Muted);}
    else if(state==Runtime::SavedAccount)key(Draw::Square,x,StripBase-2,"Use another account",Muted);
    else if(state<0&&state!=Runtime::WorkerFailed){x=key(Draw::Cross,x,StripBase-2,"Try again",Muted)+16;if(state==Runtime::LoginFailed)key(Draw::Square,x,StripBase-2,"Sign in with the phone",Muted);}
    else Draw::text(Font::Small,x,StripBase-2,"spotiPSP needs a Spotify Premium account.",Dim);
}
void Ui::header(){
    if(nested()){
        Draw::text(Font::Head,Left,20,browser.title,Paper,250);
        if(!browser.busy&&!browser.rows.empty()&&!browser.isArtist)Draw::textRight(Font::Small,Right,20,count(browser.rows.size(),"song"),Muted);
        return;
    }
    const char *names[]={"Library","Search","Queue","Settings"};
    int x=Left;
    for(int i=0;i<Sections;i++){
        bool on=i==at;
        Draw::icon(Draw::Icon(Draw::Library+i),x,5,on?Lilac:Dim);
        x+=22+Draw::text(Font::Body,x+22,18,names[i],on?Paper:Dim)+20;
    }
}
void Ui::row(const CatalogItem &r,int y,bool selected){
    int u,v;
    if(art.thumb(r.imageUrl,u,v))Draw::image(art.thumbs(),17,y+2,Art::ThumbSize,Art::ThumbSize,u,v,Art::ThumbSize,Art::ThumbSize);
    else{
        auto icon=iconOf(r);bool heart=icon==Draw::Heart;
        Draw::round(17,y+2,24,24,4,heart?(selected?Ink:Lilac):tint(r.uri));Draw::icon(icon,21,y+6,heart?(selected?Lilac:Ink):rgb(0xffffff,170));
    }
    uint32_t ink=selected?Ink:Paper,soft=selected?InkSoft:Muted;
    bool playing=r.kind==CatalogItem::TRACK&&!r.uri.empty()&&r.uri==now.song.uri;
    int room=Right-Text;
    if(playing){Draw::icon(now.song.paused?Draw::Pause:Draw::Play,Right-14,y+6,selected?Ink:Lilac);room-=24;if(!selected)ink=Lilac;}
    else if(r.durationMs>0){Draw::time(Font::Small,Right,y+18,r.durationMs,soft,true);room-=44;}
    if(r.name.empty()){
        // Its title is on the way.
        uint32_t bone=selected?rgb(0x1f1633,60):rgb(0xffffff,26);unsigned h=tint(r.uri)>>8&63;
        Draw::round(Text,y+5,80+h,7,2,bone);Draw::round(Text,y+17,50+h/2,5,2,bone);return;
    }
    if(r.metadataUnavailable&&!selected)ink=Dim;
    int wide=selected?Draw::width(Font::Body,r.name):0,slide=0;
    if(selected&&rested<=1)slides=wide>room;
    if(wide>room&&rested>1){
        float over=wide-room+4,out=over/32,t=rested-1;
        slide=int(t<out?over*t/out:t<out+1.2f?over:std::max(0.f,over*(1-(t-out-1.2f)/.4f)));
        if(t>out+1.6f)slides=false;
    }
    Draw::text(Font::Body,Text,y+(r.subtitle.empty()?18:12),r.name,ink,room,slide);
    if(!r.subtitle.empty())Draw::text(Font::Small,Text,y+25,r.subtitle,soft,room);
}
void Ui::rows(){
    int size=int(browser.rows.size()),offset=int(scroll+.5f);
    if(!size){
        std::string text=browser.busy?"Loading":!browser.error.empty()?browser.error:at==Search?(browser.isSearch?"Nothing matches \""+browser.query+"\".":"Find songs, artists, albums and playlists."):
            at==Queue?"Songs you start appear here, in the order they play.":"This list is empty.";
        Draw::paragraph(Font::Body,Left,58,300,text,browser.error.empty()?Muted:Alert,4);
        if(at==Search&&!browser.busy)key(Draw::Triangle,Left,58+36,"Type a search",Muted);
        return;
    }
    Draw::clip(Top-1,Top+Rows*Pitch+1);
    Draw::round(10,Top+int(bar+.5f)-offset,Right,Pitch,4,Lilac);
    for(int i=std::max(0,offset/Pitch);i<size&&i*Pitch-offset<Rows*Pitch;i++)row(browser.rows[i],Top+i*Pitch-offset,i==browser.selected);
    Draw::clip(0,272);
    if(size>Rows){
        // Where the list stands, against the disc.
        int track=Rows*Pitch-8,h=std::max(14,track*Rows/size),y=int(scroll*(track-h)/((size-Rows)*Pitch));
        Draw::rect(346,Top+4+std::clamp(y,0,track-h),2,h,rgb(0xffffff,90));
    }
}
void Ui::settings(){
    struct Item { Draw::Icon icon; const char *name; std::string note,value; } items[settingCount]={
        {Draw::Note,"Sound quality","From the next song on",std::to_string(runtime.bitrate.load())+" kbit/s"},
        {Draw::Device,"Play on this PSP",now.elsewhere?"Now on "+now.device:"Moves the music here from another device",now.elsewhere?"":"Here"},
        {Draw::Library,"Refresh library","Reads your playlists from Spotify again",""},
        {Draw::Check,"Hardware test","Measures sound and display, one minute",""}};
    Draw::round(10,Top+int(bar+.5f),Right,Pitch,4,Lilac);
    for(int i=0;i<settingCount;i++){
        bool on=i==setting;int y=Top+i*Pitch;auto &t=items[i];
        Draw::icon(t.icon,21,y+6,on?Ink:Muted);
        int room=Right-Text;if(!t.value.empty())room-=10+Draw::textRight(Font::Body,Right,y+18,t.value,on?Ink:Lilac);
        Draw::text(Font::Body,Text,y+12,t.name,on?Ink:Paper,room);Draw::text(Font::Small,Text,y+25,t.note,on?InkSoft:Muted,room);
    }
    int y=Top+settingCount*Pitch+26;
    y=Draw::paragraph(Font::Small,Left,y,318,"To change account, press Square while spotiPSP starts.",Dim,2);
    Draw::paragraph(Font::Small,Left,y+4,318,"An unofficial player. Spotify Premium is required.",Dim,2);
}
void Ui::hints(){
    constexpr int base=241;int x=Left;
    if(!browser.error.empty()&&!browser.rows.empty()){Draw::text(Font::Small,x,base,browser.error,Alert,325);return;}
    if(!runtime.credentialsSaved){Draw::text(Font::Small,x,base,"Your account was not saved: free some memory stick space.",Alert,325);return;}
    if(browser.sorting){Draw::text(Font::Small,x,base,"Reading titles to sort: "+std::to_string(browser.sortReady)+" of "+std::to_string(browser.rows.size()),Muted,325);return;}
    if(at==Settings){key(Draw::Cross,x,base,"Change",Muted);return;}
    if(browser.rows.empty()){if(nested())key(Draw::Circle,x,base,"Back",Muted);return;}
    bool song=browser.selected<int(browser.rows.size())&&browser.rows[browser.selected].kind==CatalogItem::TRACK;
    x=key(Draw::Cross,x,base,song?"Play":"Open",Muted)+14;
    if(nested())x=key(Draw::Circle,x,base,"Back",Muted)+14;
    if(at==Queue)x=key(Draw::Square,x,base,browser.shuffled?"Shuffle on":"Shuffle",browser.shuffled?Lilac:Muted)+14;
    else if(browser.isSearch)x=key(Draw::Square,x,base,kinds[browser.searchKind],Muted)+14;
    else if(browser.isLibrary)x=key(Draw::Square,x,base,librarySortLabel(browser.librarySort),Muted)+14;
    else if(!browser.isArtist)x=key(Draw::Square,x,base,trackSortLabel(browser.trackSort),Muted)+14;
    if(!nested())x=key(Draw::Triangle,x,base,browser.isSearch?"New search":"Search",Muted)+14;
    if(!now.nothing())keyText("SELECT",x,base,"Player");
}
void Ui::strip(){
    Draw::rect(0,StripLine,480,1,Line);
    auto &s=now.song;
    if(now.nothing()){Draw::text(Font::Small,Left,StripBase,runtime.browsingOnly?"Browsing only: playback is off.":"Nothing is playing.",Dim);return;}
    if(!s.error.empty()){Draw::text(Font::Small,Left,StripBase,s.error,Alert,425);return;}
    Draw::icon(s.paused?Draw::Pause:Draw::Play,Left-3,StripBase-12,Lilac);
    int w=std::min(140,Draw::text(Font::Body,34,StripBase,s.name,Paper,140));
    std::string who=buffering()?"Loading":now.elsewhere?"on "+now.device:s.artist;
    if(w<110)Draw::text(Font::Small,34+w+8,StripBase,who,Muted,200-34-w-8);
    if(s.durationMs>0){
        int done=int(int64_t(118)*std::min(s.positionMs,s.durationMs)/s.durationMs);
        Draw::round(208,StripBase-6,118,3,2,Groove);if(done>0)Draw::rect(208,StripBase-6,done,3,Lilac);
        Draw::time(Font::Small,360,StripBase,s.positionMs,Paper,true);Draw::time(Font::Small,390,StripBase,s.durationMs,Dim,true);
    }
}
void Ui::track(){
    constexpr int X=242,W=222;
    auto &s=now.song;
    if(now.nothing()){
        Draw::paragraph(Font::Title,X,112,W,"Nothing is playing",Paper,2);
        Draw::paragraph(Font::Body,X,166,W,"Choose a song in your library.",Muted,2);
    }else{
        std::string line[2];int n=Draw::wrap(Font::Title,s.name,W,line,2);
        int height=n*29+22+(s.album.empty()?0:18)+58,y=std::max(38,126-height/2+14);
        for(int i=0;i<n;i++,y+=29)Draw::text(Font::Title,X,y,line[i],Paper,W);
        Draw::text(Font::Head,X,y-4,s.artist,Paper,W);y+=18;
        if(!s.album.empty()){Draw::text(Font::Body,X,y-2,s.album,Muted,W);y+=18;}
        int position=seekTo>=0?seekTo:s.positionMs;y+=4;
        if(s.durationMs>0){
            int done=int(int64_t(W)*std::min(position,s.durationMs)/s.durationMs);
            Draw::rect(X,y,W,3,Groove);Draw::rect(X,y,done,3,Paper);
            Draw::round(X+std::clamp(done-4,0,W-8),y-3,8,8,4,Paper);
            Draw::time(Font::Body,X,y+21,position,seekTo>=0?Lilac:Paper,false);Draw::time(Font::Body,X+W,y+21,s.durationMs,Muted,true);
        }
        y+=42;
        if(!s.error.empty())Draw::paragraph(Font::Small,X,y,W,s.error,Alert,2);
        else{
            std::string note=now.elsewhere?"Playing on "+now.device:buffering()?"Loading":std::to_string(runtime.bitrate.load())+" kbit/s";
            Draw::text(Font::Small,X,y,note,now.elsewhere?Lilac:Dim,150);
            int index=now.elsewhere?-1:browser.playingIndex();
            if(index>=0)Draw::textRight(Font::Small,X+W,y,groupDigits(index+1)+" of "+groupDigits(browser.playingQueue.size()),Dim);
        }
    }
    Draw::rect(24,233,432,1,Line);
    struct { Draw::Icon icon; const char *label; bool on; } keys[]={{Draw::Cross,s.paused?"Play":"Pause",false},{Draw::Circle,"Back",false},
        {Draw::Square,"Shuffle",browser.shuffled},{Draw::Triangle,browser.repeat==Browser::RepeatTrack?"Repeat song":browser.repeat?"Repeat list":"Repeat",browser.repeat!=0},{Draw::KeyL,"",false}};
    // Shuffle and repeat are the queue's, and the queue is this PSP's.
    auto shownKey=[&](int i){return !now.elsewhere||(i!=2&&i!=3);};
    int skip=16+4+16+5+Draw::width(Font::Small,"Skip"),total=skip,gaps=0;
    for(int i=0;i<4;i++)if(shownKey(i)){total+=20+Draw::width(Font::Small,keys[i].label);gaps++;}
    int gap=(432-total)/std::max(1,gaps),x=24;
    for(int i=0;i<4;i++)if(shownKey(i))x=key(keys[i].icon,x,255,keys[i].label,keys[i].on?Lilac:Muted)+gap;
    Draw::icon(Draw::KeyL,x,243,Paper);Draw::icon(Draw::KeyR,x+20,243,Paper);Draw::text(Font::Small,x+41,255,"Skip",Muted);
}
void Ui::draw(){
    now=runtime.playing();
    background();
    float t=ease(open);
    disc(486+(112-486)*t,138+(119-138)*t,128+(98-128)*t);
    if(runtime.status<3){signIn();return;}
    if(t<.5f){
        Draw::layer(1-2*t,int(-40*t));
        header();
        if(at==Settings)settings();else rows();
        hints();strip();
    }else{
        Draw::layer(2*t-1,int(40*(1-t)));
        track();
    }
    Draw::layer(1);
}
