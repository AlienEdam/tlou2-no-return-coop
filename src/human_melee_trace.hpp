#pragma once
#include <windows.h>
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
enum class Event : unsigned {Selection, Returned, Clip, Alignment, Contact, Release, FirstDraw, LastLive, FirstDead, DeadStep, Signed, Selector};
inline constexpr const char* Events[]{"entry","return","clip","alignment","contact","release","firstDraw","lastLive","firstDead","deadStep","signed","selector"};
inline constexpr const char* Routes[]{"direct","ai","continuation","script"};
inline std::atomic<bool> enabled{false};
inline std::atomic<Id> sequence{};
struct ErrorGuard {DWORD saved=GetLastError();~ErrorGuard(){SetLastError(saved);}};

struct Wire {
    Id episode{},serial{},phase{},move{},root{},previous{},spawner{},ordinal{},hostId{},guestId{};
    unsigned channel{};bool issuerHost{},npcFirst{};Life target{};Id attacker{},defender{};
    bool operator==(const Wire&)const=default;
};
struct Role {
    Id actor{},id{},slot{},generation{},controller{},allocation{},allocationGeneration{},move{},clip{};
    bool ordered{};
    unsigned resource{}; // 0 untested, 1 unavailable on this rig, 2 drawable
    std::optional<Pose> pose;
    Id rig{},model{};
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
};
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
    out<<"]}";
}
inline void Write(std::ostream& out,const Store& w){
    out<<'[';Values(out,w.life);out<<','<<w.body<<','<<w.handle<<','<<w.generation<<','<<w.rig<<','<<w.model<<','<<w.segment
       <<','<<w.first<<','<<w.last<<','<<w.begin<<','<<w.end<<','<<std::quoted(w.site)<<','<<w.caller
       <<','<<w.matrix<<','<<w.world<<',';Values(out,w.before);out<<',';Values(out,w.after);
    out<<',';Maybe(out,w.submitted);out<<',';Maybe(out,w.other);out<<','<<std::quoted(w.origin?w.origin:"unknown")<<']';
}
enum Loss : unsigned {ActionFull,WriterFull,Contended,WatchFull,FrameFull,BindingLost,Count};
struct Batch {
    std::vector<Record> actions;
    std::vector<Store> stores;
    std::array<Id,Count> drops{};
    bool present{};
    void Clear(){actions.clear();stores.clear();drops={};present=false;}
    void WriteTo(std::ostream& out)const{
        if(!present)return;
        out<<",\"humanMeleeTrace\":{\"v\":1,\"drops\":";Values(out,drops);
        out<<",\"events\":[";bool comma=false;
        for(const auto& r:actions){if(comma)out<<',';Write(out,r);comma=true;}
        out<<"],\"stores\":[";comma=false;
        for(const auto& s:stores){if(comma)out<<',';Write(out,s);comma=true;}
        out<<"]}";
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
    unsigned count{},excess{};
};
class Journal {
    std::mutex lock_;
    Batch pending_;
    std::array<Watch,WatchLimit> watches_{};
    std::array<std::atomic<Id>,Count> losses_{};
    std::array<std::atomic<Id>,4> activeBits_{};
    static unsigned Bit(Id v){return static_cast<unsigned>(((v>>4)^(v>>13)^v)&255);}
    void Mark(Id v){if(v){const auto b=Bit(v);activeBits_[b/64].fetch_or(Id{1}<<(b%64),std::memory_order_relaxed);}}
    bool MightHave(Id v)const{const auto b=Bit(v);return (activeBits_[b/64].load(std::memory_order_relaxed)&(Id{1}<<(b%64)))!=0;}
    void Put(const Record& row){
        if(pending_.actions.size()>=ActionLimit){++losses_[ActionFull];return;}
        pending_.actions.push_back(row);
    }
    Watch* Find(const Binding& b,bool create,bool protectedAction=false){
        if(!b.handle||!b.generation)return nullptr;
        Watch* empty=nullptr;
        for(auto& w:watches_){
            if(w.binding.life==b.life&&w.binding.handle==b.handle&&w.binding.generation==b.generation){
                if(!w.binding.rig)w.binding.rig=b.rig;
                if(!b.rig||w.binding.rig==b.rig)return &w;
            }
            if(!w.binding.handle&&!empty)empty=&w;
        }
        if(!create)return nullptr;
        if(!empty){
            if(protectedAction){
                for(auto& w:watches_)if(!w.action.call&&!w.lastMelee&&!w.sawDead&&!w.liveAction){empty=&w;break;}
            }
            if(!empty)for(auto& w:watches_)if(w.sawDead&&w.jump&&!w.liveAction){empty=&w;break;}
            if(!empty){++losses_[WatchFull];return nullptr;}
            *empty=Watch{};
        }
        empty->binding=b;return empty;
    }
public:
    bool (*currentDraw)(Record&){};
    void Reserve(){pending_.actions.reserve(ActionLimit);pending_.stores.reserve(WriterLimit);}
    void Lost(Loss why){++losses_[why];}
    void Room(const std::array<Id,4>& room){
        std::lock_guard g(lock_);
        for(auto& bits:activeBits_)bits.store(0,std::memory_order_relaxed);
        for(auto& w:watches_)if(w.binding.handle&&!std::equal(room.begin(),room.end(),w.binding.life.begin())){
            w=Watch{};
        }
    }
    void Note(const Record& row){
        std::unique_lock g(lock_,std::try_to_lock);
        if(!g){Lost(Contended);return;}
        const auto& npc=row.roles[1-row.playerRole];
        auto* w=Find({row.life,npc.slot,npc.generation,npc.rig},row.event==Event::Selection,true);
        if(row.event==Event::Selector){
            if(!w||w->action.call!=row.call||w->selector)return;
            w->selector=true;
        }
        Put(row);
        if(!w)return;
        if(row.event==Event::Selection||row.event==Event::Returned){
            if(row.event==Event::Selection)w->selector=false;
            for(const auto& r:row.roles){Mark(r.actor);Mark(r.id);Mark(r.controller);}
            w->action=row;w->liveAction=row.event==Event::Selection||row.result!=0;
            w->awaitDraw=w->awaitPlayer=row.event==Event::Returned&&row.result;
        }else if(row.event==Event::Release&&w->action.call==row.call&&
                 row.roles[0].allocation!=row.result&&row.roles[1].allocation!=row.result){
            w->liveAction=w->awaitDraw=w->awaitPlayer=false;
        }
        else if(row.event==Event::Signed&&w->action.call==row.call)w->action.wire=row.wire;
    }
    std::optional<Record> Action(Id actor,Id allocation=0,bool byEntity=false,bool unsampledSelector=false){
        if(!actor||!MightHave(actor))return {};
        std::unique_lock g(lock_,std::try_to_lock);
        if(!g){Lost(Contended);return {};}
        const Record* found=nullptr;
        for(const auto& w:watches_)if(w.liveAction&&(!unsampledSelector||!w.selector)){
            for(const auto& r:w.action.roles){
                if((byEntity?r.id:r.actor)!=actor&&(!r.controller||r.controller!=actor))continue;
                if(allocation&&w.action.result!=allocation&&r.allocation!=allocation)continue;
                if(found&&found!=&w.action){Lost(BindingLost);return {};}
                found=&w.action;
            }
        }
        return found?std::optional{*found}:std::nullopt;
    }
    std::optional<Record> PlayerDraw(Id actor,bool take=false){
        if(!actor||!MightHave(actor))return {};
        std::unique_lock g(lock_,std::try_to_lock);
        if(!g){Lost(Contended);return {};}
        Watch* found=nullptr;
        for(auto& w:watches_)if(w.awaitPlayer&&w.action.roles[w.action.playerRole].actor==actor){
            if(found){Lost(BindingLost);return {};}
            found=&w;
        }
        if(!found)return {};
        if(take)found->awaitPlayer=false;
        return found->action;
    }
    void Writer(const Store& s){
        std::unique_lock g(lock_,std::try_to_lock);
        if(!g){Lost(Contended);return;}
        auto* w=Find({s.life,s.handle,s.generation,s.rig},false);
        if(!w)return;
        if(w->count<FrameLimit)w->pending[w->count++]=s;else ++w->excess;
    }
    void Draw(const Binding& bound,bool host,Id frame,Id us,bool alive,bool melee,const std::optional<Position>& rig,const std::optional<std::array<float,4>>& rotation={}){
        std::unique_lock g(lock_,std::try_to_lock);
        if(!g){Lost(Contended);return;}
        auto* w=Find(bound,true,melee);if(!w)return;
        if(w->lastFrame>frame){Lost(BindingLost);return;}
        const bool firstDeath=!alive&&w->sawLive&&!w->sawDead&&rig;
        bool jumped=false;
        if(!alive&&w->sawDead&&!w->jump&&rig&&w->lastRig&&w->lastFrame+1==frame){
            float squared{};for(unsigned i=0;i<3;++i){const float d=(*rig)[i]-(*w->lastRig)[i];squared+=d*d;}
            jumped=squared>1.f;
        }
        if(melee||w->lastMelee||w->liveAction||firstDeath||jumped){
            losses_[FrameFull]+=w->excess;
            for(unsigned i=0;i<w->count;++i){
                if(pending_.stores.size()<WriterLimit)pending_.stores.push_back(w->pending[i]);else Lost(WriterFull);
            }
        }
        w->count=w->excess=0;
        const auto landmark=[&](Event type,Id number,Id at,const Position& p){
            auto row=w->action;row.event=type;row.life=bound.life;row.host=host;row.frame=number;row.us=at;
            row.actor=row.roles[1-row.playerRole].actor;
            row.locator=Pose{p[0],p[1],p[2],0,0,0,1};
            Put(row);
        };
        if(w->awaitDraw&&rig){
            auto current=w->action;
            if(currentDraw&&currentDraw(current)){
                current.event=Event::FirstDraw;current.actor=current.roles[1-current.playerRole].actor;
                current.frame=frame;current.us=us;current.locator=Pose{(*rig)[0],(*rig)[1],(*rig)[2],0,0,0,1};
                if(rotation)std::copy(rotation->begin(),rotation->end(),current.locator->begin()+3);
                else current.reason="draw rotation unavailable";
                Put(current);
            }else Lost(BindingLost);
            w->awaitDraw=false;
        }
        if(firstDeath){
            if(w->lastRig)landmark(Event::LastLive,w->lastFrame,w->lastUs,*w->lastRig);
            landmark(Event::FirstDead,frame,us,*rig);w->sawDead=true;w->liveAction=false;
        }
        if(jumped){landmark(Event::DeadStep,frame,us,*rig);w->jump=true;}
        if(alive&&rig)w->sawLive=true;
        w->lastRig=rig;w->lastFrame=frame;w->lastUs=us;w->lastMelee=melee;
    }
    bool Pending(){
        if(!enabled.load(std::memory_order_relaxed))return false;
        std::lock_guard g(lock_);
        return !pending_.actions.empty()||!pending_.stores.empty()||std::any_of(losses_.begin(),losses_.end(),[](const auto& n){return n.load()!=0;});
    }
    void Take(Batch& out){
        if(!enabled.load(std::memory_order_relaxed))return;
        std::lock_guard g(lock_);
        out.Clear();out.actions.swap(pending_.actions);out.stores.swap(pending_.stores);
        // Only the background writer allocates the spare buffers.
        Reserve();out.present=true;
        for(unsigned i=0;i<Count;++i)out.drops[i]=losses_[i].exchange(0);
    }
};
inline Journal journal;
}
