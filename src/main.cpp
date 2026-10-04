#include "Platform.h"
#include "Runtime.h"
#include "Browser.h"
#include "Draw.h"
#include "Utils.h"
#include "Config.h"
#include <SpircController.h>
#include <psppower.h>
#include <pspctrl.h>
#include <psputility.h>
#include <cJSON.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <malloc.h>
PSP_MODULE_INFO("spotiPSP",0,0,1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);
PSP_HEAP_SIZE_KB(32*1024);
PSP_MAIN_THREAD_STACK_SIZE_KB(256);
static Runtime runtime;
static Browser browser(runtime);
static Draw::Texture *cover=nullptr;
static std::string coverUrl;
static bool coverBusy=false;
static bool optionsOpen=false;
static int optionSelected=0;
static int exitCallback(int,int,void*){logLine("exit requested");logFlush();sceKernelExitGame();return 0;}
static void *exitThread(void*){int cb=sceKernelCreateCallback("Exit",exitCallback,nullptr);sceKernelRegisterExitCallback(cb);sceKernelSleepThreadCB();return nullptr;}
static uint32_t white=0xffffffff,muted=0xffb3b3b3,green=0xff60d71e;
static std::string clockText(int ms){char s[32];snprintf(s,sizeof(s),"%d:%02d",ms/60000,(ms/1000)%60);return s;}
static void render(){
    Draw::begin();
    Draw::text(14,24,"spotiPSP",green);
    int state=runtime.status;
    if(state<3){
        auto login=runtime.loginSnapshot();
        Draw::text(112,24,"Connect your account",white,350);
        Draw::rect(14,33,452,1,0xff282828);
        const char *footer="HOME Exit";
        if(state==Runtime::Pairing){
            Draw::text(22,67,"Sign in with Spotify",white,430);
            Draw::text(22,100,"1. Connect your phone to the same Wi-Fi.",muted,430);
            Draw::text(22,126,"2. Open Spotify and play a song.",muted,430);
            Draw::text(22,152,"3. Open Devices and choose spotiPSP.",green,430);
            Draw::text(22,184,login.discoverable?"Waiting for your phone...":"Discovery failed. Press X to try again.",muted,430);
            footer=login.saved?"X Retry   O Use saved account   HOME Exit":"X Retry   HOME Exit";
        }else if(state==Runtime::SavedAccount){
            Draw::text(22,88,"An account is saved on this PSP.",white,430);
            Draw::text(22,119,"Connecting automatically in a few seconds.",muted,430);
            Draw::text(22,156,"Press Square now to connect another account.",green,430);
            footer="X Continue   Square Change account   HOME Exit";
        }else{
            const char *msg=state==0?"Connecting to Wi-Fi":state==1?"Signing in to Spotify":state==2?"Loading your account":
                state==-1?"Wi-Fi connection failed.":state==Runtime::PairingExpired?"Sign-in timed out.":
                state==Runtime::PairingFailed?"Could not start device pairing.":state==Runtime::WorkerFailed?"Could not start the network worker.":state==Runtime::ApiFailed?"Could not load your account.":"Spotify sign-in failed.";
            Draw::text(22,96,msg,white,430);
            Draw::text(22,128,state==Runtime::ApiFailed?login.error:state==-1?"Check Wi-Fi network profile 1 on your PSP.":state==Runtime::LoginFailed?"Retry, or connect your account from your phone.":state<0?"Check Wi-Fi, then press X to try again.":"Keep spotiPSP open.",muted,430);
            if(state==-1||state==Runtime::PairingFailed||state==Runtime::PairingExpired||state==Runtime::ApiFailed)footer="X Retry   HOME Exit";
            if(state==Runtime::LoginFailed)footer="X Retry   Square Connect account   HOME Exit";
        }
        Draw::rect(0,231,480,41,0xff181818);
        Draw::text(22,251,"Spotify Premium required",muted,430);
        Draw::text(22,267,footer,muted,440);
        Draw::end();return;
    }
    Draw::text(103,24,browser.title,white,225);
    Draw::text(355,24,browser.isLibrary?librarySortLabel(browser.librarySort):!browser.tracks.empty()?trackSortLabel(browser.trackSort):std::to_string(runtime.bitrate.load())+" kbps",muted,112);
    Draw::rect(14,33,452,1,0xff282828);
    {
        bool notice=!browser.error.empty()||runtime.browsingOnly||!runtime.credentialsSaved||browser.sorting;
        int count=notice?4:5,first=std::max(0,browser.selected-count+1);
        for(int k=0;k<count&&first+k<int(browser.rows.size());k++){
            int index=first+k;auto &row=browser.rows[index];float y=43+k*31;
            if(index==browser.selected){Draw::rect(10,y-1,306,30,0xff282828);Draw::rect(10,y-1,3,30,green);}
            Draw::text(20,y+13,row.name,row.kind==CatalogItem::TRACK?white:green,286);
            if(!row.subtitle.empty())Draw::text(20,y+28,row.subtitle,muted,286);
        }
        if(browser.rows.empty())Draw::text(20,85,browser.busy?"Loading...":"No items",muted,295);
        if(!browser.error.empty())Draw::text(20,196,browser.error,0xff8080ff,294);
        else if(browser.sorting)Draw::text(20,196,"Preparing sort "+std::to_string(browser.sortReady)+" / "+std::to_string(browser.rows.size()),muted,294);
        else if(runtime.browsingOnly)Draw::text(20,196,"Diagnostic mode: browsing only.",muted,294);
        else if(!runtime.credentialsSaved)Draw::text(20,196,"Account not saved. Check memory stick space.",0xff8080ff,294);
        Draw::rect(338,44,128,128,0xff181818);
        if(cover)Draw::image(cover,338,44,128,128);else Draw::text(365,112,"Spotify",green,100);
        auto remote=runtime.connect.snapshot();
        bool other=remote.valid&&!remote.activeId.empty()&&remote.activeId!=DEVICE_ID;
        Draw::text(338,188,other?remote.deviceName:"This PSP",other?green:muted,128);
        const char *kinds[]={"Songs","Artists","Albums","Playlists"};
        Draw::text(338,203,browser.busy?"Loading...":browser.metadataBusy?"Loading titles...":browser.isSearch?kinds[browser.searchKind]:std::to_string(browser.rows.size())+" items",muted,128);
    }
    auto song=runtime.model.snapshot();auto remote=runtime.connect.snapshot();
    bool other=remote.valid&&!remote.activeId.empty()&&remote.activeId!=DEVICE_ID;
    Draw::rect(0,210,480,62,0xff181818);
    Draw::text(14,228,other?remote.title:song.name,white,330);
    bool audioBuffering=runtime.audio&&runtime.audio->buffering&&!song.paused&&!song.loading;
    Draw::text(14,245,other?remote.artist:!song.error.empty()?song.error:audioBuffering?"Buffering audio...":song.artist,song.error.empty()?muted:0xff8080ff,330);
    int pos=other?int(remote.positionMs+(remote.playing?(nowMicros()-remote.receivedAtUs)/1000:0)):song.positionMs;
    int duration=other?remote.durationMs:song.durationMs;
    Draw::text(365,230,clockText(pos)+" / "+clockText(duration),muted,107);
    Draw::rect(14,250,452,2,0xff383838);
    if(duration>0)Draw::rect(14,250,452*std::min(1.f,float(pos)/duration),2,green);
    Draw::text(14,267,browser.isLibrary?"X Open   Square Sort   SELECT Refresh   /\\ Search":
        browser.isSearch?"X Open/Play   O Library   Square Type   < > Page":
        "X Play   Square Sort   SELECT Options   START Pause",muted,455);
    if(optionsOpen){
        Draw::rect(35,65,410,125,0xff101010);Draw::rect(35,65,410,2,green);
        Draw::text(52,88,"Playback options",white,360);
        for(int i=0;i<2;i++){
            if(i==optionSelected)Draw::rect(45,100+i*28,390,27,0xff282828);
            Draw::text(54,119+i*28,i==0?"Audio quality: "+std::to_string(runtime.bitrate.load())+" kbps":"Transfer playback to this PSP",i==optionSelected?green:muted,375);
        }
        Draw::text(54,180,"X Change / select   O Close",muted,375);
    }
    Draw::end();
}
static std::string keyboard(){
    unsigned short desc[]={ 'S','e','a','r','c','h',0 },input[128]={0},output[128]={0};
    SceUtilityOskData data{};data.language=PSP_UTILITY_OSK_LANGUAGE_DEFAULT;data.lines=1;data.unk_24=1;
    data.inputtype=PSP_UTILITY_OSK_INPUTTYPE_ALL;data.desc=desc;data.intext=input;data.outtextlength=128;data.outtextlimit=120;data.outtext=output;
    SceUtilityOskParams params{};params.base.size=sizeof(params);params.base.language=PSP_SYSTEMPARAM_LANGUAGE_ENGLISH;
    params.base.buttonSwap=1;params.base.graphicsThread=17;params.base.accessThread=19;params.base.fontThread=18;params.base.soundThread=16;
    params.datacount=1;params.data=&data;
    if(sceUtilityOskInitStart(&params)<0)return "";
    while(true){render();int s=sceUtilityOskGetStatus();if(s==PSP_UTILITY_DIALOG_VISIBLE)sceUtilityOskUpdate(1);else if(s==PSP_UTILITY_DIALOG_QUIT)sceUtilityOskShutdownStart();else if(s==PSP_UTILITY_DIALOG_NONE)break;}
    std::string result;if(data.result==PSP_UTILITY_OSK_RESULT_CANCELLED)return result;
    for(auto c:output){if(!c)break;if(c<128)result+=char(c);else if(c<2048){result+=char(0xc0|(c>>6));result+=char(0x80|(c&63));}else{result+=char(0xe0|(c>>12));result+=char(0x80|((c>>6)&63));result+=char(0x80|(c&63));}}
    return result;
}
static void transport(const std::string &action,int value=-1){
    if(runtime.browsingOnly)return;
    auto s=runtime.connect.snapshot();
    if(s.valid&&!s.activeId.empty()&&s.activeId!=DEVICE_ID){runtime.net.post([s,action,value]{runtime.connect.command(s.activeId,action=="toggle"?(s.playing?"pause":"resume"):action,value);},true);return;}
    runtime.command([action,value](SpircController &p){if(action=="toggle")p.playToggle();else if(action=="pause")p.setPause(true);else if(action=="resume")p.setPause(false);else if(action=="skip_next")p.nextSong();else if(action=="skip_prev")p.prevSong();else if(action=="seek_to")p.seek(value);});
}
#ifdef SPOTIPSP_DEVKIT
static int ack=0;
static unsigned devButtons=0;
void benchmark();
void spotipsp_test_fail_keys(int count);
void spotipsp_test_drop_chunk(int nth);
static std::string js(cJSON *obj,const char *key){auto v=cJSON_GetObjectItem(obj,key);return cJSON_IsString(v)?v->valuestring:"";}
static void devkit(){
    FILE *f=fopen("command.json","rb");if(!f)return;char buf[4096]={0};fread(buf,1,sizeof(buf)-1,f);fclose(f);remove("command.json");
    cJSON *obj=cJSON_Parse(buf);if(!obj)return;ack=cJSON_GetNumberValue(cJSON_GetObjectItem(obj,"id"));
    auto action=js(obj,"action"),value=js(obj,"value");int index=cJSON_GetNumberValue(cJSON_GetObjectItem(obj,"index"));
    if(action=="search")browser.search(value,index);
    else if(action=="button")devButtons=static_cast<unsigned>(index);
    else if(action=="bench")runtime.net.post([]{benchmark();});
    else if(action=="keyfail")spotipsp_test_fail_keys(index);
    else if(action=="chunkdrop")spotipsp_test_drop_chunk(index);
    else if(action=="library")browser.library();
    else if(action=="open"){browser.selected=index;browser.activate();}
    else if(action=="row"){browser.selected=std::max(0,std::min(index,int(browser.rows.size())-1));browser.metadata(browser.selected);}
    else if(action=="play")browser.play(index);
    else if(action=="uri")runtime.play({value},"",0);
    else if(action=="localpause")runtime.command([](SpircController &p){p.setPause(true);});
    else if(action=="quality")runtime.quality(index);
    else if(action=="shot"){render();logLine("capture=%d",Draw::capture("screen.ppm"));}
    else if(action=="here"&&!runtime.browsingOnly)runtime.net.post([]{runtime.connect.transfer(DEVICE_ID);},true);
    else if(action=="transfer"&&!runtime.browsingOnly)runtime.net.post([value]{runtime.connect.transfer(value);},true);
    else if(action=="fake"){ConnectState s;s.valid=true;s.activeId="test-device";s.deviceName="Test phone";s.title="Remote playback";s.artist="Connect test";s.playing=true;s.durationMs=180000;s.receivedAtUs=nowMicros();runtime.connect.inject(s);}
    else if(action=="fakeoff")runtime.connect.release();
    else transport(action,index);
    cJSON_Delete(obj);
}
static void stateFile(){
    cJSON *root=cJSON_CreateObject();auto s=runtime.model.snapshot();
    cJSON_AddNumberToObject(root,"ack",ack);cJSON_AddNumberToObject(root,"status",runtime.status);cJSON_AddBoolToObject(root,"token",runtime.api.has_token());
    auto login=runtime.loginSnapshot();cJSON_AddBoolToObject(root,"saved_account",login.saved);
    cJSON_AddStringToObject(root,"pairing_address",login.address.c_str());cJSON_AddBoolToObject(root,"pairing_discovery",login.discoverable);
    cJSON_AddBoolToObject(root,"credentials_saved",runtime.credentialsSaved);
    cJSON_AddBoolToObject(root,"browsing_only",runtime.browsingOnly);
    auto drawProfile=Draw::profile();auto http=httpProfile();
    cJSON_AddNumberToObject(root,"draw_calls",drawProfile.calls);cJSON_AddNumberToObject(root,"draw_cpu_us",drawProfile.cpuUs);
    cJSON_AddNumberToObject(root,"http_requests",http.requests);cJSON_AddNumberToObject(root,"http_connections",http.connections);cJSON_AddNumberToObject(root,"http_total_us",http.totalUs);
    cJSON_AddNumberToObject(root,"free",sceKernelTotalFreeMemSize());cJSON_AddNumberToObject(root,"bitrate",runtime.bitrate);
    auto memory=mallinfo();cJSON_AddNumberToObject(root,"heap_used",memory.uordblks);cJSON_AddNumberToObject(root,"heap_free",memory.fordblks);
    cJSON_AddStringToObject(root,"title",s.name.c_str());cJSON_AddStringToObject(root,"uri",s.uri.c_str());cJSON_AddNumberToObject(root,"position_ms",s.positionMs);
    cJSON_AddBoolToObject(root,"paused",s.paused);cJSON_AddBoolToObject(root,"loading",s.loading);
    cJSON_AddStringToObject(root,"playback_error",s.error.c_str());
    cJSON_AddStringToObject(root,"page",browser.title.c_str());cJSON_AddBoolToObject(root,"busy",browser.busy||browser.metadataBusy||browser.sorting);cJSON_AddStringToObject(root,"error",browser.error.c_str());
    cJSON_AddBoolToObject(root,"list_busy",browser.busy);cJSON_AddBoolToObject(root,"metadata_busy",browser.metadataBusy);
    cJSON_AddBoolToObject(root,"is_library",browser.isLibrary);cJSON_AddNumberToObject(root,"library_sort",int(browser.librarySort));
    cJSON_AddNumberToObject(root,"track_sort",int(browser.trackSort));cJSON_AddBoolToObject(root,"sorting",browser.sorting);cJSON_AddNumberToObject(root,"sort_ready",browser.sortReady);
    cJSON_AddBoolToObject(root,"options_open",optionsOpen);
    cJSON_AddNumberToObject(root,"browse_cache_bytes",browser.cache.bytes());
    cJSON_AddNumberToObject(root,"selected",browser.selected);cJSON_AddNumberToObject(root,"rows",browser.rows.size());
    if(browser.selected>=0&&browser.selected<int(browser.rows.size())){cJSON_AddStringToObject(root,"selected_uri",browser.rows[browser.selected].uri.c_str());cJSON_AddNumberToObject(root,"selected_source",browser.rows[browser.selected].sourceIndex);}
    auto list=cJSON_AddArrayToObject(root,"items");for(int i=0;i<std::min(50,int(browser.rows.size()));i++){auto row=cJSON_CreateObject();cJSON_AddStringToObject(row,"name",browser.rows[i].name.c_str());cJSON_AddStringToObject(row,"artist",browser.rows[i].subtitle.c_str());cJSON_AddStringToObject(row,"uri",browser.rows[i].uri.c_str());cJSON_AddNumberToObject(row,"source_index",browser.rows[i].sourceIndex);cJSON_AddBoolToObject(row,"unavailable",browser.rows[i].metadataUnavailable);cJSON_AddItemToArray(list,row);}
    if(runtime.audio){cJSON_AddNumberToObject(root,"pcm_bytes",runtime.audio->bytes);cJSON_AddNumberToObject(root,"blocks",runtime.audio->blocks);cJSON_AddNumberToObject(root,"underruns",runtime.audio->underruns);cJSON_AddNumberToObject(root,"nonzero_blocks",runtime.audio->nonzeroBlocks);cJSON_AddNumberToObject(root,"buffered_bytes",runtime.audio->buffered());cJSON_AddNumberToObject(root,"rebufferings",runtime.audio->rebufferings);cJSON_AddBoolToObject(root,"buffering",runtime.audio->buffering);}
    cJSON_AddBoolToObject(root,"cover",cover!=nullptr);cJSON_AddItemToObject(root,"connect",cJSON_Parse(runtime.connect.debugJson().c_str()));
    char *text=cJSON_PrintUnformatted(root);FILE *f=fopen("state.tmp","wb");if(f){fwrite(text,1,strlen(text),f);fclose(f);remove("state.json");rename("state.tmp","state.json");}free(text);cJSON_Delete(root);
}
#endif
int main(){
    start_pthread(exitThread,nullptr,32*1024);
    remove("spotipsp.previous.log");rename("spotipsp.log","spotipsp.previous.log");scePowerSetClockFrequency(333,333,166);sceCtrlSetSamplingCycle(0);sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    Draw::init();bool libraryStarted=false;
#ifdef SPOTIPSP_DEVKIT
    // Account-free controller captures; no network or audio worker is started.
    if(FILE *demo=fopen("ui-demo.flag","rb")){
        fclose(demo);runtime.status=3;runtime.credentialsSaved=true;
        const char *names[]={"Liked Songs","Evening","Acoustic","Focus","Weekend"};
        const char *folders[]={"","Daily","Genres","Daily",""};
        for(int i=0;i<5;i++){
            CatalogItem row;row.kind=CatalogItem::PLAYLIST;
            row.uri=i?"spotify:playlist:demo"+std::to_string(i):"spotify:collection:tracks";
            row.name=names[i];row.subtitle=folders[i];browser.libraryRows.push_back(std::move(row));
        }
        browser.isLibrary=true;browser.libraryFetched=nowMicros();browser.showLibrary();
        browser.selected=1;libraryStarted=true;
    }
    if(FILE *demo=fopen("ui-track-demo.flag","rb")){
        fclose(demo);runtime.status=3;runtime.credentialsSaved=true;
        browser.title="Demo playlist";browser.context="demo";browser.isLibrary=false;browser.rows.clear();browser.tracks.clear();
        const char *names[]={"Evening Drive","Acoustic","Focus","Morning","Acoustic"};
        const char *artists[]={"Nora","Atlas","Atlas","Nora","Mira"};
        for(size_t i=0;i<5;i++){
            CatalogItem r;r.uri="demo-track-"+std::to_string(i);r.sourceIndex=i;r.name=names[i];r.subtitle=artists[i];r.metadataReady=true;
            browser.tracks.push_back(r.uri);browser.rows.push_back(std::move(r));
        }
        browser.selected=2;libraryStarted=true;
    }
#endif
    if(!libraryStarted)runtime.start();
    unsigned previous=0;uint64_t repeat=0,lastPoll=0,lastState=0,lastAudio=0;unsigned remoteVersion=0;
    for(;;){
        runtime.net.drainResults();if(runtime.status==3&&!libraryStarted){browser.library();libraryStarted=true;}
        browser.continueSort();
        if(runtime.queueEnded.exchange(false))browser.continueQueue();
        auto remote=runtime.connect.snapshot();auto s=runtime.model.snapshot();bool other=remote.valid&&!remote.activeId.empty()&&remote.activeId!=DEVICE_ID;
        if(remote.version!=remoteVersion){remoteVersion=remote.version;if(other&&remote.playing&&!s.paused)runtime.command([](SpircController &p){p.yieldPlayback();});}
        auto url=other?remote.imageUrl:s.imageUrl;
        if(!url.empty()&&url!=coverUrl&&!coverBusy&&runtime.status==3){coverBusy=true;coverUrl=url;runtime.net.post([url]{uint8_t *data=nullptr;int n=image_get(url.c_str(),&data);std::vector<unsigned char> bytes;if(n>0)bytes.assign(data,data+n);free(data);runtime.net.deliver([bytes=std::move(bytes)]{Draw::free(cover);cover=Draw::image(bytes.data(),bytes.size());coverBusy=false;});});}
        SceCtrlData pad{};sceCtrlReadBufferPositive(&pad,1);unsigned pressed=pad.Buttons&~previous;
        if(pad.Buttons&(PSP_CTRL_UP|PSP_CTRL_DOWN)){if((previous&(PSP_CTRL_UP|PSP_CTRL_DOWN))==0)repeat=nowMicros()+350000;else if(nowMicros()>repeat){pressed|=pad.Buttons&(PSP_CTRL_UP|PSP_CTRL_DOWN);repeat=nowMicros()+90000;}}
        previous=pad.Buttons;
#ifdef SPOTIPSP_DEVKIT
        pressed|=devButtons;devButtons=0;
#endif
        if(runtime.status<0){
            if(pressed&PSP_CTRL_SQUARE)runtime.login(LoginAction::Pair);
            else if(pressed&PSP_CTRL_CROSS)runtime.login(LoginAction::Retry);
            else if(pressed&PSP_CTRL_CIRCLE)runtime.login(LoginAction::Saved);
        }else if(runtime.status==3){
            if(optionsOpen){
                if(pressed&PSP_CTRL_UP)optionSelected=0;
                if(pressed&PSP_CTRL_DOWN)optionSelected=1;
                if(pressed&(PSP_CTRL_CIRCLE|PSP_CTRL_SELECT))optionsOpen=false;
                if(pressed&PSP_CTRL_CROSS){
                    if(optionSelected==0)runtime.quality(runtime.bitrate==96?160:96);
                    else{if(!runtime.browsingOnly)runtime.net.post([]{runtime.connect.transfer(DEVICE_ID);},true);optionsOpen=false;}
                }
            }else{
            int old=browser.selected;if(pressed&PSP_CTRL_DOWN)browser.selected=std::min(browser.selected+1,int(browser.rows.size())-1);if(pressed&PSP_CTRL_UP)browser.selected=std::max(0,browser.selected-1);
            if(old!=browser.selected)browser.metadata(browser.selected);
            if(pressed&PSP_CTRL_CROSS)browser.activate();
            if(pressed&PSP_CTRL_CIRCLE)browser.library();
            if(pressed&PSP_CTRL_TRIANGLE){auto q=keyboard();if(!q.empty())browser.search(q);}
            if(pressed&PSP_CTRL_SQUARE){if(browser.isSearch)browser.search(browser.query,(browser.searchKind+1)%4);else if(browser.isLibrary)browser.cycleSort();else browser.cycleTrackSort();}
            int position=other?int(remote.positionMs+(remote.playing?(nowMicros()-remote.receivedAtUs)/1000:0)):s.positionMs;
            if(pressed&PSP_CTRL_RIGHT){if(browser.isSearch)browser.search(browser.query,browser.searchKind,browser.page+30);else transport("seek_to",position+10000);}
            if(pressed&PSP_CTRL_LEFT){if(browser.isSearch)browser.search(browser.query,browser.searchKind,std::max(0,browser.page-30));else transport("seek_to",std::max(0,position-10000));}
            if(pressed&PSP_CTRL_SELECT){if(browser.isLibrary)browser.library(true);else{optionsOpen=true;optionSelected=0;}}
            }
            if(pressed&PSP_CTRL_START)transport("toggle");if(pressed&PSP_CTRL_RTRIGGER)transport("skip_next");if(pressed&PSP_CTRL_LTRIGGER)transport("skip_prev");
        }
        render();
        // A music browser needs 30 frames per second; leave CPU time for Tremor.
        sceKernelDelayThread(16000);
        if(runtime.audio&&nowMicros()-lastAudio>10000000){
            // decode_pct: Tremor CPU time per second of PCM produced; near 100 cannot keep up.
            auto decode=takeDecodeStats();unsigned decodePct=decode.bytes?unsigned(uint64_t(decode.micros)*1764/100/decode.bytes):0;
            lastAudio=nowMicros();logLine("audio stats buffered=%u blocks=%u gaps=%u rebufferings=%u paused=%d decode_pct=%u decoded_kb=%u bitrate=%d",unsigned(runtime.audio->buffered()),runtime.audio->blocks.load(),runtime.audio->underruns.load(),runtime.audio->rebufferings.load(),s.paused,decodePct,unsigned(decode.bytes/1024),runtime.bitrate.load());
        }
#ifdef SPOTIPSP_DEVKIT
        if(nowMicros()-lastPoll>250000){lastPoll=nowMicros();devkit();}
        if(nowMicros()-lastState>1000000){lastState=nowMicros();stateFile();}
#endif
        scePowerTick(0);
    }
}
