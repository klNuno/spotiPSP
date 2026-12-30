#include "Ui.h"
#include "SystemFont.h"
#include "UiKit.h"
#include "Config.h"
#include <SpircController.h>
#include <pspctrl.h>
#include <pspwlan.h>
#include <algorithm>
#include <cstdlib>

using namespace Theme;
using namespace UiKit;

// Inside a playlist, an album or an artist.
bool Ui::nested() const {return at!=Settings&&!browser.context.empty();}
bool Ui::buffering(){return !now.elsewhere&&(now.song.loading||(runtime.audio&&runtime.audio->buffering&&!now.song.paused));}
bool Ui::sortable() const {return nested()?browser.sorts():at==Library&&!browser.rows.empty();}
const CatalogItem *Ui::song() const {
    if(onHome()||at==Settings||button||browser.selected>=int(browser.rows.size()))return nullptr;
    auto &r=browser.rows[browser.selected];return r.kind==CatalogItem::TRACK?&r:nullptr;
}

void Ui::show(Section s){
    at=s;
    if(s==Home||s==Library)browser.library();
    else if(s==Search){if(!browser.reopenSearch())browser.close();}
    else if(s==Queue)browser.showQueue();
    else browser.close();
}
void Ui::select(int row){
    button=nested()&&row<0&&!browser.rows.empty()&&browser.rows[0].kind==CatalogItem::TRACK;
    row=std::clamp(row,0,std::max(0,int(browser.rows.size())-1));browser.chosen=true;
    if(row==browser.selected)return;
    browser.selected=row;rested=0;browser.searchMore();
}
void Ui::ask(){
    auto words=keyboard?keyboard():std::string();if(words.empty())return;
    at=Search;browser.search(words,browser.searchKind);
}
void Ui::change(){
    if(setting==Quality){
        int next=runtime.bitrate==96?160:runtime.bitrate==160?320:96;runtime.quality(next);
        say(std::to_string(next)+" kbit/s from the next song on");
    }
    else if(setting==Look){browser.light=!browser.light;setDay(browser.light);browser.saveSettings();}
    else if(setting==Tones)tuning=true;
    else if(setting==SleepTimer)openTimer();
    else if(setting==Idle){
        int next=0;for(int minutes:{5,10,30})if(minutes>browser.idleMinutes){next=minutes;break;}
        sleep.idleMinutes=browser.idleMinutes=next;browser.saveSettings();
    }
    else if(setting==Network)network();
    else if(setting==Here){if(!runtime.browsingOnly&&now.elsewhere)runtime.net.post([this]{runtime.connect.transfer(deviceId);},true);}
    else if(setting==Reload){at=Library;browser.library(true);}
    else if(setting==Release)update.ask();
    else if(hardwareTest){runtime.command([](SpircController &p){p.setPause(true);});hardwareTest();}
}

// The console's own list of networks. Where the program waits for one, it goes on.
void Ui::network(){
    if(wifi&&!wifi())say("The Wi-Fi is busy. Try again in a moment.");
    else if(runtime.status==-1)runtime.login(LoginAction::Retry);
}

// ---- The equalizer: five bands under the thumb, heard at once

void Ui::tones(unsigned pressed){
    auto &t=browser.tones;auto before=t;
    band=std::clamp(band+(pressed&PSP_CTRL_RIGHT?1:0)-(pressed&PSP_CTRL_LEFT?1:0),0,Equalizer::Bands-1);
    t[band]=int8_t(std::clamp(t[band]+(pressed&PSP_CTRL_UP?1:0)-(pressed&PSP_CTRL_DOWN?1:0),-Equalizer::Most,Equalizer::Most));
    if(pressed&PSP_CTRL_SQUARE){
        // The one after this one; the first one after a curve of his own.
        size_t at=0;constexpr size_t n=std::size(Equalizer::Presets);while(at<n&&Equalizer::Presets[at].levels!=t)at++;
        t=Equalizer::Presets[at<n?(at+1)%n:0].levels;
    }
    if(t!=before&&runtime.audio)runtime.audio->equalize(t);
    if(pressed&(PSP_CTRL_CROSS|PSP_CTRL_CIRCLE|PSP_CTRL_TRIANGLE)){tuning=false;browser.saveSettings();}
}

