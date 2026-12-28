#include "Platform.h"
#include "Runtime.h"
#include "Browser.h"
#include "Art.h"
#include "Draw.h"
#include "Devkit.h"
#include "HardwareTest.h"
#include "SystemFont.h"
#include "Theme.h"
#include "Ui.h"
#include "Utils.h"
#include "Config.h"
#include <SpircController.h>
#include <pspctrl.h>
#include <pspdisplay.h>
#include <psppower.h>
#include <psprtc.h>
#include <psphprm.h>
#include <psputility.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <string>
// Replacing libstdc++'s verbose terminate handler avoids linking the C++ demangler.
namespace __gnu_cxx { void __verbose_terminate_handler() { std::abort(); } }
PSP_MODULE_INFO("spotiPSP",0,1,0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);
// All the memory but 8 MB, which the stacks, the Wi-Fi and the keyboard share. A
// PSP-1000 has 24 MB in all: a heap of 32 there was none at all.
PSP_HEAP_SIZE_KB(-1);
PSP_HEAP_THRESHOLD_SIZE_KB(8*1024);
PSP_MAIN_THREAD_STACK_SIZE_KB(256);
static Runtime runtime;
static Browser browser(runtime);
static Art art(runtime);
static Ui ui(runtime,browser,art);
static std::atomic<bool> asleep{false};
static int exitCallback(int,int,void*){logLine("exit requested");logFlush();sceKernelExitGame();return 0;}
static int powerCallback(int,int event,void*){if(event&(PSP_POWER_CB_POWER_SWITCH|PSP_POWER_CB_SUSPENDING))asleep=true;return 0;}
static void *systemThread(void*){
    sceKernelRegisterExitCallback(sceKernelCreateCallback("Exit",exitCallback,nullptr));
    scePowerRegisterCallback(-1,sceKernelCreateCallback("Power",powerCallback,nullptr));
    sceKernelSleepThreadCB();return nullptr;
}
// As the console's own player: put to sleep, or its headphones pulled out, it
// waits for someone to press Play. It must not wake up singing in a pocket.
static void pauseAlone(){
    static uint64_t looked=0;static int plugged=0,out=0;
    bool stop=asleep.exchange(false);uint64_t now=nowMicros();
    if(now-looked>100000){
        looked=now;
        if(sceHprmIsHeadphoneExist()>0){plugged=1;out=0;}
        else if(plugged&&++out==3){plugged=0;stop=true;}        // the plug bounces
    }
    if(stop&&runtime.audio&&!runtime.model.isPaused())runtime.command([](SpircController &p){p.setPause(true);});
}

static std::string keyboard(){
    unsigned short desc[]={'S','e','a','r','c','h',0},input[128]={0},output[128]={0};
    SceUtilityOskData data{};data.language=PSP_UTILITY_OSK_LANGUAGE_DEFAULT;data.lines=1;data.unk_24=1;
    data.inputtype=PSP_UTILITY_OSK_INPUTTYPE_ALL;data.desc=desc;data.intext=input;data.outtextlength=128;data.outtextlimit=120;data.outtext=output;
    SceUtilityOskParams params{};params.base.size=sizeof(params);params.base.language=PSP_SYSTEMPARAM_LANGUAGE_ENGLISH;
    params.base.buttonSwap=1;params.base.graphicsThread=17;params.base.accessThread=19;params.base.fontThread=18;params.base.soundThread=16;
    params.datacount=1;params.data=&data;
    if(sceUtilityOskInitStart(&params)<0)return "";
    for(;;){
        Draw::begin();ui.draw();Draw::rect(0,0,480,272,0xd8000000);Draw::under();
        int s=sceUtilityOskGetStatus();
        if(s==PSP_UTILITY_DIALOG_VISIBLE)sceUtilityOskUpdate(1);
        else if(s==PSP_UTILITY_DIALOG_QUIT)sceUtilityOskShutdownStart();
        else if(s==PSP_UTILITY_DIALOG_NONE)break;
        Draw::swap();
    }
    std::string result;if(data.result==PSP_UTILITY_OSK_RESULT_CANCELLED)return result;
    for(auto c:output){
        if(!c)break;
        if(c<128)result+=char(c);
        else if(c<2048){result+=char(0xc0|(c>>6));result+=char(0x80|(c&63));}
        else{result+=char(0xe0|(c>>12));result+=char(0x80|((c>>6)&63));result+=char(0x80|(c&63));}
    }
    return result;
}

