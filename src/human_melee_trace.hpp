#pragma once
#include <windows.h>
#include <bit>
#include <cmath>
#include "human_melee_queue.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <iomanip>
#include <mutex>
#include <optional>
#include <ostream>
#include <vector>

namespace standalone::human_melee_trace {
using Id=std::uint64_t;
using Life=std::array<Id,8>; // host boot, guest boot, run, encounter, spawner, occurrence, host id, guest id
using Pose=std::array<float,7>; // world xyz and quaternion xyzw
using Position=std::array<float,3>;
enum class Route : unsigned {Direct, Ai, Continuation, Script};
enum class Event : unsigned {Selection, Returned, Clip, Alignment, Contact, Release, FirstDraw, LastLive, FirstDead, DeadStep, Signed, Selector, Ended, Bound, RoleBound};
inline constexpr const char* Events[]{"entry","return","clip","alignment","contact","release","firstDraw","lastLive","firstDead","deadStep","signed","selector","ended","bound","roleBound"};
inline constexpr const char* Routes[]{"direct","ai","continuation","script"};
inline std::atomic<bool> enabled{false};
inline std::atomic<Id> sequence{};
inline constexpr char OldAllocation[]="stock action generation retired";
inline constexpr char LeftAddress[]="stock controller ended the action";
struct ErrorGuard {DWORD saved=GetLastError();~ErrorGuard(){SetLastError(saved);}};

struct Wire {
    Id episode{},serial{},phase{},move{},root{},previous{},spawner{},ordinal{},hostId{},guestId{};
    unsigned channel{};bool issuerHost{},npcFirst{};Life target{};Id attacker{},defender{};
    bool operator==(const Wire&)const=default;
};
struct Role {
    Id actor{},id{},slot{},generation{},controller{},allocation{},allocationGeneration{},move{},clip{};
    bool ordered{},slotKnown{};
    unsigned resource{}; // 0 untested, 1 unavailable on this rig, 2 drawable
    std::optional<Pose> pose;
    Id rig{},model{},allocationSlot{};
};
struct Record {
    Life life{};
    Id call{},parent{},us{},frame{},move{},result{},resultGeneration{},actor{},clip{};
    unsigned playerRole{},seat{};
    bool host{};
    Route route{};
    Event event{};
    Wire wire{};
    std::array<Role,2> roles{};
    std::optional<Pose> reference,locator;
    float phase{};
    const char* reason="";
    struct Begin {Id track{},layer{},definition{},ticket{},resolved{};unsigned role{};bool hasReference{};} begin;
    bool bindingRead{};
    std::optional<std::array<float,2>> constructorYaw;
    std::array<std::optional<std::array<float,3>>,2> constructorPosition{};
    std::optional<float> beginReferenceYaw;
};
inline bool BothBound(const Record& r){
    return r.result&&r.resultGeneration&&std::all_of(r.roles.begin(),r.roles.end(),[&](const Role& role){
        return role.ordered&&role.controller&&role.allocation==r.result&&role.allocationGeneration==r.resultGeneration&&role.move==r.move&&role.clip;
    });
}
template<class Read> inline bool RoleTrack(Id definition,unsigned role,Read read,Id& track){
    // The stock role selector uses inline 0xa0-byte rows when the alternate table exists.
    Id table{},rows{};track=0;
    if(!definition||role>=2||!read(definition+0x120,table))return false;
    if(!table)return read(definition+0x68+role*8,track);
    if(!read(table+8,rows)||!rows||rows>UINTPTR_MAX-0xa0*role)return false;
    track=rows+0xa0*role;return true;
}
// Fixed counters retain hook entries and first refusal reasons without creating per-call records.
enum class Probe : unsigned {Begin,Channel,TakeHit,PlayerHit,Dispatch,Start,Binding,Asset,PlayerBind,Count};
enum class Verdict : unsigned {Entered,Recorded,Arguments,Channels,NoAction,OrderedPair,Phase,SourceHandle,
    NoDispatch,StockDeclined,Track,Output,NoReference,NoLocator,EmptyRole,OtherAction,Unreadable,Ambiguous,Fiber,Ended,
    Arity,ArgumentRead,SourceRead,SourceGeneration,AssetMissing,AssetId,AssetHierarchy,AssetFrames,AssetRig,Count};
inline constexpr const char* ProbeNames[]{"begin","alignment","takeHit","playerHit","dispatch","npcControllerStart","binding","roleAsset","playerControllerPublish"};
inline constexpr const char* VerdictNames[]{"entered","recorded","arguments","channels","noAction","orderedPair","phase","sourceHandle",
    "noDispatch","stockDeclined","track","output","noReference","noLocator","emptyRole","otherAction","unreadable","ambiguous","fiber","ended",
    "argumentCount","argumentRead","sourceRead","sourceGeneration","noAsset","assetSid","differentHierarchy","noFrames","rigChanged"};
static_assert(std::size(ProbeNames)==static_cast<unsigned>(Probe::Count)&&std::size(VerdictNames)==static_cast<unsigned>(Verdict::Count));
inline std::atomic<Id> probes[std::size(ProbeNames)][std::size(VerdictNames)]{};
inline std::atomic<Id> humanProbes[std::size(ProbeNames)][std::size(VerdictNames)]{};
inline void CountProbe(Probe p,Verdict v,bool participant=false){
    probes[static_cast<unsigned>(p)][static_cast<unsigned>(v)].fetch_add(1,std::memory_order_relaxed);
    if(participant)humanProbes[static_cast<unsigned>(p)][static_cast<unsigned>(v)].fetch_add(1,std::memory_order_relaxed);
}
inline void WriteProbes(std::ostream& out,bool participant=false){
    out<<'{';
    for(unsigned p=0;p<std::size(ProbeNames);++p){
        if(p)out<<',';out<<std::quoted(ProbeNames[p])<<":{";
        for(unsigned v=0;v<std::size(VerdictNames);++v){
            if(v)out<<',';out<<std::quoted(VerdictNames[v])<<':'<<(participant?humanProbes[p][v]:probes[p][v]).load(std::memory_order_relaxed);
        }
        out<<'}';
    }
    out<<'}';
}
struct Store {
    Life life{};
    Id body{},handle{},generation{},rig{},model{},segment{},first{},last{},begin{},end{},caller{};
    const char* site{};
    bool matrix{},world{};
    Position before{},after{};
    std::optional<Position> submitted,other;
    const char* origin{};
};
template<class Range> inline void Values(std::ostream& out,const Range& values){
    out<<'[';bool comma=false;
    for(const auto& value:values){if(comma)out<<',';out<<value;comma=true;}
    out<<']';
}
template<class T> inline void Maybe(std::ostream& out,const std::optional<T>& value){
    if(value)Values(out,*value);else out<<"null";
}
inline void Write(std::ostream& out,const Record& row){
    out<<"{\"event\":"<<std::quoted(Events[static_cast<unsigned>(row.event)])<<",\"life\":";Values(out,row.life);
    out<<",\"host\":"<<row.host<<",\"seat\":"<<row.seat<<",\"playerRole\":"<<row.playerRole
       <<",\"route\":"<<std::quoted(Routes[static_cast<unsigned>(row.route)])<<",\"call\":"<<row.call
       <<",\"parent\":"<<row.parent<<",\"us\":"<<row.us<<",\"frame\":"<<row.frame<<",\"move\":"<<row.move
       <<",\"allocation\":"<<row.result<<",\"generation\":"<<row.resultGeneration<<",\"actor\":"<<row.actor
       <<",\"clip\":"<<row.clip<<",\"phase\":"<<row.phase<<",\"reason\":"<<std::quoted(row.reason)
       <<",\"wire\":";Values(out,std::array{row.wire.episode,row.wire.serial,row.wire.phase,row.wire.move,row.wire.root,row.wire.previous});
    out<<",\"wireChannel\":"<<row.wire.channel<<",\"issuerHost\":"<<row.wire.issuerHost;
    out<<",\"reference\":";Maybe(out,row.reference);out<<",\"locator\":";Maybe(out,row.locator);
    out<<",\"roles\":[";
    for(unsigned i=0;i<2;++i){
        const auto& r=row.roles[i];if(i)out<<',';
        out<<'['<<r.actor<<','<<r.id<<','<<r.slot<<','<<r.generation<<','<<r.controller<<','<<r.allocation<<','
           <<r.allocationGeneration<<','<<r.move<<','<<r.clip<<','<<r.ordered<<','<<r.resource<<',';Maybe(out,r.pose);out<<','<<r.rig<<','<<r.model<<']';
    }
    out<<']';
    if(row.event==Event::Returned&&row.constructorYaw){
        out<<",\"constructorInputYawDeg\":[";
        for(unsigned i=0;i<2;++i){
            if(i)out<<',';
            const float yaw=(*row.constructorYaw)[i];
            if(std::isfinite(yaw))out<<yaw;else out<<"null";
        }
        out<<']';
        out<<",\"constructorInputPosition\":[";
        for(unsigned i=0;i<2;++i){
            if(i)out<<',';
            if(row.constructorPosition[i])Values(out,*row.constructorPosition[i]);else out<<"null";
        }
        out<<']';
    }
    if(row.begin.track){
        out<<",\"beginWitness\":";
        Values(out,std::array<Id,6>{row.begin.role,row.begin.definition,row.begin.track,row.begin.layer,row.begin.ticket,row.begin.resolved});
        out<<",\"beginReferencePresent\":"<<row.begin.hasReference<<",\"beginReferenceYawDeg\":";
        if(row.beginReferenceYaw)out<<*row.beginReferenceYaw;else out<<"null";
    }
    out<<'}';
}
inline void Write(std::ostream& out,const Store& w){
    out<<'[';Values(out,w.life);out<<','<<w.body<<','<<w.handle<<','<<w.generation<<','<<w.rig<<','<<w.model<<','<<w.segment
       <<','<<w.first<<','<<w.last<<','<<w.begin<<','<<w.end<<','<<std::quoted(w.site)<<','<<w.caller
       <<','<<w.matrix<<','<<w.world<<',';Values(out,w.before);out<<',';Values(out,w.after);
    out<<',';Maybe(out,w.submitted);out<<',';Maybe(out,w.other);out<<','<<std::quoted(w.origin?w.origin:"unknown")<<']';
}
enum Loss : unsigned {ActionFull,WriterFull,Contended,WatchFull,FrameFull,BindingLost,Count};
enum Scope : unsigned {ActionEvidence=1,WriterEvidence=2,EntryEvidence=4,Both=3};
inline constexpr Id Forever=~Id{};
inline Id (*clockUs)(){};
inline int ClassOf(const Record& r){return (r.host==(r.seat==0)?0:2)+static_cast<int>(r.playerRole);}
struct LossRange {
    Loss cause{};unsigned scope{};Id first{},last{};Life life{};Id call{};int cls=-1;Id count=1,lastCall{};
};
struct Batch {
    std::vector<Record> actions;
    std::vector<Store> stores;
    std::vector<LossRange> losses;
    std::array<Id,Count> drops{};
    Id collisions{};
    bool present{};
    void Clear(){actions.clear();stores.clear();losses.clear();drops={};collisions=0;present=false;}
    void Add(const LossRange& l){losses.push_back(l);drops[l.cause]+=l.count;}
    void WriteTo(std::ostream& out)const{
        if(!present)return;
        out<<",\"humanMeleeTrace\":{\"v\":2,\"drops\":";Values(out,drops);
        out<<",\"collisions\":"<<collisions<<",\"losses\":[";
        bool comma=false;
        for(const auto& l:losses){
            if(comma)out<<',';comma=true;
            out<<'['<<l.cause<<','<<l.scope<<','<<l.first<<','<<l.last<<',';
            if(l.life[4])Values(out,l.life);else out<<"null";
            out<<','<<l.call<<','<<l.cls<<','<<l.count;
            if(l.lastCall&&l.lastCall!=l.call)out<<','<<l.lastCall;
            out<<']';
        }
        out<<"],\"events\":[";comma=false;
        for(const auto& r:actions){if(comma)out<<',';Write(out,r);comma=true;}
        out<<"],\"stores\":[";comma=false;
        for(const auto& s:stores){if(comma)out<<',';Write(out,s);comma=true;}
        out<<"]}";
    }
};
// When even the loss-detail queue fills, keep counts and the enclosing time
// interval by cause, scope and class. A drain never resets a bank with writers.
class LossOverflow {
    struct Bounds {
        std::atomic<Id> low{Forever},high{};
        void Add(Id a,Id b){
            auto lo=low.load();while(a<lo&&!low.compare_exchange_weak(lo,a)){}
            auto hi=high.load();while(b>hi&&!high.compare_exchange_weak(hi,b)){}
        }
    };
    struct Range {
        std::atomic<Id> count{};
        Bounds time,calls;
        std::array<std::atomic<Id>,8> ids{};
        std::atomic<bool> mixed{};
        void Identity(const Life& life){
            if(!life[4]){mixed=true;return;}
            for(unsigned i=0;i<ids.size();++i){
                const Id value=life[i]+(i==5?1:0); // zero is a valid occurrence.
                Id existing{};
                if(!ids[i].compare_exchange_strong(existing,value)&&existing!=value)mixed=true;
            }
        }
        Life TakeLife(){
            Life life{};for(unsigned i=0;i<ids.size();++i)life[i]=ids[i].exchange(0);
            if(mixed.exchange(false)||!life[4])return {};
            --life[5];return life;
        }
    };
    struct Bank {std::atomic<unsigned> users{};Range ranges[Count][8][5]{};};
    std::array<Bank,2> banks_{};
    std::atomic<Id> epoch_{},pending_{};
    int sealed_=-1;
public:
    void Add(const LossRange& l){
        for(;;){
            const auto epoch=epoch_.load();
            auto& bank=banks_[epoch%2];++bank.users;
            if(epoch_.load()!=epoch){--bank.users;continue;}
            auto& r=bank.ranges[l.cause][l.scope][l.cls+1];
            r.time.Add(l.first,l.last);r.calls.Add(l.call,l.call);r.Identity(l.life);
            r.count+=l.count;pending_+=l.count;--bank.users;return;
        }
    }
    bool Pending()const{return pending_.load(std::memory_order_relaxed)!=0;}
    void Drain(Batch& batch){
        if(sealed_<0){
            if(!Pending())return;
            sealed_=static_cast<int>(epoch_.fetch_add(1)%2);
        }
        auto& bank=banks_[sealed_];
        if(bank.users.load())return;
        for(unsigned c=0;c<Count;++c)for(unsigned scope=1;scope<8;++scope)for(int cls=-1;cls<4;++cls){
            auto& r=bank.ranges[c][scope][cls+1];
            if(const auto n=r.count.exchange(0)){
                const auto first=r.calls.low.exchange(Forever),last=r.calls.high.exchange(0);
                batch.Add({static_cast<Loss>(c),scope,r.time.low.exchange(Forever),r.time.high.exchange(0),
                           r.TakeLife(),first,cls,n,first?last:0});
                pending_-=n;
            }
        }
        sealed_=-1;
    }
};
inline constexpr unsigned ActionLimit=512,WriterLimit=4096,WatchLimit=64,FrameLimit=12;
struct Binding {
    Life life{};Id handle{},generation{},rig{};
    bool operator==(const Binding&)const=default;
};
struct Watch {
    Binding binding{};
    Record action{};
    bool liveAction{},awaitDraw{},awaitPlayer{},sawLive{},sawDead{},jump{},lastMelee{},selector{};
    Id lastFrame{},lastUs{};
    std::optional<Position> lastRig;
    std::array<Store,FrameLimit> pending{};
    unsigned count{},excess{},driftFrames{};Id excessFirst{},excessLast{};
};
class Journal {
    static constexpr unsigned LaneCount=64;
    struct Lane {
        std::mutex lock;
        std::array<unsigned,WatchLimit> slots{};
        unsigned size{};
        std::atomic<unsigned> active{};
        std::array<Id,4> room{};bool roomKnown{};
    };
    static void SetLive(Lane& lane,Watch& w,bool live){
        if(w.liveAction==live)return;
        w.liveAction=live;
        if(live)lane.active.fetch_add(1,std::memory_order_relaxed);
        else lane.active.fetch_sub(1,std::memory_order_relaxed);
    }
    std::array<Lane,LaneCount> lanes_{};
    std::array<Watch,WatchLimit> watches_{};
    std::atomic<Id> free_{Forever};
    std::array<std::atomic<Id>,256> actorLanes_{};
    Mailbox<Record,ActionLimit> actions_;
    Mailbox<Store,WriterLimit> stores_;
    Mailbox<LossRange,1024> losses_;
    LossOverflow overflow_;
    std::atomic<Id> collisions_{};
    static unsigned LaneOf(const Life& life){
        Id key=life[4]^(life[5]*0x9e3779b97f4a7c15ULL);
        key^=key>>32;key^=key>>16;return static_cast<unsigned>(key%LaneCount);
    }
    static unsigned Bit(Id v){return static_cast<unsigned>(((v>>4)^(v>>13)^v)&255);}
    void Mark(Id v,unsigned lane){if(v)actorLanes_[Bit(v)].fetch_or(Id{1}<<lane,std::memory_order_relaxed);}
    void Put(const Record& r){
        const auto result=actions_.Put(r,collisions_);
        if(result!=Push::Saved)Lose(r,result==Push::Full?ActionFull:Contended,
            ActionEvidence|(r.event==Event::Selection?static_cast<unsigned>(EntryEvidence):0u));
    }
    void EndWatch(Lane& lane,Watch& w,const char* reason,Id us,Id frame=0){
        if(!w.liveAction)return;
        auto row=w.action;row.event=Event::Ended;row.reason=reason;row.us=us;if(frame)row.frame=frame;
        Put(row);SetLive(lane,w,false);w.awaitDraw=w.awaitPlayer=false;
    }
    void BoundAt(Watch& w,const Record& row){
        if(w.action.call!=row.call||w.action.result!=row.result||w.action.resultGeneration!=row.resultGeneration||
           BothBound(w.action)||!BothBound(row))return;
        auto bound=row;bound.event=Event::Bound;bound.reason="both ordered controllers observed";
        Put(bound);w.action.roles=row.roles;
    }
    void FlushStores(Watch& w){
        if(w.excess)Lost(FrameFull,WriterEvidence,w.binding.life,w.liveAction?w.action.call:0,w.excessFirst,w.excessLast,-1,w.excess);
        for(unsigned i=0;i<w.count;++i){
            const auto& s=w.pending[i];const auto result=stores_.Put(s,collisions_);
            if(result!=Push::Saved)Lost(result==Push::Full?WriterFull:Contended,WriterEvidence,s.life,
                                        w.liveAction?w.action.call:0,s.begin,s.end);
        }
        w.count=w.excess=0;
    }
    Watch* Find(Lane& lane,const Binding& b,bool create,bool protectedAction=false){
        if(!b.handle||!b.generation)return nullptr;
        Watch* reusable=nullptr;
        for(unsigned i=0;i<lane.size;++i){
            auto& w=watches_[lane.slots[i]];
            if(w.binding.life==b.life&&w.binding.handle==b.handle&&w.binding.generation==b.generation){
                if(!w.binding.rig)w.binding.rig=b.rig;
                if(!b.rig||w.binding.rig==b.rig)return &w;
            }
            if(create&&w.liveAction&&w.binding.life==b.life&&ended){
                if(const auto* reason=ended(w.action)){
                    FlushStores(w);EndWatch(lane,w,reason,clockUs());reusable=&w;
                }
            }
            if((w.sawDead&&w.jump&&!w.liveAction)||(protectedAction&&!w.action.call&&!w.lastMelee&&!w.sawDead))reusable=&w;
        }
        if(!create)return nullptr;
        auto bits=free_.load(std::memory_order_relaxed);
        while(bits){
            const auto i=static_cast<unsigned>(std::countr_zero(bits));
            if(free_.compare_exchange_weak(bits,bits&(bits-1),std::memory_order_acquire)){
                lane.slots[lane.size++]=i;auto& w=watches_[i];w.binding=b;return &w;
            }
        }
        if(reusable){*reusable=Watch{};reusable->binding=b;}
        return reusable;
    }
public:
    bool (*currentDraw)(Record&){};
    const char* (*ended)(const Record&){};
    void Lost(Loss cause,unsigned scope,const Life& life={},Id call=0,Id first=0,Id last=0,int cls=-1,Id count=1){
        if(!first&&!last){first=clockUs?clockUs():0;last=first?first:Forever;}
        if(!last)last=first;
        const LossRange l{cause,scope,(std::min)(first,last),(std::max)(first,last),life,call,cls,count};
        if(losses_.Put(l,collisions_)!=Push::Saved)overflow_.Add(l);
    }
    void Collision(unsigned scope,const Life& life={},Id call=0,Id first=0,Id last=0,int cls=-1){
        ++collisions_;Lost(Contended,scope,life,call,first,last,cls);
    }
    void Lose(const Record& r,Loss why,unsigned scope=ActionEvidence){
        Lost(why,scope,r.life,r.call,r.us,r.us,ClassOf(r));
    }
    void Closed(Record r,const char* why){
        r.event=Event::Ended;r.reason=why;r.us=clockUs();Note(r);
    }
    void Room(const std::array<Id,4>& room){
        for(auto& lane:lanes_){
            std::lock_guard g(lane.lock);
            lane.room=room;lane.roomKnown=true;
            for(unsigned i=0;i<lane.size;){
                const auto n=lane.slots[i];auto& w=watches_[n];
                if(std::equal(room.begin(),room.end(),w.binding.life.begin())){++i;continue;}
                if(w.liveAction||w.lastMelee)FlushStores(w);
                if(w.liveAction)EndWatch(lane,w,"encounter ended",clockUs());
                w=Watch{};lane.slots[i]=lane.slots[--lane.size];
                free_.fetch_or(Id{1}<<n,std::memory_order_release);
            }
        }
        // Preserve hints for a selection admitted while the new room is being published.
        for(unsigned n=0;n<LaneCount;++n){
            auto& lane=lanes_[n];std::lock_guard g(lane.lock);
            const Id bit=Id{1}<<n;
            std::array<bool,256> keep{};
            for(unsigned j=0;j<lane.size;++j)for(const auto& r:watches_[lane.slots[j]].action.roles){
                for(const Id v:{r.actor,r.id,r.controller})if(v)keep[Bit(v)]=true;
            }
            for(unsigned i=0;i<keep.size();++i)if(!keep[i])actorLanes_[i].fetch_and(~bit,std::memory_order_relaxed);
        }
    }
    void Note(const Record& row){
        const auto index=LaneOf(row.life);auto& lane=lanes_[index];
        auto g=TryWatch(lane.lock);
        if(!g){Put(row);Collision(ActionEvidence,row.life,row.call,row.us,row.us,ClassOf(row));return;}
        const auto& npc=row.roles[1-row.playerRole];
        auto* w=Find(lane,{row.life,npc.slot,npc.generation,npc.rig},row.event==Event::Selection,true);
        if(!w&&row.event==Event::Selection)Lose(row,WatchFull);
        if(w&&row.event==Event::Selection&&w->liveAction&&w->awaitDraw&&w->action.call!=row.call){
            if(const auto reason=ended?ended(w->action):nullptr)EndWatch(lane,*w,reason,row.us,row.frame);
            else{
                CountProbe(Probe::Binding,Verdict::Ambiguous);
                Lost(BindingLost,ActionEvidence,w->action.life,w->action.call,row.us,row.us,ClassOf(w->action));
            }
        }
        if(row.event==Event::Selector){
            if(!w||w->action.call!=row.call||w->selector)return;
            w->selector=true;
        }
        if(w&&(row.event==Event::RoleBound||row.event==Event::FirstDraw)){
            BoundAt(*w,row);
        }
        Put(row);
        if(!w)return;
        if(row.event==Event::Selection||row.event==Event::Returned){
            if(row.event==Event::Selection)w->selector=false;
            for(const auto& r:row.roles){Mark(r.actor,index);Mark(r.id,index);Mark(r.controller,index);}
            w->action=row;SetLive(lane,*w,row.event==Event::Selection||row.result!=0);
            w->awaitDraw=w->awaitPlayer=row.event==Event::Returned&&row.result;
        }else if(w->action.call==row.call&&(row.event==Event::Ended||(row.event==Event::Release&&
                 row.roles[0].allocation!=row.result&&row.roles[1].allocation!=row.result))){
            SetLive(lane,*w,false);w->awaitDraw=w->awaitPlayer=false;
        }else if(row.event==Event::Signed&&w->action.call==row.call)w->action.wire=row.wire;
    }
    std::optional<Record> Lookup(Id actor,Id allocation,bool byEntity,bool selector,bool player,Id consume,bool* retired=nullptr,bool* addressOnly=nullptr){
        if(!actor)return {};
        auto mask=actorLanes_[Bit(actor)].load(std::memory_order_relaxed);
        std::optional<Record> result;
        while(mask){
            auto& lane=lanes_[std::countr_zero(mask)];mask&=mask-1;
            if(!lane.active.load(std::memory_order_relaxed))continue;
            auto g=TryWatch(lane.lock);
            if(!g){Collision(ActionEvidence,{},consume);return {};}
            for(unsigned i=0;i<lane.size;++i){
                auto& w=watches_[lane.slots[i]];
                if(!w.liveAction||(selector&&w.selector))continue;
                if(player){
                    if(!w.awaitPlayer||w.action.roles[w.action.playerRole].actor!=actor||(consume&&consume!=w.action.call))continue;
                }else if(!std::any_of(w.action.roles.begin(),w.action.roles.end(),[&](const Role& r){
                    return ((byEntity?r.id:r.actor)==actor||r.controller==actor)&&
                           (!allocation||w.action.result==allocation||r.allocation==allocation);
                }))continue;
                // An old watch sharing this player can outlive its stock controller.
                // Retire only positive native endings before declaring two candidates ambiguous.
                if(w.action.result&&ended){
                    if(const auto* reason=ended(w.action)){
                        if(retired){
                            const bool address=reason==OldAllocation||reason==LeftAddress;
                            if(addressOnly)*addressOnly=address&&(!*retired||*addressOnly);
                            *retired=true;
                        }
                        EndWatch(lane,w,reason,clockUs());continue;
                    }
                }
                if(result){
                    CountProbe(Probe::Binding,Verdict::Ambiguous);
                    const auto now=clockUs();Lost(BindingLost,ActionEvidence,w.action.life,w.action.call,now,now,ClassOf(w.action));
                    Lost(BindingLost,ActionEvidence,result->life,result->call,now,now,ClassOf(*result));return {};
                }
                if(consume){w.awaitPlayer=false;return w.action;}
                result=w.action;
            }
        }
        return result;
    }
    std::optional<Record> Action(Id actor,Id allocation=0,bool byEntity=false,bool selector=false,bool* retired=nullptr,bool* addressOnly=nullptr){
        return Lookup(actor,allocation,byEntity,selector,false,0,retired,addressOnly);
    }
    bool Watched(Id who,bool byEntity){
        if(!who)return false;
        auto mask=actorLanes_[Bit(who)].load(std::memory_order_relaxed);
        while(mask){
            auto& lane=lanes_[std::countr_zero(mask)];mask&=mask-1;
            if(!lane.active.load(std::memory_order_relaxed))continue;
            auto g=TryWatch(lane.lock);if(!g)continue;
            for(unsigned i=0;i<lane.size;++i){
                const auto& w=watches_[lane.slots[i]];
                if(w.liveAction&&std::any_of(w.action.roles.begin(),w.action.roles.end(),
                    [&](const Role& r){return who==(byEntity?r.id:r.actor);}))return true;
            }
        }
        return false;
    }
    std::optional<Record> PlayerDraw(Id actor,Id consume=0){return Lookup(actor,0,false,false,true,consume);}
    void Writer(const Store& s){
        auto& lane=lanes_[LaneOf(s.life)];auto g=TryWatch(lane.lock);
        if(!g){Collision(WriterEvidence,s.life,0,s.begin,s.end);return;}
        auto* w=Find(lane,{s.life,s.handle,s.generation,s.rig},false);
        if(!w){Lost(WatchFull,WriterEvidence,s.life,0,s.begin,s.end);return;}
        if(w->count<FrameLimit)w->pending[w->count++]=s;
        else{
            if(!w->excess){w->excessFirst=s.begin;w->excessLast=s.end;}
            w->excessFirst=(std::min)(w->excessFirst,s.begin);w->excessLast=(std::max)(w->excessLast,s.end);++w->excess;
        }
    }
    void MissedDraw(const Binding& b,Loss cause,Id us){
        auto& lane=lanes_[LaneOf(b.life)];auto g=TryWatch(lane.lock);
        if(!g){Collision(Both,b.life,0,us,us);return;}
        if(cause==Contended)++collisions_;
        auto* w=Find(lane,b,false);
        const unsigned scope=!w||w->awaitDraw?Both:WriterEvidence;
        if(w){
            FlushStores(*w); // Bracketed stores still exist even when the completed draw is unavailable.
            w->awaitDraw=false;
        }
        Lost(cause,scope,b.life,w&&w->liveAction?w->action.call:0,us,us);
    }
    void Draw(const Binding& bound,bool host,Id frame,Id us,bool alive,bool melee,const std::optional<Position>& rig,const std::optional<std::array<float,4>>& rotation={},bool confirmedDead=false){
        auto& lane=lanes_[LaneOf(bound.life)];auto g=TryWatch(lane.lock);
        if(!g){Collision(Both,bound.life,0,us,us);return;}
        if(lane.roomKnown&&!std::equal(lane.room.begin(),lane.room.end(),bound.life.begin()))return;
        auto* w=Find(lane,bound,true,melee);
        if(!w){Lost(bound.handle&&bound.generation?WatchFull:BindingLost,Both,bound.life,0,us,us);return;}
        if(w->lastFrame>frame){Lost(BindingLost,Both,bound.life,w->liveAction?w->action.call:0,us,w->lastUs);return;}
        const bool firstDeath=!alive&&w->sawLive&&!w->sawDead&&rig;
        bool jumped=false,drift=false;
        if(!alive&&w->sawDead&&rig&&w->lastRig&&w->lastFrame+1==frame){
            float squared{};for(unsigned i=0;i<3;++i){const float d=(*rig)[i]-(*w->lastRig)[i];squared+=d*d;}
            jumped=!w->jump&&squared>1.f;
            // Preserve stores across small drawn steps as well as the existing first large jump.
            // A stored call is evidence for the reader to verify, not proof that it moved the rig.
            drift=w->count&&w->driftFrames<8&&squared>.001f*.001f;
            if(drift)++w->driftFrames;
        }
        if(melee||w->lastMelee||w->liveAction||firstDeath||jumped||drift){
            FlushStores(*w);
        }
        w->count=w->excess=0;
        const auto landmark=[&](Event type,Id number,Id at,const Position& p){
            auto row=w->action;row.event=type;row.life=bound.life;row.host=host;row.frame=number;row.us=at;
            row.actor=row.roles[1-row.playerRole].actor;
            row.locator=Pose{p[0],p[1],p[2],0,0,0,1};
            Put(row);
        };
        if(confirmedDead)EndWatch(lane,*w,"roster confirmed human death",us,frame);
        if(w->awaitDraw&&rig){
            auto current=w->action;
            if(currentDraw&&currentDraw(current)){
                current.event=Event::FirstDraw;current.actor=current.roles[1-current.playerRole].actor;
                current.frame=frame;current.us=us;current.locator=Pose{(*rig)[0],(*rig)[1],(*rig)[2],0,0,0,1};
                if(rotation)std::copy(rotation->begin(),rotation->end(),current.locator->begin()+3);
                else current.reason="draw rotation unavailable";
                BoundAt(*w,current);Put(current);w->awaitDraw=false;
            }else{
                const char* reason=ended?ended(w->action):nullptr;
                if(reason){
                    EndWatch(lane,*w,reason,us,frame);
                }else if(current.bindingRead&&!BothBound(w->action)&&current.roles[0].slotKnown&&current.roles[1].slotKnown){
                    CountProbe(Probe::Binding,(!current.roles[0].allocation||!current.roles[1].allocation)?Verdict::EmptyRole:Verdict::OtherAction);
                }else{
                    CountProbe(Probe::Binding,Verdict::Unreadable);
                    Lost(BindingLost,ActionEvidence,w->action.life,w->action.call,us,us,ClassOf(w->action));w->awaitDraw=false;
                }
            }
        }
        if(firstDeath){
            if(w->lastRig)landmark(Event::LastLive,w->lastFrame,w->lastUs,*w->lastRig);
            landmark(Event::FirstDead,frame,us,*rig);w->sawDead=true;
        }
        if(jumped){landmark(Event::DeadStep,frame,us,*rig);w->jump=true;}
        if(alive&&rig)w->sawLive=true;
        w->lastRig=rig;w->lastFrame=frame;w->lastUs=us;w->lastMelee=melee;
    }
    bool Pending()const{
        return enabled.load(std::memory_order_relaxed)&&(actions_.Pending()||stores_.Pending()||losses_.Pending()||overflow_.Pending());
    }
    void Take(Batch& out){
        if(!enabled.load(std::memory_order_relaxed))return;
        out.Clear();out.present=true;
        actions_.Drain([&](const Record& r){out.actions.push_back(r);});
        stores_.Drain([&](const Store& s){out.stores.push_back(s);});
        losses_.Drain([&](const LossRange& l){out.Add(l);});
        overflow_.Drain(out);out.collisions=collisions_.exchange(0);
    }
};
inline Journal journal;
}
