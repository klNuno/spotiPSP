#include "Platform.h"
#include "Runtime.h"
#include "Browser.h"
#include "Art.h"
#include "Draw.h"
#include "Devkit.h"
#include "HardwareTest.h"
#include "Keys.h"
#include "SystemFont.h"
#include "Theme.h"
#include "Ui.h"
#include "Utils.h"
#include "Config.h"
#include <Floats.h>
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
static int powerCallback(int,int event,void*){if(event&(PSP_POWER_CB_POWER_SWITCH|PSP_POWER_CB_SUSPENDING|PSP_POWER_CB_RESUME_COMPLETE))asleep=true;return 0;}
static void *systemThread(void*){
    sceKernelRegisterExitCallback(sceKernelCreateCallback("Exit",exitCallback,nullptr));
    scePowerRegisterCallback(-1,sceKernelCreateCallback("Power",powerCallback,nullptr));
    sceKernelSleepThreadCB();return nullptr;
}
static void stop(){runtime.command([](SpircController &p){p.setPause(true);});}
// As the console's own player: put to sleep, or its headphones pulled out, it
// waits for someone to press Play. It must not wake up singing in a pocket.
static void pauseAlone(){
    static uint64_t looked=0;static int plugged=0,out=0;
    bool stop=asleep.exchange(false);uint64_t now=nowMicros();if(stop)ui.sleep.woke(now);
    if(now-looked>100000){
        looked=now;
        if(sceHprmIsHeadphoneExist()>0){plugged=1;out=0;}
        else if(plugged&&++out==3){plugged=0;stop=true;}        // the plug bounces
    }
    if(stop&&runtime.audio&&!runtime.model.isPaused())::stop();
}

// The two sleeps, and what keeps the PSP awake: music, buttons, the charger, and
// a sign-in on its way. The console's own delay is held off: ours decides. The
// screen may still go dark by itself.
static void rest(bool touched){
    static uint32_t blocks=0;static unsigned finished=0;
    uint64_t now=nowMicros();uint32_t heard=runtime.audio?runtime.audio->blocks.load():0;
    bool sounds=heard!=blocks,over=finished!=runtime.finished;blocks=heard;finished=runtime.finished;
    int status=runtime.status;touched|=(status>=0&&status<3)||status==Runtime::Pairing||status==Runtime::SavedAccount||scePowerIsPowerOnline()>0;
    auto what=ui.sleep.step(now,sounds,touched,over);
    runtime.lastRound=ui.sleep.timer()==Sleep::EndOfList;
    if(what==Sleep::Stop&&runtime.audio){logLine("sleep timer");if(!over)stop();}
    if(what==Sleep::Suspend){logLine("nothing plays: sleep");logFlush();scePowerRequestSuspend();}
    else scePowerTick(PSP_POWER_TICK_SUSPEND);
}

// ---- The console's own windows, over ours

static bool circleConfirms(){static const int swap=[]{int v=1;return sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_BUTTON_SWAP,&v)<0?1:v;}();return swap==0;}
static void likeTheConsole(pspUtilityDialogCommon &c,int size){
    int language=PSP_SYSTEMPARAM_LANGUAGE_ENGLISH;sceUtilityGetSystemParamInt(PSP_SYSTEMPARAM_ID_INT_LANGUAGE,&language);
    c.size=size;c.language=language;c.buttonSwap=circleConfirms()?PSP_UTILITY_ACCEPT_CIRCLE:PSP_UTILITY_ACCEPT_CROSS;
    // After the sound and the decoder, whatever they load.
    c.graphicsThread=0x29;c.accessThread=0x2b;c.fontThread=0x2a;c.soundThread=0x28;
}
static void showWindow(int (*status)(),int (*update)(int),int (*shut)()){
    bool seen=false;uint64_t began=nowMicros();
    for(;;){
        if(runtime.queueEnded.exchange(false))browser.continueQueue();     // a long list plays on behind it
        Draw::begin();ui.draw();Draw::rect(0,0,480,272,0xd8000000);Draw::under();
        int s=status();
        if(s==PSP_UTILITY_DIALOG_VISIBLE)update(1);
        else if(s==PSP_UTILITY_DIALOG_QUIT)shut();
        // Nothing yet is not over: a slow memory stick takes a moment to load it.
        else if(s==PSP_UTILITY_DIALOG_NONE&&(seen||nowMicros()-began>2000000))break;
        seen|=s!=PSP_UTILITY_DIALOG_NONE;
        scePowerTick(PSP_POWER_TICK_ALL);Draw::swap();
    }
}
static std::string keyboard(){
    unsigned short desc[]={'S','e','a','r','c','h',0},input[128]={0},output[128]={0};
    SceUtilityOskData data{};data.language=PSP_UTILITY_OSK_LANGUAGE_DEFAULT;data.lines=1;data.unk_24=1;
    data.inputtype=PSP_UTILITY_OSK_INPUTTYPE_ALL;data.desc=desc;data.intext=input;data.outtextlength=128;data.outtextlimit=120;data.outtext=output;
    SceUtilityOskParams params{};likeTheConsole(params.base,sizeof(params));
    params.datacount=1;params.data=&data;
    if(sceUtilityOskInitStart(&params)<0)return "";
    showWindow(sceUtilityOskGetStatus,sceUtilityOskUpdate,sceUtilityOskShutdownStart);
    std::string result;if(data.result==PSP_UTILITY_OSK_RESULT_CANCELLED)return result;
    for(auto c:output){
        if(!c)break;
        if(c<128)result+=char(c);
        else if(c<2048){result+=char(0xc0|(c>>6));result+=char(0x80|(c&63));}
        else{result+=char(0xe0|(c>>12));result+=char(0x80|((c>>6)&63));result+=char(0x80|(c&63));}
    }
    return result;
}

