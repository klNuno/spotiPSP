#include "Ui.h"
#include "SystemFont.h"
#include "Theme.h"
#include "Utils.h"
#include "Config.h"
#include <SpircController.h>
#include <pspctrl.h>
#include <psprtc.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

using Draw::Font;
using namespace Theme;
namespace {
// The panel, and what is in it. The bar takes the rest of the height.
constexpr int X=48,Y=4,W=428,H=218,Pitch=36,Fixed=36,BarY=224;
constexpr int HeadHeight=92,Page=4;                 // of a list; rows skipped by Left and Right
constexpr int Middle=256;                           // of the controls in the bar
const char *kinds[]={"Songs","Artists","Albums","Playlists"};
const char *sections[]={"Home","Search","Your Library","Queue","Settings"};
const int settingCount=4;
constexpr const char *LikedUri="spotify:collection:tracks";

float ease(float t){return 1-(1-t)*(1-t)*(1-t);}
float toward(float from,float to,float dt,float speed){float v=from+(to-from)*std::min(1.f,dt*speed);return fabsf(to-v)<.5f?to:v;}
std::string count(size_t n,const char *what){return groupDigits(int64_t(n))+" "+what+(n==1?"":"s");}
const std::string &pictureOf(const CatalogItem &r){static const std::string liked=Art::Liked;return r.uri==LikedUri?liked:r.imageUrl;}
const char *kindOf(const CatalogItem &r){return r.kind==CatalogItem::ARTIST?"Artist":r.kind==CatalogItem::ALBUM?"Album":r.kind==CatalogItem::PLAYLIST?"Playlist":"Song";}
// "Playlist, 185 songs" as Spotify writes it.
std::string describe(const CatalogItem &r){
    if(r.kind==CatalogItem::TRACK||r.kind==CatalogItem::ARTIST)return r.subtitle;
    std::string s=r.kind==CatalogItem::ALBUM?"":"Playlist";
    auto add=[&](const std::string &more){if(!more.empty()&&more!=s)s+=(s.empty()?"":" \u2022 ")+more;};
    if(r.size>0)add(count(r.size,"song"));
    add(r.subtitle);return s;
}
const char *formatClock(char *s,size_t cap,int ms){snprintf(s,cap,"%d:%02d",ms/60000,ms/1000%60);return s;}
const char *greeting(){
    ScePspDateTime t{};sceRtcGetCurrentClockLocalTime(&t);
    return t.hour>=5&&t.hour<12?"Good morning":t.hour>=12&&t.hour<18?"Good afternoon":"Good evening";
}
// A key of the console beside what it does.
int hint(Draw::Icon key,int x,int baseline,const char *label,uint32_t color=Grey){
    Draw::icon(key,x+8,baseline-4,Grey);
    return x+20+Draw::text(Font::Small,x+20,baseline,label,color);
}
int hintWidth(const char *label){return 20+Draw::width(Font::Small,label);}
void hintRight(Draw::Icon key,int right,int baseline,const char *label,uint32_t color=Grey){hint(key,right-hintWidth(label),baseline,label,color);}
int wordKey(const char *name,int x,int baseline){
    int w=Draw::width(Font::Small,name)+10;
    Draw::round(x,baseline-11,w,15,4,rgb(0xffffff,30));Draw::text(Font::Small,x+5,baseline,name,Grey);return x+w;
}
// On or off, as Spotify marks shuffle and repeat: green, with a dot under it.
void mode(Draw::Icon icon,int cx,int cy,bool on,int drop,uint32_t off=Grey){
    Draw::icon(icon,cx,cy,on?Green:off);if(on)Draw::circle(cx,cy+drop,2,Green);
}
}

// Inside a playlist, an album or an artist.
bool Ui::nested() const {return at!=Settings&&!browser.context.empty();}
bool Ui::buffering(){return !now.elsewhere&&(now.song.loading||(runtime.audio&&runtime.audio->buffering&&!now.song.paused));}

// ---- Buttons

