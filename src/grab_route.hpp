// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "grab_replay.hpp"
#include "bystander_pair.hpp"
namespace standalone::grab_replay {
// Serialized VM only. Once a victim stage has gone out on the ordinary
// channel, it cannot be selected a second time by a later injury callback.
// Refuse ambiguity (including capacity exhaustion) until scope change.
struct Publications {
    struct Entry {
        Id enemy{};
        victim_roots::Lineage step{};
        std::array<Id,2> clips{};
        bool operator==(const Entry&)const=default;
    };
    Id scope{};
    std::array<Entry,512> rows{};
    unsigned count{};
    bool full{};
    void Sent(Id room,Entry e){
        if(scope!=room){scope=room;count=0;full=false;}
        if(count&&rows[count-1]==e)return;
        if(count==rows.size()){full=true;return;}
        rows[count++]=e;
    }
    bool Available(Id room,const Cast& c)const{
        if(room!=scope)return true;
        if(full)return false;
        for(unsigned i=0;i<count;++i){
            const auto& e=rows[i];
            if(e.enemy!=c.move.ownerEnemy)continue;
            if(e.step.Valid()&&c.lineage.Valid()&&e.step!=c.lineage)continue;
            if(e.clips[0]==c.move.clips[0]||e.clips[1]==c.move.clips[1])return false;
        }
        return true;
    }
};
// One signed action number denotes an opening or a verified stock successor
// for this occurrence. Never promote controller evidence to a command.
// Actor handles are local. Bind them to the signed action separately on
// each seat. An action allocation can disappear while both actors stay put.
struct GrabActors {
    Id player{},infected{};
    unsigned playerGeneration{},infectedGeneration{};
    bool operator==(const GrabActors&)const=default;
    explicit operator bool()const{return player&&infected&&playerGeneration&&infectedGeneration;}
};
inline GrabActors Handles(const auto& player,const auto& infected){
    return {player.slot,infected.slot,player.generation,infected.generation};
}
struct GrabStep {
    victim_roots::Lineage lineage{};
    Id action{};
    bystander::Target target{};
    GrabActors actors{};
    bool idle{};
    Id Observe(const bystander::Target& occurrence,const victim_roots::Lineage& next,Id wire,GrabActors pair){
        if(!pair||!occurrence)return action;
        if(target!=occurrence||actors!=pair){*this={};target=occurrence;actors=pair;}
        const bool newGrab=idle&&lineage.Valid()&&next.Valid()&&(lineage.id!=next.id||lineage.context!=next.context);
        if(next.Valid())idle=false;
        if(!action||newGrab||victim_roots::Follows(next,lineage)){
            action=wire;
            lineage=next;
        }else if(!lineage.Valid()&&next.Valid())lineage=next;
        return action;
    }
};
inline constexpr Id ControlGraceMs=150;
// The first missed read starts the clock. Repeated misses cannot move it.
struct ControlGap {
    Id until{};
    void Miss(Id now){if(!until)until=now+ControlGraceMs;}
    bool Expired(Id now)const{return until&&now>=until;}
};
struct Receiver {
    Id scope{},through{},unclean{},issued{},denied{},boundAction{};
    GrabActors actors{};
    // Command ownership outlives every draw. Keep the original clips even
    // after the draw is gone, but never retain their sampled poses here.
    struct Position {
        bystander::Target target{};
        std::array<Id,2> clips{};
        Id stage{},seen{},blocked{};
        bool stream{},closed{};
    } position{};
    bool Live(Id room,const bystander::Stage& s)const{
        return scope==room&&issued&&issued==s.action&&boundAction==s.action&&
            position.target==s.target&&!Retired(room,s.action);
    }
    void Seen(Id room,const bystander::Stage& s,Id wire){
        if(Live(room,s))position.seen=(std::max)(position.seen,wire);
    }
    void RejectPacket(Id room,const bystander::Stage& s,Id wire){
        if(!Live(room,s))return;
        Seen(room,s,wire);
        position.blocked=position.seen;
    }
    void KeepPosition(Id room,const bystander::Stage& s,Id wire){
        if(!Live(room,s))return;
        RejectPacket(room,s,wire);
        position.stage=(std::max)(position.stage,s.stage);
    }
    bool StreamInstead(Id room,const bystander::Stage& s)const{
        return Live(room,s)&&(position.stream||position.clips!=s.clips);
    }
    bool ResumeReference(Id room,const bystander::Stage& s,Id wire)const{
        return Live(room,s)&&position.blocked&&wire>position.blocked&&s.stage>=position.stage&&
            !position.stream&&position.clips==s.clips;
    }
    void CloseReference(Id room,const bystander::Frame& end){
        if(end.released&&Live(room,end.move)&&end.sequence>position.seen&&end.move.stage>=position.stage)
            position.closed=true;
    }
    void Deny(Id room,Id action){Select(room);denied=action;}
    bool Bind(Id room,Id action,GrabActors pair){
        if(!pair||!action)return false;
        Select(room);
        if(action==denied||action<boundAction)return false;
        if(action==boundAction&&actors!=pair){Deny(room,action);return false;}
        actors=pair;boundAction=action;return true;
    }
    bool Owns(Id room,Id action,GrabActors pair)const{
        return scope!=room||boundAction!=action||actors==pair;
    }
    void Select(Id room){if(scope!=room)*this={room};}
    void Retire(Id room,Id sequence){Select(room);through=(std::max)(through,sequence);}
    bool Retired(Id room,Id sequence)const{
        return scope==room&&(sequence<=through||sequence==denied||(sequence==issued&&position.closed));
    }
    // The owner allocates serials across all occurrences in this direction.
    bool Available(Id room,const bystander::Stage& s)const{
        return s.action&&(scope!=room||(s.action>through&&s.action>issued&&s.action!=denied));
    }
    bool Claim(Id room,const bystander::Stage& s,Id wire=0){
        if(!Available(room,s))return false;
        Select(room);issued=s.action;
        position={s.target,s.clips,s.stage,wire};
        return true;
    }
    void FailedRelease(Id room){Select(room);unclean=room;}
    bool Clean(Id room)const{return room&&unclean!=room;}
};
inline bool EndsGrab(const bystander::Frame& end,Id scope,Id room,const bystander::Stage& held,Id wire){
    const auto& s=end.move;
    return end.released&&!s.victim&&!held.victim&&room==scope&&scope&&wire&&wire<end.sequence&&
        held.action==s.action&&held.target==s.target&&held.stage<=s.stage;
}
inline Publications publications;
inline Receiver receiver;
// Capability can arrive after the first ordinary packet. Start accounting
// must already be active then, but the off switch keeps stock playback.
inline Receiver* OrdinaryGrab(const bystander::Stage& stage,bool rescue=false){
    return enabled&&!rescue&&!stage.victim?&receiver:nullptr;
}
}
