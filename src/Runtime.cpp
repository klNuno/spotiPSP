#include "Runtime.h"
#include "Utils.h"
#include "Config.h"
#include "Login5.h"
#include "Pairing.h"
#include "WebSocket.h"
#include <TaskPriority.h>
#include <SpircController.h>
#include <Session.h>
#include <LoginBlob.h>
#include <ConfigJSON.h>
#include <BellLogger.h>
#include <curl/curl.h>
#include <cJSON.h>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <algorithm>

std::shared_ptr<ConfigJSON> configMan;
char deviceId[]=FIRST_DEVICE_ID;
#ifdef SPOTIPSP_DEVKIT
// access-point.flag: "address:port" of an invented one (tools/access_point.py).
std::string spotivita_ap_override(){return flagLine("access-point.flag");}
#else
std::string spotivita_ap_override(){return "";}
#endif
std::string spotipsp_resolve(const char *type){
    uint8_t *body=nullptr;long status=0;int n=download((std::string("https://apresolve.spotify.com/?type=")+type).c_str(),&body,"GET","",{},&status);
    std::string result;if(n>0&&status==200)result.assign(reinterpret_cast<char*>(body),n);free(body);return result;
}
class DiskFiles : public FileHelper {
public:
    bool readFile(std::string name,std::string &out) override {
        FILE *f=fopen(name.c_str(),"rb");if(!f)return false;
        char b[4096];size_t n;out.clear();
        while((n=fread(b,1,sizeof(b),f)) && out.size()<65536)out.append(b,n);
        fclose(f);return out.size()<65536;
    }
    bool writeFile(std::string name,std::string value) override {
        std::string tmp=name+".tmp";FILE *f=fopen(tmp.c_str(),"wb");if(!f)return false;
        bool ok=fwrite(value.data(),1,value.size(),f)==value.size();ok=fclose(f)==0&&ok;
        if(!ok){remove(tmp.c_str());return false;}
        // FAT filesystems may refuse to replace an existing file with rename.
        std::string backup=name+".bak";
        FILE *existing=fopen(name.c_str(),"rb");bool hadFile=existing!=nullptr;
        if(existing)fclose(existing);
        if(hadFile){remove(backup.c_str());if(rename(name.c_str(),backup.c_str())!=0){remove(tmp.c_str());return false;}}
        ok=rename(tmp.c_str(),name.c_str())==0;
        if(ok)remove(backup.c_str());else{if(hadFile)rename(backup.c_str(),name.c_str());remove(tmp.c_str());}
        return ok;
    }
};
class FileLogger : public bell::AbstractLogger {
    void emit(const char *level,const char *fmt,va_list ap){char b[768];vsnprintf(b,sizeof(b),fmt,ap);logLine("%s %s",level,b);}
public:
    void debug(const char *,int,const char *,const char *fmt,...) override {
#ifndef SPOTIPSP_NO_DEBUG_LOG
        va_list ap;va_start(ap,fmt);emit("D",fmt,ap);va_end(ap);
#else
        (void)fmt;
#endif
    }
    void info(const char *,int,const char *,const char *fmt,...) override {va_list ap;va_start(ap,fmt);emit("I",fmt,ap);va_end(ap);}
    void error(const char *,int,const char *,const char *fmt,...) override {va_list ap;va_start(ap,fmt);emit("E",fmt,ap);va_end(ap);}
};
// Two consoles on one account took each other's music for their own, and every
// copy of the program was the same device to Spotify.
static void ownIdentity(FileHelper &files,bool saved){
    std::string id;constexpr size_t Size=sizeof(FIRST_DEVICE_ID)-1;
    auto whole=[&]{return id.size()==Size&&std::all_of(id.begin(),id.end(),[](unsigned char c){return isxdigit(c);});};
    if((files.readFile("device.id",id)||files.readFile("device.id.bak",id))&&whole()){memcpy(deviceId,id.data(),Size);return;}
    unsigned char bytes[Size/2];if(saved||!randomBytes(bytes,sizeof(bytes)))return;
    id.clear();for(auto b:bytes){char two[3];snprintf(two,sizeof(two),"%02x",b);id+=two;}
    if(files.writeFile("device.id",id))memcpy(deviceId,id.data(),Size);
}
// From 512 KB of decoded sound to 256, and from 2 MB of the song ahead to 256 KB.
void playerMemory(bool small){
    PspAudio::Capacity=(small?256:512)*1024;PspAudio::Restart=(small?128:256)*1024;ChunkedByteStream::chunksAhead=small?2:4;ChunkedByteStream::chunksMost=small?2:16;
}
#ifdef SPOTIPSP_DEVKIT
// An account nobody has, on a link that opens and never says a word: all of the
// player but Spotify, for tools/check_consoles.py.
static std::unique_ptr<Session> rehearse(const std::string &accessPoint,std::shared_ptr<LoginBlob> &blob){
    blob=std::make_shared<LoginBlob>();blob->username="demo";blob->authData.assign(16,1);configMan->apOverride=accessPoint;
    auto session=std::make_unique<Session>();auto link=std::make_shared<PlainConnection>();std::vector<uint8_t> key(32,1);
    try{link->connectToAp(accessPoint);}catch(const std::exception &e){logLine("rehearsal: %s",e.what());}
    session->shanConn->wrapConnection(link,key,key);return session;
}
#endif
void Runtime::start(){
    bell::bellGlobalLogger=std::make_shared<FileLogger>();
    if(!start_pthread(run,this,512*1024))status=-4;
}
LoginState Runtime::loginSnapshot(){
    std::lock_guard<std::mutex> g(loginMutex);return loginState;
}
void Runtime::login(LoginAction action){
    int state=status;
    // Said while the Wi-Fi connects: the worker reads it once connected.
    if(state==SavedAccount){if(action==LoginAction::Pair){loginRequest=action;if(!status.compare_exchange_strong(state,0))loginRequest=LoginAction::None;}}
    else if(state<0&&state!=WorkerFailed)loginRequest=action;
}
void Runtime::command(std::function<void(SpircController&)> fn){
    if(status<2||browsingOnly)return;
    std::lock_guard<std::mutex> g(commandsMutex);if(commands.size()<32)commands.push_back({nowMicros(),std::move(fn)});
    if(link)link->wake();
}
void Runtime::play(std::vector<std::string> tracks,std::string context,bool more,bool follows,bool before){
    if(!follows)connect.claim();
    command([tracks=std::move(tracks),context,more,follows,before](SpircController &p){p.playTracks(tracks,context,0,more,follows,before);});
}
void Runtime::requeue(std::vector<std::string> tracks,std::string context,bool more,bool before){
    command([tracks=std::move(tracks),context,more,before](SpircController &p){p.updateQueue(tracks,context,more,before);});
}
void Runtime::whenHeard(std::function<void()> fn){
    std::lock_guard<std::mutex> g(laterMutex);later.push_back({audio->mark(),std::move(fn)});
}
bool Runtime::followSound(){
    if(audio)model.setStalled(audio->buffering);
    bool changed=false;
    for(;;){
        std::function<void()> fn;
        {
            std::lock_guard<std::mutex> g(laterMutex);
            if(later.empty()||!audio->reached(later.front().mark))return changed;
            fn=std::move(later.front().run);later.pop_front();
        }
        fn();changed=true;
    }
}
bool Runtime::tail(uint32_t &end){
    std::lock_guard<std::mutex> g(laterMutex);if(later.empty()||audio->reached(later.front().mark))return false;
    end=later.front().mark;return true;
}
void Runtime::next(){
    uint32_t end;if(tail(end)){skipping=true;audio->dropUntil(end);}else command([](SpircController &p){p.nextSong();});
}
Playing Runtime::playing(){
    Playing p;auto s=connect.snapshot();p.version=s.version;
    p.song=model.snapshot();
    // Paused there while music plays here: it is here.
    p.elsewhere=s.valid&&!s.activeId.empty()&&s.activeId!=deviceId&&(s.playing||p.song.paused);
    if(!p.elsewhere)return p;
    p.song={};
    p.device=s.deviceName;p.deviceId=s.activeId;p.song.name=s.title;p.song.artist=s.artist;p.song.imageUrl=s.imageUrl;p.song.uri=s.trackUri;
    p.song.durationMs=s.durationMs;p.song.paused=!s.playing;
    int64_t at=s.positionMs+(s.playing?(nowMicros()-s.receivedAtUs)/1000:0);
    p.song.positionMs=int(s.durationMs>0&&at>s.durationMs?s.durationMs:at);
    return p;
}
void Runtime::transport(const std::string &action,int value){
    if(browsingOnly)return;
    if(auto there=playing();there.elsewhere){
        std::string what=action=="toggle"?(there.song.paused?"resume":"pause"):action;
        connect.expect(what,value);
        if(presses.press(what,value,there.deviceId,nowMicros()))net.post([this]{
            RemotePresses::Press p;
            while(presses.next(p,nowMicros())){
                // The sound went elsewhere since, here maybe: the press was for the song before.
                if(connect.snapshot().activeId!=p.to)continue;
                if(!p.late&&connect.command(p.to,p.action,p.value))continue;
                logLine("the other device did not get %s%s",p.action.c_str(),p.late?" in time":"");
                if(p.action=="pause"||p.action=="resume")connect.expect(p.action=="pause"?"resume":"pause",-1);
            }
        },true,[this]{presses.lost();});
        return;
    }
    if(action=="skip_next"){next();return;}
    uint32_t end;
    if(action=="seek_to"&&(ended||tail(end))){
        command([value,paused=model.snapshot().paused](SpircController &p){p.seekPrevious(value,paused);});return;
    }
    command([this,action,value](SpircController &p){
        // Only the end of the last song is left: the queue has nothing to pause.
        if(ending&&(action=="toggle"||action=="pause"||action=="resume")){
            bool stop=action=="pause"||(action=="toggle"&&!model.snapshot().paused);audio->setPaused(stop);model.setPaused(stop);return;
        }
        if(action=="toggle")p.playToggle();else if(action=="pause")p.setPause(true);else if(action=="resume")p.setPause(false);
        else if(action=="skip_prev")p.prevSong();else if(action=="seek_to")p.seek(value);
    });
}
void Runtime::quality(int value){
    if(value!=96&&value!=160&&value!=320)return;
    command([this,value](SpircController &){configMan->format=value==96?AudioFormat_OGG_VORBIS_96:value==160?AudioFormat_OGG_VORBIS_160:AudioFormat_OGG_VORBIS_320;configMan->save();bitrate=value;});
}
void *Runtime::run(void *arg){
    auto &r=*static_cast<Runtime*>(arg);
    // Handshakes and parsing until the player exists: the interface goes first.
    setTaskPriority(TaskPriority::Network);
    if(FILE *flag=fopen("network-only.flag","rb")){fclose(flag);r.browsingOnly=true;}
    spotipsp_diagnostic("network worker start");
    uint64_t begin=nowMicros();
    // Ready by the time the Wi-Fi is. A connection made sooner waits for it.
    start_pthread([](void*)->void*{setTaskPriority(TaskPriority::Network);warm_tls();return nullptr;},nullptr,64*1024);
    auto files=std::make_shared<DiskFiles>();
    configMan=std::make_shared<ConfigJSON>("config.json",files);
    configMan->deviceName=DEVICE_NAME;configMan->volume=65535;configMan->format=AudioFormat_OGG_VORBIS_320;
    configMan->load();configMan->deviceName=DEVICE_NAME;configMan->volume=65535;
    if(configMan->format!=AudioFormat_OGG_VORBIS_160&&configMan->format!=AudioFormat_OGG_VORBIS_96)configMan->format=AudioFormat_OGG_VORBIS_320;
    r.bitrate=configMan->format==AudioFormat_OGG_VORBIS_96?96:configMan->format==AudioFormat_OGG_VORBIS_160?160:320;
    std::string raw;
    std::shared_ptr<LoginBlob> saved;
    if(files->readFile("authBlob.json",raw)||files->readFile("authBlob.json.bak",raw))saved=PairingProtocol::stored(raw);
    raw.clear();ownIdentity(*files,bool(saved));
    {std::lock_guard<std::mutex> g(r.loginMutex);r.loginState.saved=bool(saved);}
    r.status=saved?SavedAccount:0;
    auto join=[&](int during){
        r.status=during;
        while(!init_network()){
            r.status=-1;
            while(r.loginRequest.exchange(LoginAction::None)!=LoginAction::Retry)sceKernelDelayThread(50000);
            r.status=during;
        }
    };
    join(saved?SavedAccount:0);
    r.wifiSaving=::wifiSaving();
    curl_global_init(CURL_GLOBAL_DEFAULT);
    // Another account can be asked for while the Wi-Fi connects, which takes
    // longer than this: no wait is added.
    while(r.status==SavedAccount&&nowMicros()-begin<2000000)sceKernelDelayThread(50000);
    int waiting=SavedAccount;
    if(saved)r.status.compare_exchange_strong(waiting,1);
    auto blob=saved&&r.loginRequest.exchange(LoginAction::None)!=LoginAction::Pair?saved:nullptr;
    std::unique_ptr<Session> session;
#ifdef SPOTIPSP_DEVKIT
    if(!r.rehearsal.empty())session=rehearse(r.rehearsal,blob);
#endif
    while(!session){
        // Lost since, or by a sleep: until there is a player nobody else joins it again.
        if(!network_up())join(0);
        if(!blob){
            bool restart=false;
            try{
                PairingServer pairing(deviceId,DEVICE_NAME);
                if(!pairing.start())throw std::runtime_error("pairing listener unavailable");
                {std::lock_guard<std::mutex> g(r.loginMutex);r.loginState.address=pairing.address();r.loginState.discoverable=pairing.discoverable();}
                r.status=Pairing;
                logLine("pairing ready discovery=%d",pairing.discoverable());
                uint64_t until=nowMicros()+600000000;
                while(!blob&&nowMicros()<until){
                    auto action=r.loginRequest.exchange(LoginAction::None);
                    if(action==LoginAction::Saved&&saved){blob=saved;break;}
                    if(action==LoginAction::Retry||!network_up()){restart=true;break;}
                    blob=pairing.poll();
                }
                if(!blob)r.status=PairingExpired;
            }catch(const std::exception&){r.status=PairingFailed;logLine("pairing listener failed");}
            {std::lock_guard<std::mutex> g(r.loginMutex);r.loginState.address.clear();r.loginState.discoverable=false;}
            if(restart)continue;
        }
        if(blob){
            r.status=1;bool refused=false;
            for(int attempt=0;attempt<3&&network_up();attempt++){
                try{session=std::make_unique<Session>();session->connectWithRandomAp();auto token=session->authenticate(blob);refused=token.empty();if(refused)throw std::runtime_error("credentials rejected");break;}
                catch(const std::exception &e){logLine("login attempt failed: %s",e.what());session.reset();sceKernelDelayThread(2000000);}
            }
            if(!session&&!network_up())continue;
            if(!session)r.status=refused?LoginFailed:NoServer;
        }
        if(!session){
            LoginAction action=LoginAction::None;
            while(action==LoginAction::None){action=r.loginRequest.exchange(LoginAction::None);sceKernelDelayThread(50000);}
            if(action==LoginAction::Saved&&saved)blob=saved;
            else if(action==LoginAction::Pair||!blob)blob.reset();
        }
    }
    r.credentialsSaved=files->writeFile("authBlob.json",blob->toJson());
    logLine("credentials saved=%d",r.credentialsSaved.load());
    auto mercury=std::make_shared<MercuryManager>(std::move(session));
    mercury->networkUp=network_up;mercury->connectNetwork=[](bool again){init_network(again);};
    mercury->startTask();
    while(!mercury->isRunning)sceKernelDelayThread(10000);
    auto drainMercury=[&]{
        try{mercury->updateQueue();}
        catch(const std::exception &e){logLine("account packet failed: %s",e.what());}
    };
    r.status=2;
    r.api.set_user(blob->username);
    r.api.set_refresher([blob](int *expires){return login5_get_access_token(CLIENT_ID_ANDROID,deviceId,USER_AGENT,blob->username,blob->authData,expires);});
    // Do not advertise a playback receiver until the account API works.
    // A TLS failure must not take over another device and leave an empty library.
    while(!r.api.has_token()){
        auto token=r.api.access_token();
        if(!token.empty())break;
        {std::lock_guard<std::mutex> g(r.loginMutex);r.loginState.error=httpFailureMessage();}
        r.status=ApiFailed;
        while(r.loginRequest.exchange(LoginAction::None)!=LoginAction::Retry){
            drainMercury();sceKernelDelayThread(50000);
        }
        r.status=2;
    }
    logLine("API ready");
    spotipsp_diagnostic("account API ready");
    if(r.browsingOnly){
        logLine("diagnostic mode: browsing only");
        r.net.start();r.status=3;
        for(;;){drainMercury();sceKernelDelayThread(10000);}
    }
    r.audio=std::make_shared<PspAudio>();
    auto player=std::make_shared<SpircController>(mercury,blob->username,r.audio);
    player->flushAudio=[&r]{r.audio->flush();};
    player->heard=[&r]{return r.audio->sounded();};
    player->queueEnded=[&r]{r.queueEnded=true;};
    player->queueMoves=[&r](int by){r.net.deliver([&r,by]{r.queueMoves(by);});};
    player->queueTaken=[&r](std::vector<std::vector<uint8_t>> gids,uint32_t index){
        std::vector<std::string> uris;
        for(auto &gid:gids){
            std::string hex;char b[3];for(auto v:gid){snprintf(b,sizeof(b),"%02x",v);hex+=b;}
            uris.push_back(SPOTIFY_TRACK_HEADER+spotify_hex_to_base62(hex));
        }
        r.net.deliver([&r,uris=std::move(uris),index]()mutable{if(r.queueTaken)r.queueTaken(std::move(uris),int(index));});
    };
    player->setEventHandler([&r](CSpotEvent &e){
        switch(e.eventType){
        case CSpotEventType::TRACK_INFO:
            if(auto t=std::get_if<TrackInfo>(&e.data)){logLine("track loaded duration=%d",t->duration);r.whenHeard([&r,t=*t]{r.model.setTrack(t.name,t.album,t.artist,t.imageUrl,t.duration,"spotify:track:"+spotify_hex_to_base62(t.gid));});}break;
        case CSpotEventType::PLAY_PAUSE:if(auto p=std::get_if<bool>(&e.data)){if(!*p)r.connect.claim();r.audio->setPaused(*p);r.model.setPaused(*p);logLine("paused=%d",*p);}break;
        case CSpotEventType::SEEK:if(auto p=std::get_if<int>(&e.data))r.whenHeard([&r,p=*p]{r.model.setPosition(p);});break;
        case CSpotEventType::LOAD:if(auto p=std::get_if<int>(&e.data)){r.loadPosition=*p;r.ending=false;r.whenHeard([&r,p=*p,followed=r.audio->buffered()>0]{
                if(followed&&!r.skipping)r.finished++;
                r.skipping=r.ended=false;r.model.setPosition(p);r.model.setLoading(true);});}break;
        case CSpotEventType::PLAYBACK_START:logLine("playback started");r.whenHeard([&r,p=r.loadPosition.load()]{r.model.setPosition(p);r.model.setLoading(false);r.model.setError("");});break;
        case CSpotEventType::QUEUE_END:r.audio->finish();r.ending=true;r.whenHeard([&r]{if(!r.ending.exchange(false))return;r.ended=true;r.finished++;r.audio->setPaused(true);r.model.setPaused(true);r.model.setLoading(false);});break;
        case CSpotEventType::LOAD_WAITS:logLine("waiting for an audio key");r.whenHeard([&r]{r.model.setError("Too many songs in a row. This one starts in a moment.");});break;
        case CSpotEventType::LOAD_FAILED:
            if(auto code=std::get_if<int>(&e.data)){
                logLine("playback load failed code=%d",*code);
                r.whenHeard([&r,text=*code==SpotifyTrack::Unavailable?std::string("This song is not available. Press R for the next."):
                    *code==SpotifyTrack::Refused?"No songs for this account: it is not Premium, or too new for this player.":*code<0?"Audio stream failed. Press Start to retry.":"Audio key refused ("+std::to_string(*code)+"). Press Start to retry."]{r.model.setLoading(false);r.model.setError(text);});
            }break;
        default:break;
        }
    });
    mercury->reconnectedCallback=[&r,player]{player->subscribe();r.command([](SpircController &p){p.reloadAfterReconnect();});};
    {std::lock_guard<std::mutex> g(r.commandsMutex);r.link=mercury;}
    logLine("cspot ready");
    r.net.start();r.connect.start(deviceId);r.status=3;
    setTaskPriority(TaskPriority::Control);
    uint64_t looked=0,well=nowMicros();
    for(;;){
        if(uint64_t now=nowMicros();now-looked>500000){
            looked=now;int trouble=!network_up()?NoWifi:mercury->isConnected()?None:mercury->refused()?Refused:NoSpotify;
            if(!trouble)well=now;
            r.trouble=now-well>2000000?trouble:None;
        }
        try{
            std::deque<Command> cmds;
            {std::lock_guard<std::mutex> g(r.commandsMutex);cmds.swap(r.commands);}
            for(auto &c:cmds){
                uint64_t began=nowMicros();
                try{c.run(*player);}catch(const std::exception &e){logLine("command: %s",e.what());}
                uint64_t done=nowMicros();
                if(done-c.at>200000)logLine("a button waited %u ms and took %u ms",unsigned((began-c.at)/1000),unsigned((done-began)/1000));
            }
            player->update();
            // Until a button, an answer from Spotify or the end of a song.
            mercury->updateQueue(50);
        }catch(const std::exception &e){logLine("player: %s",e.what());sceKernelDelayThread(10000);}
    }
}
