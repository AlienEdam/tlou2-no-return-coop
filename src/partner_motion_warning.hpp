// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <semaphore>

namespace standalone::motion_warning {
using Id=std::uint64_t;
using Pose=std::array<float,8>;
using Vec=std::array<float,4>;
enum Reason:unsigned {Large=1,Reversing=2,Invalid=4};
enum Mark:unsigned {Load=1,Relocated=2,Gap=4,Teleport=8,Pair=16,Dodge=32,Landing=64,
    Cached=128,Repeated=256,Fallback=512,ExtraJob=1024,Clipped=2048,PlacementRefused=4096,
    Corrected=8192,Repaired=16384,Placed=32768,ReadBack=65536,ControllerReset=131072,
    PairChange=262144,Stopped=524288,ExtraConversion=1048576,IndependentSet=2097152,Overflow=4194304,ExtraStepTrigger=8388608};
enum Present:unsigned {Timing=1,Received=2,Draw=4,Before=8,After=16,Local=32,World=64,
    Target=128,Previous=256,Result=512,Stored=1024,VelocityIn=2048,VelocityOut=4096,
    Physics=8192,Feet=16384,Reference=65536,Conversion=131072,Applied=262144,
    JobClock=524288,Parent=1048576,Cache=2097152};
struct Key {Id life{},generation{},actor{},controller{},frame{};bool operator==(const Key&)const=default;};
// Decoded wire operands, before local clip lookup or replay. A list says
// what arrived. It makes no claim about the pose that was later drawn.
struct WireClip {Id id{};unsigned skeleton{},slot{},phaseBits{},offset{};};
struct WireList {
    Id sequence{};
    unsigned skeleton{},epoch{},words{},count{};
    std::array<WireClip,8> clips{};
    void Append(const unsigned* p,unsigned offset){
        if(count<clips.size())clips[count]={Id(p[2])|(Id(p[3])<<32),p[1],p[4],p[5],offset};
        ++count;
    }
};
enum CacheOutcome:unsigned {CacheBlocked=1,CacheBusy=2,CacheRejected=4,CacheSame=8,CacheCorrected=16,CacheOwn=32};
struct Operation {
    Id order{},thread{};
    unsigned caller{},method{},present{},flags{};
    float physics{};
    Vec delta{},velocityIn{},velocityOut{};
};
struct Frame {
    Key key{};
    Id ticket{},handle{},stream{},ownerStart{},relocations{},tick{},job{},thread{},parent{},state{},
       received{},ageMs{},lower{},upper{},sourceUs{},teleports{},applied{},appliedUpper{},order{},
       targetOrder{},targetTick{},writer{},placementOrder{},readOrder{},cacheOrder{},drops{};
    const char* placement{"unobserved"}; // immutable reason literals only
    Id appliedAge{},upperAge{};
    unsigned flags{},present{},reason{},reversals{},gate{},mode{},footMask{},badFeet{},jobs{},conversions{};
    int paused{-1};
    float seconds{},animationSeconds{},scale{};
    Pose local{},world{},reference{},targetInput{},target{},previous{},before{},after{},cacheBefore{},cacheAfter{},result{};
    std::array<float,7> requested{};
    Vec stored{};
    unsigned cacheOutcome{},operationCount{};
    std::array<Operation,4> operations{};
    unsigned listCount{};
    std::array<WireList,2> lists{};
};
inline std::atomic<Id> dropped{},reserved{},written{},errors{},observed{};
inline std::atomic_flag busy{};
inline std::counting_semaphore<512> wake{0};
inline bool Copy(void* to,const void* from,size_t n) noexcept {
    if(!from)return false;
    __try{std::memcpy(to,from,n);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
template<class T> inline void Read(Frame& r,T& to,const void* p,unsigned mask){
    if(Copy(&to,p,sizeof(to)))r.present|=mask;
}
struct Window {
    std::array<Frame,129> prefix{};
    std::array<Frame,33> completion{}; // final trigger row then 32 successors
    unsigned count{},tail{};
    std::atomic<unsigned> available{};
    unsigned sent{}; // background thread only
    bool closed{};
};
inline Window windows[8];
inline std::array<Frame,128> history{};
inline Frame current{};
inline unsigned cursor{},used{},perLife{},claimed{},streak{};
inline Id serial{},relocations{},lastTeleport{};
inline bool teleportKnown{};
inline const Frame* Prior(){return used?&history[(cursor+127)%128]:nullptr;}
inline void Finish(bool close=false){
    if(!current.key.actor)return;
    current.drops=dropped.load();
    for(unsigned i=0;i<reserved.load();++i){
        auto& w=windows[i];
        if(w.closed)continue;
        w.completion[w.tail++]=current;
        w.closed=close||w.tail==w.completion.size();
        w.available.store(w.tail+1,std::memory_order_release);
        wake.release();
    }
    history[cursor]=current;cursor=(cursor+1)%128;if(used<128)++used;
    current={};
}
struct Lock {
    bool ok=!busy.test_and_set(std::memory_order_acquire);
    Lock(){if(!ok)++dropped;}
    ~Lock(){if(ok)busy.clear(std::memory_order_release);}
};
inline void Begin(Key k,Id ticket,Id handle,Id now){
    Lock lock;if(!lock.ok)return;
    if(!k.actor){Finish();streak=0;return;}
    if(current.key==k)return;
    const auto* last=current.key.actor?&current:Prior();
    const bool load=!last||last->key.life!=k.life||last->key.generation!=k.generation||
        last->ticket!=ticket||last->handle!=handle;
    const bool moved=!load&&(last->key.actor!=k.actor||last->key.controller!=k.controller);
    const bool gap=!load&&last->key.frame+1!=k.frame;
    // Keep preceding rows across transitions. Every row has its own identity.
    Finish();
    if(load){perLife=claimed=0;relocations=lastTeleport=0;teleportKnown=false;}
    if(load||moved||gap)streak=0;
    if(moved)++relocations;
    current.key=k;current.ticket=ticket;current.handle=handle;current.tick=now;
    current.flags=(load?Load:0u)|(moved?Relocated:0u)|(gap?Gap:0u);
    current.relocations=relocations;current.order=++serial;++observed;
}
template<class F> inline void Edit(Key k,F fn){
    if(!k.actor)return;
    Lock lock;if(!lock.ok)return;
    if(k!=current.key){++dropped;return;}
    fn(current);
}
inline void Trigger(Frame& r,unsigned reason){
    r.reason|=reason;
    if(!reason||perLife==2||(reason&~claimed)==0)return;
    // Keep the other slot for sustained reversal after an isolated large move.
    if(perLife&&!(claimed&Reversing)&&!(reason&Reversing)&&!(reason&Invalid))return;
    const auto n=reserved.load();
    if(n>=std::size(windows)){claimed|=reason;++dropped;return;}
    if(n&&windows[n-1].prefix[windows[n-1].count-1].key==r.key){claimed|=reason;return;}
    auto& w=windows[n];
    for(unsigned i=0;i<used;++i)w.prefix[i]=history[(cursor+128-used+i)%128];
    w.prefix[used]=r;w.prefix[used].drops=dropped.load();w.count=used+1;
    ++perLife;claimed|=reason;reserved.store(n+1);
    w.available.store(1,std::memory_order_release);wake.release();
}
inline bool Bad(const float* p,unsigned n){
    for(unsigned i=0;i<n;++i)if(!std::isfinite(p[i]))return true;
    return false;
}
inline void FinishPlacement(Frame& r,const char* reason){
    r.placement=reason;
    if(!(r.flags&Placed))r.flags|=PlacementRefused;
}
inline void Commit(Frame& r,Operation op){
    op.order=++serial;op.thread=GetCurrentThreadId();
    if(op.method==2||(op.flags&Stopped)){
        if(r.conversions++)r.flags|=ExtraConversion;
        if(op.caller==0xba859c)op.flags|=Landing;
    }else op.flags|=op.method==0?ControllerReset:IndependentSet;
    r.flags|=op.flags;
    if(r.operationCount<r.operations.size())r.operations[r.operationCount++]=op;
    else {r.flags|=Overflow;++dropped;}
    if(((op.present&Conversion)&&Bad(op.delta.data(),3))||
       ((op.present&VelocityOut)&&Bad(op.velocityOut.data(),3)))Trigger(r,Invalid);
}
struct Job {Key key{};Id id{};};
struct ClockSample {Key key{};float seconds{};};
inline Id StartJob(Frame& r,ClockSample clock={}){
    const Id id=++serial;
    if(++r.jobs==1){
        r.job=id;
        if(clock.key.actor&&clock.key==r.key){r.animationSeconds=clock.seconds;r.present|=JobClock;}
    }else r.flags|=ExtraJob;
    return id;
}
inline void Step(Frame& r,const Pose& step,Id id=0){
    const auto len=[](const Pose& v){return double(v[0])*v[0]+double(v[2])*v[2];};
    if(id!=r.job||(r.present&Result)){
        r.flags|=ExtraJob;
        const unsigned reason=Bad(step.data(),3)?Invalid:(len(step)>.75*.75?Large:0u);
        if(reason){r.flags|=ExtraStepTrigger;Trigger(r,reason);}
        return;
    }
    r.result=step;r.present|=Result;
    if(Bad(step.data(),3)){streak=0;Trigger(r,Invalid);return;}
    const auto* p=Prior();
    const bool reverse=p&&(p->present&Result)&&p->key.life==r.key.life&&p->key.generation==r.key.generation&&!(r.flags&(Gap|Load|Relocated|Teleport))&&
        !(p->flags&Teleport)&&!Bad(p->result.data(),3)&&len(step)>.12*.12&&len(p->result)>.12*.12&&
        double(step[0])*p->result[0]+double(step[2])*p->result[2]<0.;
    streak=reverse?streak+1:0;r.reversals=streak;
    Trigger(r,(len(step)>.75*.75?Large:0u)|(streak>=3?Reversing:0u));
}
inline void Desired(Frame& r,const Pose& input,const Pose& output,Id id=0){
    if(id!=r.job||(r.present&Target)){r.flags|=ExtraJob;if(Bad(output.data(),3))Trigger(r,Invalid);return;}
    r.targetInput=input;r.target=output;r.present|=Target;r.writer=0xaefd5e;
    r.targetOrder=++serial;r.targetTick=GetTickCount64();r.thread=GetCurrentThreadId();
    if(auto* p=Prior();p&&(p->present&Target)&&!(r.flags&(Load|Gap|Relocated))){
        r.previous=p->target;r.present|=Previous;
    }
    if(Bad(output.data(),3))Trigger(r,Invalid);
}
inline Id Age(Id now,Id received){return received&&now>=received?now-received:UINT64_MAX;}
template<class Display,class Remote>
inline void Placement(Frame& r,bool placed,const Display& draw,const Remote& latest,Id at){
    if(!placed)return;
    r.flags|=Placed;r.present|=Applied;r.applied=draw.sourceSeq;r.appliedUpper=draw.upperSeq;
    r.appliedAge=Age(at,latest.lowerReceived);r.upperAge=Age(at,latest.upperReceived);
}
inline void Network(Frame& r,Id sequence,Id at,Id teleports,bool cached,bool paired,bool dodge,Id now){
    r.present|=Received;r.received=sequence;r.ageMs=Age(now,at);r.teleports=teleports;
    const auto* prior=Prior();
    const bool fresh=(r.flags&Load)||(prior&&(prior->present&Received)&&
        (prior->stream!=r.stream||prior->ownerStart!=r.ownerStart));
    if(teleportKnown&&!fresh&&teleports>lastTeleport)r.flags|=Teleport;
    lastTeleport=teleports;teleportKnown=true;
    if(cached)r.flags|=Cached;
    if(paired)r.flags|=Pair;
    if(dodge)r.flags|=Dodge;
    if(auto* p=Prior();p&&(p->present&Received)&&!(r.flags&(Load|Gap|Relocated))){
        if(p->stream!=r.stream||p->ownerStart!=r.ownerStart){r.flags|=Load;streak=0;return;}
        if(p->received==sequence)r.flags|=Repeated;
        if((p->flags^r.flags)&Pair)r.flags|=PairChange;
    }
}
inline void ReceivedList(Key key,const WireList& list){
    Edit(key,[&](Frame& r){
        if(r.listCount==r.lists.size()){r.flags|=Clipped;++dropped;return;}
        if(list.count>list.clips.size())r.flags|=Clipped;
        r.lists[r.listCount++]=list;
    });
}
inline void Encode(std::ostream& out,const Frame& r,const char* part){
    const auto& k=r.key;
    out<<"{\"part\":\""<<part<<"\",\"life\":"<<k.life<<",\"generation\":"<<k.generation
       <<",\"frame\":"<<k.frame<<",\"actor\":"<<k.actor<<",\"controller\":"<<k.controller;
    const auto scalar=[&](const char* name,auto x){out<<",\""<<name<<"\":"<<x;};
    const auto known=[&](const char* name,auto x,bool have){
        if(have)scalar(name,x);
        else out<<",\""<<name<<"\":null";
    };
    const auto bits=[&](const char* name,const auto& a,bool have){
        if(!have){known(name,0,false);return;}
        out<<",\""<<name<<"\":[";
        for(size_t i=0;i<a.size();++i)out<<(i?",":"")<<std::bit_cast<unsigned>(a[i]);
        out<<']';
    };
    out<<",\"placement\":\""<<r.placement<<"\"";
    known("appliedAge",r.appliedAge,(r.present&Applied)&&r.appliedAge!=UINT64_MAX);
    known("upperAge",r.upperAge,(r.present&Applied)&&r.upperAge!=UINT64_MAX);
    scalar("ticket",r.ticket);
    scalar("handle",r.handle);
    known("stream",r.stream,(r.present&Received));
    known("ownerStart",r.ownerStart,(r.present&Received));
    scalar("relocations",r.relocations);
    scalar("tick",r.tick);
    known("job",r.job,r.job!=0);
    known("thread",r.thread,(r.present&Target));
    known("parent",r.parent,(r.present&Parent));
    known("state",r.state,r.job!=0);
    known("received",r.received,(r.present&Received));
    known("ageMs",r.ageMs,(r.present&Received)&&r.ageMs!=UINT64_MAX);
    known("lower",r.lower,(r.present&Draw));
    known("upper",r.upper,(r.present&Draw));
    known("sourceUs",r.sourceUs,(r.present&Received));
    known("teleports",r.teleports,(r.present&Received));
    known("applied",r.applied,(r.present&Applied));
    known("appliedUpper",r.appliedUpper,(r.present&Applied));
    scalar("order",r.order);
    known("targetOrder",r.targetOrder,(r.present&Target));
    known("targetTick",r.targetTick,(r.present&Target));
    known("writer",r.writer,(r.present&Target));
    known("placementOrder",r.placementOrder,r.placementOrder!=0);
    known("readOrder",r.readOrder,(r.present&World));
    known("cacheOrder",r.cacheOrder,(r.present&Cache));
    scalar("drops",r.drops);
    scalar("flags",r.flags);
    scalar("present",r.present);
    scalar("reason",r.reason);
    scalar("reversals",r.reversals);
    known("gate",r.gate,(r.present&Received));
    known("mode",r.mode,(r.present&Received));
    known("footMask",r.footMask,(r.present&Feet));
    known("badFeet",r.badFeet,(r.present&Feet));
    scalar("jobs",r.jobs);
    scalar("conversions",r.conversions);
    known("paused",r.paused,r.paused>=0);
    known("seconds",std::bit_cast<unsigned>(r.seconds),(r.present&Timing));
    known("animationSeconds",std::bit_cast<unsigned>(r.animationSeconds),(r.present&JobClock));
    known("scale",std::bit_cast<unsigned>(r.scale),r.job!=0);
    bits("local",r.local,(r.present&Local));
    bits("world",r.world,(r.present&World));
    bits("reference",r.reference,(r.present&Reference));
    bits("targetInput",r.targetInput,(r.present&Target));
    bits("target",r.target,(r.present&Target));
    bits("previous",r.previous,(r.present&Previous));
    bits("before",r.before,(r.present&Before));
    bits("after",r.after,(r.present&After));
    bits("cacheBefore",r.cacheBefore,(r.present&Cache));
    bits("cacheAfter",r.cacheAfter,(r.present&Cache));
    bits("result",r.result,(r.present&Result));
    bits("requested",r.requested,r.placementOrder!=0);
    bits("stored",r.stored,(r.present&Stored));
    scalar("cacheOutcome",r.cacheOutcome);
    out<<",\"operations\":[";
    for(unsigned i=0;i<r.operationCount;++i){
        const auto& op=r.operations[i];
        out<<(i?",":"")<<"{\"order\":"<<op.order;
        scalar("thread",op.thread);scalar("method",op.method);known("caller",op.caller,op.caller!=0);
        scalar("flags",op.flags);scalar("present",op.present);
        known("physics",std::bit_cast<unsigned>(op.physics),op.present&Physics);
        bits("delta",op.delta,op.present&Conversion);
        bits("velocityIn",op.velocityIn,op.present&VelocityIn);
        bits("velocityOut",op.velocityOut,op.present&VelocityOut);
        out<<'}';
    }
    out<<"],\"receivedCommands\":";
    if(!r.listCount){out<<"null}\n";return;}
    out<<'[';
    for(unsigned i=0;i<r.listCount;++i){
        const auto& list=r.lists[i];
        out<<(i?",":"")<<"{\"sequence\":"<<list.sequence;
        scalar("skeleton",list.skeleton);scalar("epoch",list.epoch);scalar("words",list.words);
        scalar("clipCount",list.count);
        out<<",\"clips\":[";
        for(unsigned j=0;j<list.count&&j<list.clips.size();++j){
            const auto& c=list.clips[j];
            out<<(j?",":"")<<"{\"id\":"<<c.id;
            scalar("skeleton",c.skeleton);scalar("slot",c.slot);scalar("offset",c.offset);
            scalar("phaseBits",c.phaseBits);out<<'}';
        }
        out<<"]}";
    }
    out<<"]}\n";
}
// Only the existing incident writer owns file handles and the sent cursor.
// Publication is monotonic. No worker reuses or edits a published row.
inline void Serve(const std::filesystem::path& prefix) noexcept {
    for(unsigned i=0;i<reserved.load();++i){
        auto& w=windows[i];const auto end=w.available.load(std::memory_order_acquire);
        if(end==w.sent)continue;
        try{
            auto path=prefix;path+=L".motion-"+std::to_wstring(i+1)+L".jsonl";
            std::ofstream out(path,std::ios::app|std::ios::binary);
            if(!w.sent)for(unsigned j=0;j<w.count;++j)Encode(out,w.prefix[j],j+1==w.count?"warning":"before");
            for(unsigned j=std::max(w.sent,1u);j<end;++j)Encode(out,w.completion[j-1],j==1?"final":"after");
            out.flush();if(out)++written;else ++errors;
        }catch(...){++errors;}
        w.sent=end;
    }
}
}