void Ui::show(Section s){
    at=s;
    if(s==Home||s==Library)browser.library();
    else if(s==Search){if(!browser.reopenSearch())browser.close();}
    else if(s==Queue)browser.showQueue();
}
void Ui::select(int row){
    button=nested()&&row<0&&!browser.rows.empty()&&browser.rows[0].kind==CatalogItem::TRACK;
    row=std::clamp(row,0,std::max(0,int(browser.rows.size())-1));
    if(row==browser.selected)return;
    browser.selected=row;rested=0;browser.metadata(row);browser.searchMore();
}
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
    if(seekTo<0){seekTo=now.song.positionMs;seekFor=now.song.uri;}
    seekTo=std::clamp(seekTo+by,0,std::max(0,now.song.durationMs-1000));seekAt=nowMicros()+400000;
}
void Ui::transportKeys(unsigned pressed){
    if(now.nothing())return;
    if(pressed&PSP_CTRL_START){if(runtime.ended&&!now.elsewhere)browser.restartQueue();else runtime.transport("toggle");}
    if(pressed&(PSP_CTRL_RTRIGGER|PSP_CTRL_LTRIGGER)){seekTo=-1;runtime.transport(pressed&PSP_CTRL_RTRIGGER?"skip_next":"skip_prev");}
}
void Ui::home(unsigned pressed){
    int n=int(tiles.size());
    if(pressed&PSP_CTRL_UP&&tile>=2)tile-=2;
    if(pressed&PSP_CTRL_DOWN&&tile+2<n)tile+=2;
    if(pressed&PSP_CTRL_RIGHT&&!(tile&1)&&tile+1<n)tile++;
    else if(pressed&PSP_CTRL_LEFT){if(tile&1)tile--;else menu=true;}
    chosenTile();
    if(pressed&PSP_CTRL_CROSS&&tile<n)browser.open(browser.libraryRows[tiles[tile]]);
}
void Ui::lists(const Pad &pad,unsigned pressed){
    if(pressed&PSP_CTRL_TRIANGLE){menu=false;ask();return;}
    if(menu){
        int to=std::clamp(at+(pressed&PSP_CTRL_DOWN?1:0)-(pressed&PSP_CTRL_UP?1:0),0,Sections-1);
        if(to!=at)show(Section(to));
        if(pressed&(PSP_CTRL_CROSS|PSP_CTRL_CIRCLE|PSP_CTRL_RIGHT))menu=false;
        return;
    }
    if(onHome()){home(pressed);if(pressed&PSP_CTRL_CIRCLE)menu=true;return;}
    if(at==Settings){
        if(pressed&PSP_CTRL_UP)setting=std::max(0,setting-1);
        if(pressed&PSP_CTRL_DOWN)setting=std::min(settingCount-1,setting+1);
        if(pressed&PSP_CTRL_CROSS)change();
    }else{
        if(pressed&PSP_CTRL_UP)select(browser.selected-1);
        if(pressed&PSP_CTRL_DOWN){if(button)button=false;else select(browser.selected+1);}
        if(int whole=int(stickRows)){stickRows-=whole;select(std::max(0,browser.selected+whole));}
        if(pressed&PSP_CTRL_CROSS){
            if(!button)browser.activate();
            else if(browser.playsHere()&&!now.elsewhere)transportKeys(PSP_CTRL_START);
            else browser.play(browser.shuffled?rand()%std::max(1,int(browser.tracks.size())):0);
        }
        if(pressed&PSP_CTRL_SQUARE){
            if(at==Queue)browser.setShuffle(!browser.shuffled);
            else if(browser.isSearch)browser.search(browser.query,(browser.searchKind+1)%SEARCH_KINDS);
            else if(browser.isLibrary)browser.cycleSort();
            else browser.cycleTrackSort();
        }
    }
    if(nested()){
        if(pressed&PSP_CTRL_CIRCLE)browser.back();
        else if(pressed&(PSP_CTRL_LEFT|PSP_CTRL_RIGHT))select(std::max(0,browser.selected+(pressed&PSP_CTRL_RIGHT?Page:-Page)));
    }else if(pressed&(PSP_CTRL_LEFT|PSP_CTRL_CIRCLE))menu=true;
}
bool Ui::step(const Pad &pad,float dt){
    findTiles();                                    // the library may just have changed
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
    if(seekTo>=0){
        now=runtime.playing();
        if(now.song.uri!=seekFor){seekTo=-1;moving=true;}       // the next song started meanwhile
        else if(time>seekAt&&!(pad.held&(PSP_CTRL_LEFT|PSP_CTRL_RIGHT))){runtime.transport("seek_to",seekTo);runtime.model.setPosition(seekTo);seekTo=-1;moving=true;}
    }

    // Everything below moves by itself.
    auto glide=[&](float &v,bool on,float time){
        float to=on?1:0;if(v==to)return;
        v=to>v?std::min(1.f,v+dt/time):std::max(0.f,v-dt/time);moving=true;
    };
    glide(open,player,.34f);glide(wide,menu&&!player,.18f);
    findTiles();
    int n=entries(),chosen=at==Settings?setting:browser.selected,start=head(),fixed=nested()?Fixed:start;
    int last=onHome()?0:std::max(0,start+n*Pitch+8-H);
    bool fresh=page!=browser.page;
    if(fresh){page=browser.page;rested=0;button=false;target=0;}
    // One row stays visible beyond the chosen one; the first one shows the top of the page.
    int least=start+(chosen+2)*Pitch-H,most=chosen>0&&!button?start+(chosen-1)*Pitch-fixed:0;
    target=std::clamp(std::min(std::max(target,least),most),0,last);
    if(fresh)scroll=target;
    if(fabsf(target-scroll)>H)scroll=target+(target>scroll?-H:H);
    if(scroll!=target){scroll=toward(scroll,target,dt,18);moving=true;}
    uint32_t color=pageColor();
    if(color!=washTo){washFrom=washTo?wash():color;washTo=color;washed=0;}
    if(washed<1){washed=std::min(1.f,washed+dt/.3f);moving=true;}
    // One message at a time, over the list.
    alert=true;char sortBuf[64];
    const char *text=status==3&&!browser.rows.empty()?browser.error.c_str():"";
    if(int trouble=status==3?runtime.trouble.load():0){alert=false;text=trouble==Runtime::NoWifi?"Wi-Fi lost. Joining it again.":"Spotify does not answer. Trying again.";}
    if(!*text&&browser.sorting){alert=false;snprintf(sortBuf,sizeof(sortBuf),"Reading titles to sort: %u of %u",unsigned(browser.sortReady),unsigned(browser.rows.size()));text=sortBuf;}
    if(!*text&&status==3&&!runtime.credentialsSaved)text="Your account was not saved: free some memory stick space.";
    if(!*text&&status==3&&runtime.wifiSaving)text="If songs stop, turn off WLAN Power Save on the PSP.";
    if(notice!=text){if(!*text||alert||notice.empty())noticeAge=0;notice=text;moving=true;}
    noticeAge+=dt;
    if(status>=0&&(status<3||buffering()||browser.busy)){angle+=dt*5;if(angle>6.2832f)angle-=6.2832f;moving=true;}
    // A title that is too long slides once, then comes back.
    if(player&&slid!=now.song.uri){slid=now.song.uri;rested=0;}
    rested+=dt;moving|=slides&&rested>1;
    return moving;
}
int Ui::head() const {return nested()?130:at==Search?(browser.isSearch?76:48):42;}
int Ui::entries() const {return at==Settings?settingCount:int(browser.rows.size());}
void Ui::chosenTile(){tileUri=tile<int(tiles.size())?browser.libraryRows[tiles[tile]].uri:"";}
// What was played last on this PSP comes first, then the library's own order.
void Ui::findTiles(){
    auto &all=browser.libraryRows;
    const char *first=browser.recent.empty()?"":browser.recent[0].c_str();
    uint64_t key=browser.libraryFetched+all.size();
    if(key==tilesOf&&tilesFirst==first)return;
    tilesOf=key;tilesFirst=first;tiles.clear();
    for(auto &uri:browser.recent)for(size_t i=0;i<all.size();i++)if(all[i].uri==uri){tiles.push_back(int(i));break;}
    for(size_t i=0;i<all.size()&&tiles.size()<8;i++)if(std::find(tiles.begin(),tiles.end(),int(i))==tiles.end())tiles.push_back(int(i));
    if(tiles.size()>8)tiles.resize(8);
    // The tiles moved: the choice follows its playlist, or Cross opens another one.
    if(at==Home)for(size_t i=0;i<tiles.size();i++)if(all[tiles[i]].uri==tileUri)tile=int(i);
    tile=std::clamp(tile,0,std::max(0,int(tiles.size())-1));chosenTile();
}
uint32_t Ui::pageColor() const {
    if(nested()){
        if(art.page().picture)return art.page().color;
        auto c=art.thumbColor(browser.about.imageUrl);return c?c:Tint::Plain;
    }
    if(!onHome())return Base;
    uint32_t c=tile<int(tiles.size())?art.thumbColor(pictureOf(browser.libraryRows[tiles[tile]])):0;
    return c?c:Tint::Plain;
}
uint32_t Ui::wash() const {return mix(washFrom,washTo,washed);}

