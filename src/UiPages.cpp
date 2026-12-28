#include "Ui.h"
#include "SystemFont.h"
#include "UiKit.h"
#include <psprtc.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
// How the pages, the menus and the bar look. The buttons are in Ui.cpp.

using Draw::Font;
using namespace Theme;
using namespace UiKit;

std::string UiKit::count(size_t n,const char *what){return groupDigits(int64_t(n))+" "+what+(n==1?"":"s");}
const std::string &UiKit::pictureOf(const CatalogItem &r){static const std::string liked=Art::Liked;return r.uri==LikedUri?liked:r.imageUrl;}
const char *UiKit::kindOf(const CatalogItem &r){return r.kind==CatalogItem::ARTIST?"Artist":r.kind==CatalogItem::ALBUM?"Album":r.kind==CatalogItem::PLAYLIST?"Playlist":"Song";}
std::string UiKit::describe(const CatalogItem &r){
    if(r.kind==CatalogItem::TRACK||r.kind==CatalogItem::ARTIST)return r.subtitle;
    std::string s=r.kind==CatalogItem::ALBUM?"":"Playlist";
    auto add=[&](const std::string &more){if(!more.empty()&&more!=s)s+=(s.empty()?"":" \u2022 ")+more;};
    if(r.size>0)add(count(r.size,"song"));
    add(r.subtitle);return s;
}
int UiKit::hint(Draw::Icon key,int x,int baseline,const char *label,uint32_t color){
    Draw::icon(key,x+8,baseline-4,color);
    return x+20+Draw::text(Font::Small,x+20,baseline,label,color);
}
int UiKit::hintWidth(const char *label){return 20+Draw::width(Font::Small,label);}
void UiKit::hintRight(Draw::Icon key,int right,int baseline,const char *label,uint32_t color){hint(key,right-hintWidth(label),baseline,label,color);}
int UiKit::wordKey(const char *name,int x,int baseline){
    int w=Draw::width(Font::Small,name)+10;
    Draw::round(x,baseline-11,w,15,4,day?Base:High);Draw::text(Font::Small,x+5,baseline,name,Grey);return x+w;
}
void UiKit::mode(Draw::Icon icon,int cx,int cy,bool on,int drop,uint32_t off,uint32_t lit){
    Draw::icon(icon,cx,cy,on?lit:off);if(on)Draw::circle(cx,cy+drop,2,lit);
}

namespace {
const char *kinds[]={"Songs","Artists","Albums","Playlists"};
const char *sections[]={"Home","Search","Your Library","Queue","Settings"};
const Draw::Icon sectionIcons[]={Draw::Home,Draw::Search,Draw::Library,Draw::Queue,Draw::Settings};
const char *formatClock(char *s,size_t cap,int ms){snprintf(s,cap,"%d:%02d",ms/60000,ms/1000%60);return s;}
const char *greeting(){
    ScePspDateTime t{};sceRtcGetCurrentClockLocalTime(&t);
    return t.hour>=5&&t.hour<12?"Good morning":t.hour>=12&&t.hour<18?"Good afternoon":"Good evening";
}
// "Mar 2024", from the seconds Spotify counts.
std::string monthOf(uint32_t seconds){
    if(!seconds)return "";
    ScePspDateTime t{};if(sceRtcSetTime_t(&t,seconds)<0||t.month<1||t.month>12)return "";
    static const char names[]="JanFebMarAprMayJunJulAugSepOctNovDec";char s[16];
    snprintf(s,sizeof(s),"%.3s %d",names+(t.month-1)*3,t.year);return s;
}
}

