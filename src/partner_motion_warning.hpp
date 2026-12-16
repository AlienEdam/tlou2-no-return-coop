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
    Cached=128,Repeated=256,Fallback=512,ExtraJob=1024,Clipped=2048,Refused=4096,
    Corrected=8192,Repaired=16384,Placed=32768,ReadBack=65536,PredictedClear=131072,
    PairChange=262144,Stopped=524288,ExtraConversion=1048576};
enum Present:unsigned {Timing=1,Received=2,Draw=4,Before=8,After=16,Local=32,World=64,
    Target=128,Previous=256,Result=512,Stored=1024,VelocityIn=2048,VelocityOut=4096,
    Physics=8192,Feet=16384,Program=32768,Reference=65536,Conversion=131072,Applied=262144,
    JobClock=524288,Parent=1048576,Cache=2097152};
struct Key {Id life{},generation{},actor{},controller{},frame{};bool operator==(const Key&)const=default;};
struct Clip {Id asset{};float phase{},weight{},previousPhase{},previousWeight{};unsigned slot{},prior{};};
struct Clips {std::array<Clip,8> clip{};unsigned count{},partial{};};
struct Frame {
    Key key{};
    Id ticket{},handle{},stream{},ownerStart{},relocations{},tick{},job{},thread{},caller{},parent{},state{},
       received{},ageMs{},lower{},upper{},sourceUs{},teleports{},applied{},appliedUpper{},order{},
       targetOrder{},targetTick{},writer{},placementOrder{},readOrder{},conversionOrder{},cacheOrder{},drops{};
    const char* placement{"unobserved"}; // immutable reason literals only
    Id appliedAge{},upperAge{};
    unsigned flags{},present{},reason{},reversals{},gate{},mode{},footMask{},badFeet{},jobs{},conversions{};
    int paused{-1};
    float seconds{},animationSeconds{},physics{},scale{},fraction{},animationMs{},playClock{};
    double replayMs{};
    Pose local{},world{},reference{},targetInput{},target{},previous{},before{},after{},cacheBefore{},cacheAfter{},result{};
    std::array<float,7> requested{};
    Vec stored{},delta{},velocityIn{},velocityOut{};
    Clips roots{};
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
    if(load){perLife=claimed=0;relocations=lastTeleport=0;}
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
    w.prefix[used]=r;w.count=used+1;
    ++perLife;claimed|=reason;reserved.store(n+1);
    w.available.store(1,std::memory_order_release);wake.release();
}
inline bool Bad(const float* p,unsigned n){
    for(unsigned i=0;i<n;++i)if(!std::isfinite(p[i]))return true;
    return false;
}
inline void Step(Frame& r,const Pose& step){
    if(r.present&Result){r.flags|=ExtraJob;if(Bad(step.data(),3))Trigger(r,Invalid);return;}
    r.result=step;r.present|=Result;
    if(Bad(step.data(),3)){streak=0;Trigger(r,Invalid);return;}
    const auto len=[](const Pose& v){return double(v[0])*v[0]+double(v[2])*v[2];};
    const auto* p=Prior();
    const bool reverse=p&&(p->present&Result)&&p->key.life==r.key.life&&p->key.generation==r.key.generation&&!(r.flags&(Gap|Load|Relocated|Teleport))&&
        !(p->flags&Teleport)&&!Bad(p->result.data(),3)&&len(step)>.12*.12&&len(p->result)>.12*.12&&
        double(step[0])*p->result[0]+double(step[2])*p->result[2]<0.;
    streak=reverse?streak+1:0;r.reversals=streak;
    Trigger(r,(len(step)>.75*.75?Large:0u)|(streak>=3?Reversing:0u));
}
inline void Desired(Frame& r,const Pose& input,const Pose& output){
    if(++r.jobs>1){r.flags|=ExtraJob;if(Bad(output.data(),3))Trigger(r,Invalid);return;}
    r.targetInput=input;r.target=output;r.present|=Target;r.writer=0xaefd5e;
    r.targetOrder=++serial;r.targetTick=GetTickCount64();r.thread=GetCurrentThreadId();r.job=r.targetOrder;
    if(auto* p=Prior();p&&(p->present&Target)&&!(r.flags&(Load|Gap|Relocated))){
        r.previous=p->target;r.present|=Previous;
    }
    if(Bad(output.data(),3))Trigger(r,Invalid);
}
inline void Network(Frame& r,Id sequence,Id at,Id teleports,bool cached,bool paired,bool dodge){
    r.present|=Received;r.received=sequence;r.ageMs=r.tick>=at?r.tick-at:0;r.teleports=teleports;
    if(teleports!=lastTeleport)r.flags|=Teleport;
    lastTeleport=teleports;
    if(cached)r.flags|=Cached;
    if(paired)r.flags|=Pair;
    if(dodge)r.flags|=Dodge;
    if(auto* p=Prior();p&&(p->present&Received)&&!(r.flags&(Load|Gap|Relocated))){
        if(p->stream!=r.stream||p->ownerStart!=r.ownerStart){r.flags|=Load;streak=0;return;}
        if(p->received==sequence)r.flags|=Repeated;
        if((p->flags^r.flags)&Pair)r.flags|=PairChange;
    }
}
inline Id Age(const Frame& r,Id seq){
    if(seq&&seq==r.received)return r.ageMs;
    for(unsigned i=0;i<used;++i){
        const auto& p=history[(cursor+127-i)%128];
        if(p.key.life!=r.key.life)break;
        if(seq&&p.received==seq&&r.stream==p.stream&&r.ownerStart==p.ownerStart&&r.tick>=p.tick)
            return r.tick-p.tick+p.ageMs;
    }
    return UINT64_MAX;
}
inline void ProgramSample(Frame& r,Clips clips,float clock){
    if(r.present&Program){r.flags|=ExtraJob;return;}
    if(clips.partial)r.flags|=Clipped;
    const auto* p=Prior();
    if(p&&!(r.flags&(Relocated|Load|Gap)))for(unsigned i=0;i<clips.count;++i){
        auto& c=clips.clip[i];
        for(unsigned j=0;j<p->roots.count;++j){
            const auto& old=p->roots.clip[j];
            if(c.asset==old.asset&&c.slot==old.slot){
                c.previousPhase=old.phase;c.previousWeight=old.weight;c.prior=1;break;
            }
        }
    }
    r.roots=clips;r.playClock=clock;r.present|=Program;
}
// Follow slot zero backwards through the final draw program. A missing mask
// invalidates that branch, never substitute a uniform factor for a sparse one.
template<class Feather> inline Clips RootClips(const unsigned* words,unsigned n,Feather feather){
    Clips result{};
    unsigned short offsets[640];unsigned count=0;
    if(n>1280){result.partial=1;return result;}
    for(unsigned at=0;at<n;){
        unsigned size=words[at]>>16;
        if(size<2||size>n-at){result.partial=1;return result;}
        offsets[count++]=static_cast<unsigned short>(at);at+=size;
    }
    float weights[64]{};weights[0]=1;
    while(count){
        auto p=words+offsets[--count];unsigned op=*p&65535,size=*p>>16;
        if(op==7&&size>=6&&p[4]<64){
            float weight=weights[p[4]];weights[p[4]]=0;
            if(weight<=0)continue;
            if(result.count==result.clip.size()){result.partial=1;continue;}
            result.clip[result.count++]={Id(p[2])|(Id(p[3])<<32),std::bit_cast<float>(p[5]),weight,0,0,p[4],0};
        }else if((op==8||op==9)&&size>=6&&p[1]<64&&p[2]<64){
            auto& dst=weights[p[3]==p[2]?p[2]:p[1]];
            const float amount=dst;dst=0;if(!amount)continue;
            float mix=std::bit_cast<float>(p[5]);
            if((op==9&&(size!=12||!feather(p,mix)))||!std::isfinite(mix)){result.partial=1;continue;}
            mix=std::clamp(mix,0.f,1.f);
            auto add=[&](unsigned index,float x){weights[index]=std::min(1.f,weights[index]+x*amount);};
            add(p[1],p[4]==1?1.f-mix:1.f);add(p[2],mix);
        }else if(op==15&&size>=3&&p[1]<64&&p[2]<64){
            const float copy=weights[p[2]];weights[p[2]]=0;weights[p[1]]=std::min(1.f,weights[p[1]]+copy);
        }else if((op==13||op==12)&&p[1]<64)weights[p[1]]=0;
        else if(op==7||op==8||op==9||op==15||op==13||op==12){result.partial=1;break;}
        else if(op!=3&&op!=4&&op!=10&&op!=11&&op!=25)result.partial=1;
    }
    return result;
}
inline void Encode(std::ostream& out,const Frame& r,const char* part){
    const auto& k=r.key;
    out<<"{\"part\":\""<<part<<"\",\"life\":"<<k.life<<",\"generation\":"<<k.generation
       <<",\"frame\":"<<k.frame<<",\"actor\":"<<k.actor<<",\"controller\":"<<k.controller;
    const auto scalar=[&](const char* name,auto x){out<<",\""<<name<<"\":"<<x;};
    const auto bits=[&](const char* name,const auto& a){
        out<<",\""<<name<<"\":[";
        for(size_t i=0;i<a.size();++i)out<<(i?",":"")<<std::bit_cast<unsigned>(a[i]);
        out<<']';
    };
    out<<",\"placement\":\""<<r.placement<<"\"";
    scalar("appliedAge",r.appliedAge);scalar("upperAge",r.upperAge);
    scalar("ticket",r.ticket);
    scalar("handle",r.handle);
    scalar("stream",r.stream);
    scalar("ownerStart",r.ownerStart);
    scalar("relocations",r.relocations);
    scalar("tick",r.tick);
    scalar("job",r.job);
    scalar("thread",r.thread);
    scalar("caller",r.caller);
    scalar("parent",r.parent);
    scalar("state",r.state);
    scalar("received",r.received);
    scalar("ageMs",r.ageMs);
    scalar("lower",r.lower);
    scalar("upper",r.upper);
    scalar("sourceUs",r.sourceUs);
    scalar("teleports",r.teleports);
    scalar("applied",r.applied);
    scalar("appliedUpper",r.appliedUpper);
    scalar("order",r.order);
    scalar("targetOrder",r.targetOrder);
    scalar("targetTick",r.targetTick);
    scalar("writer",r.writer);
    scalar("placementOrder",r.placementOrder);
    scalar("readOrder",r.readOrder);
    scalar("conversionOrder",r.conversionOrder);
    scalar("cacheOrder",r.cacheOrder);
    scalar("drops",r.drops);
    scalar("flags",r.flags);
    scalar("present",r.present);
    scalar("reason",r.reason);
    scalar("reversals",r.reversals);
    scalar("gate",r.gate);
    scalar("mode",r.mode);
    scalar("footMask",r.footMask);
    scalar("badFeet",r.badFeet);
    scalar("jobs",r.jobs);
    scalar("conversions",r.conversions);
    scalar("paused",r.paused);
    scalar("seconds",std::bit_cast<unsigned>(r.seconds));
    scalar("animationSeconds",std::bit_cast<unsigned>(r.animationSeconds));
    scalar("physics",std::bit_cast<unsigned>(r.physics));
    scalar("scale",std::bit_cast<unsigned>(r.scale));
    scalar("fraction",std::bit_cast<unsigned>(r.fraction));
    scalar("animationMs",std::bit_cast<unsigned>(r.animationMs));
    scalar("playClock",std::bit_cast<unsigned>(r.playClock));
    scalar("replayMs",std::bit_cast<Id>(r.replayMs));
    bits("local",r.local);
    bits("world",r.world);
    bits("reference",r.reference);
    bits("targetInput",r.targetInput);
    bits("target",r.target);
    bits("previous",r.previous);
    bits("before",r.before);
    bits("after",r.after);
    bits("cacheBefore",r.cacheBefore);
    bits("cacheAfter",r.cacheAfter);
    bits("result",r.result);
    bits("requested",r.requested);
    bits("stored",r.stored);
    bits("delta",r.delta);
    bits("velocityIn",r.velocityIn);
    bits("velocityOut",r.velocityOut);
    out<<",\"clips\":[";
    for(unsigned i=0;i<r.roots.count;++i){
        const auto& c=r.roots.clip[i];
        out<<(i?",":"")<<"{\"asset\":"<<c.asset<<",\"slot\":"<<c.slot<<",\"prior\":"<<c.prior;
        bits("phaseWeightPrevious",Vec{c.phase,c.weight,c.previousPhase,c.previousWeight});out<<'}';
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