// ---- Drawing

// How far a title of `wide` pixels has slid in its `room`.
int Ui::slide(int wide,int room){
    if(wide<=room)return 0;
    if(rested<=1){slides=true;return 0;}
    float over=wide-room+4,out=over/32,t=rested-1;
    slides|=t<=out+1.6f;
    return int(t<out?over*t/out:t<out+1.2f?over:std::max(0.f,over*(1-(t-out-1.2f)/.4f)));
}
void Ui::picture(const std::string &url,const CatalogItem &r,int x,int y){
    int u,v;bool artist=r.kind==CatalogItem::ARTIST;
    if(art.thumb(url,u,v,artist)){
        Draw::image(art.thumbs(),x,y,Art::ThumbSize,Art::ThumbSize,u,v,Art::ThumbSize,Art::ThumbSize);
        if(r.uri==LikedUri)Draw::icon(Draw::Heart,x+16,y+16,White);
        return;
    }
    Draw::round(x,y,Art::ThumbSize,Art::ThumbSize,artist?16:3,High);
    Draw::icon(artist?Draw::Person:r.kind==CatalogItem::ALBUM?Draw::Disc:Draw::Note,x+16,y+16,Faint);
}
void Ui::dots(int cx,int cy,uint32_t color){
    for(int i=0;i<3;i++)Draw::circle(cx+(i-1)*7,cy,2,alpha(color,.35f+.65f*std::max(0.f,sinf(angle-i*.9f))));
}
// The playing song in a list: four green bars that dance.
void Ui::bars(int x,int y){
    static const uint8_t heights[8][4]={{5,10,7,3},{8,6,10,5},{10,4,8,8},{6,8,5,10},{3,11,7,7},{7,7,11,4},{11,5,6,9},{8,9,3,6}};
    auto &h=heights[now.song.paused||buffering()?0:nowMicros()/250000%8];
    for(int i=0;i<4;i++){int n=now.song.paused?2:h[i];Draw::rect(x+i*3,y-n,2,n,Green);}
}
void Ui::signIn(){
    int state=runtime.status;auto login=runtime.loginSnapshot();
    Draw::rect(0,0,480,272,Base);
    Draw::icon(Draw::LogoBig,240,48,White);
    const char *title=state==0?"Connecting to Wi-Fi":state==1?"Logging in":state==2?"Loading your account":state==Runtime::Pairing?"Log in to Spotify":
        state==Runtime::SavedAccount?"Welcome back":state==-1?"You're offline":state==Runtime::PairingExpired?"Nobody logged in":state==Runtime::ApiFailed?"Spotify did not answer":
        state==Runtime::LoginFailed?"Spotify refused the account":"Something went wrong";
    Draw::textCenter(Font::Title,240,108,title,White,440);
    if(state==Runtime::Pairing){
        const char *steps[]={"Connect your phone to the same Wi-Fi.","Play a song in the Spotify app.","Open its list of devices and choose spotiPSP."};
        int left=240-(24+Draw::width(Font::Body,steps[2]))/2;
        for(int i=0,y=138;i<3;i++,y+=24){
            Draw::circle(left+8,y-5,8,High);Draw::textCenter(Font::Small,left+8,y-1,std::to_string(i+1),White);
            Draw::text(Font::Body,left+24,y,steps[i],Grey);
        }
        Draw::textCenter(Font::Small,240,216,login.discoverable?"Waiting for your phone":"Your phone cannot see this PSP. Start again.",login.discoverable?Faint:Red,440);
    }else{
        std::string text=state==0||state==1||state==2?"":state==Runtime::SavedAccount?"Connecting to Wi-Fi.":
            state==-1?"Turn the WLAN switch on, and check network 1 in the PSP's network settings.":state==Runtime::PairingExpired?"The PSP waited ten minutes for a phone.":
            state==Runtime::ApiFailed?login.error:state==Runtime::LoginFailed?"Try again, or log in again with your phone.":
            state==Runtime::PairingFailed?"The PSP could not open its login service. Check Wi-Fi.":"Close spotiPSP with the HOME button and start it again.";
        if(text.empty())dots(240,144,White);
        else{std::string line[4];int n=Draw::wrap(Font::Body,text,320,line,4);for(int i=0;i<n;i++)Draw::textCenter(Font::Body,240,134+i*18,line[i],Grey,320);}
    }
    // The choices as Spotify's buttons: the first one is filled.
    struct { Draw::Icon key; const char *label; } keys[2];int n=0;
    if(state==Runtime::Pairing){keys[n++]={Draw::Cross,"Start again"};if(login.saved)keys[n++]={Draw::Circle,"Use the saved account"};}
    else if(state==Runtime::SavedAccount)keys[n++]={Draw::Square,"Use another account"};
    else if(state<0&&state!=Runtime::WorkerFailed){keys[n++]={Draw::Cross,"Try again"};if(state==Runtime::LoginFailed)keys[n++]={Draw::Square,"Log in with the phone"};}
    if(!n){Draw::textCenter(Font::Small,240,250,"spotiPSP needs Spotify Premium.",Faint);return;}
    int total=-12;for(int i=0;i<n;i++)total+=hintWidth(keys[i].label)+24+12;
    for(int i=0,x=240-total/2;i<n;i++){
        int w=hintWidth(keys[i].label)+24;bool first=i==0&&keys[i].key==Draw::Cross&&state!=Runtime::Pairing;
        Draw::round(x,230,w,24,12,first?Green:High);
        Draw::icon(keys[i].key,x+20,242,first?Black:White);Draw::text(Font::Small,x+32,246,keys[i].label,first?Black:White);x+=w+12;
    }
}
void Ui::sidebar(){
    float t=ease(wide);int w=40+int(112*t);
    if(t>0){Draw::rect(X,Y,W,H,rgb(0x000000,uint32_t(150*t)));Draw::rect(4,0,w+4,BarY,Black);}
    Draw::icon(Draw::Logo,24,20,White);
    if(t>0)Draw::text(Font::Head,44,26,"spotiPSP",alpha(White,2*t-1));
    Draw::round(4,40,w,H-36,8,Base);
    static const Draw::Icon icons[]={Draw::Home,Draw::Search,Draw::Library,Draw::Queue,Draw::Settings};
    for(int i=0;i<Sections;i++){
        int y=60+i*36;bool on=i==at;uint32_t color=on?White:Grey;
        if(on&&t>0)Draw::round(8,y-15,w-8,30,4,alpha(High,t));
        Draw::icon(on&&i==Home?Draw::HomeOn:icons[i],24,y,color);
        if(t>.5f)Draw::text(Font::Strong,44,y+5,sections[i],alpha(color,2*t-1),w-44);
    }
}
void Ui::panel(){
    Draw::round(X,Y,W,H,8,Base);
    Draw::clip(Y,Y+H);
    if(onHome())homePage();
    else if(nested())listHead();
    if(at==Settings)settings();
    else if(!onHome()){rows();if(nested())sticky();else if(at==Search)searchHead();}
    if(at==Library||at==Queue){
        if(nested()){Draw::clip(0,272);return;}
        Draw::rect(X+8,Y,W-16,36,Base);
        int x=X+14+Draw::text(Font::Head,X+14,Y+26,sections[at],White)+10;
        if(at==Library)hintRight(Draw::Square,X+W-14,Y+25,librarySortLabel(browser.librarySort));
        else if(!browser.rows.empty()){
            if(!browser.playingTitle.empty())Draw::text(Font::Small,x,Y+25,"Playing from "+browser.playingTitle,Grey,W-130-(x-X));
            Draw::icon(Draw::Square,X+W-46,Y+21,Grey);mode(Draw::Shuffle,X+W-24,Y+20,browser.shuffled,11);
        }
    }
    Draw::clip(0,272);
}
void Ui::homePage(){
    uint32_t c=wash(),top=mix(c,Base,.25f);
    Draw::round(X,Y,W,16,8,top);Draw::gradient(X,Y+8,W,130,top,Base);
    Draw::text(Font::Title,X+14,Y+36,greeting(),White);
    if(tiles.empty()){
        if(browser.busy)dots(X+W/2,Y+H/2+16,Grey);
        else{
            std::string line[3];int n=Draw::wrap(Font::Body,browser.error.empty()?"Your playlists will appear here.":browser.error,300,line,3);
            for(int i=0;i<n;i++)Draw::textCenter(Font::Body,X+W/2,Y+110+i*18,line[i],Grey,300);
        }
        return;
    }
    constexpr int TileW=196,TileH=36,Gap=8;
    for(int i=0;i<int(tiles.size());i++){
        auto &r=browser.libraryRows[tiles[i]];int x=X+14+(i&1)*(TileW+Gap),y=Y+52+(i>>1)*(TileH+4);bool on=i==tile&&!menu;
        Draw::round(x,y,TileW,TileH,4,rgb(0xffffff,on?64:23));
        int u,v;auto &url=pictureOf(r);
        if(art.thumb(url,u,v)){Draw::image(art.scaled(),x,y,TileH,TileH,u,v,Art::ThumbSize,Art::ThumbSize);if(r.uri==LikedUri)Draw::icon(Draw::Heart,x+18,y+18,White);}
        else{Draw::round(x,y,TileH,TileH,4,Empty);Draw::icon(Draw::Note,x+18,y+18,Grey);}
        bool here=r.uri==browser.playingContext&&!now.elsewhere&&!now.nothing();
        int room=TileW-TileH-16-(here?18:0);
        auto &cache=tileLines[i];
        if(cache.room!=room||cache.name!=r.name){cache.room=room;cache.name=r.name;cache.count=Draw::wrap(Font::Strong,r.name,room,cache.text,2);if(SystemFont::waiting())cache.room=0;}   // letters still to load have no width yet
        for(int k=0;k<cache.count;k++)Draw::text(Font::Strong,x+TileH+9,y+(cache.count>1?16:23)+k*15,cache.text[k],White,room);
        if(here)bars(x+TileW-20,y+23);
    }
}
// The top of a playlist, an album or an artist. It scrolls away with the rows.
void Ui::listHead(){
    int y=Y-int(scroll+.5f);
    if(y+HeadHeight+100<Y)return;
    uint32_t c=wash(),low=mix(c,Black,.42f),band=mix(c,Base,.62f);auto &r=browser.about;
    // The panel's round corners, in the colour that has scrolled there.
    int gone=Y-y,from=gone+8;auto shade=[&](int at){return mix(c,low,at/float(HeadHeight));};
    if(from<HeadHeight){Draw::round(X,Y,W,16,8,shade(gone));Draw::gradient(X,y+from,W,HeadHeight-from,shade(from),low);}
    Draw::gradient(X,y+HeadHeight,W,110,band,Base);
    int x=X+14;
    if(art.page().picture)Draw::image(art.page().texture,x,y+8,Art::Page,Art::Page,0,0,Art::Page,Art::Page,alpha(White,art.pageFade()));
    else{Draw::round(x,y+8,Art::Page,Art::Page,4,High);Draw::icon(r.kind==CatalogItem::ARTIST?Draw::Person:Draw::NoteBig,x+38,y+46,Faint);}
    if(r.uri==LikedUri)Draw::icon(Draw::HeartBig,x+38,y+46,White);
    x+=Art::Page+14;int room=X+W-14-x;
    // A long name takes two lines of a smaller size.
    std::string line[2];bool small=Draw::width(Font::Title,browser.title)>room;int n=small?Draw::wrap(Font::Head,browser.title,room,line,2):1;
    std::string info=browser.isArtist||browser.rows.empty()?"":count(browser.rows.size(),"song");
    if(!r.subtitle.empty()&&r.subtitle!=kindOf(r))info=r.subtitle+(info.empty()?"":" \u2022 "+info);
    Draw::text(Font::Small,x,y+(n>1?24:30),kindOf(r),White);
    if(small)for(int i=0;i<n;i++)Draw::text(Font::Head,x,y+44+i*20,line[i],White,room);
    else Draw::text(Font::Title,x-1,y+59,browser.title,White,room);
    Draw::text(Font::Small,x,y+80,info,Soft,room);
    if(browser.rows.empty()||browser.rows[0].kind!=CatalogItem::TRACK)return;
    int cy=y+HeadHeight+18;bool playing=browser.playsHere()&&!now.elsewhere&&!now.song.paused;
    if(button)Draw::circle(X+34,cy,18,rgb(0xffffff,90));
    Draw::circle(X+34,cy,16,button?rgb(0x3be477):Green);Draw::icon(playing?Draw::Pause:Draw::Play,X+34+(playing?0:1),cy,Black);
    mode(Draw::Shuffle,X+70,cy,browser.shuffled,12);
    if(!browser.isArtist)hintRight(Draw::Square,X+W-14,cy+4,trackSortLabel(browser.trackSort));
}
// The same once the rows have pushed it out: a bar in the page's colour.
void Ui::sticky(){
    float t=std::clamp((scroll-58)/24.f,0.f,1.f);if(t<=0)return;
    uint32_t c=alpha(mix(wash(),Black,.42f),t);
    if(t<1)Draw::rect(X,Y,W,Fixed,c);
    else{Draw::rect(X,Y,8,8,Black);Draw::rect(X+W-8,Y,8,8,Black);Draw::round(X,Y,W,24,8,c);Draw::rect(X,Y+12,W,Fixed-12,c);}
    float in=std::clamp((scroll-74)/20.f,0.f,1.f);if(in<=0)return;
    bool playing=browser.playsHere()&&!now.elsewhere&&!now.song.paused;int x=X+14;
    if(!browser.rows.empty()&&browser.rows[0].kind==CatalogItem::TRACK){
        Draw::circle(x+12,Y+18,12,alpha(Green,in));Draw::icon(playing?Draw::Pause:Draw::Play,x+12+(playing?0:1),Y+18,alpha(Black,in));x+=34;
    }
    int right=X+W-14;
    if(browser.rows.size()>9){auto where=groupDigits(browser.selected+1)+" of "+groupDigits(browser.rows.size());right-=Draw::textRight(Font::Small,right,Y+22,where,alpha(Soft,in))+12;}
    Draw::text(Font::Head,x,Y+24,browser.title,alpha(White,in),right-x);
}
void Ui::searchHead(){
    Draw::rect(X+8,Y,W-16,browser.isSearch?72:44,Base);
    Draw::round(X+12,Y+10,W-24,28,14,High);Draw::icon(Draw::Search,X+30,Y+24,Grey);
    Draw::text(Font::Body,X+46,Y+29,browser.isSearch?browser.query:"What do you want to play?",browser.isSearch?White:Grey,W-100);
    Draw::icon(Draw::Triangle,X+W-28,Y+24,Grey);
    if(!browser.isSearch)return;
    int x=X+12;
    for(int i=0;i<SEARCH_KINDS;i++){
        bool on=i==browser.searchKind;int w=Draw::width(Font::Small,kinds[i])+20;
        Draw::round(x,Y+46,w,20,10,on?White:High);Draw::text(Font::Small,x+10,Y+60,kinds[i],on?Black:White);x+=w+6;
    }
    Draw::icon(Draw::Square,x+10,Y+56,Grey);
}
void Ui::row(const CatalogItem &r,int index,int y,bool selected){
    if(selected)Draw::round(X+8,y,W-16,Pitch,4,Held);
    bool song=r.kind==CatalogItem::TRACK,playing=song?!r.uri.empty()&&r.uri==now.song.uri:r.uri==browser.playingContext&&!now.elsewhere&&!now.nothing();
    int x=X+12,right=X+W-18;
    if(nested()&&song){
        // Spotify counts the songs, and dances on the one that plays.
        if(playing)bars(X+20,y+23);
        else if(selected)Draw::icon(Draw::Play,X+26,y+18,White);
        else{char num[16];snprintf(num,sizeof(num),"%d",index+1);Draw::textCenter(Font::Body,X+26,y+23,num,Grey);}
        x=X+44;
    }
    if(!song||browser.about.kind!=CatalogItem::ALBUM||!nested()){picture(pictureOf(r),r,x,y+2);x+=Art::ThumbSize+10;}
    if(song&&r.durationMs>0){char dur[16];Draw::textRight(Font::Small,right,y+22,formatClock(dur,sizeof(dur),r.durationMs),Grey);right-=42;}
    if(playing&&!(nested()&&song)){bars(right-12,y+23);right-=22;}
    int room=right-x;
    if(r.name.empty()){
        // Its title is on the way.
        unsigned h=unsigned(r.uri.empty()?index:r.uri.back())*37&63;
        Draw::round(x,y+8,90+h,8,4,High);Draw::round(x,y+21,54+h/2,7,3,High);return;
    }
    std::string described;
    const std::string &below=(r.kind==CatalogItem::TRACK||r.kind==CatalogItem::ARTIST)?r.subtitle:(described=describe(r));
    Draw::text(Font::Body,x,y+(below.empty()?23:16),r.name,playing?Green:r.metadataUnavailable?Faint:White,room,selected?slide(Draw::width(Font::Body,r.name),room):0);
    if(below.empty())return;
    if(r.uri==LikedUri){Draw::icon(Draw::Pin,x+6,y+26,Green);x+=16;room-=16;}
    Draw::text(Font::Small,x,y+30,below,selected?White:Grey,room);
}
void Ui::rows(){
    int size=int(browser.rows.size()),top=head()-int(scroll+.5f),fixed=nested()?0:head()-6;
    if(!size){
        int y=Y+(nested()?160:100);
        if(browser.busy){dots(X+W/2,y,Grey);return;}
        std::string title,text=browser.error;
        if(text.empty()){
            title=at==Search?(browser.isSearch?"No results found for \""+browser.query+"\"":"Play what you love"):at==Queue?"Your queue is empty":"It's a bit empty here";
            text=at==Search?(browser.isSearch?"Check the spelling, or use fewer or different words.":"Search for songs, artists, albums and playlists."):
                at==Queue?"Songs you start appear here, in the order they play.":"";
        }
        if(!title.empty()){Draw::textCenter(Font::Head,X+W/2,y,title,White,W-40);y+=22;}
        std::string line[3];int n=Draw::wrap(Font::Body,text,330,line,3);
        for(int i=0;i<n;i++)Draw::textCenter(Font::Body,X+W/2,y+i*18,line[i],Grey,330);
        return;
    }
    Draw::clip(Y+fixed,Y+H);
    for(int i=std::max(0,(fixed-top)/Pitch);i<size&&top+i*Pitch<H;i++)row(browser.rows[i],i,Y+top+i*Pitch,i==browser.selected&&!button&&!menu);
    int all=head()+size*Pitch+8,view=H-(nested()?Fixed:fixed)-8;
    if(all>H){
        int h=std::max(20,view*H/all),y=Y+H-4-view+int((view-h)*scroll/(all-H));
        Draw::round(X+W-7,std::clamp(y,Y,Y+H-4-h),4,h,2,rgb(0xffffff,scroll!=target?110:60));
    }
    Draw::clip(Y,Y+H);
}
void Ui::settings(){
    std::string speed=std::to_string(runtime.bitrate.load())+" kbit/s";
    struct Item { const char *name; std::string note,value; } items[settingCount]={
        {"Streaming quality",speed+", from the next song on",runtime.bitrate==320?"Very high":runtime.bitrate==160?"High":"Normal"},
        {"Play on this PSP",now.elsewhere?"Listening on "+now.device:"Brings the music here from another device",now.elsewhere?"Connect":"Connected"},
        {"Reload your library","Reads your playlists from Spotify again","Reload"},
        {"Hardware test","Measures sound and display, one minute","Start"}};
    Draw::text(Font::Head,X+14,Y+26,"Settings",White);
    for(int i=0;i<settingCount;i++){
        bool on=i==setting&&!menu;int y=Y+42+i*Pitch;auto &t=items[i];
        if(on)Draw::round(X+8,y,W-16,Pitch,4,Held);
        int w=Draw::width(Font::Small,t.value)+20,right=X+W-16;bool here=i==1&&!now.elsewhere;
        if(here)Draw::text(Font::Small,right-w+10,y+22,t.value,Green);
        else{Draw::round(right-w,y+8,w,20,i?10:4,on?White:Empty);Draw::text(Font::Small,right-w+10,y+22,t.value,on?Black:White);}
        int room=right-w-10-(X+16);
        Draw::text(Font::Body,X+16,y+16,t.name,White,room);Draw::text(Font::Small,X+16,y+30,t.note,Grey,room);
    }
    int y=Y+42+settingCount*Pitch+16;
    if(!runtime.credentialsSaved)Draw::text(Font::Small,X+16,y,"Your account was not saved: free some memory stick space.",Red,W-32);
    else Draw::text(Font::Small,X+16,y,"To change account, press Square while spotiPSP starts.",Faint,W-32);
}
// Spotify's white message at the bottom of the panel.
void Ui::message(){
    if(notice.empty()||(alert&&noticeAge>9))return;
    float t=alert?std::min(1.f,(9-noticeAge)*4):1;int w=std::min(W-40,Draw::width(Font::Small,notice)+24),x=X+(W-w)/2;
    Draw::round(x,Y+H-32,w,24,4,alpha(White,t));Draw::text(Font::Small,x+12,Y+H-16,notice,alpha(Black,t),w-24);
}
void Ui::bar(){
    Draw::rect(0,BarY,480,272-BarY,Black);
    auto &s=now.song;bool idle=now.nothing();
    if(idle)Draw::text(Font::Small,10,252,runtime.browsingOnly?"Playback is off.":"",Faint,150);
    else{
        const auto &c=art.shown();float f=art.fade();
        auto small=[&](const Art::Cover &c,float a){if(c.picture)Draw::image(c.texture,8,230,Art::Small,Art::Small,Art::SmallU,0,Art::Small,Art::Small,alpha(White,a));};
        if(!c.picture||f<1){Draw::round(8,230,36,36,4,High);if(!c.picture)Draw::icon(Draw::Note,26,248,Faint);}
        if(f<1)small(art.back(),1);
        small(c,f);
        Draw::text(Font::Body,52,246,s.name,White,108);
        if(!s.error.empty())Draw::text(Font::Small,52,261,s.error,Red,108);
        else Draw::text(Font::Small,52,261,s.artist,Grey,108);
    }
    constexpr int cy=240;uint32_t ink=idle?Off:Grey;
    if(now.elsewhere||idle){Draw::icon(Draw::Shuffle,Middle-60,cy,Off);Draw::icon(Draw::Repeat,Middle+60,cy,Off);}
    else{mode(Draw::Shuffle,Middle-60,cy,browser.shuffled,10);mode(browser.repeat==Browser::RepeatTrack?Draw::RepeatOne:Draw::Repeat,Middle+60,cy,browser.repeat!=0,10);}
    Draw::icon(Draw::Previous,Middle-31,cy,ink);Draw::icon(Draw::Next,Middle+31,cy,ink);
    Draw::circle(Middle,cy,12,idle?Off:White);
    if(!idle&&buffering())dots(Middle,cy,Black);else Draw::icon(idle||s.paused?Draw::Play:Draw::Pause,Middle+(idle||s.paused?1:0),cy,Black);
    int x=Middle-62,w=124,position=seekTo>=0?seekTo:s.positionMs;
    Draw::round(x,259,w,4,2,Off);
    if(!idle&&s.durationMs>0){
        int done=int(int64_t(w)*std::min(position,s.durationMs)/s.durationMs);
        if(done>3)Draw::round(x,259,done,4,2,White);
        Draw::time(Font::Small,x-6,265,position,Grey,true);Draw::time(Font::Small,x+w+6,265,s.durationMs,Grey,false);
    }
    // What the buttons do here. On another device, its name takes the second line.
    int left=354;
    if(menu){hint(Draw::Cross,left,245,"Choose");return;}
    bool song=!onHome()&&at!=Settings&&browser.selected<int(browser.rows.size())&&browser.rows[browser.selected].kind==CatalogItem::TRACK;
    bool empty=onHome()?tiles.empty():at!=Settings&&browser.rows.empty();
    // In Settings, the word of the chosen line; none where the music is here already.
    const char *does=at!=Settings?(song||button?"Play":"Open"):setting==0?"Change":setting==2?"Reload":setting==3?"Start":now.elsewhere?"Connect":"";
    if(!empty&&*does)left=hint(Draw::Cross,left,245,does)+8;
    hint(Draw::Circle,left,245,nested()?"Back":"Menu");
    if(now.elsewhere){Draw::icon(Draw::Device,362,261,Green);Draw::text(Font::Small,376,265,now.device,Green,98);}
    else if(!idle){int x=wordKey("SELECT",354,265);Draw::text(Font::Small,x+6,265,"Player",Grey);}
}
// The full player: Spotify's own, on its side.
void Ui::track(){
    auto &s=now.song;float f=art.fade();
    uint32_t c=mix(art.back().color,art.shown().color,f);if(now.nothing())c=Tint::Plain;
    Draw::gradient(0,0,480,272,c,mix(c,Base,.82f));
    constexpr int CoverX=20,CoverY=36,Left=244,Right=460,Room=Right-Left,Center=(Left+Right)/2;
    if(!art.shown().picture||f<1){Draw::round(CoverX,CoverY,Art::Big,Art::Big,8,High);if(!art.shown().picture&&f>=1)Draw::icon(Draw::NoteBig,CoverX+100,CoverY+100,Faint);}
    auto large=[&](const Art::Cover &c,float a){if(c.picture)Draw::image(c.texture,CoverX,CoverY,Art::Big,Art::Big,0,0,Art::Big,Art::Big,alpha(White,a),false);};
    if(f<1)large(art.back(),1);
    large(art.shown(),f);
    Draw::icon(Draw::Down,28,18,White);Draw::icon(Draw::Circle,48,18,Soft);
    if(now.nothing()){Draw::text(Font::Title,Left,130,"Nothing is playing",White,Room);Draw::text(Font::Body,Left,152,"Choose a song in your library.",Soft,Room);return;}
    if(!now.elsewhere&&!browser.playingTitle.empty()){
        auto from=[&](const char *kind){return browser.playingContext.find(kind)!=std::string::npos;};
        Draw::textCenter(Font::Small,240,15,browser.playingContext.empty()?"Playing from search":from(":album:")?"Playing from album":from(":artist:")?"Playing from artist":"Playing from playlist",Soft,300);
        Draw::textCenter(Font::Small,240,29,browser.playingTitle,White,300);
    }
    int index=now.elsewhere?-1:browser.playingIndex();
    if(index>=0)Draw::textRight(Font::Small,Right,22,groupDigits(index+1)+" of "+groupDigits(browser.playingQueue.size()),Soft);
    int wideName=Draw::width(Font::Title,s.name);
    Draw::text(Font::Title,Left-1,76,s.name,White,Room,slide(wideName,Room));
    Draw::text(Font::Body,Left,96,s.artist,Soft,Room);
    if(!s.album.empty()&&s.album!=s.name)Draw::text(Font::Small,Left,113,s.album,Soft,Room);
    int position=seekTo>=0?seekTo:s.positionMs,y=134;
    Draw::round(Left,y-2,Room,4,2,Groove);
    if(s.durationMs>0){
        int done=int(int64_t(Room)*std::min(position,s.durationMs)/s.durationMs);
        if(done>3)Draw::round(Left,y-2,done,4,2,White);
        Draw::circle(Left+std::clamp(done,4,Room-4),y,seekTo>=0?6:4,White);
        Draw::time(Font::Small,Left,y+19,position,seekTo>=0?White:Soft,false);Draw::time(Font::Small,Right,y+19,s.durationMs,Soft,true);
    }
    y=184;
    if(now.elsewhere){Draw::icon(Draw::ShuffleBig,Left+11,y,rgb(0xffffff,60));Draw::icon(Draw::RepeatBig,Right-11,y,rgb(0xffffff,60));}
    else{mode(Draw::ShuffleBig,Left+11,y,browser.shuffled,14,White);mode(browser.repeat==Browser::RepeatTrack?Draw::RepeatOneBig:Draw::RepeatBig,Right-11,y,browser.repeat!=0,14,White);}
    Draw::icon(Draw::PreviousBig,Center-53,y,White);Draw::icon(Draw::NextBig,Center+53,y,White);
    Draw::circle(Center,y,22,White);
    if(buffering())dots(Center,y,Black);else Draw::icon(s.paused?Draw::PlayBig:Draw::PauseBig,Center+(s.paused?1:0),y,Black);
    // The key of each control under it.
    uint32_t quiet=rgb(0xffffff,120);
    if(!now.elsewhere){Draw::icon(Draw::Square,Left+11,y+34,quiet);Draw::icon(Draw::Triangle,Right-11,y+34,quiet);}
    Draw::icon(Draw::KeyL,Center-53,y+34,quiet);Draw::icon(Draw::Cross,Center,y+34,quiet);Draw::icon(Draw::KeyR,Center+53,y+34,quiet);
    if(!s.error.empty())Draw::textCenter(Font::Small,240,258,s.error,Red,440);
    else if(now.elsewhere){Draw::icon(Draw::Device,CoverX+8,254,Green);Draw::text(Font::Small,CoverX+22,258,now.device,Green,200);}
    else{char rate[24];snprintf(rate,sizeof(rate),"%d kbit/s",runtime.bitrate.load());Draw::text(Font::Small,CoverX,258,rate,rgb(0xffffff,150));}
    if(s.error.empty())Draw::textRight(Font::Small,Right,258,"Left, Right: 10 seconds",quiet);
}
void Ui::draw(){draw(runtime.playing());}
void Ui::draw(const Playing &state){
    now=state;slides=false;
    if(runtime.status<3){signIn();return;}
    // A playlist without a picture of its own takes its first song's.
    auto &r=browser.about;
    art.open(!nested()?"":r.uri==LikedUri?Art::Liked:!r.largeUrl.empty()?r.largeUrl:!r.imageUrl.empty()||browser.rows.empty()?r.imageUrl:browser.rows[0].imageUrl);
    float t=player?ease(open):1-ease(1-open);
    if(t<1){
        Draw::rect(0,0,480,BarY,Black);
        panel();message();sidebar();bar();
    }
    if(t>0){Draw::layer(1,int(272*(1-t)));track();Draw::layer(1);}
}