// How far a title of `wide` pixels has slid in its `room`.
int Ui::slide(int wide,int room){
    if(wide<=room)return 0;
    if(rested<=1){slides=true;return 0;}
    float over=wide-room+4,out=over/32,t=rested-1;
    slides|=t<=out+1.6f;
    return int(t<out?over*t/out:t<out+1.2f?over:std::max(0.f,over*(1-(t-out-1.2f)/.4f)));
}
void Ui::picture(const std::string &url,const CatalogItem &r,int x,int y,int size,int distance){
    bool artist=r.kind==CatalogItem::ARTIST;int slot=art.thumb(url,artist,distance);
    float f=slot<0?0:art.thumbFade(slot);
    if(f<1){
        Draw::round(x,y,size,size,artist?16:3,Empty);
        Draw::icon(artist?Draw::Person:r.kind==CatalogItem::ALBUM?Draw::Disc:Draw::Note,x+size/2,y+size/2,Faint);
    }
    if(slot<0)return;
    Draw::image(size==Art::ThumbSize?art.thumbs():art.scaled(),x,y,size,size,Art::slotU(slot),Art::slotV(slot),Art::ThumbSize,Art::ThumbSize,alpha(White,f));
    if(r.uri==LikedUri)Draw::icon(Draw::Heart,x+size/2,y+size/2,White);
}
void Ui::dots(int cx,int cy,uint32_t color){
    for(int i=0;i<3;i++)Draw::circle(cx+(i-1)*7,cy,2,alpha(color,.35f+.65f*std::max(0.f,sinf(angle-i*.9f))));
}
// The playing song in a list: four green bars that dance.
void Ui::bars(int x,int y){
    static const uint8_t heights[8][4]={{5,10,7,3},{8,6,10,5},{10,4,8,8},{6,8,5,10},{3,11,7,7},{7,7,11,4},{11,5,6,9},{8,9,3,6}};
    auto &h=heights[now.song.paused||buffering()?0:nowMicros()/250000%8];
    for(int i=0;i<4;i++){int n=now.song.paused?2:h[i];Draw::rect(x+i*3,y-n,2,n,Leaf);}
}
void Ui::signIn(){
    int state=runtime.status;auto login=runtime.loginSnapshot();
    Draw::rect(0,0,480,272,Base);
    Draw::icon(Draw::LogoBig,240,48,Ink);
    auto wifi=state==-1?wifiProblem():WifiProblem::None;bool date=state==Runtime::ApiFailed&&clockWrong();
    const char *title=state==0?"Connecting to Wi-Fi":state==1?"Logging in":state==2?"Loading your account":state==Runtime::Pairing?"Log in with your phone":
        state==Runtime::SavedAccount?"Welcome back":wifi==WifiProblem::SwitchOff?"The WLAN switch is off":wifi==WifiProblem::NoProfile?"No Wi-Fi is set up":state==-1?"You're offline":
        state==Runtime::PairingExpired?"Nobody logged in":date?"The date is wrong":state==Runtime::ApiFailed?"The server did not answer":
        state==Runtime::LoginFailed?"The account was refused":state==Runtime::NoServer?"The server did not answer":"Something went wrong";
    Draw::textCenter(Font::Title,240,108,title,Ink,440);
    if(state==Runtime::Pairing){
        const char *steps[]={"Connect your phone to the same Wi-Fi.","Play a song in your music app.","Open its list of devices and choose spotiPSP."};
        int left=240-(24+Draw::width(Font::Body,steps[2]))/2;
        for(int i=0,y=138;i<3;i++,y+=24){
            Draw::circle(left+8,y-5,8,High);Draw::textCenter(Font::Small,left+8,y-1,std::to_string(i+1),Ink);
            Draw::text(Font::Body,left+24,y,steps[i],Grey);
        }
        Draw::textCenter(Font::Small,240,216,login.discoverable?"Waiting for your phone":"Your phone cannot see this PSP. Start again.",login.discoverable?Faint:Red,440);
    }else{
        auto name=wifiName();
        std::string text=state==0||state==1||state==2?"":state==Runtime::SavedAccount?"Connecting to Wi-Fi.":
            wifi==WifiProblem::SwitchOff?"Slide it towards the ON mark on the side of the PSP. A PSP Street has no Wi-Fi.":wifi==WifiProblem::NoProfile?"Add your network in the PSP's own Network Settings, in Infrastructure Mode.":
            state==-1?"None of your saved networks answered. The PSP needs 2.4 GHz Wi-Fi with WPA2 or older: it cannot use WPA3.":state==Runtime::PairingExpired?"The PSP waited ten minutes for a phone.":
            date?"Set the date and time in the PSP's settings: secure connections depend on it.":state==Runtime::ApiFailed?login.error:state==Runtime::LoginFailed?"Try again, or log in again with your phone.":state==Runtime::NoServer?"Your account is not to blame. Check the Wi-Fi, then try again.":
            state==Runtime::PairingFailed?"The PSP could not open its login service. Check Wi-Fi.":"Close spotiPSP with the HOME button and start it again.";
        if(text.empty()){dots(240,144,Ink);if(state<=1&&!name.empty())Draw::textCenter(Font::Small,240,168,name,Faint,300);}
        else{std::string line[4];int n=Draw::wrap(Font::Body,text,320,line,4);for(int i=0;i<n;i++)Draw::textCenter(Font::Body,240,134+i*18,line[i],Grey,320);}
    }
    // The choices as Spotify's buttons: the first one is filled.
    struct { Draw::Icon key; const char *label; } keys[2];int n=0;
    if(state==Runtime::Pairing){keys[n++]={Draw::Cross,"Start again"};if(login.saved)keys[n++]={Draw::Circle,"Use the saved account"};}
    else if(state==Runtime::SavedAccount)keys[n++]={Draw::Square,"Use another account"};
    else if(state<0&&state!=Runtime::WorkerFailed){keys[n++]={Draw::Cross,"Try again"};if(state==Runtime::LoginFailed)keys[n++]={Draw::Square,"Log in with the phone"};if(state==-1&&wifi!=WifiProblem::SwitchOff)keys[n++]={Draw::Square,"Choose a network"};}
    if(!n){Draw::textCenter(Font::Small,240,250,"spotiPSP needs a Premium account.",Faint);return;}
    int total=-12;for(int i=0;i<n;i++)total+=hintWidth(keys[i].label)+24+12;
    for(int i=0,x=240-total/2;i<n;i++){
        int w=hintWidth(keys[i].label)+24;bool first=i==0&&keys[i].key==Draw::Cross&&state!=Runtime::Pairing;
        Draw::round(x,230,w,24,12,first?Green:High);
        hint(keys[i].key,x+12,246,keys[i].label,first?Black:Ink);x+=w+12;
    }
}
void Ui::sidebar(){
    float t=ease(wide);int w=40+int(112*t);
    if(t>0){Draw::rect(X,Y,W,H,alpha(Theme::colors.veil,t));Draw::rect(4,0,w+4,BarY,Ground);}
    Draw::icon(Draw::Logo,24,20,Ink);
    if(t>0)Draw::text(Font::Head,44,26,"spotiPSP",alpha(Ink,2*t-1));
    Draw::round(4,40,w,H-36,8,Base);
    if(t>0)Draw::round(8,45+menuAt*36,w-8,30,4,alpha(Held,t));
    for(int i=0;i<Sections;i++){
        int y=60+i*36;bool on=menu?i==menuAt:i==at;uint32_t color=on?Ink:Grey;
        Draw::icon(i==at&&i==Home?Draw::HomeOn:sectionIcons[i],24,y,color);
        if(i==Settings&&update.state()==Update::Newer)Draw::circle(33,y-8,3,Leaf);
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
    if(!nested()&&(at==Library||at==Queue)){
        Draw::rect(X+8,Y,W-16,36,Base);
        int x=X+14+Draw::text(Font::Head,X+14,Y+26,sections[at],Ink)+10;
        if(at==Library)hintRight(Draw::Square,X+W-14,Y+25,librarySortLabel(browser.librarySort),Grey);
        else if(!browser.rows.empty()){
            if(!browser.playingTitle.empty())Draw::text(Font::Small,x,Y+25,"Playing from "+browser.playingTitle,Grey,W-130-(x-X));
            Draw::icon(Draw::Square,X+W-46,Y+21,Grey);mode(Draw::Shuffle,X+W-24,Y+20,browser.shuffled,11,Grey,Leaf);
        }
    }
    Draw::clip(0,272);
}
void Ui::homePage(){
    uint32_t c=wash(),top=day?mix(c,White,.5f):mix(c,Base,.25f);
    Draw::round(X,Y,W,16,8,top);Draw::gradient(X,Y+8,W,130,top,Base);
    Draw::text(Font::Title,X+14,Y+36,greeting(),Ink);
    if(tiles.empty()&&!browser.busy&&!browser.libraryBusy){
        std::string line[3];int n=Draw::wrap(Font::Body,browser.error.empty()?"Your playlists will appear here.":browser.error,300,line,3);
        for(int i=0;i<n;i++)Draw::textCenter(Font::Body,X+W/2,Y+110+i*18,line[i],Grey,300);
        return;
    }
    constexpr int TileW=196,TileH=36,Gap=8;
    for(int i=0;i<(tiles.empty()?8:int(tiles.size()));i++){
        int x=X+14+(i&1)*(TileW+Gap),y=Y+52+(i>>1)*(TileH+4);bool on=!tiles.empty()&&i==tile&&!menu;
        // They come one after the other.
        float in=std::clamp(enter*2-i*.12f,0.f,1.f);Draw::layer(tiles.empty()?1:in,0);
        Draw::round(x,y,TileW,TileH,4,on?day?rgb(0x000000,40):rgb(0xffffff,64):Theme::colors.tile);
        if(tiles.empty()){skeleton(y,i,.5f);continue;}
        auto &r=tiles[i];
        picture(pictureOf(r),r,x,y,TileH,abs(i-tile));
        bool here=r.uri==browser.playingContext&&!now.elsewhere&&!now.nothing();
        int room=TileW-TileH-16-(here?18:0);
        auto &cache=tileLines[i];
        if(cache.room!=room||cache.name!=r.name){cache.room=room;cache.name=r.name;cache.count=Draw::wrap(Font::Strong,r.name,room,cache.text,2);if(SystemFont::waiting())cache.room=0;}   // letters still to load have no width yet
        for(int k=0;k<cache.count;k++)Draw::text(Font::Strong,x+TileH+9,y+(cache.count>1?16:23)+k*15,cache.text[k],Ink,room);
        if(here)bars(x+TileW-20,y+23);
    }
    Draw::layer(1);
}
// The top of a playlist, an album or an artist. It scrolls away with the rows.
void Ui::listHead(){
    int y=Y-int(scroll+.5f);
    if(y+HeadHeight+100<Y)return;
    uint32_t c=wash(),high=shade(c,0),low=shade(c,.42f),band=mix(day?low:c,Base,.62f);auto &r=browser.about;
    // The panel's round corners, in the colour that has scrolled there.
    int gone=Y-y,from=gone+8;auto tone=[&](int at){return mix(high,low,at/float(HeadHeight));};
    if(from<HeadHeight){Draw::round(X,Y,W,16,8,tone(gone));Draw::gradient(X,y+from,W,HeadHeight-from,tone(from),low);}
    Draw::gradient(X,y+HeadHeight,W,110,band,Base);
    int x=X+14;
    float seen=art.page().picture?art.pageFade():0;
    if(seen<1){Draw::round(x,y+8,Art::Page,Art::Page,4,High);Draw::icon(r.kind==CatalogItem::ARTIST?Draw::Person:Draw::NoteBig,x+38,y+46,Faint);}
    if(seen>0)Draw::image(art.page().texture,x,y+8,Art::Page,Art::Page,0,0,Art::Page,Art::Page,alpha(White,seen));
    if(r.uri==LikedUri)Draw::icon(Draw::HeartBig,x+38,y+46,White);
    x+=Art::Page+14;int room=X+W-14-x;
    // A long name takes two lines of a smaller size.
    std::string line[2];bool small=Draw::width(Font::Title,browser.title)>room;int n=small?Draw::wrap(Font::Head,browser.title,room,line,2):1;
    std::string info=browser.isArtist||(browser.rows.empty()&&!r.size)?"":count(browser.rows.empty()?r.size:browser.rows.size(),"song");
    if(!r.subtitle.empty()&&r.subtitle!=kindOf(r))info=r.subtitle+(info.empty()?"":" \u2022 "+info);
    Draw::text(Font::Small,x,y+(n>1?24:30),kindOf(r),Ink);
    if(small)for(int i=0;i<n;i++)Draw::text(Font::Head,x,y+44+i*20,line[i],Ink,room);
    else Draw::text(Font::Title,x-1,y+59,browser.title,Ink,room);
    Draw::text(Font::Small,x,y+80,info,Quiet,room);
    if(browser.rows.empty()||browser.rows[0].kind!=CatalogItem::TRACK)return;
    int cy=y+HeadHeight+18;bool playing=browser.playsHere()&&!now.elsewhere&&!now.song.paused;
    if(button)Draw::circle(X+34,cy,18,alpha(Ink,.35f+.4f*pushed));
    Draw::circle(X+34,cy,16,button?rgb(0x3be477):Green);Draw::icon(playing?Draw::Pause:Draw::Play,X+34+(playing?0:1),cy,Black);
    mode(Draw::Shuffle,X+70,cy,browser.shuffled,12,Grey,Leaf);
    if(sortable()){
        const char *label=trackSortLabel(browser.orderShown());
        Draw::icon(browser.order.reversed?Draw::Up:Draw::Down,X+W-22,cy,Quiet);hintRight(Draw::Square,X+W-34,cy+4,label,Quiet);
    }
}
// The same once the rows have pushed it out: a bar in the page's colour.
void Ui::sticky(){
    float t=std::clamp((scroll-58)/24.f,0.f,1.f);if(t<=0)return;
    uint32_t c=alpha(shade(wash(),.42f),t);
    if(t<1)Draw::rect(X,Y,W,Fixed,c);
    else{Draw::rect(X,Y,8,8,Ground);Draw::rect(X+W-8,Y,8,8,Ground);Draw::round(X,Y,W,24,8,c);Draw::rect(X,Y+12,W,Fixed-12,c);}
    float in=std::clamp((scroll-74)/20.f,0.f,1.f);if(in<=0)return;
    bool playing=browser.playsHere()&&!now.elsewhere&&!now.song.paused;int x=X+14;
    if(!browser.rows.empty()&&browser.rows[0].kind==CatalogItem::TRACK){
        Draw::circle(x+12,Y+18,12,alpha(Green,in));Draw::icon(playing?Draw::Pause:Draw::Play,x+12+(playing?0:1),Y+18,alpha(Black,in));x+=34;
    }
    int right=X+W-14;
    if(browser.rows.size()>9){auto where=groupDigits(browser.selected+1)+" of "+groupDigits(browser.rows.size());right-=Draw::textRight(Font::Small,right,Y+22,where,alpha(Quiet,in))+12;}
    Draw::text(Font::Head,x,Y+24,browser.title,alpha(Ink,in),right-x);
}
void Ui::searchHead(){
    Draw::rect(X+8,Y,W-16,browser.isSearch?72:44,Base);
    Draw::round(X+12,Y+10,W-24,28,14,High);Draw::icon(Draw::Search,X+30,Y+24,Grey);
    Draw::text(Font::Body,X+46,Y+29,browser.isSearch?browser.query:"What do you want to play?",browser.isSearch?Ink:Grey,W-100);
    if(!browser.isSearch){Draw::icon(Draw::Cross,X+W-28,Y+24,Grey);return;}
    int x=X+12;
    for(int i=0;i<SEARCH_KINDS;i++){
        bool on=i==browser.searchKind;int w=Draw::width(Font::Small,kinds[i])+20;
        Draw::round(x,Y+46,w,20,10,on?Ink:High);Draw::text(Font::Small,x+10,Y+60,kinds[i],on?Base:Ink);x+=w+6;
    }
    Draw::icon(Draw::Square,x+10,Y+56,Grey);
}
// A row, or a tile, whose words are on the way.
void Ui::skeleton(int y,unsigned seed,float light){
    if(onHome()){int x=X+14+int(seed&1)*204+45;Draw::round(x,y+14,60+int(seed*37&63),8,4,alpha(High,light+.3f));return;}
    int x=X+(nested()?44:12);unsigned wide=seed*37&63;
    if(!nested()||browser.about.kind!=CatalogItem::ALBUM){Draw::round(x,y+2,Art::ThumbSize,Art::ThumbSize,3,alpha(High,light));x+=Art::ThumbSize+10;}
    Draw::round(x,y+8,90+int(wide),8,4,alpha(High,light));Draw::round(x,y+21,54+int(wide),7,3,alpha(High,light));
}
void Ui::row(const CatalogItem &r,int index,int y,bool selected){
    bool song=r.kind==CatalogItem::TRACK,playing=song?!r.uri.empty()&&r.uri==now.song.uri:r.uri==browser.playingContext&&!now.elsewhere&&!now.nothing();
    int x=X+12,right=X+W-18;
    if(nested()&&song){
        // Spotify counts the songs, and dances on the one that plays.
        if(playing)bars(X+20,y+23);
        else if(selected)Draw::icon(Draw::Play,X+26,y+18,Ink);
        else{char num[16];snprintf(num,sizeof(num),"%d",index+1);Draw::textCenter(Font::Body,X+26,y+23,num,Grey);}
        x=X+44;
    }
    if(r.name.empty()){skeleton(y,r.uri.empty()?index:unsigned(r.uri.back()),1);return;}
    if(!song||browser.about.kind!=CatalogItem::ALBUM||!nested()){picture(pictureOf(r),r,x,y+2,Art::ThumbSize,abs(index-browser.selected));x+=Art::ThumbSize+10;}
    if(song&&r.durationMs>0){char dur[16];Draw::textRight(Font::Small,right,y+22,formatClock(dur,sizeof(dur),r.durationMs),Grey);right-=42;}
    // In Liked Songs they all are.
    if(SongId id;song&&r.uri!=LikedUri&&browser.context!=LikedUri&&songId(r.uri,id)&&browser.likes.has(id)){Draw::icon(Draw::HeartSmall,right-6,y+18,Leaf);right-=20;}
    if(selected&&carried>=0){Draw::icon(Draw::Up,right-26,y+18,Leaf);Draw::icon(Draw::Down,right-8,y+18,Leaf);right-=44;}
    else if(song&&selected&&choices.empty()){Draw::icon(Draw::Triangle,right-4,y+18,Grey);right-=22;}
    if(playing&&!(nested()&&song)){bars(right-12,y+23);right-=22;}
    int room=right-x;
    std::string described;
    const std::string &below=(r.kind==CatalogItem::TRACK||r.kind==CatalogItem::ARTIST)?r.subtitle:(described=describe(r));
    Draw::text(Font::Body,x,y+(below.empty()?23:16),r.name,playing?Leaf:r.metadataUnavailable?Faint:Ink,room,selected?slide(Draw::width(Font::Body,r.name),room):0);
    if(below.empty())return;
    if(r.uri==LikedUri){Draw::icon(Draw::Pin,x+6,y+26,Leaf);x+=16;room-=16;}
    Draw::text(Font::Small,x,y+30,below,selected?Ink:Grey,room);
}
void Ui::rows(){
    int size=int(browser.rows.size()),top=head()-int(scroll+.5f),fixed=nested()?0:head()-6;
    if(!size){
        if(browser.busy){
            // The shape of what is coming, breathing.
            Draw::clip(Y+fixed,Y+H);
            float light=.55f+.45f*sinf(angle);
            for(int i=0;Y+top+i*Pitch<Y+H;i++)skeleton(Y+top+i*Pitch,i*5+3,light);
            Draw::clip(Y,Y+H);return;
        }
        int y=Y+(nested()?160:100);
        std::string title,text=browser.error;
        if(text.empty()){
            title=at==Search?(browser.isSearch?"No results found for \""+browser.query+"\"":"Play what you love"):at==Queue?"Your queue is empty":"It's a bit empty here";
            text=at==Search?(browser.isSearch?"Check the spelling, or use fewer or different words.":"Search for songs, artists, albums and playlists."):
                at==Queue?"Songs you start appear here, in the order they play.":"";
        }
        if(!title.empty()){Draw::textCenter(Font::Head,X+W/2,y,title,Ink,W-40);y+=22;}
        std::string line[3];int n=Draw::wrap(Font::Body,text,330,line,3);
        for(int i=0;i<n;i++)Draw::textCenter(Font::Body,X+W/2,y+i*18,line[i],Grey,330);
        return;
    }
    Draw::clip(Y+fixed,Y+H);
    if(!button&&!menu)Draw::round(X+8,Y+top+int(cursor+.5f),W-16,Pitch,4,Held);
    if(carried>=0)Draw::round(X+8,Y+top+int(cursor+.5f),3,Pitch,2,Leaf);
    // A new list rises into place.
    float in=ease(enter);Draw::layer(in,int((1-in)*10));
    for(int i=std::max(0,(fixed-top)/Pitch);i<size&&top+i*Pitch<H;i++)row(browser.rows[i],i,Y+top+i*Pitch,i==browser.selected&&!button&&!menu);
    Draw::layer(1);
    int all=head()+size*Pitch+8,view=H-(nested()?Fixed:fixed)-8;
    if(all>H){
        int h=std::max(20,view*H/all),y=std::clamp(Y+H-4-view+int((view-h)*scroll/(all-H)),Y,Y+H-4-h);
        Draw::round(X+W-7,y,4,h,2,alpha(Ink,scroll!=target?.43f:.24f));
        if(flight>0){
            // Where a long list has flown to: a letter, a month or a number.
            std::string where;auto &r=browser.rows[browser.selected];auto by=nested()?browser.orderShown():TrackSort::Custom;
            if(by==TrackSort::Added&&browser.rows.songs())where=monthOf(browser.rows.song(browser.selected).added);
            else if((by==TrackSort::Title||by==TrackSort::Artist||by==TrackSort::Album)&&!r.name.empty()){
                auto &s=by==TrackSort::Title?r.name:by==TrackSort::Artist?r.subtitle:r.album.name;size_t n=1;
                while(n<s.size()&&(s[n]&0xc0)==0x80)n++;
                where=s.substr(0,n);if(where[0]>='a'&&where[0]<='z')where[0]-=32;
            }
            if(where.empty())where=groupDigits(browser.selected+1);
            int w=std::max(34,Draw::width(Font::Head,where)+20),cy=std::clamp(y+h/2,Y+54,Y+H-20);
            Draw::round(X+W-14-w,cy-14,w,28,14,alpha(Ink,flight));Draw::textCenter(Font::Head,X+W-14-w/2,cy+6,where,alpha(Base,flight));
        }
    }
    Draw::clip(Y,Y+H);
}
void Ui::settings(){
    std::string speed=std::to_string(runtime.bitrate.load())+" kbit/s";auto known=update.state();
    int timer=sleep.timer(),left=sleep.left(nowMicros()),idle=browser.idleMinutes;
    auto minutes=[](int n){return std::to_string(n)+" min";};
    struct Item { const char *name; std::string note,value; } items[SettingCount]={
        {"Streaming quality",speed+", from the next song on",runtime.bitrate==320?"Very high":runtime.bitrate==160?"High":"Normal"},
        {"Appearance","The full player keeps the colours of the cover",day?"Light":"Dark"},
        {"Equalizer","Five bands, or a ready-made curve",Equalizer::nameOf(browser.tones)},
        {"Sleep timer",timer<0?"The music stops after this song":timer?"The music stops, then the PSP sleeps":"Stops the music after a while",timer<0?"This song":timer?minutes(left)+" left":"Off"},
        {"Sleep when nothing plays",idle?"Without a button pressed either, off the charger":"The PSP stays awake until you put it to sleep",idle?minutes(idle):"Never"},
        {"Play on this PSP",now.elsewhere?"Listening on "+now.device:"Brings the music here from another device",now.elsewhere?"Connect":"Connected"},
        {"Wi-Fi network",wifiName().empty()?"Choose one, or add one":"On "+wifiName(),"Choose"},
        {"Reload your library","Reads your playlists again","Reload"},
        {"spotiPSP " SPOTIPSP_VERSION,known==Update::Newer?"Version "+update.version()+" is out: github.com/klNuno/spotiPSP":known==Update::Latest?"This is the latest version":
            known==Update::Failed?"GitHub did not answer":known==Update::Asking?"Asking GitHub":"Is there a newer version?",known==Update::Newer?"New":"Check"},
        {"Hardware test","Measures sound and display, one minute","Start"}};
    int top=Y+head()-int(scroll+.5f);
    Draw::clip(Y+36,Y+H);
    if(!menu)Draw::round(X+8,top+int(cursor+.5f),W-16,Pitch,4,Held);
    float in=ease(enter);Draw::layer(in,int((1-in)*10));
    for(int i=0;i<entries();i++){
        bool on=i==setting&&!menu,here=i==Here&&!now.elsewhere,fresh=i==Release&&known==Update::Newer;int y=top+i*Pitch;auto &t=items[i];
        int w=Draw::width(Font::Small,t.value)+20,right=X+W-16;
        if(here)Draw::text(Font::Small,right-w+10,y+22,t.value,Leaf);
        else{Draw::round(right-w,y+8,w,20,i<=Idle?4:10,fresh?Green:on?Ink:Empty);Draw::text(Font::Small,right-w+10,y+22,t.value,fresh?Black:on?Base:Ink);}
        int room=right-w-10-(X+16);
        Draw::text(Font::Body,X+16,y+16,t.name,Ink,room);Draw::text(Font::Small,X+16,y+30,t.note,fresh?Leaf:Grey,room);
    }
    Draw::layer(1);Draw::clip(Y,Y+36);
    Draw::rect(X+8,Y,W-16,36,Base);
    int x=X+14+Draw::text(Font::Head,X+14,Y+26,"Settings",Ink)+14;
    Draw::text(Font::Small,x,Y+25,"Another account: hold Square as spotiPSP starts",Faint,X+W-14-x);
    Draw::clip(Y,Y+H);
}
// The orders of a list, under the word that opened them. What can be done with a
// song, at the right from top to bottom, as in the console's own menu.
void Ui::choicesPage(){
    if(unfold<=0||folding.empty())return;
    float t=ease(unfold);int n=int(folding.size());
    if(folded!=Song){
        constexpr int Line=26,Wide=164;
        int right=X+W-12,top=folded==Timer?std::clamp(Y+head()-int(scroll+.5f)+setting*Pitch-n*Line/2+14,Y+38,Y+H-n*Line-14):nested()?std::clamp(Y+HeadHeight+34-int(scroll+.5f),Y+Fixed+4,Y+H-n*Line-14):Y+36,tall=n*Line+8;
        Draw::rect(X,Y,W,H,alpha(Theme::colors.veil,.5f*t));
        Draw::layer(t,int((t-1)*8));
        Draw::round(right-Wide-1,top-1,Wide+2,tall+2,6,alpha(Black,day?.16f:.35f));Draw::round(right-Wide,top,Wide,tall,6,day?Base:High);
        Draw::round(right-Wide+4,top+4+foldingAt*Line,Wide-8,Line,4,Held);
        for(int i=0;i<n;i++){
            auto &c=folding[i];int y=top+4+i*Line;uint32_t ink=c.on?Leaf:Ink;
            Draw::text(Font::Body,right-Wide+14,y+18,c.name,ink,Wide-60);
            if(c.on)Draw::icon(Draw::Check,right-16,y+13,ink);
            // Cross on the order in use turns it round.
            if(c.on&&c.arrow)Draw::icon(c.arrow<0?Draw::Up:Draw::Down,right-36,y+13,ink);
        }
        Draw::layer(1);return;
    }
    constexpr int Wide=214;int x=480-int(Wide*t);uint32_t back=day?Base:rgb(0x1a1a1a);
    Draw::rect(X,0,480-X,BarY,alpha(Theme::colors.veil,t));Draw::rect(x,0,Wide,BarY,back);Draw::rect(x,0,1,BarY,alpha(Ink,.18f));
    picture(chosen.imageUrl,chosen,x+14,14,Art::ThumbSize,0);
    Draw::text(Font::Strong,x+56,28,chosen.name,Ink,Wide-68);Draw::text(Font::Small,x+56,43,chosen.subtitle,Grey,Wide-68);
    Draw::rect(x+14,58,Wide-28,1,alpha(Ink,.12f));
    int line=std::min(34,(BarY-72)/n);
    Draw::round(x+8,66+foldingAt*line,Wide-16,line,4,Held);
    for(int i=0;i<n;i++){
        bool on=i==foldingAt;int y=66+i*line;
        Draw::icon(folding[i].icon,x+28,y+line/2,on?Ink:Grey);Draw::text(Font::Body,x+50,y+line/2+5,folding[i].name,on?Ink:Grey,Wide-60);
    }
}
// The curve of the equalizer, its five knobs at the height they have.
void Ui::tonesPage(){
    if(tune<=0)return;
    float t=ease(tune);constexpr int Wide=248,Middle=122,Tall=5;int x=480-int(Wide*t);uint32_t back=day?Base:rgb(0x1a1a1a);
    Draw::rect(X,0,480-X,BarY,alpha(Theme::colors.veil,t));Draw::rect(x,0,Wide,BarY,back);Draw::rect(x,0,1,BarY,alpha(Ink,.18f));
    auto &levels=browser.tones;
    Draw::text(Font::Head,x+16,29,"Equalizer",Ink);Draw::textRight(Font::Body,x+Wide-16,28,Equalizer::nameOf(levels),Leaf);
    auto column=[&](int i){return x+40+i*42;};auto height=[&](int i){return Middle-levels[i]*Tall;};
    static const char *const names[]={"60","230","910","3.6k","14k"};
    Draw::rect(x+24,Middle,Wide-48,1,alpha(Ink,.16f));
    for(int i=0;i<Equalizer::Bands;i++){
        int cx=column(i),cy=height(i);bool on=i==band;char db[8];snprintf(db,sizeof(db),"%+d",levels[i]);
        Draw::round(cx-2,Middle-12*Tall-4,4,24*Tall+8,2,alpha(Ink,on?.26f:.14f));
        if(cy!=Middle)Draw::rect(cx-2,std::min(cy,Middle),4,abs(cy-Middle),Green);
        if(on)Draw::circle(cx,cy,11,alpha(Ink,.22f));
        Draw::circle(cx,cy,on?7:5,Ink);
        Draw::textCenter(Font::Small,cx,50,levels[i]?db:"0",on?Ink:Faint);Draw::textCenter(Font::Small,cx,206,names[i],on?Ink:Grey);
    }
}
// Spotify's white message at the bottom of the panel.
void Ui::message(){
    if(notice.empty()||(alert&&noticeAge>9))return;
    float in=std::min(1.f,noticeAge/.2f),t=std::min(in,alert?(9-noticeAge)*4:1);int w=std::min(W-40,Draw::width(Font::Small,notice)+24),x=X+(W-w)/2;
    Draw::layer(t,int((1-ease(in))*12));
    Draw::round(x,Y+H-32,w,24,4,Ink);Draw::text(Font::Small,x+12,Y+H-16,notice,Base,w-24);
    Draw::layer(1);
}
void Ui::bar(){
    Draw::rect(0,BarY,480,272-BarY,Ground);
    auto &s=now.song;bool idle=now.nothing();
    if(idle)Draw::text(Font::Small,10,252,runtime.browsingOnly?"Playback is off.":"",Faint,150);
    else{
        const auto &c=art.shown();float f=art.fade();
        auto small=[&](const Art::Cover &c,float a){if(c.picture)Draw::image(c.texture,8,230,Art::Small,Art::Small,Art::SmallU,0,Art::Small,Art::Small,alpha(White,a));};
        if(!c.picture||f<1){Draw::round(8,230,36,36,4,High);if(!c.picture)Draw::icon(Draw::Note,26,248,Faint);}
        if(f<1)small(art.back(),1);
        small(c,f);
        Draw::text(Font::Body,52,246,s.name,Ink,108);
        if(!s.error.empty())Draw::text(Font::Small,52,261,s.error,Red,108);
        else Draw::text(Font::Small,52,261,s.artist,Grey,108);
    }
    constexpr int cy=240;uint32_t ink=idle?Off:Grey;
    if(now.elsewhere||idle){Draw::icon(Draw::Shuffle,Middle-60,cy,Off);Draw::icon(Draw::Repeat,Middle+60,cy,Off);}
    else{mode(Draw::Shuffle,Middle-60,cy,browser.shuffled,10,Grey,Leaf);mode(browser.repeat==Browser::RepeatTrack?Draw::RepeatOne:Draw::Repeat,Middle+60,cy,browser.repeat!=0,10,Grey,Leaf);}
    Draw::icon(Draw::Previous,Middle-31,cy,ink);Draw::icon(Draw::Next,Middle+31,cy,ink);
    if(pushed>0)Draw::circle(Middle,cy,14,alpha(Ink,.4f*pushed));
    Draw::circle(Middle,cy,12,idle?Off:Ink);
    if(!idle&&buffering())dots(Middle,cy,Ground);else Draw::icon(idle||s.paused?Draw::Play:Draw::Pause,Middle+(idle||s.paused?1:0),cy,Ground);
    int x=Middle-62,w=124,position=seekTo>=0?seekTo:s.positionMs;
    Draw::round(x,259,w,4,2,Off);
    if(!idle&&s.durationMs>0){
        int done=int(int64_t(w)*std::min(position,s.durationMs)/s.durationMs);
        if(done>3)Draw::round(x,259,done,4,2,Ink);
        Draw::time(Font::Small,x-6,265,position,Grey,true);Draw::time(Font::Small,x+w+6,265,s.durationMs,Grey,false);
    }
    // What the buttons do here. On another device, its name takes the second line.
    int left=354;
    if(tuning){left=hint(Draw::Square,left,245,"Next",Grey)+8;hint(Draw::Circle,left,245,"Close",Grey);}
    else if(carried>=0)hint(Draw::Cross,left,245,"Put it here",Grey);
    else if(menu||!choices.empty()){left=hint(Draw::Cross,left,245,"Choose",Grey)+8;hint(Draw::Circle,left,245,"Close",Grey);}
    else{
        bool empty=onHome()?tiles.empty():at!=Settings&&browser.rows.empty();
        // In Settings, the word of the chosen line; none where the music is here already.
        static const char *const words[]={"Change","Change","Open","Set","Change","","Choose","Reload","Check","Start"};
        const char *does=at==Settings?(setting==Here?(now.elsewhere?"Connect":""):words[setting]):at==Search&&empty&&!browser.busy?"Search":empty?"":song()||button?"Play":"Open";
        if(*does)left=hint(Draw::Cross,left,245,does,Grey)+8;
        hint(Draw::Circle,left,245,nested()?"Back":"Menu",Grey);
    }
    if(now.elsewhere){Draw::icon(Draw::Device,362,261,Leaf);Draw::text(Font::Small,376,265,now.device,Leaf,98);}
    else if(!idle){int x=wordKey("SELECT",354,265);Draw::text(Font::Small,x+6,265,"Player",Grey);}
}
void Ui::draw(){draw(runtime.playing());}
void Ui::draw(const Playing &state){
    now=state;slides=false;art.frame();
    if(runtime.status<3){signIn();return;}
    // A playlist without a picture of its own takes its first song's.
    auto &r=browser.about;
    art.open(!nested()?"":r.uri==LikedUri?Art::Liked:!r.largeUrl.empty()?r.largeUrl:!r.imageUrl.empty()||browser.rows.empty()?r.imageUrl:browser.rows[0].imageUrl);
    float t=player?ease(open):1-ease(1-open);
    if(t<1){
        Draw::rect(0,0,480,BarY,Ground);
        panel();message();sidebar();choicesPage();tonesPage();bar();
    }
    if(t>0){int dy=int(272*(1-t));Draw::layer(1,dy);track(dy);Draw::layer(1);}
}
