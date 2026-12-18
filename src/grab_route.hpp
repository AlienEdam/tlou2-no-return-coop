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
struct GrabStep {
    victim_roots::Lineage lineage{};
    Id action{};
    bystander::Target target{};
    Id Observe(const bystander::Target& occurrence,const victim_roots::Lineage& next,Id wire){
        if(target!=occurrence){*this={};target=occurrence;}
        if(!action||victim_roots::Follows(next,lineage)){
            action=wire;
            lineage=next;
        }else if(!lineage.Valid()&&next.Valid())lineage=next;
        return action;
    }
};
struct Receiver {
    Id scope{},through{},unclean{},issued{};
    void Select(Id room){if(scope!=room)*this={room};}
    void Retire(Id room,Id sequence){Select(room);through=(std::max)(through,sequence);}
    bool Retired(Id room,Id sequence)const{return scope==room&&sequence<=through;}
    // The owner allocates serials across all occurrences in this direction.
    bool Available(Id room,const bystander::Stage& s)const{
        return s.action&&(scope!=room||(s.action>through&&s.action>issued));
    }
    bool Claim(Id room,const bystander::Stage& s){
        if(!Available(room,s))return false;
        Select(room);issued=s.action;
        return true;
    }
    void FailedRelease(Id room){Select(room);unclean=room;}
    bool Clean(Id room)const{return room&&unclean!=room;}
};
inline bool EndsGrab(const bystander::Frame& end,Id scope,Id room,const bystander::Stage& held,Id wire){
    const auto& s=end.move;
    return end.released&&!s.victim&&!held.victim&&room==scope&&scope&&wire&&wire<end.sequence&&
        held.action==s.action&&held.target==s.target&&held.stage<=s.stage&&
        held.ticket.generation==s.ticket.generation;
}
inline Publications publications;
inline Receiver receiver;
// Capability can arrive after the first ordinary packet. Start accounting
// must already be active then, but the off switch keeps stock playback.
inline Receiver* OrdinaryGrab(const bystander::Stage& stage,bool rescue=false){
    return enabled&&!rescue&&!stage.victim?&receiver:nullptr;
}
}
