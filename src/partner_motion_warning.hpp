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
    Corrected=8192,Repaired=16384,Placed=32768,ReadBack=65536,PredictedClear=131072,
    PairChange=262144,Stopped=524288,ExtraConversion=1048576,IndependentSet=2097152,Overflow=4194304};
enum Present:unsigned {Timing=1,Received=2,Draw=4,Before=8,After=16,Local=32,World=64,
    Target=128,Previous=256,Result=512,Stored=1024,VelocityIn=2048,VelocityOut=4096,
    Physics=8192,Feet=16384,Program=32768,Reference=65536,Conversion=131072,Applied=262144,
    JobClock=524288,Parent=1048576,Cache=2097152};
struct Key {Id life{},generation{},actor{},controller{},frame{};bool operator==(const Key&)const=default;};
struct Clip {Id asset{};float phase{},weight{},previousPhase{},previousWeight{};unsigned slot{},prior{},store{},sample{};};
struct Clips {std::array<Clip,8> clip{};unsigned count{},partial{};};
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
    float seconds{},animationSeconds{},scale{},fraction{},animationMs{},playClock{};
    double replayMs{};
    Pose local{},world{},reference{},targetInput{},target{},previous{},before{},after{},cacheBefore{},cacheAfter{},result{};
    std::array<float,7> requested{};
    Vec stored{};
    unsigned cacheOutcome{},operationCount{};
    std::array<Operation,4> operations{};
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
inline void FinishPlacement(Frame& r,const char* reason){
    r.placement=reason;
    if(!(r.flags&Placed))r.flags|=PlacementRefused;
}
inline void Commit(Frame& r,Operation op){
    op.order=++serial;op.thread=GetCurrentThreadId();
    if(op.method==2||(op.flags&Stopped)){
        if(r.conversions++)r.flags|=ExtraConversion;
        if(op.caller==0xba859c)op.flags|=Landing;
        if(op.caller==0xde7ab0)op.flags|=PredictedClear;
    }else op.flags|=IndependentSet;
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
    if(id!=r.job){if(Bad(step.data(),3))Trigger(r,Invalid);return;}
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
inline void Desired(Frame& r,const Pose& input,const Pose& output,Id id=0){
    if(id!=r.job||(r.present&Target)){r.flags|=ExtraJob;if(Bad(output.data(),3))Trigger(r,Invalid);return;}
    r.targetInput=input;r.target=output;r.present|=Target;r.writer=0xaefd5e;
    r.targetOrder=++serial;r.targetTick=GetTickCount64();r.thread=GetCurrentThreadId();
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
inline void ProgramSample(Frame& r,Clips clips,float clock,bool continuous=true){
    if(r.present&Program){r.flags|=ExtraJob;return;}
    if(clips.partial)r.flags|=Clipped;
    const auto* p=Prior();
    if(continuous&&p&&!(r.flags&(Relocated|Load|Gap)))for(unsigned i=0;i<clips.count;++i){
        auto& c=clips.clip[i];
        for(unsigned j=0;j<p->roots.count;++j){
            const auto& old=p->roots.clip[j];
            if(c.asset==old.asset&&c.slot==old.slot&&c.store==old.store){
                c.previousPhase=old.phase;c.previousWeight=old.weight;c.prior=1;break;
            }
        }
    }
    r.roots=clips;r.playClock=clock;r.present|=Program;
}
// Evaluate only clip metadata. A restore replaces the entire slot, including
// when the corresponding capture is unavailable.
struct ReplayDraw {
    Key key{};
    Id owner{},rig{},resource{},epoch{},serial{};
    std::array<unsigned,2> time{};
};
struct Replay {
    ReplayDraw last{};
    Clips saved[2]{};
    unsigned valid{};
    bool Advance(ReplayDraw d,Id completed){
        auto k=last.key;k.frame=d.key.frame;
        const bool continuous=last.serial&&last.serial==completed&&last.serial+1==d.serial&&
            last.owner==d.owner&&last.rig==d.rig&&last.resource==d.resource&&last.epoch==d.epoch&&
            k==d.key&&d.key.frame-last.key.frame<=1;
        if(!d.owner||!continuous)valid=0;
        for(unsigned i=0;i<2;++i)if(!d.time[i]||last.time[i]!=d.time[i])valid&=~(1u<<i);
        last=d;return continuous;
    }
};
inline Clips Unknown(){Clips c{};c.partial=1;return c;}
inline Clips Mix(const Clips& a,const Clips& b,float x,bool normal){
    Clips out{};
    auto add=[&](const Clips& src,float factor,unsigned limit){
        if(!factor)return;
        out.partial|=src.partial;
        for(unsigned i=0;i<src.count;++i){
            auto c=src.clip[i];c.weight*=factor;
            if(!c.weight)continue;
            if(out.count==limit){out.partial=1;break;}
            out.clip[out.count++]=c;
        }
    };
    const float left=normal?1.f-x:1.f;
    // Reserve space for both sides if a very large blend exceeds the row cap.
    add(b,x,8-(left?std::min(a.count,4u):0));
    add(a,left,8);
    return out;
}
template<class Feather,class Store>
inline Clips RootClips(const unsigned* words,unsigned n,Feather feather,Replay& replay,Store store){
    thread_local std::array<Clips,64> slots;
    Id present{};
    const auto unknown=Unknown();
    const auto get=[&](unsigned i)->const Clips&{return present&(Id{1}<<i)?slots[i]:unknown;};
    const auto set=[&](unsigned i,const Clips& c){slots[i]=c;present|=Id{1}<<i;};
    const auto fail=[&]{replay.valid=0;return Unknown();};
    if(!n||n>1280)return fail();
    unsigned limit=64;
    for(unsigned at=0;at<n;){
        const auto p=words+at;
        const unsigned op=*p&65535,size=*p>>16;
        if(size<2||size>n-at)return fail();
        at+=size;
        if(op==3&&at==2&&p[1]&&p[1]<=64){limit=p[1];continue;}
        if(op==4&&size==2&&at==n)return get(0);
        if(op==7&&size==6&&p[4]<limit){
            Clips c{};c.count=1;
            c.clip[0]={Id(p[2])|(Id(p[3])<<32),std::bit_cast<float>(p[5]),1.f,0,0,p[4]};
            set(p[4],c);
        }else if((op==8||op==9)&&size==(op==8?6u:12u)&&p[1]<limit&&p[2]<limit&&
                 (p[3]==p[1]||p[3]==p[2])){
            float mix=std::bit_cast<float>(p[5]);
            if((op==9&&!feather(p,mix))||!std::isfinite(mix)||mix<0||mix>1)set(p[3],Unknown());
            else set(p[3],Mix(get(p[1]),get(p[2]),mix,p[4]==1));
        }else if(op==15&&size==4&&p[1]<limit&&p[2]<limit)set(p[2],get(p[1]));
        else if(op==13&&size==2&&p[1]<limit)set(p[1],{});
        else if((op==12||op==0x20)&&size==10&&p[1]<limit)set(p[1],Unknown());
        else if((op==0x21||op==0x22)&&size==4&&p[1]<limit){
            const bool capture=op==0x22;
            const int i=store(Id(p[2])|(Id(p[3])<<32),capture);
            if(capture){
                if(i<0||i>1||!replay.last.owner){replay.valid=0;continue;}
                auto& saved=replay.saved[i];saved=get(p[1]);
                for(unsigned j=0;j<saved.count;++j){
                    saved.clip[j].store=i+1;saved.clip[j].sample=replay.last.time[i];
                }
                replay.valid|=1u<<i;
            }else set(p[1],i>=0&&i<2&&(replay.valid&(1u<<i))?replay.saved[i]:Unknown());
        }else if(op!=10&&op!=11&&op!=25&&op!=27&&op!=28&&op!=29)return fail();
    }
    return get(0);
}
template<class Feather> inline Clips RootClips(const unsigned* words,unsigned n,Feather feather){
    Replay scratch{};
    return RootClips(words,n,feather,scratch,[](Id,bool){return -1;});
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
    scalar("cacheOutcome",r.cacheOutcome);
    out<<",\"operations\":[";
    for(unsigned i=0;i<r.operationCount;++i){
        const auto& op=r.operations[i];
        out<<(i?",":"")<<"{\"order\":"<<op.order;
        scalar("thread",op.thread);scalar("method",op.method);scalar("caller",op.caller);
        scalar("flags",op.flags);scalar("present",op.present);
        scalar("physics",std::bit_cast<unsigned>(op.physics));
        bits("delta",op.delta);bits("velocityIn",op.velocityIn);bits("velocityOut",op.velocityOut);
        out<<'}';
    }
    out<<']';
    const auto status=!(r.present&Program)?"missing":r.roots.partial?(r.roots.count?"partial":"unknown"):
        r.roots.count?"present":"empty";
    out<<",\"clipStatus\":\""<<status<<"\"";
    out<<",\"clips\":[";
    for(unsigned i=0;i<r.roots.count;++i){
        const auto& c=r.roots.clip[i];
        out<<(i?",":"")<<"{\"asset\":"<<c.asset<<",\"slot\":"<<c.slot<<",\"prior\":"<<c.prior;
        scalar("store",c.store);scalar("sampleMs",c.sample);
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
