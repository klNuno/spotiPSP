// The equalizer on known tones, the clock of the two sleeps, the other ways
// to press a button.
#include "Equalizer.h"
#include "Keys.h"
#include "Sleep.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
static void check(bool ok,const char *what){if(!ok){printf("FAIL %s\n",what);exit(1);}}
// How much louder a tone comes out, in dB, once the filters have settled.
static float gain(Equalizer &e,float hz,float level=8000){
    static int16_t pcm[1024][2];double in=0,out=0;long n=0;
    for(int block=0;block<24;block++){
        for(auto &f:pcm){f[0]=f[1]=int16_t(level*sinf(2*float(M_PI)*hz*n++/44100));if(block>=12)in+=double(f[0])*f[0];}
        e.run(pcm,1024);if(block>=12)for(auto &f:pcm){out+=double(f[0])*f[0];check(f[0]==f[1],"both sides get the same");}
    }
    return 10*log10(out/in);
}
int main(){
    {
        Equalizer none;check(!none.on(),"off by default");
        int16_t pcm[1024][2],before[1024][2];for(int i=0;i<1024;i++)pcm[i][0]=int16_t(i*63),pcm[i][1]=int16_t(-i*31);
        memcpy(before,pcm,sizeof(pcm));none.run(pcm,1024);check(!memcmp(before,pcm,sizeof(pcm)),"off, not one sample changes");
    }
    for(int band=0;band<Equalizer::Bands;band++)for(int db:{-12,-6,6,12}){
        Equalizer::Levels l{};l[band]=int8_t(db);Equalizer e(l);float down=20*log10f(e.volume());
        float got=gain(e,Equalizer::Centers[band],3000);
        check(fabsf(got-down-db)<.3f,"a band moves its own frequency by what it says");
        check(fabsf(down+(db>0?db:0))<.2f,"and the whole is turned down by as much, no more");
        Equalizer again(l);check(fabsf(gain(again,Equalizer::Centers[band]<900?9000:50,3000)-down)<1.5f,"far from it nothing moves");
    }
    // The loudest sound there is, in every preset: a clipped sample would show as a flat top.
    for(auto &p:Equalizer::Presets)for(float hz:{60.f,230.f,910.f,3600.f,14000.f}){
        Equalizer e(p.levels);int16_t pcm[1024][2];int flat=0;long n=0;
        for(int block=0;block<20;block++){
            for(auto &f:pcm)f[0]=f[1]=int16_t(32000*sinf(2*float(M_PI)*hz*n++/44100));
            e.run(pcm,1024);if(block>4&&e.on())for(auto &f:pcm)flat+=f[0]==32767||f[0]==-32768;
        }
        check(!flat,p.name);
    }
    check(!strcmp(Equalizer::nameOf({4,2,-1,2,4}),"Rock")&&!strcmp(Equalizer::nameOf({4,2,-1,2,5}),"Custom"),"a preset knows its name");
    {
        // A square wave at full scale through every band at 12: no wrap to the other side.
        Equalizer e({12,12,12,12,12});int16_t pcm[1024][2];
        int full=0,before=0;
        for(int block=0;block<40;block++){
            for(int i=0;i<1024;i++)pcm[i][0]=pcm[i][1]=(block*1024+i)%400<200?32767:-32768;
            e.run(pcm,1024);
            for(int i=0;i<1024;i++){
                full+=abs(pcm[i][0])>=32767;
                if((block*1024+i)%200>2)check(abs(pcm[i][0]-before)<33000,"too loud stays at the top, it never wraps round");
                before=pcm[i][0];
            }
        }
        check(full>0,"this one is too loud somewhere");
        e.rest();for(auto &f:pcm)f[0]=f[1]=0;e.run(pcm,1024);for(auto &f:pcm)check(!f[0],"after a rest, silence is silence");
    }

    constexpr uint64_t Minute=60000000;
    {
        Sleep s;uint64_t t=5;s.idleMinutes=10;
        for(int i=0;i<180;i++)check(s.step(t+=Minute,true,false,false)==Sleep::Nothing,"music keeps it awake for hours");
        for(int i=0;i<9;i++)check(s.step(t+=Minute,false,false,false)==Sleep::Nothing,"ten minutes without sound");
        check(s.step(t+=Minute,false,false,false)==Sleep::Suspend,"then it sleeps");
        // Six hours later someone wakes it.
        s.woke(t+=360*Minute);check(s.step(t,false,false,false)==Sleep::Nothing&&s.step(t+=9*Minute,false,false,false)==Sleep::Nothing,"awake, it does not go straight back to sleep");
        s.step(t,false,true,false);check(s.step(t+=9*Minute,false,false,false)==Sleep::Nothing&&s.step(t+=Minute,false,false,false)==Sleep::Suspend,"a button starts the wait again");
        s.idleMinutes=0;for(int i=0;i<100;i++)check(s.step(t+=Minute,false,false,false)==Sleep::Nothing,"never means never");
    }
    {
        Sleep s;uint64_t t=5;s.idleMinutes=0;s.set(30,t);check(s.left(t)==30&&s.left(t+1)==30&&s.left(t+Minute)==29,"minutes left");
        for(int i=0;i<29;i++)check(s.step(t+=Minute,true,i<20,false)==Sleep::Nothing,"the timer waits");
        check(s.step(t+=Minute,true,false,false)==Sleep::Stop&&s.timer()==0&&!s.left(t),"and stops the music once");
        check(s.step(t+=Minute/2,false,false,false)==Sleep::Nothing&&s.step(t+=Minute/2,false,false,false)==Sleep::Suspend,"a minute later the console sleeps, whatever the other setting says");
        check(s.step(t+=5*Minute,false,false,false)==Sleep::Nothing,"once");
        s.set(15,t);s.step(t+=15*Minute,true,false,false);s.step(t+=1000,false,true,false);check(s.step(t+=5*Minute,false,false,false)==Sleep::Nothing,"someone was awake after all");
    }
    {
        Sleep s;uint64_t t=5;s.set(Sleep::EndOfSong,t);check(s.step(t+=300*Minute,true,false,false)==Sleep::Nothing&&s.step(t,true,false,true)==Sleep::Stop,"the end of the song, however long");
        // Put to sleep by hand with a timer running: it must not stop the music of the next day.
        s.set(30,t);s.woke(t+=600*Minute);check(!s.timer()&&s.step(t,true,false,false)==Sleep::Nothing,"a timer that ran out during a sleep is forgotten");
    }
    {
        using namespace Keys;
        check(confirm(Cross|0x10,false)==(Cross|0x10u)&&confirm(Circle,false)==Circle,"Cross confirms: nothing changes");
        check(confirm(Cross,true)==Circle&&confirm(Circle|0x40,true)==(Cross|0x40u)&&confirm(Cross|Circle,true)==(Cross|Circle),"Circle confirms: the two change places");
        unsigned before=0;
        check(remote(0x1,before)==Start&&remote(0x1,before)==0&&remote(0,before)==0&&remote(0x1,before)==Start,"a press of the remote counts once");
        before=0;check(remote(0x4,before)==R&&remote(0x4|0x8,before)==L,"next and previous are the shoulder buttons");
        before=0;check(remote(0x80|0x1,before)==0&&remote(0x1,before)==Start&&remote(0x10|0x20,before)==0,"locked, or the volume: nothing");
    }
    puts("PASS comfort: five bands to the decibel, nothing clipped, sleep timer, sleep when idle");
}
