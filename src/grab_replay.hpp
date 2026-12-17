// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <span>
#include <sstream>
#include "local_observation_time.hpp"

namespace standalone::grab_replay {
using Id=std::uint64_t;
inline bool enabled{};
inline constexpr unsigned Capability=0xc1;
inline std::atomic<Id> peerScope{};
inline bool Shared(Id scope){return enabled&&scope&&peerScope.load()==scope;}
constexpr unsigned MarginMs=180,AcquireMs=450;
enum class End : unsigned char { None, Complete, Bound, Kill, Stun, Disconnect, Travel, Replaced, Missing, Failed, OtherDown, Stale };
inline const char* Reason(End e){
    constexpr const char* names[]{"playing","complete","clip bound","attacker killed","attacker stunned","disconnect",
        "travel","cast changed","missing clip or alignment","play declined","second patient","stale"};
    return names[static_cast<unsigned>(e)];
}
// The player's clip is always first. Only occurrence keys and stock IDs cross the wire.
struct Move {
    Id action{},spawner{},ownerEnemy{},otherEnemy{};
    std::array<Id,2> clips{};
    std::uint16_t occurrence{};
    bool Valid()const{return action&&spawner&&ownerEnemy&&otherEnemy&&clips[0]&&clips[1]&&clips[0]!=clips[1];}
    bool operator==(const Move&)const=default;
};
struct Cast {
    Move move{};
    Id playerSlot{},enemySlot{};
    unsigned playerGeneration{},enemyGeneration{};
};
struct Cue {
    Move move{};
    Id episode{};
    unsigned length{},elapsed{};
    End end{};
    bool Active()const{return episode&&end==End::None;}
    bool Valid()const{
        if(!episode||end>End::Stale)return false;
        if(end!=End::None)return move==Move{}&&!length&&!elapsed;
        return move.Valid()&&(length?length>200&&length<=30000&&elapsed<length+MarginMs:elapsed<AcquireMs);
    }
};
struct Request {
    Cue cue{};
    Cast cast{};
    Id scope{},binding{},received{};
    bool local{};
    bool Same(const Request& b)const{
        return local==b.local&&scope==b.scope&&binding==b.binding&&cue.episode==b.cue.episode&&cue.move==b.cue.move;
    }
};
inline bool (*capture)(Id scope,bool host,Id playerSlot,Id playerId,unsigned generation,Cast&){};
// Signed extension of the rescue heartbeat. It shares the existing serial,
// binding, body incarnations, episode ordering and signature with the down.
constexpr size_t Extra=6*8+2+8+1+8;
template<class Bytes> void Write(Bytes bytes,const Cue& cue){
    size_t p{};
    const auto put=[&](Id v,unsigned n){for(unsigned i=0;i<n;++i)bytes[p++]=static_cast<std::uint8_t>(v>>(8*i));};
    const auto& m=cue.move;
    for(auto v:{m.action,m.spawner,m.ownerEnemy,m.otherEnemy,m.clips[0],m.clips[1]})put(v,8);
    put(m.occurrence,2);put(cue.length,4);put(cue.elapsed,4);put(static_cast<unsigned>(cue.end),1);put(cue.episode,8);
}
inline bool Read(std::span<const std::uint8_t> bytes,Cue& cue){
    if(bytes.size()!=Extra)return false;
    size_t p{};
    const auto get=[&](unsigned n){Id v{};for(unsigned i=0;i<n;++i)v|=Id{bytes[p++]}<<(8*i);return v;};
    auto& m=cue.move;
    for(auto* v:{&m.action,&m.spawner,&m.ownerEnemy,&m.otherEnemy,&m.clips[0],&m.clips[1]})*v=get(8);
    m.occurrence=static_cast<std::uint16_t>(get(2));
    cue.length=static_cast<unsigned>(get(4));cue.elapsed=static_cast<unsigned>(get(4));
    cue.end=static_cast<End>(get(1));cue.episode=get(8);return cue.Valid();
}
enum class Event { Detected, Start, End };
struct Row {
    Id at{},episode{},scope{};
    Move move{};
    unsigned length{},offset{};
    Event event{};
    End reason{};
    bool local{};
};
inline std::array<std::atomic<Row>,32> history{};
inline std::atomic<unsigned> written{};
inline void Note(Id now,const Request& r,Event event,End why=End::None,unsigned length=0,unsigned offset=0){
    history[written.fetch_add(1)%history.size()].store({now,r.cue.episode,r.scope,r.cue.move,length,offset,event,why,r.local});
}
inline std::string Status(){
    std::ostringstream out;out<<"[";bool first=true;
    const auto count=written.load();
    for(auto i=count-(std::min)(count,static_cast<unsigned>(history.size()));i<count;++i){
        const auto r=history[i%history.size()].load();if(!r.episode)continue;
        if(!first)out<<',';
        first=false;
        out<<"{\"at\":"<<r.at<<",\"scope\":"<<r.scope<<",\"episode\":"<<r.episode<<",\"localVictim\":"<<r.local
           <<",\"event\":\""<<(r.event==Event::Start?"start":r.event==Event::End?"end":"detected")
           <<"\",\"reason\":\""<<(r.event==Event::End?Reason(r.reason):"")<<"\",\"action\":"<<r.move.action
           <<",\"spawner\":"<<r.move.spawner<<",\"occurrence\":"<<r.move.occurrence<<",\"ownerEnemy\":"<<r.move.ownerEnemy
           <<",\"otherEnemy\":"<<r.move.otherEnemy<<",\"victimClip\":"<<r.move.clips[0]<<",\"attackerClip\":"<<r.move.clips[1]
           <<",\"lengthMs\":"<<r.length<<",\"offsetMs\":"<<r.offset<<"}";
    }
    return out.str()+"]";
}
struct Window {
    Cast cast{};
    Id episode{},detected{},started{};
    unsigned length{};
    End end{};
    bool Active()const{return episode&&end==End::None;}
    Id Limit()const{return started?started+length+MarginMs:detected+AcquireMs;}
    Id Finish(Id now,End why){
        if(!Active())return 0;
        end=why;
        return LocalObservationAge((std::min)(now,Limit()),detected);
    }
    Cue Packet(Id now)const{
        if(!Active())return {{},episode,0,0,end};
        return {cast.move,episode,length,static_cast<unsigned>(LocalObservationAge(now,started?started:detected)),End::None};
    }
};
// A role is issued once. A disappearing layer cannot restart a short role or
// extend the original deadline. Stock duration, never an enemy-specific timer.
struct Playback {
    Request request{};
    Id deadline{};
    unsigned mask{},ended{};
    std::array<float,2> seconds{};
    unsigned Length()const{return static_cast<unsigned>(std::ceil(1000.f*(std::max)(seconds[0],seconds[1])));}
    template<class Play> End Begin(Id now,Id delay,Play play){
        for(float d:seconds)if(!(d>.2f&&d<30.f))return End::Missing;
        const auto span=request.local?Length():(std::min)(Length(),request.cue.length);
        if(delay>=span)return End::Stale;
        deadline=now+span+MarginMs-delay;
        for(unsigned i=0;i<2;++i){
            const float at=(std::min)(1.f,static_cast<float>(delay)*.001f/seconds[i]);
            if(!play(i,at))return End::Failed;
            mask|=1u<<i;
        }
        return End::None;
    }
    template<class Phase> End Poll(Id now,Phase phase){
        if(now>=deadline)return End::Bound;
        for(unsigned i=0;i<2;++i)if(!(ended&(1u<<i))){
            const auto p=phase(i);
            if(p&&*p>=1.f)ended|=1u<<i;
        }
        return ended==3?End::Complete:End::None;
    }
    template<class Fade> void Stop(Fade fade){
        const auto old=mask;mask=0;
        for(unsigned i=0;i<2;++i)if(old&(1u<<i))fade(i);
    }
};

// The VM alone issues presentation calls. A signed repeat updates the age
// but cannot start another pair. The owner alone decides when rescue opens.
struct Driver {
    Playback play{};
    template<class Api,class Channel> void Stop(Api& api,Channel& channel,Id now,End why){
        if(!play.request.cue.episode)return;
        channel.StopVisual(play.request,now,why);
        play.Stop([&](unsigned i){api.Fade(i,play.request);});
        if(!play.request.local)Note(now,play.request,Event::End,why,play.Length());
        play={};
    }
    template<class Api,class Channel> bool Tick(Api& api,Channel& channel,Id now,Id transit,End interrupt=End::None){
        End reason{};
        const auto next=channel.Visual(now,reason);
        if(play.request.cue.episode&&!play.request.Same(next)){
            Stop(api,channel,now,interrupt!=End::None?interrupt:reason==End::None?End::Replaced:reason);
        }
        if(!next.cue.Active())return false;
        if(!play.request.cue.episode){
            play.request=next;
            if(!next.local)Note(now,next,Event::Detected);
        }
        if(interrupt==End::None)interrupt=api.Check(next,play.mask!=0);
        if(interrupt!=End::None){Stop(api,channel,now,interrupt);return false;}
        if(play.mask){
            const auto result=play.Poll(now,[&](unsigned i){return api.Phase(i,next);});
            if(result==End::None||(!next.local&&result==End::Complete))return true;
            Stop(api,channel,now,result);return false;
        }
        const Id delay=next.local?0:next.cue.elapsed+transit+LocalObservationAge(now,next.received);
        if(!next.local&&!next.cue.length){
            if(delay<AcquireMs)return true;
            Stop(api,channel,now,End::Stale);return false;
        }
        if(!api.Prepare(next,play.seconds,delay)){
            if((next.local?next.cue.elapsed:delay)<AcquireMs)return true;
            Stop(api,channel,now,End::Missing);return false;
        }
        const auto started=play.Begin(now,delay,[&](unsigned i,float phase){return api.Play(i,next,phase);});
        if(started!=End::None){Stop(api,channel,now,started);return false;}
        if(next.local&&!channel.StartVisual(next,now,play.Length())){
            Stop(api,channel,now,End::Replaced);return false;
        }
        Note(now,next,Event::Start,End::None,play.Length(),static_cast<unsigned>(delay));return true;
    }
};
inline Request occupied{};
inline bool presenting{}; // serialized VM only
inline bool (*service)(void*,End){};
}
