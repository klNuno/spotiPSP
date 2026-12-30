#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <algorithm>
// Five bands, up to 12 dB each way, on the samples about to be played. The
// output thread runs it outside of every lock: 3 to 6 % of 333 MHz with all
// five, by the model of tools/cycles, nothing with none.
//
// What a band raises never costs the others anything. Spotify's level for the
// song leaves most of them room, so it is applied here and not after; where the
// sum is still too loud for the output, only what was raised is held back.
class Equalizer {
public:
    static constexpr int Bands=5,Most=12;
    static constexpr int Centers[Bands]={60,230,910,3600,14000};
    static constexpr int Ahead=64;              // frames it comes out late, to see a peak before it is played
    using Levels=std::array<int8_t,Bands>;      // dB
    struct Preset { const char *name; Levels levels; };
    static constexpr Preset Presets[]={{"Off",{0,0,0,0,0}},{"Bass booster",{6,3,0,0,0}},{"Bass reducer",{-6,-3,0,0,0}},{"Treble booster",{0,0,0,3,6}},
        {"Vocal booster",{-2,-1,3,3,0}},{"Rock",{4,2,-1,2,4}},{"Pop",{-1,2,4,2,-1}},{"Loudness",{5,2,0,1,4}}};
    static const char *nameOf(const Levels &l){for(auto &p:Presets)if(p.levels==l)return p.name;return "Custom";}

    explicit Equalizer(const Levels &levels={}){
        // What is turned down comes first: it makes room for the rest.
        for(int up=0;up<2;up++)for(int i=0;i<Bands;i++){
            if(!levels[i]||(levels[i]>0)!=bool(up))continue;
            // Peaking filters of the Audio EQ Cookbook, 1.1 wide.
            float a=powf(10,levels[i]/40.f),w=2*float(M_PI)*Centers[i]/44100,alpha=sinf(w)/2.2f,d=1+alpha/a;
            filters_[used_++]={(1+alpha*a)/d,-2*cosf(w)/d,(1-alpha*a)/d,(1-alpha/a)/d,{}};
            if(!up)cuts_=used_;
        }
    }
    bool on() const {return used_>0;}
    // A song that starts after a silence owes nothing to the one before.
    void rest(){for(auto &f:filters_)f.memory[0]=f.memory[1]={};held_={};room_=share_=1;}
    // `frames`: a multiple of Ahead. `volume`: 1 at most.
    void run(int16_t (*pcm)[2],int frames,float volume=1){
        for(int from=0;from<frames;from+=Ahead){
            auto out=pcm+from;
            if(!used_){if(volume!=1)for(int i=0;i<Ahead;i++)for(int c=0;c<2;c++)out[i][c]=int16_t(out[i][c]*volume);continue;}
            Slice next;
            for(int i=0;i<Ahead;i++){next.raised[i][0]=out[i][0]*volume;next.raised[i][1]=out[i][1]*volume;}
            // Both sides in one go: one fills the time the other waits for its sums.
            for(int k=0;k<cuts_;k++)filters_[k].run(next.raised,Ahead);
            memcpy(next.plain,next.raised,sizeof(next.plain));
            for(int k=cuts_;k<used_;k++)filters_[k].run(next.raised,Ahead);
            float room=roomIn(next),before=share_;
            // Down in time for the peak that comes, up again in half a second.
            share_=std::min({room_,room,before+(1-before)*.004f});room_=room;
            if(before<1||share_<1)hold(before,(share_-before)/Ahead);
            for(int i=0;i<Ahead;i++)for(int c=0;c<2;c++){float v=held_.raised[i][c];out[i][c]=int16_t(v>32767?32767:v<-32768?-32768:v);}
            held_=next;
        }
    }
private:
    struct Slice { float plain[Ahead][2],raised[Ahead][2]; };
    struct Filter {
        float b0,b1,b2,a2;struct { float s,t; } memory[2];      // a1 is b1 in this family
        __attribute__((noinline)) void run(float (*work)[2],int n){
            float c0=b0,c1=b1,c2=b2,d2=a2,s=memory[0].s,t=memory[0].t,u=memory[1].s,v=memory[1].t;
            for(auto end=work+n;work!=end;work++){
                float x=(*work)[0],p=(*work)[1],y=c0*x+s,q=c0*p+u,dy=x-y,dq=p-q;
                (*work)[0]=y;(*work)[1]=q;
                s=c1*dy+t;u=c1*dq+v;t=c2*x-d2*y;v=c2*p-d2*q;
            }
            // Too small to hear, and too small for the processor soon after.
            // fabsf() would keep the four of them in integer registers.
            if(s*s+t*t<1e-12f)s=t=0;
            if(u*u+v*v<1e-12f)u=v=0;
            memory[0]={s,t};memory[1]={u,v};
        }
    };
    // How much of what was raised fits in this slice: 1 for all of it.
    static float roomIn(const Slice &s){
        float share=1;
        for(int i=0;i<Ahead;i++)for(int c=0;c<2;c++){
            float v=s.raised[i][c];if(v<=Full&&v>=-Full)continue;
            float a=s.plain[i][c],most=v>0?Full:-Full;
            share=std::min(share,v>0?(a<most?(most-a)/(v-a):0):(a>most?(most-a)/(v-a):0));
        }
        return share;
    }
    __attribute__((noinline)) void hold(float share,float step){
        for(int i=0;i<Ahead;i++,share+=step)for(int c=0;c<2;c++){float a=held_.plain[i][c];held_.raised[i][c]=a+share*(held_.raised[i][c]-a);}
    }
    static constexpr float Full=32700;
    std::array<Filter,Bands> filters_={};int cuts_=0,used_=0;
    Slice held_={};float room_=1,share_=1;      // of the slice held back, and what the last one ended on
};
