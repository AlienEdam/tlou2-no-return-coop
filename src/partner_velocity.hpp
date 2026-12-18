#pragma once
#include "action_group_journal.hpp"
#include "retail_pins.hpp"
#include "motion_snapshot.hpp"
#include "partner_controller.hpp"
#include <bit>
#include <cmath>
#include <cstring>

namespace standalone::partner_velocity {
using W=freeze::Word;
using Vec=std::array<float,3>;
inline constexpr W Magic=0x31564c4556524eULL;
inline constexpr float Limit=1.0e20f;
enum class Event:W { Birth, Retired, Submit, Readback, CommitBefore, CommitAfter, WriterBefore, WriterAfter, Probe, Guard };
struct Identity {W host{},guest{},run{},encounter{},handle{},generation{},body{};bool operator==(const Identity&)const=default;};
struct Row {
    W qpc{},tick{},frame{},thread{},event{},invocation{},parent{},site{},callerModule{},caller{},network{},mode{},reason{},packet{},age{};
    Identity actor{};
    W interval{},fields{},overlap{};
    std::array<W,3> previous{},requested{},readback{},velocity{},ray{};
    W squared{},limit{};
};
static_assert(sizeof(Row)==42*sizeof(W));
struct Journal {
    W magic=Magic;
    freeze::Cell latched{},consumer{},missing{},overlap{},rolled{};
    freeze::Ring<42,256> rows{};
};
struct Extended {action_group::File original;Journal velocity;};
inline std::atomic<bool> enabled{};
inline std::atomic<Journal*> journal{};
inline MotionSnapshot<Identity> who{};
inline std::atomic<W> nativeFrame{},frameDelta{},calls{},inside{};
inline std::atomic_flag writing=ATOMIC_FLAG_INIT;
bool Prepare(W base);
inline W game{},gameSize{},plugin{},pluginSize{};
inline thread_local W parent{};
struct Source {Identity id{};W mode{},reason{},packet{},received{};};
inline MotionSnapshot<Source> latestSource{};
inline constexpr W Previous=1,Requested=2,Readback=4,Velocity=8,Ray=16,Interval=32;
inline auto Bits(Vec v){return std::array<W,3>{std::bit_cast<unsigned>(v[0]),std::bit_cast<unsigned>(v[1]),std::bit_cast<unsigned>(v[2])};}
// Twelve Weeks limits extrapolated remote motion to .010 metres/ms.
inline constexpr float ProbeSpeedLimit=10.f;
enum class GuardReason:unsigned { Valid, Nonfinite, Overspeed };
inline GuardReason Classify(Vec velocity){
    double squared=0.;
    for(const float component:velocity){
        if(!std::isfinite(component))return GuardReason::Nonfinite;
        squared+=static_cast<double>(component)*component;
    }
    return squared>static_cast<double>(ProbeSpeedLimit)*ProbeSpeedLimit?GuardReason::Overspeed:GuardReason::Valid;
}
struct GuardCount {
    std::atomic<W> calls{},frames{},framePlusOne{};
    void Apply(float* result,const Vec& bounded){
        std::memcpy(result,bounded.data(),sizeof(bounded));
        calls.fetch_add(1,std::memory_order_relaxed);
        // A delayed worker must never move the observed frame backwards.
        const auto frame=nativeFrame.load(std::memory_order_relaxed)+1;
        auto prior=framePlusOne.load(std::memory_order_relaxed);
        while(prior<frame){
            if(framePlusOne.compare_exchange_weak(prior,frame,std::memory_order_relaxed)){
                frames.fetch_add(1,std::memory_order_relaxed);break;
            }
        }
    }
};
inline GuardCount nonfinite,overspeed;
inline constexpr W ProbeVelocityReturn=retail::partner_probe::VelocityCall.rva+retail::partner_probe::VelocityCall.size;
using Getter=float*(__fastcall*)(W,float*);
using Admit=bool(*)(W);
inline Getter stockGetter{};
inline Admit admitProbe{};
inline void RecordGuard(W,const Vec&,const Vec&,GuardReason);
inline void GuardInput(W actor,W caller,float* result,Admit admitted){
    if(!result||caller!=game+ProbeVelocityReturn)return;
    Vec raw{};
    std::memcpy(raw.data(),result,sizeof(raw));
    const auto reason=Classify(raw);
    if(reason==GuardReason::Valid||!actor)return;
    if(reason==GuardReason::Nonfinite){
        if(partner_collision::native::PhysicalBody(actor))return;
    }else if(!admitted||!admitted(actor))return;
    Vec bounded{};
    if(reason==GuardReason::Overspeed){
        const double length=std::hypot(static_cast<double>(raw[0]),static_cast<double>(raw[1]),static_cast<double>(raw[2]));
        // Round toward the interior so converting three components to float cannot exceed the sphere.
        const double scale=std::nextafter(ProbeSpeedLimit,0.f)/length;
        for(unsigned i=0;i<3;++i)bounded[i]=static_cast<float>(raw[i]*scale);
    }
    (reason==GuardReason::Nonfinite?nonfinite:overspeed).Apply(result,bounded);
    RecordGuard(actor,raw,bounded,reason);
}
inline float* ReadForProbe(Getter stock,Admit admitted,W actor,float* output,W caller){
    auto* result=stock(actor,output);
    const auto error=GetLastError();
    GuardInput(actor,caller,result,admitted);
    SetLastError(error);
    return result;
}
inline bool Bad(const std::array<W,3>& a){
    for(auto bits:a)if(!std::isfinite(std::bit_cast<float>(static_cast<unsigned>(bits))))return true;
    return false;
}
inline void Caller(Row& r,W pc){
    if(pc>=game&&pc-game<gameSize){r.callerModule=1;r.caller=pc-game;}
    else if(pc>=plugin&&pc-plugin<pluginSize){r.callerModule=2;r.caller=pc-plugin;}
    else {
        MEMORY_BASIC_INFORMATION region{};
        if(pc&&VirtualQuery(reinterpret_cast<const void*>(pc),&region,sizeof(region))&&region.Type==MEM_IMAGE){
            const auto base=reinterpret_cast<W>(region.AllocationBase);
            r.callerModule=base;r.caller=pc-base;
        }else {r.callerModule=0;r.caller=pc;}
    }
}
inline Row Retained(const Journal& j,W serial){
    const auto& slot=j.rows.slots[(serial-1)%256];
    std::array<W,42> words{};
    for(unsigned i=0;i<words.size();++i)words[i]=slot.values[i].load();
    return std::bit_cast<Row>(words);
}
inline void Put(Journal& j,Row r){
    const bool probe=r.event==static_cast<W>(Event::Probe);
    const bool guard=r.event==static_cast<W>(Event::Guard);
    if(j.latched.load(std::memory_order_acquire)&&(!(probe||guard)||j.consumer.load()))return;
    if(writing.test_and_set(std::memory_order_acquire)){++j.missing;return;}
    struct Unlock {~Unlock(){writing.clear(std::memory_order_release);}} unlock;
    if(j.latched.load()&&(!(probe||guard)||j.consumer.load()))return;
    r.thread=GetCurrentThreadId();
    if(const auto seq=j.latched.load()){
        const auto trigger=Retained(j,seq);
        if(trigger.actor!=r.actor)return;
        const auto tail=j.rows.next.load();
        if(guard&&(tail!=seq||trigger.event==static_cast<W>(Event::Guard)))return;
        if(probe){
            const auto last=tail==seq?trigger:Retained(j,tail);
            if(last.event==static_cast<W>(Event::Guard)&&
               (r.thread!=last.thread||!(r.fields&Velocity)||r.velocity!=last.readback))return;
        }
    }
    LARGE_INTEGER qpc{};QueryPerformanceCounter(&qpc);r.qpc=qpc.QuadPart;r.tick=GetTickCount64();
    r.overlap=inside.load();if(r.overlap>1)++j.overlap;
    if(j.rows.next.load()>=256)++j.rolled;
    const auto seq=j.rows.next.load()+1;
    // Finite controller excursions can recover before the query. Keep their stores rolling until the guard actually fires.
    const bool invalid=r.event==static_cast<W>(Event::Guard)||((r.fields&Previous)&&Bad(r.previous))||((r.fields&Requested)&&Bad(r.requested))||
        ((r.fields&Readback)&&Bad(r.readback))||((r.fields&Velocity)&&Bad(r.velocity))||
        ((r.fields&Interval)&&!std::isfinite(std::bit_cast<float>(static_cast<unsigned>(r.interval))))||
        ((r.fields&Ray)&&(Bad(r.ray)||!(std::bit_cast<float>(static_cast<unsigned>(r.squared))<Limit)));
    j.rows.Put(std::bit_cast<std::array<W,42>>(r));
    if(!j.latched.load()&&invalid)j.latched.store(seq,std::memory_order_release);
    if(probe&&j.latched.load())j.consumer.store(seq,std::memory_order_release);
}
inline Row Start(Identity id,Event event,W invocation=0){
    Row r{};r.actor=id;r.event=static_cast<W>(event);r.invocation=invocation;r.parent=parent;r.frame=nativeFrame.load();
    r.interval=frameDelta.load();if(r.interval)r.fields|=Interval;r.limit=std::bit_cast<unsigned>(Limit);return r;
}
inline void RecordGuard(W actor,const Vec& raw,const Vec& bounded,GuardReason reason){
    const auto id=who.Load();
    auto* j=journal.load();
    if(!j||id.body!=actor||!actor)return;
    auto row=Start(id,Event::Guard,++calls);
    row.site=0xdade90;row.callerModule=1;row.caller=ProbeVelocityReturn;
    row.fields|=Velocity|Readback;row.velocity=Bits(raw);row.readback=Bits(bounded);
    row.reason=static_cast<W>(reason);
    Put(*j,row);
}
inline void Bind(Identity id,W frame,float seconds){
    if(!enabled.load())return;
    nativeFrame=frame;frameDelta=std::bit_cast<unsigned>(seconds);
    // Bind and Submit publish on the serialized player frame.
    const auto prior=who.Load();
    if(prior==id)return;
    who.Store(id);
    auto* j=journal.load();if(!j)return;
    if(prior.body)Put(*j,Start(prior,Event::Retired));
    if(id.body)Put(*j,Start(id,Event::Birth));
}
inline W (*encounterFor)(W,W,W){};
inline bool (*sameActor)(const Identity&){};
inline bool (*readVec)(W,Vec&){};
inline void Sample(Row& r,W at,W flag,std::array<W,3>& target){
    Vec data{};
    if(readVec&&readVec(at,data)){target=Bits(data);r.fields|=flag;}
    else if(auto* j=journal.load())++j->missing;
}
struct RootSpan {
    Journal* j{};Row r{};W former{};
    RootSpan(W actor,Event first,W site,W caller,W mode,W reason,W packet,W age,bool network,const float* request){
        if(!enabled.load(std::memory_order_relaxed))return;
        const auto id=who.Load();if(!actor||id.body!=actor||!sameActor||!sameActor(id)||!(j=journal.load()))return;
        former=parent;r=Start(id,first,++calls);parent=r.invocation;
        const auto now=GetTickCount64();
        if(first==Event::Submit)latestSource.Store({id,mode,reason,packet,now>=age?now-age:0});
        else if(const auto src=latestSource.Load();src.id==id){
            mode=src.mode;reason=src.reason;packet=src.packet;age=now>=src.received?now-src.received:0;
        }
        r.site=site;r.mode=mode;r.reason=reason;r.packet=packet;r.age=age;r.network=network;Caller(r,caller);
        Sample(r,actor+0x130,Previous,r.previous);
        if(request)Sample(r,reinterpret_cast<W>(request),Requested,r.requested);
        Put(*j,r);
    }
    void Finish(Event after,W at){
        if(!j)return;r.event=static_cast<W>(after);
        if(who.Load()==r.actor&&sameActor(r.actor))Sample(r,at,Readback,r.readback);
        else ++j->missing;
        Put(*j,r);
    }
    ~RootSpan(){if(j)parent=former;}
};
}