static bool wifiWindow(){
    static pspUtilityNetconfData data;static struct pspUtilityNetconfAdhoc adhoc;
    data={};adhoc={};likeTheConsole(data.base,sizeof(data));data.action=PSP_NETCONF_ACTION_CONNECTAP;data.adhocparam=&adhoc;
    int r=sceUtilityNetconfInitStart(&data);if(r<0){logLine("wifi window=%08x",r);return false;}
    showWindow(sceUtilityNetconfGetStatus,sceUtilityNetconfUpdate,sceUtilityNetconfShutdownStart);
    logLine("wifi window result=%08x up=%d",data.base.result,network_up());return true;
}

// Presses since the last call, even released since: a frame that takes long,
// while a list is read, used to lose them.
static unsigned takePresses(){SceCtrlLatch latch{};sceCtrlReadLatch(&latch);return latch.uiMake&0xffff;}
static Ui::Pad readPad(){
    SceCtrlData raw{};sceCtrlPeekBufferPositive(&raw,1);
    // The top bits report switches (WLAN, disc, memory stick), not buttons.
    static unsigned wire=0;u32 remote=0;sceHprmPeekCurrentKey(&remote);
    Ui::Pad pad;pad.held=(raw.Buttons&0xffff);pad.pressed=takePresses()|Keys::remote(remote,wire);pad.stick=int(raw.Ly)-128;
#ifdef SPOTIPSP_DEVKIT
    pad.pressed|=Devkit::takeButtons();
#endif
    pad.pressed=Keys::confirm(pad.pressed,circleConfirms());pad.held=Keys::confirm(pad.held,circleConfirms());
    return pad;
}
static void hardwareTest(){HardwareTest::run();takePresses();}

int main(){
    bell::calmFloats();
    start_pthread(systemThread,nullptr,32*1024);
    remove("spotipsp.previous.log");rename("spotipsp.log","spotipsp.previous.log");
    scePowerSetClockFrequency(333,333,166);
    sceCtrlSetSamplingCycle(0);sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    u64 clock=0;sceRtcGetCurrentTick(&clock);srand(unsigned(clock));   // for shuffle
    // A PSP-1000 has 24 MB: less sound ahead, fewer titles.
    void *large=malloc(20<<20);free(large);playerMemory(!large);if(!large)browser.titles.limit=1024*1024;
    browser.loadSettings();Theme::setDay(browser.light);ui.sleep.idleMinutes=browser.idleMinutes;
    Draw::init();Draw::circleConfirms(circleConfirms());art.init();
    ui.keyboard=[]{auto words=keyboard();takePresses();return words;};ui.hardwareTest=hardwareTest;
    ui.wifi=[]{bool shown=chooseWifi(wifiWindow);takePresses();return shown;};
    runtime.net.failed=[]{browser.jobLost();};art.thread().failed=[]{art.jobLost();};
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
        if(status==3&&!opened){opened=true;if(runtime.audio)runtime.audio->equalize(browser.tones);ui.show(Ui::Home);changed=true;}
        // A newer release is looked for once, long after the start.
        if(status==3&&now-start>60000000&&art.idle()&&!browser.busy)ui.update.askQuietly();
        browser.loadTitles(art.idle());browser.loadLikes(art.idle());browser.loadHome(art.idle());
        changed|=runtime.followSound();
        if(runtime.queueEnded.exchange(false)){browser.continueQueue();changed=true;}
        auto pad=readPad();bool touched=pad.pressed||pad.held||abs(pad.stick)>40;
        changed|=ui.step(pad,dt);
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
        rest(touched);
    }
}
