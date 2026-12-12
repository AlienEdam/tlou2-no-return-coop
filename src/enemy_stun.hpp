#pragma once
#include "guest_hit_owners.hpp"
#include "perception_native.hpp"
#include "awareness_state.hpp"
#include <array>
#include <cmath>
#include <string_view>
#include <mutex>
#include <sstream>

namespace standalone::enemy_stun {
using Id=std::uint64_t;
using Stun=r20_awareness::Stun;
using Actor=guest_combat::Actor;
using Target=r20_awareness::Target;
using Pin=encounter_start_pin::Target;
inline constexpr Pin HostStunned{"npc-is-stunned?",0x640210,40,0x44e4694bb180d3a9ULL};
inline constexpr Pin Exists{"fact-exists?",0x210a0e0,40,0x2924bc0e67b15154ULL};
inline constexpr Pin Dictionary{"fact-get-dictionary",0x210a370,40,0x99c73c77bfa18dd3ULL};
inline constexpr Pin Lookup{"fact-lookup-bool",0x210a850,40,0x703ba068e54e8742ULL};
inline constexpr Pin Box{"new-boxed-value",0xd52500,40,0x2170a839ff9fc9ebULL};
inline constexpr Pin Set{"fact-set",0x210b190,40,0x93786485018948d5ULL};
inline constexpr std::array Pins{HostStunned,Exists,Dictionary,Lookup,Box,Set};
inline constexpr Id RemoteFact=0x821e14d325402eb1ULL;

inline Stun Boolean(Id value){return value==0?Stun::Clear:value==1?Stun::Active:Stun::Unknown;}
template<class Game> Stun ReadHost(Game& game,Id id){
    Id value{};
    return id&&r17_perception::Query(game,HostStunned,{id},value)?Boolean(value):Stun::Unknown;
}
template<class Game> struct Facts {
    Game& game;
    static bool Same(const Actor& actor){
        return actor.id&&actor.Matches(native_join::native::Resolve(actor.handle));
    }
    Stun Read(const Actor& actor){
        Id dictionary{},exists{},value{};
        if(!Same(actor)||!r17_perception::Query(game,Dictionary,{actor.id},dictionary)||!dictionary||
           !r17_perception::Query(game,Exists,{actor.id,RemoteFact},exists)||exists>1)return Stun::Unknown;
        if(!exists)return Stun::Clear;
        return r17_perception::Query(game,Lookup,{dictionary,RemoteFact,0},value)?Boolean(value):Stun::Unknown;
    }
    template<class Current> bool Write(const Actor& actor,bool active,Current current){
        Id boxed{},ignored{};
        // The stock melee-fact-set-bool script passes a boxed type-1 boolean as its third argument.
        return Same(actor)&&current()&&r17_perception::Query(game,Box,{1,Id(active)},boxed)&&boxed&&
            Same(actor)&&current()&&r17_perception::Query(game,Set,{actor.id,RemoteFact,boxed},ignored);
    }
};

struct Subject {
    Target target{};Id hostBoot{},guestBoot{};std::uint32_t run{},encounter{},generation{};
    bool operator==(const Subject&)const=default;
};
inline Subject SubjectOf(const Target& target,const nr_enemy::Link& link,unsigned generation=0){
    return {target,link.hostBoot,link.joinBoot,link.run,link.encounter,generation};
}
struct Note {Subject subject{};const char* event{};Id tick{},wire{},move{};unsigned queued{};Id controllerMove{};unsigned controllerGeneration{};Actor readbackActor{};};
class Journal {
    std::mutex mutex_;std::array<Note,64> notes_{};Id total_{};
public:
    void Put(const Subject& subject,const char* event,Id wire=0,Id move=0,unsigned queued=0,Id controllerMove=0,unsigned controllerGeneration=0,Actor readbackActor={}){
        std::lock_guard guard(mutex_);notes_[total_++%notes_.size()]={subject,event,GetTickCount64(),wire,move,queued,controllerMove,controllerGeneration,readbackActor};
    }
    // On an unbound press, identify only the most recent guest fact transition in this room.
    // Its tick describes a historical readback. A later clear or cleanup invalidates it.
    std::optional<Note> TryLastGuestReadback(const Subject& room){
        std::unique_lock guard(mutex_,std::try_to_lock);
        if(!guard)return {};
        const auto retained=(std::min)(total_,Id(notes_.size()));
        for(Id i=0;i<retained;++i){
            const auto& n=notes_[(total_-i-1)%notes_.size()];const auto& s=n.subject;
            if(s.hostBoot!=room.hostBoot||s.guestBoot!=room.guestBoot||s.run!=room.run||s.encounter!=room.encounter)continue;
            if(std::string_view(n.event)=="guest-stun-readback"&&n.readbackActor.id&&
               n.readbackActor.id==s.target.guestId&&n.readbackActor.handle.generation==s.generation)return n;
            break;
        }
        return {};
    }
    Id LastHostClear(const Subject& subject){
        if(!subject.generation)return 0;
        std::lock_guard guard(mutex_);
        const auto count=(std::min)(total_,Id(notes_.size()));
        for(Id i=0;i<count;++i){
            const auto& n=notes_[(total_-1-i)%notes_.size()];
            if(n.subject==subject)return std::string_view(n.event)=="host-cleared"?n.tick:0;
        }
        return 0;
    }
    std::string Json(){
        std::array<Note,64> notes{};Id end{};
        {std::lock_guard guard(mutex_);notes=notes_;end=total_;}
        std::ostringstream out;out<<"{\"total\":"<<end<<",\"history\":[";
        const Id first=end>notes.size()?end-notes.size():0;
        for(Id i=first;i<end;++i){
            const auto& n=notes[i%notes.size()];const auto& s=n.subject;
            if(i!=first)out<<',';
            out<<"{\"hostBoot\":"<<s.hostBoot<<",\"guestBoot\":"<<s.guestBoot<<",\"run\":"<<s.run
               <<",\"encounter\":"<<s.encounter<<",\"spawner\":"<<s.target.spawner<<",\"occurrence\":"<<s.target.ordinal
               <<",\"generation\":"<<s.generation<<",\"tick\":"<<n.tick<<",\"wire\":"<<n.wire
               <<",\"hostControllerMove\":"<<n.controllerMove<<",\"hostControllerGeneration\":"<<n.controllerGeneration<<",\"move\":"<<n.move<<",\"queuedBytes\":"<<n.queued<<",\"hostId\":"<<s.target.hostId<<",\"guestId\":"<<s.target.guestId<<",\"event\":\""<<n.event<<"\"}";
        }
        return out.str()+"]}";
    }
};
inline Journal journal;
inline Journal meleeInputs,signedActions;

// The victim's native read and its own last clear use one clock. The attacker's
// observed press is joined offline by signed wire and the send/ack bracket.
inline const char* StrikeWindow(Stun state,Id arrival,Id lastClear,double oneWay){
    if(state==Stun::Active)return "active at native read";
    if(state!=Stun::Clear||!arrival||!lastClear||!std::isfinite(oneWay)||oneWay<0)return "stun window unmeasured";
    if(arrival<lastClear)return "arrival preceded observed clear";
    // Twelve Weeks SHIV_STUN_GRACE is 0.5 seconds beyond the peer's playout.
    return static_cast<double>(arrival-lastClear)<=oneWay+500.0?"inside post-stun window":"outside post-stun window";
}
class StrikeTiming {
    struct Sample {Subject who;Id episode,wire,move,arrival,read,clear;Stun state;double oneWay;};
    std::mutex mutex_;
    std::array<Sample,64> samples_{};
    Id total_{};
public:
    void Record(const Subject& who,Id episode,Id wire,Id move,Id arrival,Id read,Stun state,Id clear,double oneWay){
        std::lock_guard guard(mutex_);
        samples_[total_++%samples_.size()]={who,episode,wire,move,arrival,read,clear,state,
            std::isfinite(oneWay)&&oneWay>=0?oneWay:-1.0};
    }
    std::string Json(){
        decltype(samples_) rows;Id end;
        {std::lock_guard guard(mutex_);rows=samples_;end=total_;}
        std::ostringstream out;out<<"{\"total\":"<<end<<",\"graceMs\":500,\"arrivals\":[";
        const auto first=end>rows.size()?end-rows.size():0;
        for(auto i=first;i<end;++i){
            const auto& r=rows[i%rows.size()];const auto& s=r.who;if(i!=first)out<<',';
            out<<"{\"hostBoot\":"<<s.hostBoot<<",\"guestBoot\":"<<s.guestBoot<<",\"run\":"<<s.run
               <<",\"encounter\":"<<s.encounter<<",\"spawner\":"<<s.target.spawner<<",\"occurrence\":"<<s.target.ordinal
               <<",\"hostId\":"<<s.target.hostId<<",\"guestId\":"<<s.target.guestId<<",\"generation\":"<<s.generation
               <<",\"episode\":"<<r.episode<<",\"wire\":"<<r.wire<<",\"move\":"<<r.move<<",\"arrival\":"<<r.arrival
               <<",\"nativeReadTick\":"<<r.read<<",\"lastObservedClear\":"<<r.clear<<",\"oneWayMs\":"<<r.oneWay
               <<",\"window\":\""<<StrikeWindow(r.state,r.arrival,r.clear,r.oneWay)<<"\"}";
        }
        return out.str()+"]}";
    }
};
inline StrikeTiming strikeTiming;
struct ButtonEdge {
    Id scope{},actor{};bool known{},down{};
    bool Rise(Id epoch,Id physical,bool pressed){
        if(scope!=epoch||actor!=physical){scope=epoch;actor=physical;known=false;}
        const bool edge=known&&pressed&&!down;
        down=pressed;known=true;return edge;
    }
};

struct Lease {Actor actor{};Subject subject{};Id scope{},origin{},until{};};
class GuestFacts {
    std::array<Lease,r20_awareness::Capacity> leases_{};
    template<class Api,class Log> static bool Release(Lease& lease,Api& api,Log& log,bool hostCleared=false){
        if(!lease.actor.id)return true;
        if(!api.Same(lease.actor)){lease={};return true;} // this physical actor is gone
        auto value=api.Read(lease.actor);
        if(value==Stun::Active){
            api.Write(lease.actor,false,[&]{return api.Same(lease.actor);});
            value=api.Read(lease.actor);
        }
        if(value!=Stun::Clear)return false;
        log(lease.subject,hostCleared?"guest-clear-readback":"guest-cleanup-readback");lease={};return true;
    }
public:
    bool Pending()const{
        return std::any_of(leases_.begin(),leases_.end(),[](const auto& lease){return lease.actor.id!=0;});
    }
    void Retire(unsigned index){if(index<leases_.size())leases_[index].until=0;}
    template<class Api,class Log> void Sweep(Id scope,Id now,bool guest,Api& api,Log log){
        for(auto& lease:leases_)
            if(lease.actor.id&&(!guest||lease.scope!=scope||lease.until<=now))Release(lease,api,log);
    }
    template<class Api,class Current,class Log> void Follow(unsigned index,Id scope,const Subject& subject,
        const Actor& actor,const r20_awareness::State* state,Id now,Api& api,Current current,Log log){
        if(index>=leases_.size()||!actor.id)return;
        auto& lease=leases_[index];
        if(lease.actor.id&&(lease.actor!=actor||lease.subject!=subject||lease.scope!=scope||
            (state&&state->origin!=lease.origin))){
            lease.until=0;
            if(!Release(lease,api,log))return;
        }
        if(!state||!state->origin||state->expiresAt<=now||state->stun==Stun::Unknown||!current())return;
        if(state->stun==Stun::Clear){
            if(lease.actor.id){lease.until=0;Release(lease,api,log,true);}
            return;
        }
        // Don't take ownership of an already-set fact. Only our earlier write permits a later clear.
        if(!api.Same(actor))return;
        const auto before=api.Read(actor);
        if(before==Stun::Unknown||!current())return;
        if(before==Stun::Active){if(lease.actor.id)lease.until=state->expiresAt;return;}
        for(unsigned i=0;i<leases_.size();++i)
            if(i!=index&&leases_[i].actor==actor)return;
        lease={actor,subject,scope,state->origin,state->expiresAt};
        api.Write(actor,true,current);
        const auto after=api.Read(actor);
        if(after==Stun::Active)log(subject,"guest-stun-readback");
        else if(after==Stun::Clear)lease={};
        // A failed readback could follow a successful write. Keep responsibility for cleanup.
    }
};
inline GuestFacts guestFacts;
}
