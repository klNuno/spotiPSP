#include <PlayerState.h>
#include <BellLogger.h>
#include <cassert>
#include <fstream>
#include <iterator>
#include <cstdio>
std::shared_ptr<ConfigJSON> configMan;
char deviceId[]="test-device";
class QuietLogger:public bell::AbstractLogger{
public:
 void debug(const char*,int,const char*,const char*,...)override{}
 void info(const char*,int,const char*,const char*,...)override{}
 void error(const char*,int,const char*,const char*,...)override{}
};
static std::vector<uint8_t> read(const char *path){std::ifstream f(path,std::ios::binary);assert(f);return {std::istreambuf_iterator<char>(f),{}};}
int main(int argc,char **argv){
    bell::bellGlobalLogger=std::make_shared<QuietLogger>();
    configMan=std::make_shared<ConfigJSON>("",nullptr);
    auto clock=std::make_shared<TimeProvider>();
    PlayerState state(clock);
    if(argc==1){
        // Connect transfer may omit context_uri and per-track uri/context.
        state.remoteFrame.has_state=true;
        auto &remote=state.remoteFrame.state;
        remote.track_count=30;remote.track=static_cast<TrackRef*>(calloc(30,sizeof(TrackRef)));
        for(unsigned i=0;i<30;i++)remote.track[i].gid=vectorToPbArray(std::vector<uint8_t>(16,i));
        for(int i=0;i<100;i++){
            state.updateTracks();
            assert(state.innerFrame.state.context_uri!=nullptr);
            assert(state.innerFrame.state.context_uri[0]=='\0');
            assert(state.innerFrame.state.track_count==30);
            assert(state.innerFrame.state.track[0].gid!=remote.track[0].gid);
            assert(state.getCurrentTrack()->gid.size()==16);
            assert(!state.encodeCurrentFrame(MessageType_kMessageTypeNotify).empty());
        }
    }
    {
        auto &s=state.innerFrame.state;auto next=[&](unsigned at,bool repeat,bool wrap){s.playing_track_index=at;s.repeat=repeat;auto t=state.following(wrap);return t?int(t-s.track):-1;};
        assert(next(3,false,false)==4&&next(3,true,false)==3);
        assert(next(29,false,false)==-1&&next(29,false,true)==0);
        assert(state.following(false,true)==nullptr);s.playing_track_index=3;s.repeat=true;assert(state.following(false,true)==s.track+4);
        assert(state.nextTrack()&&s.playing_track_index==3);
        assert(state.nextTrack(true)&&s.playing_track_index==4&&s.repeat);
        s.playing_track_index=29;assert(!state.nextTrack(true)&&s.playing_track_index==0&&s.repeat);
        s.repeat=false;s.playing_track_index=0;
    }
    if(argc==3){
        auto before=read(argv[1]),load=read(argv[2]);
        pb_release(Frame_fields,&state.innerFrame);state.innerFrame={};
        pbDecode(state.innerFrame,Frame_fields,before);pbDecode(state.remoteFrame,Frame_fields,load);
        for(int i=0;i<100;i++){
            state.updateTracks();auto current=state.getCurrentTrack();
            auto encoded=state.encodeCurrentFrame(MessageType_kMessageTypeNotify);assert(!encoded.empty());
        }
    }
    puts("PASS: player state replay");
}
