#pragma once
#include "Songs.h"
#include <algorithm>
#include <cstdint>
#include <vector>
// Which songs are in Liked Songs, and the presses on their hearts: shown at
// once, sent one after another, taken back when the request fails. GUI thread
// only.
class Likes {
public:
    enum Outcome { Done, Again, Failed };
    // Until the list was read once, nobody knows what a heart should look like.
    bool known() const {return known_;}
    bool has(const SongId &id) const {return std::binary_search(ids_.begin(),ids_.end(),id);}
    size_t size() const {return ids_.size();}
    // The list as Spotify or the memory stick has it.
    void set(const std::vector<Song> &songs){
        ids_.resize(songs.size());for(size_t i=0;i<songs.size();i++)ids_[i]=songs[i].id;
        std::sort(ids_.begin(),ids_.end());known_=true;
        for(auto &p:presses_)show(p.id,p.wanted);
    }
    // True if a request has to leave: none is on its way for this song.
    bool press(const SongId &id,bool on,uint32_t added){
        show(id,on);
        auto p=find(id);
        if(p==presses_.end()){presses_.push_back({id,on,on,!on,true,added,0});return true;}
        p->wanted=on;p->added=added;if(p->busy)return false;
        p->busy=true;p->sent=on;return true;
    }
    // The answer to it. Again: he pressed once more meanwhile, `sent` says what to ask for.
    Outcome answer(const SongId &id,bool ok,uint64_t now){
        auto p=find(id);if(p==presses_.end())return Done;
        p->busy=false;if(ok){p->there=p->sent;p->at=now;}
        if(p->wanted==p->there)return Done;
        if(ok){p->sent=p->wanted;p->busy=true;return Again;}
        p->wanted=p->there;show(id,p->there);return Failed;
    }
    // A list asked for at `began` may lack what was accepted since, or just before.
    // True if it did.
    bool correct(std::vector<Song> &songs,uint64_t began){
        bool lacked=false;
        for(auto p=presses_.begin();p!=presses_.end();){
            if(p->at&&p->at+Settles>=began)lacked|=change(songs,p->id,p->there,p->added);
            else if(!p->busy){p=presses_.erase(p);continue;}
            ++p;
        }
        return lacked;
    }
    // The last one added comes first. True if the list was another one.
    static bool change(std::vector<Song> &songs,const SongId &id,bool on,uint32_t added){
        auto at=std::find_if(songs.begin(),songs.end(),[&](const Song &s){return s.id==id;});
        if(on==(at!=songs.end())||(on&&songs.size()>=Rows::Most))return false;
        if(on)songs.insert(songs.begin(),{id,added});
        else songs.erase(std::remove_if(at,songs.end(),[&](const Song &s){return s.id==id;}),songs.end());
        return true;
    }
private:
    static constexpr uint64_t Settles=60000000;
    struct Press { SongId id;bool wanted,sent,there,busy;uint32_t added;uint64_t at; };
    std::vector<SongId> ids_;std::vector<Press> presses_;bool known_=false;
    std::vector<Press>::iterator find(const SongId &id){return std::find_if(presses_.begin(),presses_.end(),[&](const Press &p){return p.id==id;});}
    void show(const SongId &id,bool on){
        auto at=std::lower_bound(ids_.begin(),ids_.end(),id);bool here=at!=ids_.end()&&*at==id;
        if(on==here)return;
        if(on)ids_.insert(at,id);else ids_.erase(at);
    }
};
