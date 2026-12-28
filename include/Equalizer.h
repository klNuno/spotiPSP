#pragma once
#include <array>
#include <cmath>
#include <cstdint>
// Five bands, up to 12 dB each way, on the samples about to be played. The
// output thread runs it outside of every lock: 3 to 5 % of 333 MHz with all
// five, by the model of tools/cycles, nothing with none.
class Equalizer {
public:
    static constexpr int Bands=5,Most=12;
    static constexpr int Centers[Bands]={60,230,910,3600,14000};
    using Levels=std::array<int8_t,Bands>;      // dB
    struct Preset { const char *name; Levels levels; };
    static constexpr Preset Presets[]={{"Off",{0,0,0,0,0}},{"Bass booster",{6,3,0,0,0}},{"Bass reducer",{-6,-3,0,0,0}},{"Treble booster",{0,0,0,3,6}},
        {"Vocal booster",{-2,-1,3,3,0}},{"Rock",{4,2,-1,2,4}},{"Pop",{-1,2,4,2,-1}},{"Loudness",{5,2,0,1,4}}};
    static const char *nameOf(const Levels &l){for(auto &p:Presets)if(p.levels==l)return p.name;return "Custom";}

    explicit Equalizer(const Levels &levels={}){
        for(int i=0;i<Bands;i++){
            if(!levels[i])continue;
            // Peaking filters of the Audio EQ Cookbook, 1.1 wide.
            float a=powf(10,levels[i]/40.f),w=2*float(M_PI)*Centers[i]/44100,alpha=sinf(w)/2.2f,d=1+alpha/a;
            filters_[used_++]={(1+alpha*a)/d,-2*cosf(w)/d,(1-alpha*a)/d,(1-alpha/a)/d,{}};
        }
        // Turned down by the most the bands add up to, so that nothing clips.
        float top=1;
        auto look=[&](float f){float gain=1;for(int i=0;i<used_;i++)gain*=filters_[i].at(2*float(M_PI)*f/44100);top=fmaxf(top,gain);};
        if(used_){for(float f=20;f<22000;f*=1.06f)look(f);for(int f:Centers)look(f);}
        volume_=1/top;
    }
    bool on() const {return used_>0;}
    float volume() const {return volume_;}
    // A song that starts after a silence owes nothing to the one before.
    void rest(){for(auto &f:filters_)f.memory[0]=f.memory[1]={};}
    void run(int16_t (*pcm)[2],int frames){
        if(!used_)return;
        float work[64][2];
        for(int from=0;from<frames;from+=64){
            int n=frames-from<64?frames-from:64;auto out=pcm+from;
            for(int i=0;i<n;i++){work[i][0]=out[i][0]*volume_;work[i][1]=out[i][1]*volume_;}
            // Both sides in one go: one fills the time the other waits for its sums.
            for(int k=0;k<used_;k++)filters_[k].run(work,n);
            for(int i=0;i<n;i++)for(int c=0;c<2;c++){float v=work[i][c];out[i][c]=int16_t(v>32767?32767:v<-32768?-32768:v);}
        }
    }
private:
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
        float at(float w) const {
            float c=cosf(w),s=sinf(w),c2=cosf(2*w),s2=sinf(2*w);
            float nr=b0+b1*c+b2*c2,ni=b1*s+b2*s2,dr=1+b1*c+a2*c2,di=b1*s+a2*s2;
            return sqrtf((nr*nr+ni*ni)/(dr*dr+di*di));
        }
    };
    std::array<Filter,Bands> filters_={};int used_=0;float volume_=1;
};