// Presses since the last call, even released since: a frame that takes long,
// while a list is read, used to lose them.
static unsigned takePresses(){SceCtrlLatch latch{};sceCtrlReadLatch(&latch);return latch.uiMake&0xffff;}
static Ui::Pad readPad(){
    SceCtrlData raw{};sceCtrlPeekBufferPositive(&raw,1);
    // The top bits report switches (WLAN, disc, memory stick), not buttons.
    Ui::Pad pad;pad.held=(raw.Buttons&0xffff);pad.pressed=takePresses();pad.stick=int(raw.Ly)-128;
#ifdef SPOTIPSP_DEVKIT
    pad.pressed|=Devkit::takeButtons();
#endif
    return pad;
}
static void hardwareTest(){HardwareTest::run();takePresses();}

int main(){
    // A console starts its threads with traps on a float divided by zero or out
    // of bounds, which end the program. No drawing is worth that.
    unsigned fpu;asm volatile("cfc1 %0,$31":"=r"(fpu));asm volatile("ctc1 %0,$31"::"r"(fpu&~0xf80u));
    start_pthread(systemThread,nullptr,32*1024);
    remove("spotipsp.previous.log");rename("spotipsp.log","spotipsp.previous.log");
    scePowerSetClockFrequency(333,333,166);
    sceCtrlSetSamplingCycle(0);sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    u64 clock=0;sceRtcGetCurrentTick(&clock);srand(unsigned(clock));   // for shuffle
    // A PSP-1000 has 24 MB: less sound ahead, fewer titles.
    void *large=malloc(20<<20);free(large);playerMemory(!large);if(!large)browser.titles.limit=1024*1024;
    browser.loadSettings();Theme::setDay(browser.light);
    Draw::init();art.init();
    ui.keyboard=[]{auto words=keyboard();takePresses();return words;};ui.hardwareTest=hardwareTest;
    // Started with R held: no account, no Wi-Fi.
    SceCtrlData first{};sceCtrlPeekBufferPositive(&first,1);
    if(first.Buttons&PSP_CTRL_RTRIGGER)hardwareTest();
    takePresses();
    bool opened=false;
#ifdef SPOTIPSP_DEVKIT
    Devkit::fetch();opened=Devkit::demo(runtime,browser,ui);
#endif
    if(!opened)runtime.start();
    unsigned seen=0;int lastStatus=-999;uint64_t start=nowMicros(),before=start,built=0,reported=0;
    for(;;){
        uint64_t now=nowMicros();float dt=std::min(.05f,float(now-before)/1e6f);before=now;
        bool changed=runtime.net.drainResults();
        int status=runtime.status;
        if(status!=lastStatus){lastStatus=status;changed=true;}
        if(status==3&&!opened){opened=true;ui.show(Ui::Home);changed=true;}
        // A newer release is looked for once, long after the start.
        if(status==3&&now-start>60000000&&art.idle()&&!browser.busy)ui.update.askQuietly();
        browser.loadTitles(art.idle());browser.loadLikes(art.idle());
        changed|=runtime.followSound();
        if(runtime.queueEnded.exchange(false)){browser.continueQueue();changed=true;}
        changed|=ui.step(readPad(),dt);
        changed|=art.step(dt)|SystemFont::waiting();
        // Without an event the screen is looked at again four times a second:
        // enough for the clock, and the frame is sent only if it differs.
        if(changed||now-built>250000){
            built=now;
            auto playing=runtime.playing();
            if(playing.version!=seen){
                seen=playing.version;
                if(playing.elsewhere&&!playing.song.paused&&!runtime.model.isPaused())runtime.command([](SpircController &p){p.yieldPlayback();});
            }
            art.show(playing.nothing()?"":playing.song.imageUrl);
            Draw::begin();ui.draw(playing);Draw::end();
        }else sceDisplayWaitVblankStart();
        if(runtime.audio&&now-reported>10000000){
            // decode_pct: Tremor CPU time per second of PCM produced; near 100 cannot keep up.
            auto decode=takeDecodeStats();unsigned decodePct=decode.bytes?unsigned(uint64_t(decode.micros)*1764/100/decode.bytes):0;
            reported=now;logLine("audio stats buffered=%u blocks=%u gaps=%u rebufferings=%u paused=%d decode_pct=%u decoded_kb=%u bitrate=%d %s threads%s",unsigned(runtime.audio->buffered()),runtime.audio->blocks.load(),runtime.audio->underruns.load(),runtime.audio->rebufferings.load(),runtime.model.isPaused(),decodePct,unsigned(decode.bytes/1024),runtime.bitrate.load(),wifiReport().c_str(),threadReport().c_str());
        }
        logWifi();pauseAlone();
#ifdef SPOTIPSP_DEVKIT
        Devkit::step(runtime,browser,ui,art);
#endif
        // Music keeps the PSP awake; the screen may still go dark by itself.
        scePowerTick(PSP_POWER_TICK_SUSPEND);
    }
}
