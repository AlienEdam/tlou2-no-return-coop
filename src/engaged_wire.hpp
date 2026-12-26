#pragma once
#include "engaged_interrupt.hpp"
#include "fight_owner.hpp"
#include "stage_priority.hpp"
#include "lib/enemy/pose_wire.hpp"
#include <span>

namespace standalone::engaged {
using Bytes=std::span<const std::uint8_t>;
inline constexpr unsigned Header=37,EntryBytes=29,FightBytes=29,Mac=32;
inline bool Marker(Bytes b){return b.size()>=Header+Mac&&b[0]=='N'&&b[1]=='E'&&b[2]=='I'&&b[3]=='2';}
// The network publisher owns one sequence across transport callback types.
struct Publisher {Id priorScope{},sent{},sequence{},clearThrough{};};
inline Publisher publisher;
template<class Link,class Sign,class Tx,class Dead>
void Send(const Link& link,Id scope,Id now,Sign sign,Tx tx,Dead dead){
    auto& [priorScope,sent,sequence,clearThrough]=publisher;
    if(!link.host||!link.Fresh(now)||!scope||state.hostScope!=scope)return;
    if(scope==priorScope&&now>=sent&&now-sent<40)return;
    if(scope!=priorScope)clearThrough=0;
    priorScope=scope;sent=now;
    auto windows=state.Snapshot(scope,now);
    unsigned count=0;
    for(auto& w:windows)if(w.target){
        if(dead(w.target)){stage_priority::decisions.Released(scope,w.target);state.Death(scope,w.target);w={};}
        else ++count;
    }
    auto fights=fight_owner::book.Contested(scope,now);
    unsigned fighting=0;
    for(auto& f:fights)if(f.target){if(dead(f.target))f={};else ++fighting;}
    if(count||fighting)clearThrough=now+250;
    else if(!clearThrough||now>clearThrough)return;
    nr_enemy::pose::Out out;out.Put(0x3249454e,4);
    out.Put(link.hostBoot,8);out.Put(link.joinBoot,8);out.Put(link.run,4);out.Put(link.encounter,4);
    out.Put(++sequence,8);out.Put(count,1);
    for(const auto& w:windows)if(w.target){
        out.Put(w.target.spawner,8);out.Put(w.target.hostId,8);out.Put(w.target.guestId,8);out.Put(w.target.occurrence,2);
        out.Put(unsigned(w.ownerHost)|(unsigned(w.hold)<<1)|(unsigned(w.terminal)<<2)|(unsigned(w.committed)<<3),1);
        out.Put((std::min<Id>)(w.through-now,250),2);
    }
    out.Put(fighting,1);
    for(const auto& f:fights)if(f.target){
        out.Put(f.target.spawner,8);out.Put(f.target.hostId,8);out.Put(f.target.guestId,8);out.Put(f.target.occurrence,2);
        out.Put(unsigned(f.ownerHost),1);out.Put(f.through-now,2);
    }
    const auto mac=sign(Bytes(out.bytes));out.bytes.insert(out.bytes.end(),mac.begin(),mac.end());tx(Bytes(out.bytes));
}
template<class Link,class Verify>
bool Receive(Bytes bytes,const Link& link,Id scope,Id now,Verify verify){
    if(!Marker(bytes)||!scope||state.activeScope!=scope||link.host||!link.Fresh(now))return false;
    const auto payload=bytes.first(bytes.size()-Mac);
    const unsigned count=payload[Header-1];
    if(count>Capacity||payload.size()<=Header+count*EntryBytes||!verify(payload,bytes.last(Mac)))return false;
    nr_enemy::pose::In in{payload};in.Get(4);
    if(in.Get(8)!=link.hostBoot||in.Get(8)!=link.joinBoot||in.Get(4)!=link.run||in.Get(4)!=link.encounter)return false;
    const auto sequence=in.Get(8);in.Get(1);
    Windows windows{};
    for(unsigned i=0;i<count;++i){
        auto& w=windows[i];auto& t=w.target;
        t.spawner=in.Get(8);t.hostId=in.Get(8);t.guestId=in.Get(8);t.occurrence=static_cast<std::uint16_t>(in.Get(2));
        const auto flags=in.Get(1),remaining=in.Get(2);
        if(!t||flags>15||!remaining||remaining>250)return false;
        w.ownerHost=(flags&1)!=0;w.hold=(flags&2)!=0;w.terminal=(flags&4)!=0;w.committed=(flags&8)!=0;w.through=now+remaining;
    }
    fight_owner::Decisions fights{};
    const auto fighting=in.Get(1);
    if(fighting>fights.size()||payload.size()!=Header+count*EntryBytes+1+fighting*FightBytes)return false;
    for(unsigned i=0;i<fighting;++i){
        auto& f=fights[i];auto& t=f.target;
        t.spawner=in.Get(8);t.hostId=in.Get(8);t.guestId=in.Get(8);t.occurrence=static_cast<std::uint16_t>(in.Get(2));
        const auto owner=in.Get(1),remaining=in.Get(2);
        if(!t||owner>1||!remaining||remaining>fight_owner::DecisionMs)return false;
        f.ownerHost=owner!=0;f.through=now+remaining;
    }
    if(!sequence||!in.ok||in.at!=payload.size())return false;
    state.Receive(scope,sequence,windows);fight_owner::book.Receive(scope,sequence,fights);return true;
}
}

