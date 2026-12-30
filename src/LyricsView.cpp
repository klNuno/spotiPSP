#include "LyricsView.h"
#include "Draw.h"
#include "Runtime.h"
#include "SystemFont.h"
#include "Theme.h"
#include "Utils.h"
#include <algorithm>
#include <cmath>
using Draw::Font;
using namespace Theme;

void LyricsView::fetch(){
    busy=true;tries++;
    runtime.net.post([this,uri=uri]{
        auto res=runtime.api.get_lyrics(uri.substr(uri.rfind(':')+1));
        auto fresh=std::make_shared<Lyrics>(Lyrics::parse(res.body));
        logLine("lyrics HTTP=%ld bytes=%u lines=%u timed=%d",res.status,unsigned(res.body.size()),unsigned(fresh->lines.size()),fresh->timed);
        runtime.net.deliver([this,uri,fresh,status=res.status,rest=std::min(retryAfter(),600)*1000000ULL]{
            busy=false;if(uri!=this->uri)return;
            // 404, or an empty answer: Spotify has none for this song.
            if(!fresh->lines.empty()){words=fresh;at=Ready;}
            else if(status==404||(status>=200&&status<300))at=None;
            else{at=Failed;askAt=nowMicros()+std::max<uint64_t>(rest,tries<4?5000000ULL<<tries:600000000ULL);}
        });
    },false,[this,uri=uri]{busy=false;if(uri==this->uri){at=Failed;askAt=nowMicros()+60000000;}});
}
void LyricsView::lay(int w){
    width=w;rows.clear();middles.clear();int y=0,n=0;
    for(auto &l:words->lines){
        std::string text[Rows];int count=l.text.empty()?1:Draw::wrap(Font::Head,l.text,w,text,Rows);
        middles.push_back(y+count*Pitch/2);
        for(int i=0;i<count;i++,y+=Pitch)rows.push_back({std::move(text[i]),y,n});
        y+=Gap;n++;
    }
    tall=y;
    if(SystemFont::waiting())width=0;               // letters still to load have no width yet
}
bool LyricsView::step(float dt,const PlayerModel::Snapshot &song,bool wanted,bool shown){
    if(song.uri!=uri){
        uri=song.uri;words=std::make_shared<Lyrics>();at=uri.empty()?None:Waiting;tries=0;askAt=nowMicros()+600000;   // not for each song skipped
        rows.clear();middles.clear();width=0;active=before=picked=-1;scroll=target=0;lit=1;placed=false;
    }
    if(!wanted)return false;
    bool calm=!runtime.audio||runtime.model.isPaused()||runtime.audio->buffered()>=128*1024;
    if((at==Waiting||at==Failed)&&!busy&&calm&&nowMicros()>=askAt&&runtime.trouble==Runtime::None)fetch();
    bool moving=false;
    // A little early: the eye reads before the ear.
    int now=words->active(song.positionMs+150);
    if(now!=active){before=active;active=now;lit=0;moving=true;}
    if(lit<1){lit=std::min(1.f,lit+dt/.25f);moving=true;}
    if(at==Waiting&&shown){angle+=dt*5;moving=true;}
    if(at!=Ready||!view||middles.empty())return moving;
    if(picked>=0&&nowMicros()>rest){picked=-1;moving=true;}
    // The line sung is always at the same height, the first and the last too: at
    // the ends of the page they would fade. The first one waits there for its turn.
    if(words->timed)target=middles[std::max(0,picked>=0?picked:active)]-view*2/5;
    else target=placed?std::clamp(target,float(-Top),float(std::max(-Top,tall-view+Top))):-Top;
    if(!placed){placed=true;scroll=target;}
    if(scroll!=target){
        // Slower for one line than for a jump, and never behind the singer.
        float far=fabsf(target-scroll);
        if(!shown||far>2*view)scroll=target;
        else{scroll+=(target-scroll)*std::min(1.f,dt*(picked>=0?16:7));if(fabsf(target-scroll)<.4f)scroll=target;}
        moving=true;
    }
    return moving;
}
void LyricsView::move(int lines){
    if(at!=Ready)return;
    if(!words->timed){target+=lines*(Pitch+Gap)*2;return;}
    picked=std::clamp((picked>=0?picked:std::max(0,active))+lines,0,int(words->lines.size())-1);rest=nowMicros()+4000000;
}
int LyricsView::chosen() const {return picked>=0&&picked<int(words->lines.size())?words->lines[picked].startMs:-1;}
void LyricsView::draw(int x,int y,int w,int h,float a){
    view=h;
    if(at!=Ready){
        if(at==Waiting){for(int i=0;i<3;i++)Draw::circle(x+4+i*9,y+h/2-4,3,Theme::alpha(White,a*(.35f+.65f*std::max(0.f,sinf(angle-i*.9f)))));return;}
        Draw::text(Font::Title,x-1,y+h/2-14,at==None?"No lyrics for this song":"The lyrics did not come",Theme::alpha(White,a),w);
        Draw::text(Font::Body,x,y+h/2+10,at==None?"Some songs come without them.":"No answer. Trying again.",Theme::alpha(Soft,a),w);return;
    }
    if(width!=w)lay(w);
    Draw::clip(y,y+h);
    int top=y-int(scroll+.5f);
    constexpr float Rest=.42f,Edge=24;
    for(auto &r:rows){
        int line=top+r.y;if(line+Pitch<=y)continue;
        if(line>=y+h)break;
        float on=!words->timed?.9f:r.line==active?Rest+(1-Rest)*lit:r.line==before?1-(1-Rest)*lit:Rest;
        if(picked>=0)on=r.line==picked?1:Rest*.8f;
        // Lines come and go at both ends of the page, never cut in two.
        float in=std::min(line-y,y+h-Pitch-line)/Edge+.2f;
        uint32_t color=Theme::alpha(White,a*on*std::clamp(in,0.f,1.f));
        if(r.line==picked&&chosen()>=0)Draw::round(x-10,line-1,3,Pitch,2,Theme::alpha(White,a));
        if(r.text.empty())Draw::icon(Draw::Note,x+8,line+12,color);
        else Draw::text(Font::Head,x,line+17,r.text,color,w);
    }
    if(!words->provider.empty()&&top+tall<y+h)Draw::text(Font::Small,x,top+tall+12,"Lyrics provided by "+words->provider,Theme::alpha(Soft,a*.8f),w);
    Draw::clip(0,272);
}
