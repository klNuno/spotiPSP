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
// A song: a bass and a voice, or a drum every half second with noise over it. One second, after two to settle.
struct Song { float bass,voice,noise; };
static float part(const std::vector<int16_t> &pcm,float hz){
    double c=0,s=0;size_t n=pcm.size()/2;for(size_t i=0;i<n;i++){double w=2*M_PI*hz*i/44100;c+=pcm[2*i]*cos(w);s+=pcm[2*i]*sin(w);}
    return float(2*sqrt(c*c+s*s)/n);
}
static std::vector<int16_t> play(Equalizer &e,Song song,float volume){
    std::vector<int16_t> all;int16_t pcm[1024][2];unsigned seed=1;long n=0;
    for(int block=0;block<130;block++){
        for(auto &f:pcm){
            float t=n++/44100.f,hit=fmodf(t,.5f),v=song.bass*sinf(2*float(M_PI)*60*t)+song.voice*sinf(2*float(M_PI)*1000*t);
            if(song.noise)v+=song.noise*((seed=seed*1103515245+12345)>>16)/32768.f-song.noise+.8f*expf(-9*hit)*sinf(2*float(M_PI)*60*hit);
            f[0]=f[1]=int16_t(32767*fmaxf(-1,fminf(1,v)));
        }
        e.run(pcm,1024,volume);if(block>=87)all.insert(all.end(),&pcm[0][0],&pcm[0][0]+2048);
    }
    all.resize(2*44100);return all;
}
int main(){
    {
        Equalizer none;check(!none.on(),"off by default");
        int16_t pcm[1024][2],before[1024][2];for(int i=0;i<1024;i++)pcm[i][0]=int16_t(i*63),pcm[i][1]=int16_t(-i*31);
        memcpy(before,pcm,sizeof(pcm));none.run(pcm,1024);check(!memcmp(before,pcm,sizeof(pcm)),"off, not one sample changes");
    }
    for(int band=0;band<Equalizer::Bands;band++)for(int db:{-12,-6,6,12}){
        Equalizer::Levels l{};l[band]=int8_t(db);Equalizer e(l);
        check(fabsf(gain(e,Equalizer::Centers[band],3000)-db)<.3f,"a band moves its own frequency by what it says");
        Equalizer again(l);check(fabsf(gain(again,Equalizer::Centers[band]<900?9000:50,3000))<1.5f,"far from it nothing moves");
    }
    // He heard it on his console: more bass took the volume of all the rest.
    for(float volume:{1.f,.7f,.4f})for(int db:{6,12}){
        Equalizer flat,bass({int8_t(db),0,0,0,0});auto a=play(flat,{.75f,.2f,0},volume),b=play(bass,{.75f,.2f,0},volume);
        float voice=20*log10f(part(b,1000)/part(a,1000)),low=20*log10f(part(b,60)/part(a,60));
        check(fabsf(voice)<.1f,"more bass leaves the voice where it was, room or no room");
        check(low>.3f&&low<db+.1f,"and the bass goes up as far as it fits");
        if(volume==.4f&&db==6)check(low>5.9f,"all the way at the level Spotify gives a loud song");
    }
    {
        Equalizer flat,bass({6,3,0,0,0});auto a=play(flat,{0,.1f,.15f},.42f),b=play(bass,{0,.1f,.15f},.42f);
        check(part(b,60)/part(a,60)>1.9f&&fabsf(20*log10f(part(b,1000)/part(a,1000)))<.15f,"drums at that level get their six decibels too");
    }
    // The loudest sound there is, in every preset: a clipped sample would show as a flat top.
    for(auto &p:Equalizer::Presets)for(float hz:{60.f,230.f,910.f,3600.f,14000.f}){
        Equalizer e(p.levels);int16_t pcm[1024][2];int flat=0;long n=0;
        for(int block=0;block<20;block++){
            for(auto &f:pcm)f[0]=f[1]=int16_t(32000*sinf(2*float(M_PI)*hz*n++/44100));
            e.run(pcm,1024);if(e.on())for(auto &f:pcm)flat+=f[0]==32767||f[0]==-32768;
        }
        check(!flat,p.name);
    }
    check(!strcmp(Equalizer::nameOf({4,2,-1,2,4}),"Rock")&&!strcmp(Equalizer::nameOf({4,2,-1,2,5}),"Custom"),"a preset knows its name");
    {
        // A square wave at full scale through every band at 12: there is no room at all.
        Equalizer e({12,12,12,12,12});int16_t pcm[1024][2];auto wave=[](int i){return i<0?0:i%400<200?32767:-32768;};
        for(int block=0;block<40;block++){
            for(int i=0;i<1024;i++)pcm[i][0]=pcm[i][1]=wave(block*1024+i);
            e.run(pcm,1024);
            for(int i=0;i<1024;i++)check(abs(pcm[i][0]-wave(block*1024+i-Equalizer::Ahead))<=1,"the song comes out as it was, it never wraps round");
        }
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
        Sleep s;uint64_t t=5;s.set(Sleep::EndOfList,t);check(s.step(t+=300*Minute,true,false,false)==Sleep::Nothing&&s.step(t,true,false,true)==Sleep::Stop,"the end of the list, however long");
        // Put to sleep by hand with a timer running: it must not stop the music of the next day.
        s.set(30,t);s.woke(t+=600*Minute);check(!s.timer()&&s.step(t,true,false,false)==Sleep::Nothing,"a timer that ran out during a sleep is forgotten");
        s.set(Sleep::EndOfList,t);s.woke(t+=600*Minute);check(!s.timer(),"so is the end of a list of the day before");
        s.set(30,t);s.woke(t+=Minute);check(s.left(t)==29,"one that still runs goes on");s.set(Sleep::EndOfList,t);
        check(s.step(t+=9*Minute,false,false,false)==Sleep::Nothing&&s.step(t+=Minute,false,false,false)==Sleep::Suspend,"a list that breaks off with the timer on: it sleeps, even when set to never");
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
    puts("PASS comfort: five bands to the decibel, the rest left alone, nothing clipped, sleep timer, sleep when idle");
}
