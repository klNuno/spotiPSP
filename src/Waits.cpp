#include <pspthreadman.h>
#include <atomic>
// What the SDK does not give each thread: a wait that sleeps, and an errno of
// its own. The linker puts these in place of its versions (CMakeLists.txt).
namespace {
struct Slot { std::atomic<int> thread{0}; int value=0; };
Slot slots[64];
bool gone(int thread){SceKernelThreadRunStatus s{};s.size=sizeof(s);return sceKernelReferThreadRunStatus(thread,&s)<0;}
}
extern "C" {
// Every wait of the SDK that a thread could be cancelled from, so condition
// variables and sem_wait, asked the kernel ten thousand times a second whether
// it was over: 5 % of the processor for each thread that waits, measured on a
// PSP-3000. Nothing here cancels a thread, so this one sleeps until it is.
// Same arguments and same answers: a semaphore, and milliseconds or nullptr.
int pte_osSemaphorePend(int semaphore,unsigned int *milliseconds);
int __wrap_pte_osSemaphoreCancellablePend(int semaphore,unsigned int *milliseconds){
    return pte_osSemaphorePend(semaphore,milliseconds);
}
// The SDK has one errno for the whole program. A thread that found nothing on
// its socket could read what a wait of the decoder had just left there, and
// took a connection in good health for a dead one.
int *__wrap___errno(){
    static int early;
    int me=sceKernelGetThreadId();if(me<=0)return &early;
    unsigned at=(unsigned(me)>>6^unsigned(me)>>12)%64;
    for(unsigned i=0;i<64;i++){
        auto &s=slots[(at+i)%64];int thread=s.thread;
        if(!thread&&s.thread.compare_exchange_strong(thread,me)){s.value=0;return &s.value;}
        if(thread==me)return &s.value;
    }
    // Every place was taken once: that of a thread that ended is free.
    for(unsigned i=0;i<64;i++){
        auto &s=slots[(at+i)%64];int thread=s.thread;
        if(gone(thread)&&s.thread.compare_exchange_strong(thread,me)){s.value=0;return &s.value;}
    }
    return &early;
}
}