// ---- A song that moves in the queue

void Ui::carry(unsigned pressed){
    int by=(pressed&PSP_CTRL_DOWN?1:0)-(pressed&PSP_CTRL_UP?1:0);by*=repeats>70?8:repeats>30?3:1;
    if(int whole=int(stickRows)){stickRows-=whole;by+=whole;}
    if(by){
        int to=browser.moveQueued(carried,carried+by);
        // It started to play under the thumb: nothing moves any more.
        if(to<0){carried=-1;return;}
        carried=browser.selected=to;
    }
    if(pressed&(PSP_CTRL_CROSS|PSP_CTRL_CIRCLE|PSP_CTRL_TRIANGLE|PSP_CTRL_LEFT))carried=-1;
}

// ---- Choices over the page

std::vector<std::string> Ui::choiceNames() const {
    std::vector<std::string> names;for(auto &c:choices)names.push_back(c.name);return names;
}
// Nothing is sorted, nor asked for, before Cross.
void Ui::openSort(){
    offer=Orders;choices.clear();
    if(!nested()){
        auto s=browser.librarySort;bool down=s==LibrarySort::Ascending,up=s==LibrarySort::Descending;
        choices={{"Custom order",int(LibrarySort::Spotify),0,s==LibrarySort::Spotify},
            {"Alphabetical",int(down?LibrarySort::Descending:LibrarySort::Ascending),up?-1:1,down||up},{"Folder",int(LibrarySort::Folder),0,s==LibrarySort::Folder}};
    }else for(auto by:browser.orders()){
        bool on=by==browser.orderShown();
        choices.push_back({trackSortLabel(by),int(by),by==TrackSort::Custom?0:on&&browser.order.reversed?-1:1,on});
    }
    choice=0;for(size_t i=0;i<choices.size();i++)if(choices[i].on)choice=int(i);
}
void Ui::openTimer(){
    offer=Timer;choices.clear();int now=sleep.timer();
    for(auto &c:{std::pair<const char*,int>{"Off",0},{"15 minutes",15},{"30 minutes",30},{"45 minutes",45},{"1 hour",60},{"End of playlist",Sleep::EndOfList}})
        choices.push_back({c.first,c.second,0,c.second==now});
    choice=0;for(size_t i=0;i<choices.size();i++)if(choices[i].on)choice=int(i);
}
void Ui::openSong(const CatalogItem &r){
    offer=Song;chosen=r;choice=0;choices.clear();
    auto add=[&](const char *name,int id,Draw::Icon icon){Choice c;c.name=name;c.id=id;c.icon=icon;choices.push_back(std::move(c));};
    // The queue of another device is its own.
    bool queue=at==Queue&&!nested();
    if(queue&&!now.elsewhere&&browser.canMove(browser.selected)){add("Move",Move,Draw::Order);add("Remove from queue",Remove,Draw::Minus);}
    else if(!queue&&!now.elsewhere)add("Add to queue",AddToQueue,Draw::Add);
    if(browser.likes.known()){SongId id;bool on=songId(r.uri,id)&&browser.likes.has(id);add(on?"Unlike this song":"Like this song",Like,on?Draw::Heart:Draw::HeartLine);}
    if(!browser.isArtist)add("Go to artist",ToArtist,Draw::Person);
    if(browser.about.kind!=CatalogItem::ALBUM||!nested())add("Go to album",ToAlbum,Draw::Disc);
    add("Search",NewSearch,Draw::Search);
}
void Ui::choose(const Choice &c){
    if(offer==Orders){if(nested())browser.sortBy(TrackSort(c.id));else browser.sortLibraryBy(LibrarySort(c.id));return;}
    if(offer==Timer){
        sleep.set(c.id,nowMicros());
        say(!c.id?"The sleep timer is off":c.id<0?"The music stops at the end of the playlist":"The music stops in "+std::to_string(c.id)+" minutes");return;
    }
    if(c.id==AddToQueue){browser.enqueue(chosen.uri);say("Added to your queue");}
    else if(c.id==Like)browser.like(chosen.uri);
    else if(c.id==Move)carried=browser.selected;
    else if(c.id==Remove)browser.removeQueued(browser.selected);
    else if(c.id==ToArtist)browser.openFrom(chosen.uri,CatalogItem::ARTIST);
    else if(c.id==ToAlbum)browser.openFrom(chosen.uri,CatalogItem::ALBUM);
    else ask();
}
void Ui::overlay(unsigned pressed){
    choice=std::clamp(choice+(pressed&PSP_CTRL_DOWN?1:0)-(pressed&PSP_CTRL_UP?1:0),0,int(choices.size())-1);
    if(pressed&PSP_CTRL_CROSS){auto c=choices[choice];closeChoices();choose(c);}
    else if(pressed&(PSP_CTRL_CIRCLE|PSP_CTRL_LEFT|(offer==Orders?PSP_CTRL_SQUARE:PSP_CTRL_TRIANGLE)))closeChoices();
}

