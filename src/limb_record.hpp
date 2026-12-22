// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "stun_watch.hpp"
#include "continuous_fire_trace.hpp"
#include "freeze_telemetry.hpp"
#include "audio_identity.hpp"
#include "lib/join-run/native_read_bytes.hpp"
#include "enemy_wound_fiber.hpp"
#include "human_clip_residency.hpp"
#include "lib/method6/enemy/clip_packages.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <bitset>
#include <type_traits>
#include <optional>
#include <span>

namespace standalone::limb_record {
using Id=std::uint64_t;
namespace ident=r15_audio::identity;
using ident::Read;
using Body=ident::Body;
inline std::atomic<bool> enabled{true},producerInstalled{};
inline Id image{};
inline std::atomic<Id> dropped{},expired{},partial{},scope{},until{};
// A completed inner hook may still be inside an outer gameplay pass. Only
// the outermost return can inspect live state. Script and socket passes own
// their own value buffers. Never keep stock input or result buffers alive.
inline bool Deciding();
constexpr unsigned Window=6000;
inline Id Frame(){
    Id manager{},frame{};
    return image&&Read(image+0x4250bb8,manager)&&manager&&Read(manager+0x48,frame)?frame:0;
}
inline bool Watching(){return enabled.load(std::memory_order_relaxed)&&GetTickCount64()<until.load(std::memory_order_relaxed);}

// A writer claims a new generation once. Readers never hold a slot. The payload
// is atomic too, so even a discarded copy cannot race a wrapped publication.
template<class T> struct Cell {
    static_assert(std::is_trivially_copyable_v<T> && std::atomic<Id>::is_always_lock_free);
    using Words=std::array<Id,(sizeof(T)+7)/8>;
    std::atomic<Id> stamp{};
    std::array<std::atomic<Id>,std::tuple_size_v<Words>> data{};
    bool Save(Id ticket,const T& value){
        Id old=stamp.load(std::memory_order_acquire);
        if((old&1)||old>=ticket*2||!stamp.compare_exchange_strong(old,ticket*2-1)){++dropped;return false;}
        Words words{};std::memcpy(words.data(),&value,sizeof(value));
        std::atomic_thread_fence(std::memory_order_release);
        for(unsigned i=0;i<words.size();++i)data[i].store(words[i],std::memory_order_relaxed);
        stamp.store(ticket*2,std::memory_order_release);return true;
    }
    bool Load(T& value,Id ticket=0)const{
        const Id v=stamp.load(std::memory_order_acquire);
        if(!v||(v&1)||(ticket&&v!=ticket*2))return false;
        Words words{};
        for(unsigned i=0;i<words.size();++i)words[i]=data[i].load(std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_acquire);
        if(stamp.load(std::memory_order_relaxed)!=v)return false;
        std::memcpy(&value,words.data(),sizeof(value));return true;
    }
};
template<class T,unsigned N> struct History {
    std::atomic<Id> total{};
    std::array<Cell<T>,N> cells{};
    Id Add(const T& row){
        const Id t=++total;
        return cells[t%N].Save(t,row)?t:0;
    }
    template<class Visit> void Each(Visit visit)const{
        const Id last=total.load();
        for(Id i=last>N?last-N+1:1;i<=last;++i){T row{};if(cells[i%N].Load(row,i))visit(i,row);}
    }
};
struct Motion {Body who{};Id tick{},frame{},set{},context{};};
inline std::array<Cell<Motion>,256> motions;
inline std::atomic<Id> motionTicket{};
inline unsigned Index(Body who){return unsigned((who.entry>>4)^who.generation)%motions.size();}
inline void Transition(const Motion& m,Id actor);
inline void Produced(Id object,Id input){
    if(!enabled.load(std::memory_order_relaxed)||!input||!object)return;
    if(Deciding()){++partial;return;}
    Id vt{},actor{};
    if(!Read(object,vt)||vt!=image+0x2bc1860||!Read(object+8,actor))return;
    const auto who=ident::BodyOf(actor);
    Motion m{who,GetTickCount64(),Frame()};
    if(who&&Read(input+0x40,m.set)&&Read(input+0x50,m.context)&&ident::BodyOf(actor)==who)
    {
        if(obs::enabled.load(std::memory_order_relaxed))Transition(m,actor);
        motions[Index(who)].Save(++motionTicket,m);
    }
}
inline Motion Latest(Body who,Id now){
    Motion m{};return motions[Index(who)].Load(m)&&m.who==who&&now>=m.tick&&now-m.tick<=1000?m:Motion{};
}
struct Life {
    Body who{};
    Id room{},spawner{},hostId{},guestId{};
    unsigned run{},encounter{},ordinal{},family{};
    bool host{};
};
struct Shot {
    Life life{};
    Id tick{},frame{},trace{},serial{},weapon{},joint{};
    float range{-1};
    bool shooterHost{};
};
constexpr unsigned Keep=32;
inline History<Shot,Keep> shots;
struct Watch {Id ref{},tick{},room{},control{},actor{};Body who{};bool local{};};
inline std::array<Cell<Watch>,Keep> watches;
inline std::atomic<Id> watchTicket{};
inline bool Live(const Watch& w,Id now){
    return w.ref&&w.room==scope.load(std::memory_order_relaxed)&&now>=w.tick&&now-w.tick<Window&&
        shots.cells[w.ref%Keep].stamp.load(std::memory_order_acquire)==2*w.ref;
}
inline void Transition(const Motion& m,Id actor){
    if(m.tick>=until.load(std::memory_order_relaxed))return;
    const auto prior=Latest(m.who,m.tick);
    if(prior.tick&&prior.set==m.set&&prior.context==m.context)return;
    Watch recent{};
    for(auto& cell:watches){
        Watch w{};
        if(cell.Load(w)&&w.ref>recent.ref&&w.who==m.who&&w.actor==actor&&Live(w,m.tick))recent=w;
    }
    if(recent.ref)obs::Note(obs::Limb,"motion change","ref actor generation slotTag bodyTag frame priorFrame priorSet set priorContextTag contextTag",
        {recent.ref,m.who.id,m.who.generation,obs::Tag(m.who.entry),obs::Tag(actor),m.frame,prior.frame,prior.set,
         m.set,obs::Tag(prior.context),obs::Tag(m.context)});
}
inline Watch Find(Id actor,Id control=0){
    if(!Watching()||(!actor&&!control)||Deciding())return {};
    const auto now=GetTickCount64();
    Watch found{};
    for(auto& slot:watches){
        Watch w{};
        if(slot.Load(w)&&w.ref>found.ref&&(actor?w.actor==actor:w.control==control)&&Live(w,now))found=w;
    }
    Id ac{};
    if(found.ref&&ident::BodyOf(found.actor)==found.who&&(!control||
       (Read(found.actor+0x1b8,ac)&&ac==control)))return found;
    return {};
}
inline float Distance(Id from,Id to){
    // BoundFrame local translation is world space only with an identity parent.
    const auto position=[](Id a,std::array<float,3>& p){
        Id parent{};std::array<float,8> transform{};
        return a&&Read(a+0x108,parent)&&!parent&&Read(a+0x110,transform)&&
            transform==std::array<float,8>{0,0,0,0,0,0,0,1}&&Read(a+0x130,p);
    };
    std::array<float,3> a{},b{};
    if(!position(from,a)||!position(to,b))return -1;
    float n{};for(unsigned i=0;i<3;++i)n+=(a[i]-b[i])*(a[i]-b[i]);
    return std::isfinite(n)&&n<1.e10f?std::sqrt(n):-1;
}
struct Part {Id name{};unsigned char primary{},secondary{};bool operator==(const Part&)const=default;};
struct Model {
    unsigned parts{},sockets{},children{};
    std::array<unsigned char,3> views{};
    std::array<Part,64> rows{};
    std::array<Id,64> joints{};
    std::array<Id,24> attached{};
    unsigned known{},truncated{};
    bool operator==(const Model&)const=default;
};
// Same row flags as SubmittedPart, socket names as AttachedSocket and child
// handles as ChildrenOf. No native lookup, page query, or pointer in the JSON.
inline Model Inspect(Id a){
    Model m{};Id group{},rows{},check{},same{};unsigned n{};
    if(Read(a+0x1b0,group)&&group&&Read(group+8,rows)&&rows&&Read(group+0x14,m.parts)&&
       m.parts&&m.parts<=512&&Read(group+0x48,m.views)){
        if(m.parts>m.rows.size())m.truncated|=1;
        bool ok=true;
        for(unsigned i=0;i<m.parts&&i<m.rows.size();++i){
            const auto p=rows+0x390ull*i;auto& r=m.rows[i];
            if(!Read(p+0x28,r.name)||!Read(p+0x384,r.primary)||!Read(p+0x386,r.secondary)){ok=false;break;}
        }
        std::array<unsigned char,3> v{};
        if(ok&&Read(group+8,check)&&check==rows&&Read(group+0x14,n)&&n==m.parts&&
           Read(group+0x48,v)&&v==m.views&&Read(a+0x1b0,same)&&same==group)m.known|=1;
    }
    if(Read(a+0x1f0,group)&&group&&Read(group,m.sockets)&&m.sockets<=256&&Read(group+8,rows)&&(!m.sockets||rows)){
        if(m.sockets>m.joints.size())m.truncated|=2;
        bool ok=true;
        for(unsigned i=0;i<m.sockets&&i<m.joints.size();++i)
            if(!Read(rows+0x40ull*i+0x20,m.joints[i])){ok=false;break;}
        if(ok&&Read(group+8,check)&&check==rows&&Read(group,n)&&n==m.sockets&&Read(a+0x1f0,same)&&same==group)m.known|=2;
    }
    if(Read(a+0x2c00,group)&&group&&Read(group+0xa0,m.children)&&m.children<=512&&Read(group+0xa8,rows)&&(!m.children||rows)){
        if(m.children>m.attached.size())m.truncated|=4;
        bool ok=true;
        for(unsigned i=0;i<m.children&&i<m.attached.size();++i){
            const auto p=rows+0x28ull*i+8;Id slot{};
            if(!Read(p,slot)){ok=false;break;}
            if(slot){auto b=ident::Handle(p);if(!b){ok=false;break;}m.attached[i]=b.id;}
        }
        if(ok&&Read(group+0xa8,check)&&check==rows&&Read(group+0xa0,n)&&n==m.children&&Read(a+0x2c00,same)&&same==group)m.known|=4;
    }
    return m;
}
inline unsigned Loaded(const char* name){
    if(!name)return 0;
    return unsigned(human_clip::ResidentAtMiss(human_clip::managerAddress.load(),human_clip::BankKey(name),
        [](Id p,auto& v){return Read(p,v);}));
}
struct State {
    Id look{},set{},context{},motionFrame{};
    float hp{-1};
    std::array<unsigned short,14> grades{};
    bool graded{};
    unsigned rig{},legless{};
    Model model{};
};
inline State Sample(Id actor,Body who,Id now){
    State s{};
    if(!who||ident::BodyOf(actor)!=who)return s;
    Id component{},vtable{},again{},instance{},resource{};int hp{};float fraction{};
    if(Read(actor+0x610,component)&&component&&Read(component,vtable)&&vtable==image+0x2fc1050&&
       Read(component+0x40,hp)&&hp>=0&&hp<=1000000&&Read(component+0x44,fraction)&&fraction>=0&&fraction<1&&
       Read(actor+0x610,again)&&again==component)s.hp=float(hp)+fraction;
    std::array<unsigned,14> raw{};
    if(Read(actor+0x1a40,raw)){
        s.graded=true;
        for(unsigned i=0;i<raw.size();++i)s.grades[i]=static_cast<unsigned short>(raw[i]>>16);
    }
    Read(actor+0x180,s.look);
    if(Read(actor+0x1c0,instance)&&instance&&Read(instance+0x28,resource)&&resource)Read(resource+0x34,s.rig);
    const auto motion=Latest(who,now);
    s.set=motion.set;s.context=motion.context;s.motionFrame=motion.frame;
    s.model=Inspect(actor);s.legless=Loaded("anim-inf-legless");
    if(ident::BodyOf(actor)!=who)return {};
    return s;
}
enum class Point {Before,After,VisualBefore,VisualAfter,Follow,SelectorBefore,SelectorAfter};
struct Snapshot {Id ref{},tick{},frame{};Point point{};State state{};};
inline History<Snapshot,192> snapshots;
// The serial roster is copied during gameplay. Only the released outer
// pass can sample live bodies. A previous pass is not a pre-call reading.
struct Prior {Body who{};Id actor{},room{},spawner{},peer{},at{},frame{};unsigned ordinal{};State state{};};
inline std::array<Cell<Prior>,64> baselines;
inline std::atomic<Id> baselineTicket{};
inline History<Snapshot,Keep> priorParts;
inline void AttachPrior(Id ref,Id actor,const Shot& s){
    if(!obs::enabled.load(std::memory_order_relaxed)||Deciding())return;
    const auto& l=s.life;Prior prior{};
    const auto& b=baselines[l.who.id%baselines.size()];
    if(b.Load(prior)&&prior.who==l.who&&prior.actor==actor&&prior.room==l.room&&prior.spawner==l.spawner&&
       prior.ordinal==l.ordinal&&prior.peer==(l.host?l.guestId:l.hostId)&&prior.at<s.tick&&s.tick-prior.at<=500)
        priorParts.Add({ref,prior.at,prior.frame,Point::Before,prior.state});
    obs::Note(obs::Limb,"shot binding","ref trace serial actor generation slotTag bodyTag host shooterHost weapon joint",
        {ref,s.trace,s.serial,l.who.id,l.who.generation,obs::Tag(l.who.entry),obs::Tag(actor),l.host,s.shooterHost,s.weapon,s.joint});
}
template<class Actors> void RememberRoster(Id room,const Actors& actors,Id now){
    if(!obs::enabled.load(std::memory_order_relaxed)||!room||actors.empty()||Deciding())return;
    // Only the service batch owner comes here. Four actors cover a full
    // 32-body roster every eight callbacks, without scanning active pages.
    static unsigned cursor{};
    const auto frame=Frame();
    for(unsigned i=0;i<4&&i<actors.size();++i){
        const auto& a=actors[cursor++%actors.size()];
        if(!a.actor||!a.id||!a.peerId)continue;
        const auto who=ident::BodyOf(a.actor);
        if(!who||who.id!=a.id||who.generation!=a.generation)continue;
        Prior p{who,a.actor,room,a.key.spawner,a.peerId,now,frame,a.key.occurrence};
        std::array<unsigned,14> raw{};
        if(Read(a.actor+0x1a40,raw)){
            p.state.graded=true;
            for(unsigned j=0;j<raw.size();++j)p.state.grades[j]=static_cast<unsigned short>(raw[j]>>16);
        }
        Read(a.actor+0x180,p.state.look);
        p.state.model=Inspect(a.actor);
        if(ident::BodyOf(a.actor)==who)baselines[a.id%baselines.size()].Save(++baselineTicket,p);
    }
}
inline void AfterController(const Watch& w,Id now){
    if(!obs::enabled.load(std::memory_order_relaxed)||now<w.tick||now-w.tick>500||Deciding())return;
    Id agent{},data{},controller{},owner{},descriptor{},clock{},deadline{},time{},again{};unsigned action{},flags{};
    const auto body=w.actor;
    // Same links and offsets as native_stun. No methods or script calls.
    const bool valid=Read(body+0x1bc8,agent)&&agent&&Read(agent+8,data)&&data&&Read(data+0x18,controller)&&controller&&
        Read(controller+8,owner)&&owner==body&&Read(controller+0x70,action)&&Read(controller+0x890,flags)&&
        Read(controller+0x758,descriptor)&&Read(controller+0x738,deadline)&&Read(body+0xd0,clock)&&clock&&
        Read(clock+0x10,time)&&Read(data+0x18,again)&&again==controller&&ident::BodyOf(body)==w.who;
    obs::Note(obs::Control,"after pass","ref actor generation bodyTag frame valid controllerTag action descriptorTag flags deadline clock now",
        {w.ref,w.who.id,w.who.generation,obs::Tag(body),Frame(),valid,obs::Tag(controller),action,obs::Tag(descriptor),flags,deadline,time,now});
}
inline void SnapshotAt(Id ref,Id actor,Point point){
    if(!ref)return;
    Shot shot{};
    if(!shots.cells[ref%Keep].Load(shot,ref)){++expired;return;}
    const auto now=GetTickCount64();
    snapshots.Add({ref,now,Frame(),point,Sample(actor,shot.life.who,now)});
}
enum class Kind {Signed,Selector,Returned,Applied,Suppressed,PeerResult,NamedSuppressed,Sent,Received,Presented,Refused,Ack,NamedReturn};
struct Event {
    Id ref{},tick{},frame{};Kind kind{};
    Id serial{},joint{},effect{},table{};
    float before{-1},after{-1},distance{-1};
    int result{-1};unsigned component{},ordinal{},changed{};
};
inline History<Event,384> events;
inline void Note(Event e){
    if(!e.ref)return;
    e.tick=GetTickCount64();e.frame=Frame();events.Add(e);
}
inline Id Peer(Id serial,bool shooterHost,Id hostId,Id guestId,unsigned run,unsigned encounter){
    Id ref{};
    if(serial&&enabled.load())shots.Each([&](Id i,const Shot& s){
        const auto& l=s.life;
        if(l.room==scope.load()&&s.serial==serial&&s.shooterHost==shooterHost&&l.hostId==hostId&&
           l.guestId==guestId&&l.run==run&&l.encounter==encounter)ref=i;
    });
    return ref;
}
// An authenticated visual can arrive before either a health record or a
// resolved body. Retain its wire identity, never the address or session keys.
struct Transit {
    Id tick{},frame{},host{},guest{},serial{},weapon{},joint{};
    unsigned run{},encounter{},generation{},part{},ordinal{},child{};
    bool shooterHost{};Kind kind{};float before{},after{};
};
inline History<Transit,256> transit;
inline auto deliveryClock=GetTickCount64;
inline void PublishDelivery(Transit row){
    row.tick=deliveryClock();row.frame=Frame();transit.Add(row);
}
inline void SubmitDelivery(Transit row);
template<class Packet> inline void Delivery(const Packet& p,std::string_view stage,float before,float after){
    if(!enabled.load()||!p.key.damage)return;
    Kind k{};
    if(stage=="sent")k=Kind::Sent;
    else if(stage=="received")k=Kind::Received;
    else if(stage=="presented")k=Kind::Presented;
    else if(stage=="refused")k=Kind::Refused;
    else if(stage=="acknowledged")k=Kind::Ack;
    else return;
    const auto& key=p.key;
    SubmitDelivery({0,0,key.target.hostId,key.target.guestId,key.damage,p.impact.weapon,p.impact.joint,
        key.scope.run,key.scope.encounter,key.generation,unsigned(p.part.kind),p.ordinal,key.child,key.host,k,before,after});
}
inline Id Start(Shot s,Id actor,Id shooter,Point point=Point::Before){
    if(!enabled.load()||!actor||!s.life.who||ident::BodyOf(actor)!=s.life.who)return 0;
    if(!shooter&&image&&s.life.host!=s.shooterHost)shooter=ident::Resolve(ident::Handle(image+0x41227c0));
    s.tick=GetTickCount64();s.frame=Frame();s.life.room=scope.load();s.range=Distance(shooter,actor);
    auto& l=s.life;
    if(l.who.id!=(l.host?l.hostId:l.guestId))return 0;
    Id ref=Peer(s.serial,s.shooterHost,l.hostId,l.guestId,l.run,l.encounter);
    Shot prior{};
    if(!ref||!shots.cells[ref%Keep].Load(prior,ref)||prior.life.who!=l.who||prior.life.spawner!=l.spawner||
       prior.life.ordinal!=l.ordinal||s.tick-prior.tick>=Window){
        ref=shots.Add(s);
        if(!ref)return 0;
        Id control{};Read(actor+0x1b8,control);
        watches[ref%Keep].Save(++watchTicket,{ref,s.tick,l.room,control,actor,l.who,l.host});
        until.store(s.tick+Window);
        AttachPrior(ref,actor,s);
    }
    SnapshotAt(ref,actor,point);return ref;
}
// Keep only value operands while the engine can still change the result.
// No clock, body walk, history lookup or publication on the way into stock.
struct Pending;
inline enemy_wound_fiber::Slot<Pending> active;
struct Pending {
    Shot shot{};
    Id actor{},event{},component{};
    Body shooter{};
    unsigned (*family)(Id){};
    Point point{Point::After};
    std::array<std::optional<Event>,12> rows;
    std::array<std::optional<Transit>,2> delivery;
    unsigned count{},notices{};
    void Add(Event row){
        if(count<rows.size())rows[count]=row;
        ++count;
    }
    void Publish()const{
        if(Deciding()){++partial;return;}
        if(notices>delivery.size())partial+=notices-delivery.size();
        for(unsigned i=0;i<notices&&i<delivery.size();++i)PublishDelivery(*delivery[i]);
        if(!shot.life.who)return;
        const auto body=ident::Resolve(shot.life.who);
        Id hp{};
        // A confirmed guest debit carries a stamp instead of an address.
        // All other contacts must still resolve to their original address.
        const bool stamped=!actor&&component&&shot.serial&&shot.shooterHost&&!shot.life.host;
        if(!body||(!stamped&&body!=actor)||(component&&(!Read(body+0x610,hp)||hp!=component))){++expired;return;}
        auto copy=shot;
        if(family)copy.life.family=family(body);
        const auto ref=Start(copy,body,ident::Resolve(shooter),point);
        if(!ref)return;
        if(count>rows.size())partial+=count-rows.size();
        for(unsigned i=0;i<count&&i<rows.size();++i){
            auto row=*rows[i];row.ref=ref;Note(row);
        }
    }
    void Commit()const;
};
inline Pending* Current(Id actor,Id hit=0){
    auto* p=active.Get();
    return p&&actor==p->actor&&(!hit||!p->event||p->event==hit)?p:nullptr;
}
template<class S,class T>
inline Shot Contact(S room,T target,bool host,bool shooterHost,Body who,Id trace,Id serial,Id weapon,Id joint,unsigned family){
    Life life{who,0,target.spawner,target.hostId,target.guestId,room.run,room.encounter,target.occurrence,family,host};
    if(!life.hostId&&host)life.hostId=who.id;
    if(!life.guestId&&!host)life.guestId=who.id;
    return {life,0,0,trace,serial,weapon,joint,-1,shooterHost};
}
// A nested response borrows its physical attack. A different hit on this
// fiber gets its own identity. SEH hooks restore the parent in __finally.
struct Capture {
    Pending pending{};
    Pending* prior{};
    bool bound{};
    // Even an untraced attack can call a traced selector or another attack.
    void Cover(){
        if(!bound&&enabled.load(std::memory_order_relaxed)&&!active.Get()){
            prior=active.Set(&pending);bound=true;
        }
    }
    void Bind(Shot shot,Id actor,Id event=0,Id component=0,Body shooter={},unsigned (*family)(Id)=nullptr){
        pending.shot=shot;pending.actor=actor;pending.event=event;pending.component=component;
        pending.shooter=shooter;pending.family=family;
        prior=active.Set(&pending);bound=true;
    }
    void End(bool submitted=true){
        if(!bound)return;
        active.Set(prior);bound=false;
        if(submitted)pending.Commit();
    }
};

// C++ callbacks can unwind while the caller catches and continues servicing.
struct ScopedCapture:Capture {
    ~ScopedCapture(){End(false);}
};

struct Last {Id ref{},at{};State state{};};
inline std::array<Last,Keep> lastSample; // only the roster publisher writes these
template<class Actors> void Follow(Id room,const Actors& actors,Id now){
    scope.store(room,std::memory_order_relaxed);
    if(!Watching())return;
    for(const auto& a:actors){
        if(!a.actor||!a.id)continue;
        Watch best{};
        for(auto& cell:watches){
            Watch w{};
            if(cell.Load(w)&&w.ref>best.ref&&w.who.id==a.id&&w.who.generation==a.generation&&Live(w,now))best=w;
        }
        if(!best.ref||ident::BodyOf(a.actor)!=best.who)continue;
        Shot s{};
        if(!shots.cells[best.ref%Keep].Load(s,best.ref)||s.life.spawner!=a.key.spawner||
           s.life.ordinal!=a.key.occurrence||a.peerId!=(s.life.host?s.life.guestId:s.life.hostId))continue;
        Id ac{};Read(a.actor+0x1b8,ac);
        if(best.control!=ac||best.local!=a.ownedHere||best.actor!=a.actor){
            best.control=ac;best.local=a.ownedHere;best.actor=a.actor;
            watches[best.ref%Keep].Save(++watchTicket,best);
        }
        AfterController(best,now);
        auto& prev=lastSample[best.ref%Keep];
        if(prev.ref==best.ref&&now-prev.at<80)continue;
        const auto state=Sample(a.actor,best.who,now);
        const auto& p=prev.state;
        if(prev.ref!=best.ref||state.set!=p.set||state.context!=p.context||state.legless!=p.legless||state.hp!=p.hp||
           p.model!=state.model||p.graded!=state.graded||p.grades!=state.grades||p.rig!=state.rig||p.look!=state.look)
            snapshots.Add({best.ref,now,Frame(),Point::Follow,state});
        prev={best.ref,now,state};
    }
}

// A script pass can submit sixteen effects and service eight signed hits.
// Stage both channels together, including expiry notices. A busy pass can
// lose diagnostics, never block the VM or borrow another fiber's results.
namespace fire_tail {
struct Room {Id hostBoot{},guestBoot{};unsigned run{},encounter{};bool host{};};
template<class Actors> void Follow(Room,Id,const Actors&,Id);
}
struct ServiceBatch;
inline enemy_wound_fiber::Slot<ServiceBatch> service;
struct ServiceBatch {
    struct Actor {
        struct {Id spawner;unsigned occurrence;} key;
        Id actor,id,peerId;
        unsigned generation;
        bool ownedHere;
    };
    struct Storage {
        std::array<Pending,32> hits;
        std::array<Transit,128> notices;
        std::array<Actor,32> actors;
    };
    static inline Storage storage;
    static inline std::atomic_flag busy=ATOMIC_FLAG_INIT;
    ServiceBatch* prior{};
    unsigned hits{},notices{},actors{},lost{};
    bool owns{},attached{},roster{};
    Id room{};
    fire_tail::Room fireRoom{};
    ServiceBatch()=default;
    ServiceBatch(const ServiceBatch&)=delete;
    void Begin(){
        prior=service.Set(this);attached=true;
        owns=!busy.test_and_set(std::memory_order_acquire);
    }
    template<class Actors> void Roster(Id version,const Actors& jobs){
        if(!owns)return;
        roster=true;room=version;actors=0;
        for(const auto& a:jobs){
            if(actors==storage.actors.size()){++lost;continue;}
            storage.actors[actors++]={{a.key.spawner,a.key.occurrence},a.actor,a.id,a.peerId,a.generation,a.ownedHere};
        }
    }
    ~ServiceBatch(){
        if(!attached)return;
        service.Set(prior);
        if(lost)partial+=lost;
        if(!owns)return;
        if(Deciding()){
            partial+=hits+notices+actors;
            busy.clear(std::memory_order_release);return;
        }
        if(roster)scope.store(room,std::memory_order_relaxed);
        for(unsigned i=0;i<hits;++i)storage.hits[i].Publish();
        for(unsigned i=0;i<notices;++i)PublishDelivery(storage.notices[i]);
        if(roster){
            const auto list=std::span(storage.actors).first(actors);
            const auto now=GetTickCount64();
            stun_observation::AfterPass(room,list,now,&Frame,Deciding());
            Follow(room,list,now);
            RememberRoster(room,list,now);
            fire_tail::Follow(fireRoom,room,list,now);
        }
        busy.clear(std::memory_order_release);
    }
};
inline void Pending::Commit()const{
    if(!enabled.load()||(!shot.life.who&&!notices))return;
    if(auto* batch=service.Get()){
        if(batch->owns&&batch->hits<batch->storage.hits.size())batch->storage.hits[batch->hits++]=*this;
        else ++batch->lost;
    }else if(auto* outer=active.Get()){
        // A selector can be the first witness of an otherwise untraced hit.
        // Never overwrite an enclosing shot with a different nested one.
        if(!outer->shot.life.who&&!outer->notices)*outer=*this;
        else ++partial;
    }else Publish();
}
struct Display {
    Id ref{},tick{},frame{};
    bool alive{},visible{},measured{};
    float pelvis{},neck{};
    std::array<char,48> owner{};
};
inline History<Display,1024> poses;
template<class Draw,class Heights> void Displayed(Id actor,const Draw& d,const Heights& heights){
    const auto w=Find(actor);if(!w.ref)return;
    Display e{w.ref,GetTickCount64(),d.frame,d.alive,d.visible};
    if(heights){
        const auto& h=*heights;
        if(std::isfinite(h[0])&&std::isfinite(h[1])){e.measured=true;e.pelvis=h[0];e.neck=h[1];}
    }
    // Controller descriptions are project constants. Reject anything outside
    // the label alphabet, never copy actor strings or network data.
    if(d.renderOwner)for(unsigned i=0;i+1<e.owner.size()&&d.renderOwner[i];++i){
        const auto c=d.renderOwner[i];
        if((c<'a'||c>'z')&&(c<'A'||c>'Z')&&c!=' '&&c!='-')break;
        e.owner[i]=c;
    }
    poses.Add(e);
}
enum class Stage {Chosen,Encoded,Sent,SendFailed,Received,Decoded,Rejected,StockDraw,PeerDraw,BuildFailed,Missing};
struct Clip {
    Id id{};
    unsigned source{},phase{},slot{},package{UINT_MAX},loaded{};
};
struct List {
    unsigned rig{},hierarchy{},count{},skipped{};
    std::array<Clip,12> clips{};
    template<class Load=decltype(&Loaded)>
    void Add(Id id,unsigned source,unsigned phase,unsigned slot,Load load=Loaded){
        if(!id||count==clips.size()){++skipped;return;}
        auto& c=clips[count++];c={id,source,phase,slot};
        using namespace nr_clip_packages;
        auto i=std::lower_bound(Clips,Clips+EntryCount,id)-Clips;
        for(;i<EntryCount&&Clips[i]==id;++i)if(Namespaces[i]==source){
            c.package=Packages[i];c.loaded=load(Names[c.package]);break;
        }
    }
    template<class Load=decltype(&Loaded)>
    void Decode(const unsigned* words,unsigned n,bool native,Load load=Loaded){
        if(n>8192||(!words&&n)){++skipped;return;}
        for(unsigned i=0;i<n;){
            const unsigned size=words[i]>>16;
            if(!size||size>n-i){++skipped;return;}
            if((words[i]&65535)==7){
                if(size<6){++skipped;return;}
                Id id{};std::memcpy(&id,words+i+2,8);
                unsigned source=words[i+1];
                if(native){
                    const auto asset=id;id=0;
                    if(!asset||!Read(asset+0x18,id)||!Read(asset+0x50,source))id=0;
                }
                Add(id,source,words[i+5],words[i+4],load);
            }
            i+=size;
        }
    }
};
struct Row {
    Id ref{},tick{},frame{};
    Stage stage{};
    unsigned sequence{},capture{},owner{},reason{},legless{};
    Id set{},motionFrame{};
    List list{};
};
inline History<Row,4096> frames;
inline Id WireRef(Id room,Id spawner,unsigned ordinal,Id id=0,unsigned generation=0){
    if(!Watching()||scope.load()!=room)return 0;
    const auto now=GetTickCount64();Id ref{};
    shots.Each([&](Id i,const Shot& s){
        auto& l=s.life;
        if(l.room==room&&l.spawner==spawner&&l.ordinal==ordinal&&(!id||(l.who.id==id&&l.who.generation==generation))&&
           now>=s.tick&&now-s.tick<Window)ref=i;
    });
    return ref;
}
inline void Log(Id ref,Stage stage,unsigned seq,unsigned capture,const List& list={},unsigned why=0,unsigned owner=0){
    if(!ref)return;
    Shot shot{};
    if(!shots.cells[ref%Keep].Load(shot,ref)){++expired;return;}
    const auto now=GetTickCount64();
    if(now-shot.tick>=Window)return;
    const auto motion=Latest(shot.life.who,now);
    if(list.skipped)++partial;
    frames.Add({ref,now,Frame(),stage,seq,capture,owner,why,Loaded("anim-inf-legless"),motion.set,motion.frame,list});
}
// The socket worker can drain several packets, service buffered openings,
// and retry old sends in one pass. Keep the codec's own words until every
// decision in that pass is final. Never retain a pointer to a bank or queue.
struct WireRow {
    Id room,spawner,id;
    unsigned ordinal,generation;
    Stage stage;
    unsigned sequence,capture,reason,owner,rig,hierarchy,offset,count;
    void Publish(const unsigned* words)const{
        if(Deciding()){++partial;return;}
        const auto ref=WireRef(room,spawner,ordinal,id,generation);
        if(!ref)return;
        List clips{rig,hierarchy};
        if(count)clips.Decode(words+offset,count,false);
        Log(ref,stage,sequence,capture,clips,reason,owner);
    }
};
struct NetworkBatch {
    // One socket worker owns this storage. Other threads cannot join its pass.
    static inline std::array<WireRow,512> rows;
    static inline std::array<unsigned,128*1024> words;
    static inline std::array<Transit,256> notices;
    static inline thread_local NetworkBatch* current{};
    Id now;
    unsigned count{},used{},deliveries{},lost{};
    explicit NetworkBatch(Id at):now(at){if(!current)current=this;}
    NetworkBatch(const NetworkBatch&)=delete;
    void Finish(){
        if(current!=this)return;
        current=nullptr;
        if(Deciding()){partial+=count+deliveries+lost;return;}
        for(unsigned i=0;i<count;++i)rows[i].Publish(words.data());
        for(unsigned i=0;i<deliveries;++i)PublishDelivery(notices[i]);
        partial+=lost;
    }
    ~NetworkBatch(){Finish();}
};
inline bool Deciding(){return NetworkBatch::current||service.Get()||active.Get();}
inline void Wire(WireRow row,const unsigned* words=nullptr){
    if(!enabled.load(std::memory_order_relaxed))return;
    auto* pass=NetworkBatch::current;
    if(!pass){row.Publish(words);return;}
    if(pass->now>=until.load(std::memory_order_relaxed))return;
    if(pass->count==pass->rows.size()||row.count>pass->words.size()-pass->used){++pass->lost;return;}
    row.offset=pass->used;
    if(row.count)std::copy_n(words,row.count,pass->words.data()+pass->used);
    pass->used+=row.count;
    pass->rows[pass->count++]=row;
}

inline void SubmitDelivery(Transit row){
    if(auto* pass=NetworkBatch::current){
        if(pass->deliveries<pass->notices.size())pass->notices[pass->deliveries++]=row;
        else ++pass->lost;
    }else if(auto* batch=service.Get()){
        if(batch->owns&&batch->notices<batch->storage.notices.size())batch->storage.notices[batch->notices++]=row;
        else ++batch->lost;
    }else if(auto* hit=active.Get()){
        if(hit->notices<hit->delivery.size())hit->delivery[hit->notices]=row;
        ++hit->notices;
    }else PublishDelivery(row);
}

struct Job {
    Watch watch{};unsigned cursor{},sequence{},capture{},reason{};bool peer{},valid{};
    Id through{};
    struct Miss {Id id;unsigned seq,time,source,phase,slot,rig,reason;};
    std::array<Miss,12> misses{};
    unsigned count{},overflow{};
};
// Mark failed command offsets in the replay scratch only. The original
// operands belong to the builder and are read after both draw locks leave.
// Never borrow a receive-ring entry or attribute a retry to another list.
template<unsigned Words> struct MissMap {
    std::bitset<Words> missing,rejected;
    unsigned seq{},time{},rig{},omitted{};
    void Replace(){
        if(missing.any()){omitted+=unsigned(missing.count());missing.reset();rejected.reset();}
    }
    void Mark(unsigned at,bool reject,unsigned sequence,unsigned capture,unsigned skeleton){
        seq=sequence;time=capture;rig=skeleton;missing[at]=true;rejected[at]=reject;
    }
    void Save(Job& j,const unsigned* source)const{
        j.overflow+=omitted;
        if(missing.none())return;
        for(unsigned at=0;at+6<=Words;++at)if(missing[at]){
            if(j.count==j.misses.size()){++j.overflow;continue;}
            Id id{};std::memcpy(&id,source+at+2,sizeof id);
            j.misses[j.count++]={id,seq,time,source[at+1],source[at+5],source[at+4],rig,rejected[at]?2u:1u};
        }
    }
};
inline void Built(const Job& j,Id context,Id list,bool success){
    if(Deciding()){++partial;return;}
    const auto& w=j.watch;
    Id control{},instance{},resource{},actual{},base{},hierarchy{};unsigned end{};
    if(!Live(w,GetTickCount64())||ident::BodyOf(w.actor)!=w.who||!Read(w.actor+0x1b8,control)||control!=w.control)return;
    if(j.overflow)partial+=j.overflow;
    for(unsigned i=0;i<j.count;++i){
        const auto& m=j.misses[i];
        List l{};l.rig=m.rig;l.Add(m.id,m.source,m.phase,m.slot);
        Log(w.ref,Stage::Missing,m.seq,m.time,l,m.reason,2);
    }
    List clips{};
    const auto bad=[&]{Log(w.ref,Stage::BuildFailed,j.sequence,j.capture,clips,j.reason,j.peer?2:1);};
    if(!j.valid||!success||!Read(w.actor+0x1c0,instance)||!instance||!Read(instance+0x28,resource)||!resource||
       !Read(context,actual)||resource!=actual||!Read(resource+0x34,clips.rig)||!Read(list,base)||!base||
       !Read(list+12,end)||end<=j.cursor||end-j.cursor>2048){bad();return;}
    if(Read(resource+0x50,hierarchy)&&hierarchy)Read(hierarchy+4,clips.hierarchy);
    std::array<unsigned,2048> copy;
    const unsigned n=end-j.cursor;
    if(!native_join::native::ReadBytes(base+4ull*j.cursor,copy.data(),4ull*n)){bad();return;}
    clips.Decode(copy.data(),n,true);
    if(ident::BodyOf(w.actor)!=w.who||!Read(w.actor+0x1b8,control)||control!=w.control){++expired;return;}
    if(!j.peer)Log(w.ref,Stage::Chosen,0,j.capture,clips,j.reason,1);
    Log(w.ref,j.peer?Stage::PeerDraw:Stage::StockDraw,j.sequence,j.capture,clips,j.reason,j.peer?2:1);
}
#include "continuous_fire_enemy.inl"
} // namespace standalone::limb_record
