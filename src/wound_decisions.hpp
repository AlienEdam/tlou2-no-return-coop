// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "combat_observation.hpp"
#include "native_melee_action.hpp"
#include <algorithm>
#include "clicker_stun_window.hpp"

// Value-only evidence. No native reader, controller lookup, actor resolution,
// pointer to a chooser list or pointer back into the ledger belongs here.
namespace standalone::wound_decisions {
using obs::Id;
using obs::Tag;
using Ticket=unsigned;
inline bool Enabled(){return trace_options::wound&&obs::enabled.load(std::memory_order_relaxed);}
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
// Outcomes describe the returned index and the existing selected-row read.
// They say nothing about why the engine constructed this particular list.
inline const char* ChoiceResult(unsigned count,unsigned index,bool resolved){
    if(!count)return "empty list";
    if(index==0xffff)return "no selection";
    if(index>=count)return "index outside list";
    if(count>65535)return "list exceeds reader limit";
    return resolved?"selected row verified":"selected index, row unverified";
}
struct Choice {unsigned count{},index{};Id clip{},descriptorTag{},caller{};};
// The chooser can run several empty passes before the final one. Its caller
// supplies only a count and an index. Reuse the selected-row read on success.
struct Choices {
    unsigned calls{};
    std::array<Choice,4> rows{};
    Id actualTag{},hitCaller{},eventTag{};
    unsigned returned{};bool answered{},descriptorRead{};
    const char* HitResult(bool committed)const{
        if(!answered)return "no observed return";
        if(committed)return "selected descriptor and clip committed";
        if(!descriptorRead)return "commit unverified";
        if(!actualTag)return "empty descriptor";
        return "selection did not verify";
    }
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
    MeleeStart,MeleeEnd,NewHit,Stock0,Stock1,Stock2,Stock3,NextChoice,RequestSample,Count
};
constexpr std::array names{
    "peer","evaluation","evaluationMiss","replacement","ownerKnee","ownerFailure","grant","withdraw","guestJob","relocation",
    "occupied","guard","binding","pending","ordinary","request","receipt","beforeCall","predicate","afterRequest",
    "active","clear","afterPass","transition","descriptor","controllerChange","exit","expiry",
    "meleeStart","meleeEnd","takeHit","stock0","stock1","stock2","stock3","nextChoice","requestSample"};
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
    std::atomic<Id> control{},boundBody{},room{},through{},guestFrame{};
    std::atomic<unsigned> stockCalls{};
    // Every ticket in one ledger life points to its first ticket. Only that
    // anchor's newest field is used, independent of body and service order.
    Ticket lifeTicket{};
    Id intakeOrder{};
    std::atomic<Ticket> newest{};
    std::atomic<Id> opened{},meleeController{};
    std::atomic<bool> closed{};
    Id MeleeLimit()const{
        // Before a reaction arrives, observe only within the ordinary
        // 500 ms witness interval. This never opens a stock-call window.
        const auto limit=through.load();
        return limit?limit:hit.tick+500;
    }
    bool WatchingMelee(Id now)const{
        return hit.tick<=now&&now<=MeleeLimit()&&!closed.load()&&!events[Replacement].Ready();
    }
    bool Live(Id now)const{
        const auto start=opened.load();
        return start&&start<=now&&now<=through.load()&&!closed.load();
    }
};
inline std::array<Record,Capacity> records;
// Keep retries separate from the first request, its callback and its first
// verified sample. A clear closes the old callback window, not this history.
inline constexpr unsigned MaxReentries=3;
struct FollowHistory {
    std::array<First,MaxReentries> calls{};
    First end{};
};
inline std::array<FollowHistory,Capacity> follows;
static_assert(sizeof(follows)<2u*1024*1024);
static_assert(sizeof(records)<16u*1024*1024);
inline std::atomic<unsigned> reserved{},invalid{},collisions{};
// Order the observations, not their publication. A saved snapshot or a
// reservation replayed after a stock call keeps its original place.
inline std::atomic<Id> bodyOrder{};
inline Id NextBodyOrder(){return bodyOrder.fetch_add(1,std::memory_order_relaxed)+1;}
// Called under the ledger's existing lock. Even if two immutable snapshots
// publish in reverse order their reserved numbers already share one anchor.
inline Ticket Reserve(Ticket member=0){
    // Guest knee grants and the stun watch use the same correlation
    // number even when the separate wound snapshot is disabled.
    if(!obs::enabled.load(std::memory_order_relaxed))return 0;
    const Ticket t=++reserved;
    if(trace_options::wound&&t<=Capacity){
        records[t-1].lifeTicket=member&&member<t?records[member-1].lifeTicket:t;
        records[t-1].intakeOrder=NextBodyOrder();
    }
    return t;
}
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
    template<class Match,class InUse> void Store(Id key,Ticket t,Match matches,InUse inUse){
        if(!key)return;
        const auto start=Tag(key)%slots.size();
        for(unsigned i=0;i<8;++i){
            auto& slot=slots[(start+i)%slots.size()];
            auto old=slot.load();auto* r=Get(old);
            if(r&&!matches(*r)&&inUse(*r))continue;
            if(old==t||slot.compare_exchange_strong(old,t))return;
        }
        ++collisions;
    }
    template<class Match> void Bind(Id key,Ticket t,Match matches,Id now){
        Store(key,t,matches,[&](const Record& r){return !r.closed.load()&&r.through.load()>=now;});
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
inline Index controllers,guests,melee;
// A projectile record alone does not open a stock-call window. The caller
// supplies a committed stun/knee evaluation, signed impact or live request.
// A delayed request starts its own interval. Repeated polls never extend it.
// Ordinary playback may have followed the original handle to a new body.
// A playback check and permission to request a stun are separate proofs.
struct Reservation {
    Id body{},slot{},local{},peer{};
    unsigned generation{};
    Id order{body?NextBodyOrder():0};
    bool Matches(const Hit& h,Id current)const{
        return body&&body==current&&slot&&slot==h.slot&&generation&&generation==h.generation&&
               local==(h.host?h.hostId:h.guestId)&&peer==(h.host?h.guestId:h.hostId);
    }
};
inline bool SameLife(const Hit& a,const Hit& b){
    return a.slot==b.slot&&a.generation==b.generation&&a.host==b.host&&
        a.hostBoot==b.hostBoot&&a.guestBoot==b.guestBoot&&a.run==b.run&&a.encounter==b.encounter&&
        a.spawner==b.spawner&&a.occurrence==b.occurrence&&a.hostId==b.hostId&&a.guestId==b.guestId;
}
inline bool Newer(const Hit& h,const Hit& p){
    return h.tick>=p.tick&&(h.hostOrigin!=p.hostOrigin||h.serial>p.serial);
}
// Resolve the newest hit within the same ledger life at every event.
inline Record* Current(const Record& member){
    return Get(records[member.lifeTicket-1].newest.load());
}
// One claim per address. The low bits identify the ledger life (including
// actor IDs, slot and generation), never a particular controller or request.
// Replacing the whole claim also evicts the previous life, with no fallback.
// The anchor can still be publishing its own hit when a later hit arrives.
struct BodyLinks {
    static constexpr unsigned LifeBits=13;
    static constexpr Id LifeMask=(Id{1}<<LifeBits)-1;
    static_assert(Capacity<=LifeMask&&std::atomic<Id>::is_always_lock_free);
    struct Slot {
        std::atomic<Id> address{},claim{};
    };
    std::array<Slot,16*Capacity> slots{};
    Slot* Find(Id body,bool insert=false){
        if(!body||!Enabled()||!reserved.load(std::memory_order_relaxed))return nullptr;
        const auto start=Tag(body)%slots.size();
        for(unsigned i=0;i<32;++i){
            auto& slot=slots[(start+i)%slots.size()];
            auto key=slot.address.load();
            if(!key){
                if(!insert)return nullptr;
                if(slot.address.compare_exchange_strong(key,body))return &slot;
            }
            if(key==body)return &slot;
        }
        if(insert)++collisions;
        return nullptr;
    }
    void Learn(const Record& member,Id body,Id order){
        auto* slot=Find(body,true);
        if(!slot||!order)return;
        const Id next=(order<<LifeBits)|member.lifeTicket;
        auto old=slot->claim.load();
        while((old>>LifeBits)<order){
            if(slot->claim.compare_exchange_strong(old,next))return;
        }
    }
    Record* Owner(Id body){
        auto* slot=Find(body);
        const auto life=slot?slot->claim.load()&LifeMask:0;
        return life?Get(records[life-1].newest.load()):nullptr;
    }
};
inline BodyLinks bodies;
inline Record* MeleeOwner(Id body){return bodies.Owner(body);}
// The existing successful binding is enough, even for a skipped request
// or a later poll. Never arm a controller or alter a deadline here.
inline void VerifiedBody(Ticket t,Id now,Reservation proof){
    auto* r=Get(t);
    if(!r||!now||now<r->hit.tick||r->hit.superseded||!proof.Matches(r->hit,proof.body))return;
    auto* owner=Current(*r);
    if(owner&&SameLife(owner->hit,r->hit))bodies.Learn(*r,proof.body,proof.order);
}
// Borrow an existing interval only until the owner has its own. Never
// refresh an inherited interval, reopen a retired hit or create a request.
inline void ShareLimit(Record& owner,Id limit,Id now){
    if(!limit||limit<now||!owner.WatchingMelee(now))return;
    Id empty{};
    owner.through.compare_exchange_strong(empty,limit);
}
inline void Accept(Ticket t,Record& r){
    if(r.hit.superseded)return;
    auto& head=records[r.lifeTicket-1].newest;
    auto prior=head.load();
    for(;;){
        auto* old=Get(prior);
        if(old&&!SameLife(r.hit,old->hit))return;
        if(old&&(prior>=t||!Newer(r.hit,old->hit)))break;
        if(!head.compare_exchange_strong(prior,t))continue;
        if(old){
            const auto& h=r.hit;
            if(old->WatchingMelee(h.tick))ShareLimit(r,old->through.load(),h.tick);
            Note(*old,Replacement,"new wound serial hostOrigin generation body clip ticket",h.tick,
                 {h.serial,h.hostOrigin,h.generation,Tag(h.body),h.clip,t});
            if(old->events[Request].Ready())old->closed=true;
        }
        break;
    }
    // Snapshots may publish in reverse order. The earlier contact still
    // proves an address, even when it cannot become the newest hit.
    bodies.Learn(r,r.hit.body,r.intakeOrder);
}
inline void Arm(Ticket t,Id body,Id ctl,Id now,unsigned duration,bool request=false,Reservation verified={}){
    auto* r=Get(t);
    if(!r||!now||now<r->hit.tick||r->hit.superseded)return;
    const bool matched=verified.Matches(r->hit,body);
    if(r->hit.body!=body&&!matched)return;
    if(matched){
        // Issue has just checked the live controller against this body.
        // A ledger publishing its saved reservation after the call has no
        // such new observation, even if it still has a controller value.
        if(request&&ctl)verified.order=NextBodyOrder();
        VerifiedBody(t,now,verified);
    }
    if(r->closed.load())return;
    Id empty{};
    const bool first=r->opened.compare_exchange_strong(empty,now);
    if(first||request){
        // A late service can supply a real request but cannot revive an
        // opening that already ran out of time before this call.
        if(now>r->MeleeLimit())r->meleeController=0;
        r->through=now+(duration>500?duration:500);
    }
    else if(r->control.load()||!r->Live(now))return;
    // A saved intake controller belongs to this hit, but says nothing
    // about the current occupant of its old address.
    if(ctl||matched)r->boundBody=body;
    if(auto* owner=Current(*r);owner&&owner!=r)ShareLimit(*owner,r->through.load(),now);
    if(!ctl)return;
    r->control=ctl;
    controllers.Bind(ctl,t,[&](const Record& v){return v.control==ctl;},now);
}
inline void Close(Ticket t){
    if(auto* r=Get(t))r->closed=true;
}
template<class Key,class Sample>
void Commit(Ticket t,const Key& k,bool host,Id slot,unsigned generation,Id body,const Sample& s,
            unsigned zone,Id now,bool thrown,bool superseded,const Input& input){
    if(!trace_options::wound||!t||t>Capacity)return;
    auto& r=records[t-1];const auto& a=k.scope;const auto& b=k.target;
    r.hit={a.hostBoot,a.guestBoot,b.spawner,b.hostId,b.guestId,k.serial,now,body,slot,s.controller,s.descriptor,
           s.symbol,a.run,a.encounter,b.occurrence,generation,zone,host,k.hostOrigin,thrown,s.committed,s.hasImpact,
           superseded,s.impactLocal,input,s.choices};
    r.ready.store(true,std::memory_order_release);
    Accept(t,r);
}
// A stock call may yield or re-enter. Never look up its identity for the
// first time at return, or let a replacement inherit the old call's result.
inline Record* Window(Id ctl,Id now){
    return controllers.Find(ctl,[&](const Record& v){return v.control==ctl&&v.Live(now);});
}
inline Record* Enter(Id ctl){
    if(!Enabled()||!ctl||!reserved.load(std::memory_order_relaxed))return nullptr;
    const auto error=GetLastError();
    auto* r=Window(ctl,GetTickCount64());
    SetLastError(error);
    return r;
}
inline void Stock(Record* entry,Id ctl,Id caller,Id secondsBits,Id flags,Id accepted,Id now){
    if(!entry||entry->control!=ctl)return;
    if(entry!=Window(ctl,now)){
        // The original call can span another hit. Keep its return only if
        // the controller still identifies that life within its own limit.
        auto* bound=controllers.Find(ctl,[&](const Record& v){return v.control==ctl;});
        if(!bound||bound->lifeTicket!=entry->lifeTicket||!entry->events[Replacement].Ready()||
           now<entry->opened.load()||now>entry->through.load())return;
    }
    const auto n=entry->stockCalls++;
    if(n<4)Note(*entry,Event(Stock0+n),accepted?
        "accepted, controller caller secondsBits flags accepted":
        "refused, branch unknown, controller caller secondsBits flags accepted",now,
        {Tag(ctl),caller,secondsBits,flags,accepted});
}
inline void ChooserReturn(Record* entry,Id ctl,const Choice& last,Id now){
    if(!entry||entry!=Window(ctl,now))return;
    Note(*entry,NextChoice,ChoiceResult(last.count,last.index,last.descriptorTag&&last.clip),now,
        {Tag(ctl),last.caller,last.count,last.index,last.clip,last.descriptorTag});
}
inline void HitReturn(Record* entry,Id body,Id ctl,Id caller,Id actual,bool read,bool suppressed,unsigned answer,Id now){
    if(!entry||entry!=Window(ctl,now)||(body&&entry->boundBody!=body))return;
    Note(*entry,NewHit,suppressed?"suppressed, body controller stunController same caller descriptor result read":
        "take hit, body controller stunController same caller descriptor result read",now,
        {Tag(body),Tag(ctl),Tag(ctl),true,caller,Tag(actual),answer,read});
}
// PublishedController already verified the NPC role and allocation. Index
// only that first start, never a body guessed from a controller or grab.
template<class Row> bool MatchesRole(const Record& record,const Row& row,Id ctl){
    const auto& h=record.hit;
    if(row.playerRole>1||h.host!=row.host)return false;
    const auto& role=row.roles[1-row.playerRole];
    return role.controller==ctl&&role.actor&&role.slot==h.slot&&role.generation==h.generation&&
        role.id==(h.host?h.hostId:h.guestId)&&row.life==std::array<Id,8>{
            h.hostBoot,h.guestBoot,h.run,h.encounter,h.spawner,h.occurrence,h.hostId,h.guestId};
}
inline Record* MeleeLink(Id ctl){
    return melee.Find(ctl,[&](const Record& r){return r.meleeController==ctl&&r.events[MeleeStart].Ready();});
}
inline void RetireMelee(Id ctl){
    if(auto* r=MeleeLink(ctl))r->meleeController=0;
}
struct Performer {
    Id body{},slot{},generation{},id{},clip{};
    bool operator==(const Performer&)const=default;
};
// The opening is immutable once the start event is published. Addresses
// here are comparison values only. The original action tag stays in the log.
struct Opening {
    std::atomic_flag claimed{},updating{};
    Id call{},move{},slot{},original{},body{};
    std::array<Performer,2> cast{};
    victim_roots::Lineage chain{};
    std::atomic<Id> current{};
};
inline std::array<Opening,Capacity> openings;
inline Opening& OpeningOf(const Record& r){return openings[&r-records.data()];}
template<class Row> bool SameMeleeLife(const Record& record,const Row& row,Id ctl){
    return MatchesRole(record,row,ctl)&&MeleeOwner(row.roles[1-row.playerRole].actor)==&record;
}
struct SharedAction {
    Id previous{},address{},generation{},move{};
    std::array<Performer,2> cast{};
    victim_roots::Lineage chain{};
    template<class Actor> static SharedAction From(Id old,const victim_roots::Action& live,
            const Actor& player,Id playerBody,const Actor& npc,Id npcBody,Id playerClip,Id npcClip){
        return {old,live.instance,live.generation,live.name,
            {Performer{playerBody,player.handle.slot,player.handle.generation,player.id,playerClip},
             Performer{npcBody,npc.handle.slot,npc.handle.generation,npc.id,npcClip}},live.lineage};
    }
    void Publish()const{
        if(!previous||!address||!generation||!move||!chain.Valid()||!Enabled())return;
        auto* r=MeleeOwner(cast[1].body);
        if(!r||!r->meleeController.load()||!r->events[MeleeStart].Ready())return;
        if(r->events[Replacement].Ready()||generation!=r->events[MeleeStart].result.values[7])return;
        auto& s=OpeningOf(*r);
        if(!s.slot||s.move!=move||s.cast!=cast||s.updating.test_and_set(std::memory_order_acquire))return;
        if((s.current==previous||s.current==address)&&(!s.chain.Valid()||s.chain==chain)){
            s.chain=chain;s.current=address;
        }
        s.updating.clear(std::memory_order_release);
    }
};
template<class Row> void BeginMelee(const Row& row,Id ctl,Id caller,Id result,Id now){
    if(!ctl||row.playerRole>1)return;
    const auto& role=row.roles[1-row.playerRole];
    auto* r=MeleeOwner(role.actor);
    if(!r||!MatchesRole(*r,row,ctl)||!r->WatchingMelee(now)||r->events[MeleeStart].Ready())return;
    auto& s=OpeningOf(*r);
    if(s.claimed.test_and_set())return;
    s.body=role.actor;s.call=row.call;s.move=row.move;s.original=row.result;s.current=row.result;
    const auto& first=row.roles[0];
    if(!row.playerRole&&first.ordered&&first.controller&&first.allocation==row.result&&
       first.allocationGeneration==row.resultGeneration&&first.move==row.move&&
       first.allocationSlot==role.allocationSlot&&first.clip&&role.clip){
        s.slot=role.allocationSlot;
        s.cast={Performer{first.actor,first.slot,first.generation,first.id,first.clip},
                Performer{role.actor,role.slot,role.generation,role.id,role.clip}};
    }
    r->meleeController=ctl;
    const auto stun=r->control.load();
    Note(*r,MeleeStart,"body controller stunController same caller action result actionGeneration",now,
         {Tag(role.actor),Tag(ctl),Tag(stun),ctl==stun,caller,Tag(row.result),result,row.resultGeneration});
    // An end releases its slot even while the wound window remains open.
    melee.Store(ctl,Ticket(r-records.data()+1),[&](const Record& v){
        const auto bound=v.meleeController.load();
        return !bound||bound==ctl;
    },[&](const Record& v){return v.MeleeLimit()>=now;});
}
template<class Row> bool MatchingRelease(const Record& link,Id ctl,Id slot,Id generation,Id proc,
                                              const Row* ending,bool retired,bool addressOnly){
    const auto& s=OpeningOf(link);
    const auto current=s.current.load();
    const auto gen=link.events[MeleeStart].result.values[7];
    const bool moved=current!=s.original;
    if((generation&&generation!=gen)||(proc&&proc!=current)||(s.slot&&slot&&slot!=s.slot))return false;
    if(moved&&(!s.slot||slot!=s.slot||generation!=gen||proc!=current))return false;
    if(!ending)return !retired||(moved&&addressOnly);
    return SameMeleeLife(link,*ending,ctl)&&ending->call==s.call&&ending->move==s.move&&
        ending->resultGeneration==gen&&(ending->result==current||(moved&&ending->result==s.original));
}
inline void EndMelee(Record* link,Id ctl,Id caller,Id reason,Id result,Id now){
    // Keep the original start across a sampled clear. A new start, different
    // life or replacement during the stock call cannot inherit this end.
    if(!link||link!=MeleeLink(ctl)||link->meleeController.exchange(0)!=ctl)return;
    const auto& start=link->events[MeleeStart].result;
    const auto body=OpeningOf(*link).body;
    if(now<start.tick||now>link->MeleeLimit()||link->events[Replacement].Ready()||
       Tag(body)!=start.values[0]||link!=MeleeOwner(body))return;
    const auto& a=start.values;
    Note(*link,MeleeEnd,"body controller stunController same caller argument result",now,
         {a[0],a[1],a[2],a[3],caller,reason,result});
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
    enum class Route : unsigned {Unknown,Ordinary,Knee,Follow};
    Ticket followTicket{};
    unsigned attempt{};
    Result reentry{},followEnd{};
    void Reentry(Ticket t,unsigned number,const char* outcome,Id at,Id ctl,unsigned flags,unsigned ms,
                 Id deadline,Id through,unsigned action,Id previous){
        if(!Get(t))return;
        followTicket=t;attempt=number;
        reentry.Set(outcome,at,{number,Tag(ctl),flags,ms,deadline,through,action,previous});
    }
    void Stop(Ticket t,const char* why,Id at,Id through,unsigned attempts){
        if(!Get(t))return;
        followTicket=t;followEnd.Set(why,at,{through,attempts});
    }
    bool requested{};
    Route route{};
    Id verifiedDeadline{};
    Reservation reservation{};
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
    // A cleared or changed descriptor ends the wound, not the verified
    // melee action. Only the ledger can report a replacement hit.
    void OwnerDescriptor(const char* why,Id ctl,Id prior,Id observedTag,Id onset){
        Add(Descriptor,why,{Tag(ctl),Tag(prior),observedTag,onset});
    }
    void Query(Id ctl,int general,int knee,int active,bool priorRequest){
        Add(Predicate,"controller general knee active",{Tag(ctl),general,knee,active});
        if(requested||priorRequest)Add(AfterRequest,"controller general knee active",{Tag(ctl),general,knee,active});
    }
    bool Fail(Event e,const char* why,Id value=0){
        Add(e,why,{value});return false;
    }
    void Publish()const{
        if(Get(followTicket)){
            auto& history=follows[followTicket-1];
            if(attempt&&attempt<=MaxReentries)history.calls[attempt-1].Put(reentry);
            if(followEnd.reason)history.end.Put(followEnd);
        }
        if(auto* r=Get(ticket)){
            for(unsigned i=0;i<count;++i)r->events[items[i].kind].Put(items[i].value);
            if(requested&&r->events[Replacement].Ready())r->closed=true;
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
    if(!active)r->closed=true;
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
// Reuse only a fully verified sample taken by the existing after-service
// watch. A matching deadline still cannot date a descriptor to acceptance.
// The watch may have sampled this same hit before the timer was requested.
inline void AfterRequestPass(Ticket t,Id now,Id start,Id frame,Id ctl,unsigned action,unsigned flags,
                             Id descriptor,Id deadline,Id clock){
    const auto* rec=Get(t);
    if(!rec||rec->control!=ctl||now<start||now-start>500||rec->events[RequestSample].Ready())return;
    const auto& request=rec->events[Request];
    const auto& receipt=rec->events[Receipt];
    if(!request.Ready()||!receipt.Ready()||request.result.n!=8||receipt.result.n!=6)return;
    const auto& q=request.result.values;
    const auto& a=receipt.result.values;
    if(!q[5]||!q[6]||q[0]!=Tag(ctl)||a[0]!=q[0]||a[3]!=start||!start)return;
    const auto expected=a[5];
    const auto why=!expected?"accepted deadline unverified":deadline!=expected?"deadline changed":
        action!=1||!(flags&clicker_reaction::NativeWindow::mask)?"same deadline, already clear":
        flags!=q[4]?"same deadline, flags differ":"same deadline, active";
    Note(t,RequestSample,why,now,{Tag(ctl),action,flags,Tag(descriptor),deadline,expected,clock,frame});
}
inline std::string Json(){
    TraceText out;
    const auto end=trace_options::wound?reserved.load():0u;
    out<<"{\"schema\":2,\"enabled\":"<<Enabled()<<",\"capacity\":"<<Capacity<<",\"overflow\":"<<(end>Capacity?end-Capacity:0)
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
        const auto opened=r->opened.load();
        for(unsigned j=0;j<c.calls&&j<c.rows.size();++j){
            const auto& x=c.rows[j];const bool known=x.index<x.count&&x.clip&&x.descriptorTag;
            out<<(j?",":"")<<"{\"count\":"<<x.count<<",\"index\":"<<x.index<<",\"clip\":"<<x.clip
               <<",\"descriptorTag\":"<<x.descriptorTag<<",\"unknownCandidates\":"<<(x.count-unsigned(known));
            if(opened)out<<",\"caller\":"<<x.caller<<",\"outcome\":\""<<ChoiceResult(x.count,x.index,known)<<'"';
            out<<'}';
        }
        out<<']';
        if(opened){
            out<<",\"windowStart\":"<<opened<<",\"windowLimit\":"<<r->through.load()
               <<",\"acceptanceDescriptorTag\":null";
            const auto& request=r->events[Request];
            if(request.Ready()&&request.result.n==8){
                const auto route=Probe::Route(request.result.values[7]);
                out<<",\"requestCaller\":\""<<(route==Probe::Route::Ordinary?"ordinary playback":
                    route==Probe::Route::Knee?"knee playback":route==Probe::Route::Follow?"stun re-entry":"unknown")<<'"';
            }
            if(c.answered)out<<",\"takeHitCaller\":"<<c.hitCaller<<",\"eventTag\":"<<c.eventTag
                <<",\"descriptorRead\":"<<c.descriptorRead<<",\"commitOutcome\":\""<<c.HitResult(h.committed)<<'"';
        }
        out<<",\"stockCalls\":"<<r->stockCalls.load()<<",\"events\":{";
        bool comma=false;
        for(unsigned k=0;k<Count;++k){
            const auto& event=r->events[k];if(!event.Ready())continue;
            const auto& v=event.result;
            out<<(comma?",":"")<<'"'<<names[k]<<"\":["<<v.tick<<",\""<<v.reason<<'"';
            for(unsigned j=0;j<v.n;++j)out<<','<<v.values[j];
            out<<']';comma=true;
        }
        const auto& history=follows[i];
        const auto append=[&](const First& event,const char* name,unsigned suffix=0){
            if(!event.Ready())return;
            const auto& v=event.result;
            out<<(comma?",":"")<<'"'<<name;
            if(suffix)out<<suffix;
            out<<"\":["<<v.tick<<",\""<<v.reason<<'"';
            for(unsigned j=0;j<v.n;++j)out<<','<<v.values[j];
            out<<']';comma=true;
        };
        for(unsigned n=0;n<MaxReentries;++n)append(history.calls[n],"stunReentry",n+1);
        append(history.end,"stunFollowEnd");
        out<<"}}";
    }
    out<<"]}";return std::move(out.text);
}
} // namespace standalone::wound_decisions
namespace standalone {namespace wd=wound_decisions;}