// ---- Buttons

// Presses add up; the jump is made once the thumb rests.
void Ui::seek(int by){
    if(now.nothing()||now.song.durationMs<=0)return;
    if(seekTo<0){seekTo=now.song.positionMs;seekFor=now.song.uri;}
    seekTo=std::clamp(seekTo+by,0,std::max(0,now.song.durationMs-1000));seekAt=nowMicros()+400000;
}
void Ui::transportKeys(unsigned pressed){
    if(now.nothing())return;
    if(pressed&PSP_CTRL_START){pushed=1;if(runtime.ended&&!now.elsewhere)browser.restartQueue();else runtime.transport("toggle");}
    if(pressed&PSP_CTRL_RTRIGGER){seekTo=-1;left=now.song.uri;leftAt=nowMicros();runtime.transport("skip_next");}
    if(pressed&PSP_CTRL_LTRIGGER){
        // Back to its start first, as everywhere on Spotify. Another device does it by itself.
        // The song R or L just called is at its start, whatever is still shown.
        bool called=now.song.uri==left&&nowMicros()-leftAt<5000000;
        bool again=!now.elsewhere&&!called&&(seekTo>=0?seekTo:now.song.positionMs)>3000;seekTo=-1;
        if(again){runtime.transport("seek_to",0);runtime.model.setPosition(0);}else{left=now.song.uri;leftAt=nowMicros();runtime.transport("skip_prev");}
    }
}
void Ui::playerKeys(const Pad&,unsigned pressed){
    if(pressed&PSP_CTRL_CIRCLE){if(words)words=false;else player=false;return;}
    int by=(pressed&PSP_CTRL_DOWN?1:0)-(pressed&PSP_CTRL_UP?1:0);
    if(!words){
        // One press, one heart: held, it would beat on and off.
        if(by<0&&!repeats&&!now.nothing()){browser.like(now.song.uri);beat=1;}
        if(by>0&&!now.nothing()){words=true;lyrics.follow();}
        by=0;
    }
    if(int whole=int(stickRows)){stickRows-=whole;by+=whole;}
    if(words&&by)lyrics.move(by);
    if(pressed&PSP_CTRL_CROSS){
        int from=words?lyrics.chosen():-1;
        if(from<0)transportKeys(PSP_CTRL_START);
        else{
            seekTo=-1;runtime.transport("seek_to",from);runtime.model.setPosition(from);lyrics.follow();
            if(now.song.paused)transportKeys(PSP_CTRL_START);
        }
    }
    if(pressed&PSP_CTRL_LEFT)seek(-10000);
    if(pressed&PSP_CTRL_RIGHT)seek(10000);
    if(now.elsewhere)return;
    if(pressed&PSP_CTRL_SQUARE)browser.setShuffle(!browser.shuffled);
    if(pressed&PSP_CTRL_TRIANGLE)browser.cycleRepeat();
}
void Ui::home(unsigned pressed){
    int n=int(tiles.size());
    if(pressed&PSP_CTRL_UP&&tile>=2)tile-=2;
    if(pressed&PSP_CTRL_DOWN&&tile+2<n)tile+=2;
    if(pressed&PSP_CTRL_RIGHT&&!(tile&1)&&tile+1<n)tile++;
    else if(pressed&PSP_CTRL_LEFT){if(tile&1)tile--;else menu=true;}
    chosenTile();
    if(pressed&PSP_CTRL_CROSS&&tile<n){auto r=tiles[tile];browser.open(r);}
}
void Ui::lists(const Pad&,unsigned pressed){
    if(!choices.empty()){overlay(pressed);return;}
    if(tuning){tones(pressed);return;}
    if(carried>=0){carry(pressed);return;}
    if(menu){
        menuAt=std::clamp(menuAt+(pressed&PSP_CTRL_DOWN?1:0)-(pressed&PSP_CTRL_UP?1:0),0,Sections-1);
        if(pressed&(PSP_CTRL_CROSS|PSP_CTRL_CIRCLE|PSP_CTRL_RIGHT))menu=false;
        if(pressed&PSP_CTRL_CROSS&&(menuAt!=at||nested()))show(Section(menuAt));
        return;
    }
    auto chosenSong=song();
    if(pressed&PSP_CTRL_TRIANGLE||(pressed&PSP_CTRL_RIGHT&&chosenSong)){
        if(!chosenSong)ask();
        else if(!chosenSong->name.empty())openSong(*chosenSong);        // its title is on its way
        return;
    }
    menuAt=at;
    if(onHome()){home(pressed);if(pressed&PSP_CTRL_CIRCLE)menu=true;return;}
    if(at==Settings){
        if(pressed&PSP_CTRL_UP)setting=std::max(0,setting-1);
        if(pressed&PSP_CTRL_DOWN)setting=std::min(SettingCount-1,setting+1);
        if(pressed&PSP_CTRL_CROSS)change();
    }else{
        // Held for long, it flies: thousands of songs in some lists.
        int by=repeats>70?8:repeats>30?3:1;
        if(pressed&PSP_CTRL_UP)select(browser.selected>0?std::max(0,browser.selected-by):-1);
        if(pressed&PSP_CTRL_DOWN){if(button)button=false;else select(browser.selected+by);}
        if(int whole=int(stickRows)){stickRows-=whole;select(std::max(0,browser.selected+whole));}
        if(pressed&PSP_CTRL_CROSS){
            if(at==Search&&browser.rows.empty()&&!browser.busy)ask();
            else if(!button)browser.activate();
            else if(browser.playsHere()&&!now.elsewhere)transportKeys(PSP_CTRL_START);
            else browser.play(browser.shuffled?rand()%std::max(1,int(browser.rows.ids().size())):0);
        }
        if(pressed&PSP_CTRL_SQUARE){
            if(at==Queue&&!nested())browser.setShuffle(!browser.shuffled);
            else if(browser.isSearch)browser.search(browser.query,(browser.searchKind+1)%SEARCH_KINDS);
            else if(sortable())openSort();
        }
    }
    if(pressed&PSP_CTRL_LEFT)menu=true;
    else if(pressed&PSP_CTRL_CIRCLE){
        if(!nested())menu=true;
        else if(at==Queue&&browser.history.empty())browser.showQueue();
        else browser.back();
    }
}
bool Ui::step(const Pad &pad,float dt){
    findTiles();                                    // the library may just have changed
    unsigned pressed=pad.pressed;
    const unsigned arrows=PSP_CTRL_UP|PSP_CTRL_DOWN|(player?PSP_CTRL_LEFT|PSP_CTRL_RIGHT:0);
    uint64_t time=nowMicros();
    if(pressed&arrows){repeatAt=time+320000;repeats=0;}
    else if(pad.held&arrows){if(time>repeatAt){pressed|=pad.held&arrows;repeatAt=time+(++repeats>8?45000:85000);}}
    else repeats=0;
    int push=abs(pad.stick)<40?0:pad.stick>0?1:-1;
    leaned=push?leaned+dt:0;
    float fast=player?.25f:std::clamp((leaned-1.5f)*2,1.f,8.f);
    stickRows=push?stickRows+push*fast*(powf((abs(pad.stick)-40)/87.f,2)*45+3)*dt:0;
    bool flying=!player&&((pad.held&arrows&&repeats>8)||abs(pad.stick)>90);art.hold(flying);
    int status=runtime.status;bool moving=pressed!=0||push;
    if(status<0){
        if(pressed&PSP_CTRL_SQUARE){if(status==-1)network();else runtime.login(LoginAction::Pair);}
        else if(pressed&PSP_CTRL_CROSS)runtime.login(LoginAction::Retry);
        else if(pressed&PSP_CTRL_CIRCLE)runtime.login(LoginAction::Saved);
    }else if(status==3&&moving){
        now=runtime.playing();
        if(pressed&PSP_CTRL_SELECT){player=!player;menu=tuning=false;closeChoices();}
        else if(player)playerKeys(pad,pressed);
        else lists(pad,pressed);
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
    if(!choices.empty()){folding=choices;foldingAt=choice;folded=offer;}
    glide(open,player,.34f);glide(wide,menu&&!player,.18f);glide(verse,words,.3f);glide(unfold,!choices.empty(),.16f);glide(tune,tuning,.18f);glide(pushed,false,.25f);glide(beat,false,.3f);
    if(player){
        now=runtime.playing();
        moving|=lyrics.step(dt,now.song,!now.nothing(),words);
    }
    findTiles();
    int n=entries(),picked=at==Settings?setting:browser.selected,start=head(),fixed=nested()?Fixed:start;
    if(carried>=0&&(player||picked!=carried))carried=-1;
    int last=onHome()?0:std::max(0,start+n*Pitch+8-H);
    bool fresh=page!=browser.page||pageAt!=at;
    if(fresh){page=browser.page;pageAt=at;rested=0;button=false;target=0;enter=0;browser.moved=0;carried=-1;}
    if(waited&&!browser.busy)enter=0;
    waited=browser.busy;
    glide(enter,true,.24f);glide(flight,flying&&n>40&&!onHome(),.2f);
    // One row stays visible beyond the chosen one; the first one shows the top of the page.
    if(int by=browser.moved){scroll=std::max(0.f,scroll+by*Pitch);target+=by*Pitch;cursor+=by*Pitch;browser.moved=0;}
    int least=start+(picked+2)*Pitch-H,most=picked>0&&!button?start+(picked-1)*Pitch-fixed:0;
    target=std::clamp(std::min(std::max(target,least),most),0,last);
    if(fresh)scroll=target;
    if(fabsf(target-scroll)>H)scroll=target+(target>scroll?-H:H);
    if(scroll!=target){scroll=toward(scroll,target,dt,18);moving=true;}
    // The light on the chosen row slides from one to the next.
    float to=picked*Pitch;if(fresh||fabsf(to-cursor)>3*Pitch)cursor=to;
    if(cursor!=to){cursor=toward(cursor,to,dt,26);moving=true;}
    uint32_t color=pageColor();
    if(color!=washTo){washFrom=washTo?wash():color;washTo=color;washed=0;}
    if(washed<1){washed=std::min(1.f,washed+dt/.3f);moving=true;}

    // One message at a time, over the list.
    alert=true;char counted[64];
    const char *text=status==3&&(at==Settings||!browser.rows.empty())?browser.error.c_str():"";
    if(int trouble=status==3?runtime.trouble.load():0){alert=false;text=trouble==Runtime::NoWifi?(sceWlanGetSwitchState()?"Wi-Fi lost. Joining it again.":"The WLAN switch is off."):trouble==Runtime::Refused?"Signed out. Hold Square as spotiPSP starts.":"The server does not answer. Trying again.";}
    if(!*text&&browser.sorting()){
        alert=false;snprintf(counted,sizeof(counted),"Reading titles: %u of %u",unsigned(browser.titled),unsigned(browser.rows.size()));text=counted;
    }
    if(!*text&&status==3&&!runtime.credentialsSaved)text="Your account was not saved: free some memory stick space.";
    if(!*text&&status==3&&runtime.wifiSaving)text="If songs stop, turn off WLAN Power Save on the PSP.";
    if(update.state()==Update::Newer&&!told&&status==3){told=true;say("Version "+update.version()+" is out. See Settings.");}
    // The bar has room for its first words only.
    if(!*text&&!player&&!now.elsewhere)text=now.song.error.c_str();
    if(!said.empty()){saidAge+=dt;if(saidAge>2.2f)said.clear();else text=said.c_str();}
    if(notice!=text){if(!*text||alert||notice.empty())noticeAge=0;notice=text;moving=true;}
    noticeAge+=dt;moving|=!notice.empty()&&(noticeAge<.3f||(alert&&noticeAge>8.7f&&noticeAge<9.1f));
    if(status>=0&&(status<3||buffering()||browser.busy)){angle+=dt*5;if(angle>6.2832f)angle-=6.2832f;moving=true;}
    // A title that is too long slides once, then comes back.
    if(player&&slid!=now.song.uri){slid=now.song.uri;rested=0;}
    rested+=dt;moving|=slides&&rested>1;
    return moving;
}
int Ui::head() const {return nested()?130:at==Search?(browser.isSearch?76:48):42;}
int Ui::entries() const {return at==Settings?SettingCount:int(browser.rows.size());}
void Ui::chosenTile(){tileUri=tile<int(tiles.size())?tiles[tile].uri:"";}
// What was played last comes first, then the library's own order.
void Ui::findTiles(){
    if(browser.libraryVersion==tilesOf)return;
    tilesOf=browser.libraryVersion;tiles.clear();
    auto here=[&](const std::string &uri){return std::any_of(tiles.begin(),tiles.end(),[&](const CatalogItem &t){return t.uri==uri;});};
    for(auto &p:browser.recent)for(auto rows:{&browser.libraryRows,&browser.homeRows})for(auto &r:*rows)
        if(r.uri==p.uri&&tiles.size()<8&&!here(r.uri))tiles.push_back(r);
    for(auto &r:browser.libraryRows){if(tiles.size()>=8)break;if(!here(r.uri))tiles.push_back(r);}
    // The tiles moved: the choice follows its playlist, or Cross opens another one.
    if(at==Home)for(size_t i=0;i<tiles.size();i++)if(tiles[i].uri==tileUri)tile=int(i);
    tile=std::clamp(tile,0,std::max(0,int(tiles.size())-1));chosenTile();
}
uint32_t Ui::pageColor() const {
    if(nested()){
        if(art.page().picture)return art.page().color;
        auto c=art.thumbColor(browser.about.imageUrl);return c?c:Tint::Plain;
    }
    if(!onHome())return Tint::Plain;
    uint32_t c=tile<int(tiles.size())?art.thumbColor(pictureOf(tiles[tile])):0;
    return c?c:Tint::Plain;
}
// By day a page takes a pale shade of its cover: the text on it is black.
uint32_t Ui::wash() const {return mix(washFrom,washTo,washed);}
uint32_t Ui::shade(uint32_t c,float down) const {return day?mix(mix(c,White,.5f),White,down*.5f):mix(c,Black,down);}
