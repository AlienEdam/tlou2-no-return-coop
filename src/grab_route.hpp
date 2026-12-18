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
// The signed allocation advances on a new stock step. Proof, placement,
// stage edges and retransmissions may all change within that allocation.
// Keep each infected clip spent even if another segment intervenes.
struct Receiver {
    Id scope{},through{},unclean{},allocation{};
    std::array<Id,32> issued{};
    unsigned count{};
    void Select(Id room){if(scope!=room)*this={room};}
    void Retire(Id room,Id sequence){Select(room);through=(std::max)(through,sequence);}
    bool Retired(Id room,Id sequence)const{return scope==room&&sequence<=through;}
    static Id Step(const bystander::Stage& s){return s.ticket.allocation?s.ticket.allocation:s.action;}
    bool Available(Id room,const bystander::Stage& s)const{
        if(scope!=room)return true;
        const Id step=Step(s);
        if(step<=through||step<allocation)return false;
        if(step!=allocation)return true;
        for(unsigned i=0;i<count;++i)if(issued[i]==s.clips[1])return false;
        return count<issued.size();
    }
    bool Claim(Id room,const bystander::Stage& s){
        Select(room);
        if(!Available(room,s))return false;
        const Id step=Step(s);
        if(step!=allocation){allocation=step;count=0;}
        issued[count++]=s.clips[1];return true;
    }
    void FailedRelease(Id room){Select(room);unclean=room;}
    bool Clean(Id room)const{return room&&unclean!=room;}
};
inline Publications publications;
inline Receiver receiver;
// Capability can arrive after the first ordinary packet. Start accounting
// must already be active then, but the off switch keeps stock playback.
inline Receiver* OrdinaryGrab(const bystander::Stage& stage,bool rescue=false){
    return enabled&&!rescue&&!stage.victim?&receiver:nullptr;
}
}
