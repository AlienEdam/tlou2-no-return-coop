// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "combat_observation.hpp"
#include "clicker_stun_window.hpp"

// Value-only evidence. No native reader, controller lookup, actor resolution,
// pointer to a chooser list or pointer back into the ledger belongs here.
namespace standalone::wound_decisions {
using obs::Id;
using obs::Tag;
using Ticket=unsigned;
inline bool Enabled(){return obs::enabled.load(std::memory_order_relaxed);}
constexpr unsigned Capacity=4096;
struct Input {
    Id weapon{},joint{};
    unsigned kind{UINT32_MAX},points{},head{};
    float damage{},pointDamage{};
    bool world{};
    std::array<float,4> point{},ray{};
};
template<class Contact> Input Projectile(const Contact& c,float damage=0){
    return {c.item,c.joint,c.kind,c.points,c.headshot,damage,c.pointDamage,c.item!=0,c.point,c.ray};
}
template<class Bullet> Input BulletInput(const Bullet& b,float damage){
    auto input=Projectile(b.contact,damage);
    if(!input.weapon)input.weapon=b.weapon;
    if(!input.world&&b.world){
        input.world=true;input.point=b.world->point;input.ray=b.WorldRay();input.kind=b.world->kind;
    }
    return input;
}
struct Choice {unsigned count{},index{};Id clip{},descriptorTag{},caller{};};
// The chooser can run several empty passes before the final one. Its caller
// supplies only a count and an index. Reuse the selected-row read on success.
struct Choices {
    unsigned calls{};
    std::array<Choice,4> rows{};
    Id actualTag{};
    unsigned returned{};bool answered{};
    void Add(unsigned count,unsigned index,Id clip,Id descriptor,Id caller){
        if(!Enabled())return;
        const auto i=calls<rows.size()?calls:rows.size()-1;
        rows[i]={count,index,clip,Tag(descriptor),caller};++calls;
    }
};
struct Hit {
    Id hostBoot{},guestBoot{},spawner{},hostId{},guestId{},serial{},tick{},body{},slot{},controller{},descriptor{},clip{};
    unsigned run{},encounter{},occurrence{},generation{},zone{};
    bool host{},hostOrigin{},thrown{},committed{},localPoint{},superseded{};
    std::array<float,3> impact{};
    Input input{};
    Choices choices{};
};
// Repeated polling, ordinary selectors and even later hits on the same life
// cannot evict these first occurrences. Only committed contacts consume slots.
enum Event : unsigned {
    Peer,Evaluation,Miss,Replacement,OwnerKnee,OwnerFailure,Grant,Withdraw,GuestJob,Relocation,
    Occupied,Guard,Binding,Pending,Ordinary,Request,Receipt,BeforeCall,Predicate,AfterRequest,
    FirstActive,FirstClear,AfterPass,Transition,Descriptor,ControllerChange,Exit,Expiry,
    MeleeStart,MeleeEnd,NewHit,Stock0,Stock1,Stock2,Stock3,Count
};
constexpr std::array names{
    "peer","evaluation","evaluationMiss","replacement","ownerKnee","ownerFailure","grant","withdraw","guestJob","relocation",
    "occupied","guard","binding","pending","ordinary","request","receipt","beforeCall","predicate","afterRequest",
    "active","clear","afterPass","transition","descriptor","controllerChange","exit","expiry",
    "meleeStart","meleeEnd","takeHit","stock0","stock1","stock2","stock3"};
static_assert(names.size()==Count);
struct Result {
    const char* reason{};
    Id tick{};
    std::array<Id,8> values{};
    unsigned n{};
    void Set(const char* why,Id now,std::initializer_list<obs::Value> args){
        reason=why;tick=now;n=0;
        for(auto arg:args)values[n++]=arg.n;
    }
};
struct First {
    std::atomic<unsigned char> state{};
    Result result{};
    bool Ready()const{return state.load(std::memory_order_acquire)==2;}
    void Put(const Result& value){
        unsigned char free{};
        if(!state.compare_exchange_strong(free,1,std::memory_order_acquire))return;
        result=value;
        state.store(2,std::memory_order_release);
    }
};
struct Record {
    std::atomic<bool> ready{};
    Hit hit{};
    std::array<First,Count> events{};
    std::atomic<Id> control{},room{},through{},guestFrame{};
    std::atomic<unsigned> stockCalls{};
};
inline std::array<Record,Capacity> records;
static_assert(sizeof(records)<16u*1024*1024);
inline std::atomic<unsigned> reserved{},invalid{},collisions{};
inline Ticket Reserve(){return Enabled()?++reserved:0;}
inline Record* Get(Ticket t){
    if(!t||t>Capacity||!Enabled())return nullptr;
    return records[t-1].ready.load(std::memory_order_acquire)?&records[t-1]:nullptr;
}
inline void Note(Record& r,Event e,const char* why,Id now,std::initializer_list<obs::Value> args){
    if(r.events[e].Ready())return;
    if(args.size()>8){++invalid;return;}
    Result v{};v.Set(why,now,args);r.events[e].Put(v);
}
inline void Note(Ticket t,Event e,const char* why,Id now,std::initializer_list<obs::Value> args){
    if(auto* r=Get(t))Note(*r,e,why,now,args);
}
// Short-lived indexes are hints only. Check the actual value, room and
// lifespan on every lookup. A collision never changes a retained hit.
struct Index {
    std::array<std::atomic<Ticket>,1024> slots{};
    template<class Match> void Bind(Id key,Ticket t,Match matches,Id now){
        if(!key)return;
        const auto start=Tag(key)%slots.size();
        for(unsigned i=0;i<8;++i){
            auto& slot=slots[(start+i)%slots.size()];
            auto old=slot.load();auto* r=Get(old);
            if(r&&r->through.load()>=now&&!matches(*r))continue;
            if(old==t||slot.compare_exchange_strong(old,t))return;
        }
        ++collisions;
    }
    template<class Match> Record* Find(Id key,Match matches)const{
        if(!key||!Enabled()||!reserved.load(std::memory_order_relaxed))return nullptr;
        const auto start=Tag(key)%slots.size();
        for(unsigned i=0;i<8;++i){
            auto* r=Get(slots[(start+i)%slots.size()].load());
            if(r&&matches(*r))return r;
        }
        return nullptr;
    }
};
inline Index controllers,bodies,guests;
inline void Arm(Ticket t,Id body,Id ctl,Id now,unsigned duration){
    auto* r=Get(t);
    if(!r||r->hit.body!=body||!ctl)return;
    r->control=ctl;
    r->through=now+(duration>500?duration:500);
    controllers.Bind(ctl,t,[&](const Record& v){return v.control==ctl;},now);
    bodies.Bind(body,t,[&](const Record& v){return v.hit.body==body;},now);
}
template<class Key,class Sample>
void Commit(Ticket t,const Key& k,bool host,Id slot,unsigned generation,Id body,const Sample& s,
            unsigned zone,Id now,bool thrown,bool superseded,const Input& input){
    if(!t||t>Capacity)return;
    auto& r=records[t-1];const auto& a=k.scope;const auto& b=k.target;
    r.hit={a.hostBoot,a.guestBoot,b.spawner,b.hostId,b.guestId,k.serial,now,body,slot,s.controller,s.descriptor,
           s.symbol,a.run,a.encounter,b.occurrence,generation,zone,host,k.hostOrigin,thrown,s.committed,s.hasImpact,
           superseded,s.impactLocal,input,s.choices};
    r.ready.store(true,std::memory_order_release);
    if(!superseded)Arm(t,body,s.controller,now,500);
}
inline void Stock(Id ctl,Id caller,Id secondsBits,Id flags,Id accepted,Id now){
    auto* r=controllers.Find(ctl,[&](const Record& v){return v.control==ctl&&v.hit.tick<=now&&now<=v.through;});
    if(!r)return;
    const auto n=r->stockCalls++;
    if(n<4)Note(*r,Event(Stock0+n),"controller caller secondsBits flags accepted",now,
        {Tag(ctl),caller,secondsBits,flags,accepted});
}
inline void Action(Event e,Id body,Id ctl,Id caller,Id arg,Id result,Id now){
    // A body is available only if an existing observer already resolved it.
    // With no body, correlate an exact controller argument and say so.
    auto* r=body?bodies.Find(body,[&](const Record& v){return v.hit.body==body&&v.hit.tick<=now&&now<=v.through;}):
        controllers.Find(ctl,[&](const Record& v){return v.control==ctl&&v.hit.tick<=now&&now<=v.through;});
    if(!r)return;
    const auto controller=r->control.load();
    Note(*r,e,body?"body controller stunController same caller argument result":
                   "body unknown, controller stunController same caller argument result",now,
        {Tag(body),Tag(ctl),Tag(controller),ctl==controller,caller,arg,result});
}
inline void Guest(Ticket t,Id room,Id frame,Id now){
    auto* r=Get(t);if(!r||!room||!frame)return;
    r->room=room;r->guestFrame=frame;
    const auto actor=r->hit.guestId;
    guests.Bind(actor,t,[&](const Record& v){return v.hit.guestId==actor;},now);
}
inline void Job(Id room,Id actor,Id id,unsigned gen,Id slot,Id frame,bool held){
    auto* r=guests.Find(id,[&](const Record& v){
        const auto& h=v.hit;
        return v.room==room&&h.guestId==id&&h.generation==gen&&(!slot||h.slot==slot);
    });
    if(!r)return;
    const auto last=r->guestFrame.load();
    if(!last||frame<last||frame-last>32)return;
    const bool moved=actor&&r->hit.body!=actor;
    const auto e=moved?Relocation:GuestJob;
    if(!r->events[e].Ready())Note(*r,e,"frame grantFrame oldBody body slot held",GetTickCount64(),
        {frame,last,Tag(r->hit.body),Tag(actor),Tag(slot),held});
}
// Stack-owned until the ledger accepts the result. The VM may re-enter
// with a different hit, so no global "current hit" or thread-local pointer.
inline void Observe(Ticket,Id,Id,unsigned,unsigned,Id,Id,bool);
struct Probe {
    Ticket ticket{};
    Id tick{};
    bool requested{};
    struct Reading {Id ctl{};unsigned action{},flags{};};
    std::array<Reading,3> readings{};
    unsigned samples{};
    void Sample(Id ctl,unsigned action,unsigned flags){
        if(ticket&&samples<readings.size())readings[samples++]={ctl,action,flags};
    }
    struct Item {Event kind{};Result value{};};
    std::array<Item,12> items{};
    unsigned count{};
    void Add(Event e,const char* why,std::initializer_list<obs::Value> args={}){
        auto* r=Get(ticket);
        if(!r||r->events[e].Ready())return;
        for(unsigned i=0;i<count;++i)if(items[i].kind==e)return;
        if(count==items.size()||args.size()>8){++invalid;return;}
        auto& item=items[count++];item.kind=e;item.value.Set(why,tick,args);
    }
    void Query(Id ctl,int general,int knee,int active,bool priorRequest){
        Add(Predicate,"controller general knee active",{Tag(ctl),general,knee,active});
        if(requested||priorRequest)Add(AfterRequest,"controller general knee active",{Tag(ctl),general,knee,active});
    }
    bool Fail(Event e,const char* why,Id value=0){
        Add(e,why,{value});return false;
    }
    void Publish()const{
        if(auto* r=Get(ticket)){
            for(unsigned i=0;i<count;++i)r->events[items[i].kind].Put(items[i].value);
            for(unsigned i=0;i<samples;++i){
                const auto& s=readings[i];
                Observe(ticket,tick,s.ctl,s.action,s.flags,0,0,false);
            }
        }
    }
};
inline void Observe(Ticket t,Id now,Id ctl,unsigned action,unsigned flags,Id descriptor=0,Id deadline=0,bool detailed=false){
    auto* r=Get(t);if(!r||!ctl||r->control!=ctl||now<r->hit.tick)return;
    const bool active=action==1&&(flags&clicker_reaction::NativeWindow::mask);
    if(detailed)Note(*r,AfterPass,"controller action flags descriptor deadline",now,
        {Tag(ctl),action,flags,Tag(descriptor),deadline});
    if(active)Note(*r,FirstActive,"controller action flags descriptorKnown descriptor deadline",now,
        {Tag(ctl),action,flags,detailed,Tag(descriptor),deadline});
    const auto& old=r->events[FirstActive];
    if(!old.Ready()||old.result.tick>now||old.result.values[0]!=Tag(ctl))return;
    const auto& v=old.result.values;
    if(!active)Note(*r,FirstClear,action!=1?"action no longer 1":"stun flags absent",now,
        {Tag(ctl),v[1],action,v[2],flags,detailed,Tag(descriptor),deadline});
    if(action!=v[1]||flags!=v[2])Note(*r,Transition,"controller priorAction action priorFlags flags",now,
        {Tag(ctl),v[1],action,v[2],flags});
    if(!detailed)return;
    // The immediate predicate reads only action and flags. Preserve the first
    // later, verified active descriptor as a separate baseline, never as the
    // descriptor at the instant the timer was accepted.
    const auto& pass=r->events[AfterPass];
    if(!v[3]&&(!pass.Ready()||pass.result.tick<old.result.tick||pass.result.tick>now||
       pass.result.values[0]!=Tag(ctl)||pass.result.values[1]!=1||
       !(pass.result.values[2]&clicker_reaction::NativeWindow::mask)))return;
    const auto prior=v[3]?v[4]:pass.result.values[3];
    if(prior!=Tag(descriptor))Note(*r,Descriptor,"controller priorDescriptor descriptor baselineTick",now,
        {Tag(ctl),prior,Tag(descriptor),v[3]?old.result.tick:pass.result.tick});
}
inline std::string Json(){
    std::ostringstream out;
    const auto end=reserved.load();
    out<<"{\"schema\":1,\"enabled\":"<<Enabled()<<",\"capacity\":"<<Capacity<<",\"overflow\":"<<(end>Capacity?end-Capacity:0)
       <<",\"indexMisses\":"<<collisions.load()<<",\"invalid\":"<<invalid.load()
       <<",\"nativeWriterKnown\":false,\"nativeRefusalBranchKnown\":false,\"candidateExclusionsKnown\":false,\"hits\":[";
    unsigned written{};
    for(unsigned i=0;i<end&&i<Capacity;++i){
        const auto* r=Get(i+1);if(!r)continue;
        const auto& h=r->hit;const auto& a=h.input;const auto& c=h.choices;
        out<<(written++?",":"")<<"{\"ticket\":"<<i+1<<",\"hostBoot\":"<<h.hostBoot<<",\"guestBoot\":"<<h.guestBoot
           <<",\"run\":"<<h.run<<",\"encounter\":"<<h.encounter<<",\"spawner\":"<<h.spawner<<",\"occurrence\":"<<h.occurrence
           <<",\"hostId\":"<<h.hostId<<",\"guestId\":"<<h.guestId<<",\"serial\":"<<h.serial<<",\"hostOrigin\":"<<h.hostOrigin
           <<",\"hostSeat\":"<<h.host<<",\"generation\":"<<h.generation<<",\"bodyTag\":"<<Tag(h.body)<<",\"slotTag\":"<<Tag(h.slot)
           <<",\"tick\":"<<h.tick<<",\"thrown\":"<<h.thrown<<",\"zone\":"<<h.zone<<",\"weapon\":"<<a.weapon<<",\"joint\":"<<a.joint
           <<",\"kind\":"<<a.kind<<",\"points\":"<<a.points<<",\"head\":"<<a.head<<",\"damageBits\":"<<std::bit_cast<unsigned>(a.damage)
           <<",\"pointDamageBits\":"<<std::bit_cast<unsigned>(a.pointDamage)<<",\"world\":"<<a.world<<",\"local\":"<<h.localPoint;
        const auto vec=[&](const char* key,const auto& values){
            out<<",\""<<key<<"\":[";
            bool comma=false;
            for(float f:values){if(comma)out<<',';out<<std::bit_cast<unsigned>(f);comma=true;}
            out<<']';
        };
        vec("pointBits",a.point);vec("rayBits",a.ray);vec("localBits",h.impact);
        out<<",\"controllerTag\":"<<Tag(h.controller)<<",\"selectedTag\":"<<Tag(h.descriptor)<<",\"clip\":"<<h.clip
           <<",\"committed\":"<<h.committed<<",\"superseded\":"<<h.superseded<<",\"answered\":"<<c.answered
           <<",\"answer\":"<<c.returned<<",\"actualTag\":"<<c.actualTag<<",\"chooserCalls\":"<<c.calls<<",\"choices\":[";
        for(unsigned j=0;j<c.calls&&j<c.rows.size();++j){
            const auto& x=c.rows[j];const bool known=x.index<x.count&&x.clip&&x.descriptorTag;
            out<<(j?",":"")<<"{\"count\":"<<x.count<<",\"index\":"<<x.index<<",\"clip\":"<<x.clip
               <<",\"descriptorTag\":"<<x.descriptorTag<<",\"caller\":"<<x.caller<<",\"unknownCandidates\":"<<(x.count-unsigned(known))<<'}';
        }
        out<<"],\"stockCalls\":"<<r->stockCalls.load()<<",\"events\":{";
        bool comma=false;
        for(unsigned k=0;k<Count;++k){
            const auto& event=r->events[k];if(!event.Ready())continue;
            const auto& v=event.result;
            out<<(comma?",":"")<<'"'<<names[k]<<"\":["<<v.tick<<",\""<<v.reason<<'"';
            for(unsigned j=0;j<v.n;++j)out<<','<<v.values[j];
            out<<']';comma=true;
        }
        out<<"}}";
    }
    out<<"]}";return out.str();
}
} // namespace standalone::wound_decisions
namespace standalone {namespace wd=wound_decisions;}
