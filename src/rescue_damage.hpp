#pragma once
#include "combat_notes.hpp"
#include <optional>
#include "guest_hit_owners.hpp"
#include "melee_trace.hpp"

namespace standalone::rescue_damage {
using interactions::U;
using guest_combat::Actor;
namespace mem=native_join::native;
struct Watch {
    U scope{},grab{},press{},begin{},move{},sync{};
    hits::Target target{};
    Actor enemy{},helper{};
    bool host{},victimHost{},accepted{};
    bool Same(const Watch& w)const{
        return scope==w.scope&&grab==w.grab&&press==w.press&&enemy==w.enemy&&move==w.move&&helper==w.helper;
    }
};
struct Reading {U body{},pool{};float hp{-1};};
struct Event {
    Watch watch{};
    U tick{},body{},pool{},caller{},image{},serial{},activeMove{},received{},actionGeneration{};
    const char* source{};
    float requested{},before{},after{};
    unsigned cause{};
    bool change{},issued{},mirroring{},signedDebit{};
};
struct State {Watch watch{};Reading last{};bool changed{};};
inline interactions::History<Event,128> changes,updates;
inline interactions::History<Event,64> first;
inline interactions::Cell<std::array<State,2>> slots;
inline std::atomic<U> until{},busy{},unbound{};
inline bool Due(U now){return interactions::enabled&&now<=until.load(std::memory_order_relaxed);}
inline bool Read(const Watch& w,Reading& r){
    r.body=mem::Resolve(w.enemy.handle);
    return guest_combat::ReadHealth(mem::game,w.enemy,r.body,0,r.pool,r.hp);
}
inline void (*readAction)(Event&){};
inline void Record(State& slot,Event e,Reading current){
    const auto previous=slot.last;
    slot.last=current;
    // A gap before a method call is a separate observation. Never credit
    // that earlier loss to the later caller, even on the same component.
    if(previous.pool&&previous.hp!=e.before){
        Event gap{slot.watch,e.tick,current.body,current.pool};
        gap.activeMove=e.activeMove;gap.actionGeneration=e.actionGeneration;
        gap.source="between samples";gap.before=previous.hp;gap.after=e.before;gap.change=true;
        changes.Put(gap);
        if(!slot.changed){first.Put(gap);slot.changed=true;}
    }
    if(e.before==e.after)return;
    e.change=true;changes.Put(e);
    if(!slot.changed){first.Put(e);slot.changed=true;}
}
template<class F> inline void Each(U scope,U now,F inspect){
    if(!Due(now))return;
    melee_trace::ErrorState preserve;
    std::array<Watch,2> copy{};
    if(!slots.Visit([&](auto& rows){for(unsigned i=0;i<2;++i)copy[i]=rows[i].watch;})){++busy;return;}
    for(auto& w:copy){
        if(!w.press||w.scope!=scope||now<w.begin||now-w.begin>6000)continue;
        inspect(w);
    }
}
inline void Arm(Watch w){
    if(!interactions::enabled||!w.press||!w.enemy.id||!w.helper.id)return;
    melee_trace::ErrorState preserve;
    Reading r{};
    if(!Read(w,r)){++unbound;return;}
    if(!slots.Visit([&](auto& rows){
        auto& s=rows[w.victimHost];
        if(s.watch.Same(w)){
            s.watch.accepted|=w.accepted;
        }else s={w,r};
        until.store(w.begin+6000,std::memory_order_relaxed);
    })){++busy;return;}
    Event e{w,w.begin,r.body,r.pool};e.before=e.after=r.hp;
    e.source=w.accepted?"rescue accepted":"stock entry requested";
    updates.Put(e);
}
// A guest drain can settle eight hits, each watched from up to two seats.
// Save the measured debit by value. Inspect the action only after both the
// completion clock and every following admission in this drain are final.
struct DebitBatch {
    std::array<std::optional<Event>,16> rows;
    unsigned count{};
    static void PublishOne(Event e){
        melee_trace::ErrorState preserve;
        if(readAction)readAction(e);
        if(!slots.Visit([&](auto& entries){
            auto& s=entries[e.watch.victimHost];
            if(s.watch.Same(e.watch)&&s.watch.begin==e.watch.begin&&s.last.hp!=e.after)
                Record(s,e,{e.body,e.pool,e.after});
        }))++busy;
    }
    void Publish(){
        for(unsigned i=0;i<count;++i)PublishOne(*rows[i]);
        count=0;
    }
};
// Settlement has already verified the live actor and component. A stale or
// unreadable receipt cannot identify a change, even if the debit was issued.
inline void SignedDebit(U scope,U now,const hits::Event& hit,const hits::Stamp& stamp,Reading r,float before,U caller,DebitBatch* batch){
    Each(scope,now,[&](const Watch& w){
        if(w.target!=hit.target||w.enemy.id!=hit.target.guestId||w.enemy.handle.slot!=stamp.entry||
           w.enemy.handle.generation!=stamp.generation||before==r.hp)return;
        Event e{w,now,r.body,r.pool,caller,mem::game,hit.serial};
        e.source="signed wound debit";e.requested=before-hit.health.after;e.mirroring=e.signedDebit=true;
        e.before=before;e.after=r.hp;
        if(!batch)DebitBatch::PublishOne(e);
        else if(batch->count<batch->rows.size())batch->rows[batch->count++]=e;
        else ++busy;
    });
}
inline void Sample(U scope,U now,U pool=0,U caller=0,const char* method=nullptr,float request=0,float before=-1,
                   U mirror=0,U debit=0,U serial=0){
    Each(scope,now,[&](const Watch& w){
        Reading r{};
        if(!Read(w,r)){++unbound;return;}
        if(pool&&r.pool!=pool)return;
        Event e{w,now,r.body,r.pool,caller,mem::game,serial};
        e.source=method?method:"frame readback";e.requested=request;e.mirroring=mirror==w.enemy.id;
        e.signedDebit=debit==r.pool;e.after=r.hp;
        if(readAction&&(!method||before!=r.hp))readAction(e);
        if(!slots.Visit([&](auto& rows){
            auto& s=rows[w.victimHost];
            if(!s.watch.Same(w)||s.watch.begin!=w.begin)return;
            e.before=pool?before:s.last.hp;
            Record(s,e,r);
        }))++busy;
    });
}
inline void Roster(U scope,U now,U id,float before,float requested){
    Each(scope,now,[&](const Watch& w){
        if(w.enemy.id!=id)return;
        Reading r{};if(!Read(w,r)){++unbound;return;}
        Event e{w,now,r.body,r.pool};e.source="roster setter";e.issued=true;
        e.requested=requested;e.before=before;e.after=r.hp;updates.Put(e);
        if(before!=r.hp&&readAction)readAction(e);
        if(!slots.Visit([&](auto& rows){
            auto& s=rows[w.victimHost];
            if(s.watch.Same(w)&&s.watch.begin==w.begin&&s.last.hp!=r.hp)Record(s,e,r);
        }))++busy;
    });
}
inline void Receipt(U scope,U now,const hits::Event& hit,const hits::Progress& p,hits::Result result){
    Each(scope,now,[&](const Watch& w){
        if(w.target!=hit.target||(p.victim.generation&&p.victim.generation!=w.enemy.handle.generation))return;
        Event e{w,now,0,p.victim.component,0,0,hit.serial};
        e.source=result==hits::Result::Applied?"signed hit applied":"signed hit refused";
        e.received=p.service.received;e.cause=static_cast<unsigned>(hit.cause);e.issued=p.issued;
        e.before=hit.health.before;e.after=hit.health.after;e.requested=hit.amount;updates.Put(e);
    });
}
inline void Write(std::ostream& out,const Event& e){
    const auto& w=e.watch;
    out<<"{\"scope\":"<<w.scope<<",\"host\":"<<w.host<<",\"victimHost\":"<<w.victimHost
       <<",\"grab\":"<<w.grab<<",\"press\":"<<w.press<<",\"start\":"<<w.begin<<",\"tick\":"<<e.tick
       <<",\"spawner\":"<<w.target.spawner<<",\"occurrence\":"<<w.target.occurrence
       <<",\"hostId\":"<<w.target.hostId<<",\"guestId\":"<<w.target.guestId
       <<",\"enemy\":"<<w.enemy.id<<",\"generation\":"<<w.enemy.handle.generation
       <<",\"helper\":"<<w.helper.id<<",\"helperGeneration\":"<<w.helper.handle.generation
       <<",\"entry\":"<<w.move<<",\"sync\":"<<w.sync<<",\"acceptedAtSample\":"<<w.accepted
       <<",\"activeMove\":"<<e.activeMove<<",\"actionGeneration\":"<<e.actionGeneration
       <<",\"body\":"<<e.body<<",\"component\":"<<e.pool<<",\"source\":\""<<e.source
       <<"\",\"caller\":"<<e.caller<<",\"imageBase\":"<<e.image<<",\"requested\":";
    if((e.caller||e.issued||e.serial)&&std::isfinite(e.requested))out<<e.requested;else out<<"null";
    out<<",\"before\":"<<e.before<<",\"after\":"<<e.after<<",\"change\":"<<e.change
       <<",\"hostHealthScope\":"<<e.mirroring<<",\"signedDebit\":"<<e.signedDebit
       <<",\"hit\":"<<e.serial<<",\"cause\":"<<e.cause<<",\"received\":"<<e.received<<",\"issued\":"<<e.issued<<'}';
}
inline void Json(std::ostream& out){
    out<<"{\"busy\":"<<busy.load()<<",\"unbound\":"<<unbound.load()<<",\"first\":";
    first.Write(out,Write);out<<",\"changes\":";changes.Write(out,Write);
    out<<",\"updates\":";updates.Write(out,Write);out<<'}';
}
}
