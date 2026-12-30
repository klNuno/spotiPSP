// The cost of the equalizer with its five bands, for one second of sound: with
// room for all it raises, then so loud that it holds back the whole time.
#include "Equalizer.h"
extern "C" { void sim_start(void); void sim_stop(const char *, int); void _exit(int); void *malloc(size_t); void free(void *); }
static void second(const char *name,int shift){
    static int16_t pcm[1024][2] __attribute__((aligned(64)));unsigned seed=1;
    Equalizer bands(Equalizer::Levels{5,2,-1,1,4});
    for(int block=0;block<43;block++){
        for(auto &f:pcm)for(auto &v:f)v=int16_t((seed=seed*1103515245+12345)>>shift);
        if(block<2)continue;                    // the caches are warm
        sim_start();bands.run(pcm,1024,.8f);if(block==42)sim_stop(name,1024*1000/44100);
    }
}
int main(){second("equalizer",18);second("equalizer, too loud",16);return 0;}
