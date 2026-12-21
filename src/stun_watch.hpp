// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "combat_observation.hpp"
#include "wound_decisions.hpp"
#include "freeze_telemetry.hpp"
#include "audio_identity.hpp"
#include "clicker_stun_window.hpp"

namespace standalone::stun_observation {
using obs::Id;
namespace identity=r15_audio::identity;
constexpr unsigned Window=500;
constexpr unsigned Mask=clicker_reaction::NativeWindow::mask;
struct Life {
    Id scope{},serial{},spawner{},peer{},body{},controller{};
    identity::Body who{};
    unsigned occurrence{};
    bool host{},receiver{},thrown{};
    wd::Ticket decision{};
    bool operator==(const Life&)const=default;
};
struct Sample {
    Id controller{},descriptor{},deadline{},clock{};
    unsigned action{},flags{};
    bool valid{};
    bool Active()const{return valid&&action==1&&(flags&Mask);}
};
struct Watch {
    Life life{};
    Id token{},start{},expected{},lastFrame{};
    Sample prior{};
    bool sampled{};
};
inline std::atomic<Id> tokens{},until{},searchUntil{};
// Only the script service publishes life bindings. Each slot is held only
// across a copy, never across stock, a memory read or a journal submission.
struct Cell {
    std::atomic_flag writing{};
    Watch watch{};
    template<class F> bool Visit(F fn){
        if(writing.test_and_set(std::memory_order_acquire)){++obs::watchBusy;return false;}
        fn(watch);
        writing.clear(std::memory_order_release);
        return true;
    }
};
inline std::array<Cell,64> cells;
inline std::array<std::atomic<Id>,128> actorForController;
inline Cell& For(Id actor){return cells[obs::Tag(actor)%cells.size()];}
inline bool Live(const Watch& w,Id now){return w.token&&now>=w.start&&now-w.start<=Window;}
inline bool Searching(Id now){
    return obs::enabled.load(std::memory_order_relaxed)&&now<searchUntil.load(std::memory_order_relaxed);
}
// Correlate already supplied controller arguments only. An unobserved
// pointer reuse cannot be ruled out until the next owner/slot verification.
inline Id Match(Id ctl,Id now){
    if(!ctl||!obs::enabled.load(std::memory_order_relaxed)||now>until.load(std::memory_order_relaxed))return 0;
    const auto actor=actorForController[obs::Tag(ctl)%actorForController.size()].load();
    Id token{};
    if(actor)For(actor).Visit([&](const Watch& w){
        if(Live(w,now)&&w.life.who.id==actor&&w.life.controller==ctl)token=w.token;
    });
    return token;
}
inline Id Caller(Id site,Id base){return base&&site>=base&&site-base<0x4000000?site-base:0;}
inline void StockReturn(const char* label,Id ctl,Id caller,Id a,Id b,Id result){
    if(!obs::enabled.load(std::memory_order_relaxed))return;
    if(const auto token=Match(ctl,GetTickCount64()))
        obs::Note(obs::Stock,label,"token controllerTag returnRva arg0 arg1 result",
            {token,obs::Tag(ctl),caller,a,b,result});
}
inline void Extend(std::atomic<Id>& limit,Id end){
    // Normally just one publisher. Losing contention must not shorten a window.
    auto previous=limit.load();
    for(unsigned i=0;i!=3&&previous<end;++i)if(limit.compare_exchange_strong(previous,end))return;
    if(previous<end)++obs::watchMissed;
}
inline Id Arm(const Life& l,Id now,Id expected,Id localClip,Id peerClip,unsigned flags,unsigned ms){
    if(!obs::enabled.load(std::memory_order_relaxed)||!l.scope||!l.serial||!l.body||!l.who||!now)return 0;
    Id token{};bool fresh{};
    For(l.who.id).Visit([&](Watch& w){
        if(w.token&&w.start>now){++obs::watchMissed;return;}
        if(w.token&&w.life==l&&w.start==now){token=w.token;return;}
        if(Live(w,now))++obs::watchReplaced;
        token=++tokens;fresh=true;
        w={l,token,now,expected};
    });
    if(fresh){
        if(l.controller)actorForController[obs::Tag(l.controller)%actorForController.size()].store(l.who.id);
        Extend(until,now+Window);
        Extend(searchUntil,now+15000);
        obs::Note(obs::Stun,"watch","token scope serial host receiver thrown actor generation slotTag bodyTag controllerTag spawner occurrence peer localClip peerClip deadline flags ms start",
            {token,l.scope,l.serial,l.host,l.receiver,l.thrown,l.who.id,l.who.generation,obs::Tag(l.who.entry),
             obs::Tag(l.body),obs::Tag(l.controller),l.spawner,l.occurrence,l.peer,localClip,peerClip,expected,flags,ms,now});
    }
    return token;
}
template<class Row> Life Binding(const Row& r,Id scope,Id body,Id ctl){
    const auto& t=r.key.target;
    return {scope,r.key.serial,t.spawner,r.host?t.guestId:t.hostId,body,ctl,
        {r.slot,r.host?t.hostId:t.guestId,r.local.generation},t.occurrence,r.host,r.Receiver(),
        r.Receiver()?r.peer.thrownImpact:r.local.thrownImpact,r.decision};
}
// Receipts are copied after the individual decisions. Never ask the game
// whether a layer started or repeat a query to complete a missing value.
template<class Row,class Playback>
inline void Receiver(const Row& r,const Playback& p,Id scope,Id body,Id now,Id measuredCtl,int active){
    if(!obs::enabled.load(std::memory_order_relaxed)||(!r.SignedImpact()&&!r.peer.knee))return;
    const auto& old=r.playback;
    const auto& receipt=p.stunReceipt;
    const bool request=p.nativeRequested&&!old.nativeRequested;
    const bool first=!old.began&&p.began;
    const bool observed=!old.firstTick&&p.firstTick;
    const bool clear=!old.stunReceipt.firstClearAfterActive&&receipt.firstClearAfterActive;
    const bool end=!old.exit&&p.exit;
    if(!first&&!request&&!observed&&!clear&&!end&&!(r.SignedImpact()&&receipt.tick&&now>=receipt.tick&&now-receipt.tick<=Window))return;
    const auto ctl=p.nativeController?p.nativeController:(measuredCtl?measuredCtl:p.knee.controller);
    const auto l=Binding(r,scope,body,ctl);
    // A delayed request can follow an initial layer. Start a new interval
    // at the actual request, even if that earlier layer used this controller.
    const auto start=receipt.tick?receipt.tick:(p.began?p.began:now);
    if(now>start&&now-start>Window&&!end)return;
    const auto token=Arm(l,start,Id(p.nativeDeadline),r.local.symbol,r.peer.symbol,
        receipt.requested.flags,receipt.requested.milliseconds);
    obs::Note(obs::Stun,"receiver step","token serial host thrown now measuredTag active requested acceptedDeadline state began firstTick exit firstActive firstClear localStun peerStun phaseBits superseded peerEnd",
        {token,r.key.serial,r.host,l.thrown,now,obs::Tag(measuredCtl),active,p.nativeRequested,p.nativeDeadline,
         p.state,p.began,p.firstTick,p.exit,receipt.firstActive,receipt.firstClearAfterActive,r.local.nativeStun,
         r.peer.nativeStun,p.phase,r.superseded,r.peer.endTick});
}
template<class Row,class WindowType>
inline void Source(const Row& r,Id scope,Id now,unsigned stun,bool knee,const WindowType& window){
    if(r.Receiver()||r.local.firstTick||(!r.local.thrownImpact&&!knee)||!obs::enabled.load(std::memory_order_relaxed))return;
    const auto token=Arm(Binding(r,scope,r.body,r.sample.controller),now,0,r.local.symbol,0,window.flags,window.milliseconds);
    obs::Note(obs::Stun,"owner evaluation","token serial host thrown stun knee descriptorTag flags ms",
        {token,r.key.serial,r.host,r.local.thrownImpact,stun,knee,obs::Tag(r.sample.descriptor),window.flags,window.milliseconds});
}
inline Sample ReadAfterPass(const Life& life){
    using identity::Read;
    Sample s{};Id agent{},data{},owner{},clock{},again{},verify{};unsigned a{},f{};
    const auto body=life.body;
    s.valid=identity::BodyOf(body)==life.who&&Read(body+0x1bc8,agent)&&agent&&Read(agent+8,data)&&data&&
        Read(data+0x18,s.controller)&&s.controller&&Read(s.controller+8,owner)&&owner==body&&
        Read(s.controller+0x70,s.action)&&Read(s.controller+0x890,s.flags)&&Read(s.controller+0x758,s.descriptor)&&
        Read(s.controller+0x738,s.deadline)&&Read(body+0xd0,clock)&&clock&&Read(clock+0x10,s.clock)&&
        Read(data+0x18,again)&&again==s.controller&&Read(agent+8,again)&&again==data&&
        Read(body+0x1bc8,again)&&again==agent&&Read(s.controller+8,again)&&again==body&&
        Read(s.controller+0x738,verify)&&verify==s.deadline&&
        Read(s.controller+0x70,a)&&a==s.action&&Read(s.controller+0x890,f)&&f==s.flags&&
        Read(s.controller+0x758,again)&&again==s.descriptor&&identity::BodyOf(body)==life.who;
    return s;
}
// Only ServiceBatch, after releasing the enclosing pass, calls this sampler.
// A gap, replacement body or controller must not be reported as a writer.
template<class Actors,class Frame>
void AfterPass(Id room,const Actors& actors,Id now,Frame frame,bool deciding){
    if(deciding||!obs::enabled.load(std::memory_order_relaxed)||!room||now>until.load(std::memory_order_relaxed))return;
    for(const auto& a:actors){
        if(!a.id||!a.actor)continue;
        auto& slot=For(a.id);Watch w{};
        if(!slot.Visit([&](const Watch& row){w=row;})||!Live(w,now))continue;
        const auto& l=w.life;
        if(l.scope!=room||l.who.id!=a.id||l.who.generation!=a.generation||l.body!=a.actor||
           l.spawner!=a.key.spawner||l.occurrence!=a.key.occurrence||l.peer!=a.peerId)continue;
        const Id at=frame();
        if(at&&at==w.lastFrame)continue;
        const auto sample=ReadAfterPass(l);
        const bool same=sample.valid&&l.controller&&l.controller==sample.controller;
        const auto& prev=w.prior;
        const bool compare=same&&w.sampled&&prev.valid&&prev.controller==l.controller;
        if(same&&!w.sampled&&w.expected)
            obs::Note(obs::Stun,"first deadline","token frame expected observed changed active",
                {w.token,at,w.expected,sample.deadline,w.expected!=sample.deadline,sample.Active()});
        const bool changed=compare&&(sample.action!=prev.action||sample.flags!=prev.flags||
            sample.deadline!=prev.deadline||sample.descriptor!=prev.descriptor);
        bool current=false;
        slot.Visit([&](Watch& v){
            if(v.token!=w.token)return;
            v.prior=sample;v.sampled=true;v.lastFrame=at;current=true;
        });
        if(!current){++obs::watchMissed;continue;}
        if(same){
            wd::Observe(l.decision,now,sample.controller,sample.action,sample.flags,sample.descriptor,sample.deadline,true);
            if(l.receiver)wd::AfterRequestPass(l.decision,now,w.start,at,sample.controller,sample.action,sample.flags,
                                               sample.descriptor,sample.deadline,sample.clock);
        }
        else if(sample.valid)wd::Note(l.decision,wd::ControllerChange,"prior controller frame",now,
            {obs::Tag(l.controller),obs::Tag(sample.controller),at});
        obs::Note(obs::Stun,"after update","token now frame valid controllerTag same action descriptorTag flags deadline clock active expected compare changed clear priorDeadline priorAction priorFlags priorDescriptorTag",
            {w.token,now,at,sample.valid,obs::Tag(sample.controller),same,sample.action,obs::Tag(sample.descriptor),
             sample.flags,sample.deadline,sample.clock,sample.Active(),w.expected,compare,changed,
             compare&&prev.Active()&&!sample.Active(),prev.deadline,prev.action,prev.flags,obs::Tag(prev.descriptor)});
    }
}
} // namespace standalone::stun_observation
