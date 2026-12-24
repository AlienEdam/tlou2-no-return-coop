// SPDX-License-Identifier: GPL-3.0-only
// Twelve Weeks 461f22bc, tools/ext/flame2013.c. All handles stay in the receiving process.
#pragma once
#include "player_shot_events.hpp"
#include "equipment_observation.hpp"
#include "tw_player_locator.hpp"
#include "guest_hit_owners.hpp"
#include "limb_record.hpp"
#include "body_read.hpp"
#include <intrin.h>

namespace standalone::player_fire_flame {
namespace shot=player_shots;
namespace cf=continuous_fire;
namespace actor=r15_audio::identity;
namespace mem=native_join::native;
namespace tw=tw_player_inputs::detail;
using Id=std::uint64_t;
using Ptr=std::uintptr_t;
using Pin=tw::Pin;
using Result=shot::Presentation;
inline constexpr Id Ammo=0x5ab43ce08c2d9ff0ULL,Hand=0x8bf9bd94ce265a0dULL,None=0x3c0d17bad169557bULL;
inline constexpr Id Muzzle=0x9242cabfbfa76c1cULL,Shell=0x32392da3feca3131ULL,SoundCue=0x3152a32e15c72f39ULL;
inline constexpr unsigned Refresh=250,Lease=800,Pulse=100,PieceLife=250;
inline constexpr Pin Locator{"get-joint-locator",0xd430f0,0x1f8,0xe1d86906b591d788ULL};
inline constexpr Pin Particle{"spawn-particles-at-bound-frame",0xd61310,0x1da,0x4b92d8ad6eb93987ULL};
inline constexpr Pin Kill{"kill-particles",0xd4f310,0x11f,0x5f998b1256a02649ULL};
inline constexpr Pin Play{"play-sound-at-joint",0x1eed490,0x15a,0x9b80c89343918900ULL};
inline constexpr Pin Stop{"stop-sound",0x1eee500,0x153,0xee089e572c56b9fdULL};
inline constexpr Ptr PhysicalAdd=0x114e7a0;
inline constexpr Pin Pins[]{
    Locator,Particle,Kill,Play,Stop,
    {"get-joint-locator registration",0x14f630,0x35,0xb352bd6bace40b48ULL},
    {"spawn-particles-at-bound-frame registration",0x158680,0x35,0x7fbb4545e6c03db2ULL},
    {"kill-particles registration",0x153590,0x35,0x18e1fe7d07b57042ULL},
    {"play-sound-at-joint registration",0x2498c0,0x35,0xc59e140e3c06f3f7ULL},
    {"stop-sound registration",0x249d70,0x35,0x9e3354009253a767ULL},
    {"sound process generation result",0x1eeec46,0x46,0xba022a03b2569ab2ULL},
    {"find process by exact sound generation",0x1341ad0,0x13d,0x1c71b104fdf8d7e1ULL},tw::ServiceLookup,
    {"pack particle slot and generation",0x1b57280,0x3a,0x86a8105e47506fcfULL},
    {"insert a physical FlameBall then draw its particle",PhysicalAdd,0x1e9,0xe27afb5339110974ULL},
    {"start physical continuous fire and check holder",0x118ffb7,0x86,0xc132bf5324ec0b1aULL},
    {"second physical stream origin",0x11903e8,0x2d,0xee5423809ec9ee9bULL},
    {"update physical continuous fire",0x1192083,0x27,0x87da2a53631d305dULL},
    {"clip count for the requested ammunition",0x1185ea0,0x14,0x2571bb008d7997f8ULL},
    {"BoundFrame has a live parent",0x133e2e0,0x18,0x3fc3c1effe818ff1ULL},
    {"BoundFrame world transform",0x133db30,0x112,0xa7fb8a0de78cd044ULL},
    tw::ContextPlayer,tw::Queries[tw::Fire].entry,tw::Queries[tw::Fire].registration
};
inline bool Verify(Ptr base){
    for(const auto& pin:Pins)if(!base||!tw::Matches(base,pin))return false;
    return true;
}

struct Stats {
    std::atomic<Id> starts{},refreshes{},stops{},expired{},muzzles{},shells{},retired{},killFailed{},
        soundStarted{},soundReady{},soundMissing{},soundCovered{},soundStopped{},physicalSkipped{},
        handAccepted{},handUnparented{},handLane{},handRefused{},handFault{};
};
inline Stats counts;
inline bool Current(const shot::Context& ctx,const shot::BodyPair& pair,Id now){
    const auto current=shot::channel.Current(now);
    return pair&&current.Fresh(now)&&ctx.Same(current)&&ctx.binding==current.binding&&shot::channel.Bodies(now)==pair;
}
struct Holder {Ptr body{},gun{};int clip{-1};};
struct Selection {
    Id item{},ammo{};
    unsigned generation{};
    const char* gate="body unavailable";
    bool operator==(const Selection&)const=default;
};
inline Holder Held(actor::Body who,bool fuel,Selection* sample=nullptr){
    const auto body=actor::Resolve(who);
    if(!body)return {};
    const mem::Handle handle{who.entry,who.generation};
    // Most frames contain a different weapon. Its live current handle is an inexpensive
    // negative filter. A possible flamethrower still needs the full typed ownership check.
    Ptr ctl{},slot{},itemObj{},link{},physicalWeapon{};unsigned gen{},actual{},linkedGen{};Id selected{};
    if(!actor::Read(body+0x2f60,ctl)||!ctl||!actor::Read(ctl+0x70,slot)||!slot||!actor::Read(ctl+0x78,gen)||!gen||
       !actor::Read(slot+8,itemObj)||!itemObj||!actor::Read(itemObj+0x94,actual)||actual!=gen||
       !actor::Read(itemObj+0x80,link)||!link||!actor::Read(link+8,physicalWeapon)||!physicalWeapon||
       !actor::Read(physicalWeapon+0x94,linkedGen)||linkedGen!=gen||
       !actor::Read(physicalWeapon+0x840,selected)){
        if(sample)sample->gate="current weapon unavailable";
        return {};
    }
    if(sample)*sample={selected,0,gen,"different item"};
    if(selected!=shot::FlamethrowerItem)return {};
    const auto item=equipment::Selected(handle,body);
    Ptr inventory{},component{};float hp{};
    if(sample)sample->gate=item.switching?"switching":"typed selection refused";
    if(!item.valid||item.switching||item.id!=shot::FlamethrowerItem||!item.object)return {};
    if(sample)sample->gate="holder refused";
    if(!actor::Read(item.object+0x4b0,inventory)||!inventory||actor::Handle(inventory+0x10)!=who)return {};
    if(sample)sample->gate="health refused";
    if(!guest_combat::ReadHealth(mem::game,{handle,who.id},body,0,component,hp)||hp<=0.f)return {};
    Holder h{body,item.object};
    if(fuel){
        Id ammo{};std::int16_t clip{};
        if(sample)sample->gate="ammo unreadable";
        if(!actor::Read(h.gun+0xb28,ammo))return {};
        if(sample){sample->ammo=ammo;sample->gate=ammo==Ammo?"clip refused":"unexpected ammo";}
        if(ammo!=Ammo||!actor::Read(h.gun+0xb20,clip)||clip<0)return {};
        h.clip=clip;
    }
    const bool same=actor::Resolve(who)==body;
    if(sample)sample->gate=same?"held":"body changed";
    return same?h:Holder{};
}
struct PhysicalLease {
    shot::Context ctx{};shot::BodyPair pair{};Holder held{};
};
inline std::mutex physicalLock;
inline PhysicalLease physical{};
inline std::atomic<Id> physicalUntil{};
inline void ArmPhysical(const shot::Context& c,const shot::BodyPair& p,Holder h,Id until){
    if(!until){physicalUntil.store(0,std::memory_order_release);return;}
    std::lock_guard guard(physicalLock);physical={c,p,h};physicalUntil.store(until,std::memory_order_release);
}
inline bool PhysicalMatch(Ptr caller,Id group,Id managerItem,Ptr holder,Ptr signedBody,Ptr manager,Ptr signedManager){
    return (caller==0x1190038||caller==0x119040d||caller==0x11920a7)&&(group==Shell||group==Muzzle)&&
        managerItem==shot::FlamethrowerItem&&holder&&holder==signedBody&&manager&&manager==signedManager;
}
using PhysicalFn=void(__fastcall*)(Ptr,const void*,const void*,Id,Ptr,bool);
inline PhysicalFn stockPhysical{};
inline void __fastcall PhysicalHook(Ptr balls,const void* point,const void* travel,Id group,Ptr holder,bool first){
    const auto saved=GetLastError();const auto site=reinterpret_cast<Ptr>(_ReturnAddress())-mem::game;
    const auto now=GetTickCount64();
    if(physicalUntil.load(std::memory_order_acquire)>now&&balls&&holder&&(group==Shell||group==Muzzle)){
        PhysicalLease lease;{std::lock_guard guard(physicalLock);lease=physical;}
        Ptr manager{};Id item{};
        if(PhysicalMatch(site,group,actor::Read(balls+0x118,item)?item:0,holder,lease.held.body,balls,
                         lease.held.gun&&actor::Read(lease.held.gun+0xd28,manager)?manager:0)&&
           Current(lease.ctx,lease.pair,now)&&Held(lease.pair.remote,false).gun==lease.held.gun&&
           physicalUntil.load(std::memory_order_acquire)>now){
            ++counts.physicalSkipped;
            cf::physical.Add(now,"replica suppressed","site group first actor generation item",site,group,first,
                lease.pair.remote.id,lease.pair.remote.generation,item);
            SetLastError(saved);return;
        }
    }
    SetLastError(saved);stockPhysical(balls,point,travel,group,holder,first);
    // Physical emissions can precede selection or occur without a signed
    // stream. Inspect only after stock returns. No native arguments escape.
    if(cf::On()&&(group==Shell||group==Muzzle)){
        const auto error=GetLastError();
        // Returning from stock need not finish an enclosing gameplay pass.
        const bool nested=limb_record::Deciding();
        const auto who=nested?actor::Body{}:actor::BodyOf(holder);Id item{};
        const bool known=!nested&&balls&&actor::Read(balls+0x118,item);
        cf::physical.Add(now,"stock returned","site group first actor generation item itemKnown nested",
            site,group,first,who.id,who.generation,item,known,nested);
        cf::Watch(now);SetLastError(error);
    }
}
template<std::size_t N> inline bool Invoke(const Pin& script,void* vm,const std::array<Id,N>& args,Id& value){
    if(!vm||!mem::game||!r15_context::OwnsIdleFrame())return false;
    alignas(16) Id out[2]{};
    __try{
        if(reinterpret_cast<tw::Native>(mem::game+script.rva)(out,N,args.data(),vm)!=out)return false;
        value=out[0];return value!=UINT64_MAX;
    }__except(NR_FREEZE_FILTER(111, r15_context::NativeException(GetExceptionCode()))){return false;}
}
// Stock binds the locator to the collision body that owns exactly this joint.
// A prop joint normally has none, so its world pose correctly has no parent. A
// joint stock cannot find also gives an unparented frame, but at the world origin.
// Accept either kind only beside the partner. The w lane carries no position.
enum class HandFault:unsigned {None,Address,Read,NonFinite,Range,Rotation,Far};
inline constexpr float HandReach=3.f;
struct HandCheck {
    HandFault fault{HandFault::Address};
    bool checked{},parented{};
    float lane{},distance{};
    bool Valid()const{return fault==HandFault::None;}
};
inline HandFault JudgeHand(native_join::Body hand,native_join::Body body,float& distance){
    body_read::FixLane(hand);body_read::FixLane(body);
    for(const auto& pose:{hand,body}){
        const auto fault=body_read::Classify(pose);
        if(fault==body_read::NonFinite)return HandFault::NonFinite;
        if(fault==body_read::Range)return HandFault::Range;
        if(fault!=body_read::FaultCount)return HandFault::Rotation;
    }
    if(!shot::UnitRotation({hand.v[4],hand.v[5],hand.v[6],hand.v[7]}))return HandFault::Rotation;
    distance=std::hypot(hand.v[0]-body.v[0],hand.v[1]-body.v[1],hand.v[2]-body.v[2]);
    return distance<=HandReach?HandFault::None:HandFault::Far;
}
inline HandCheck HandPose(Ptr frame,Ptr body){
    HandCheck check;
    if(frame<0x10000||(frame&15)||body<0x10000)return check;
    check.checked=true;check.fault=HandFault::Read;
    alignas(16) native_join::Body world{},root{};
    using Parent=bool(__fastcall*)(Ptr);
    using World=native_join::Body*(__fastcall*)(Ptr,native_join::Body*);
    __try{
        const auto read=reinterpret_cast<World>(mem::game+0x133db30);
        check.parented=reinterpret_cast<Parent>(mem::game+0x133e2e0)(frame);
        if(read(frame,&world)!=&world||read(body+0x100,&root)!=&root)return check;
    }__except(NR_FREEZE_FILTER(112, r15_context::NativeException(GetExceptionCode()))){return check;}
    check.lane=world.v[3];
    check.fault=JudgeHand(world,root,check.distance);
    return check;
}
inline void CountHand(const HandCheck& check){
    if(!check.Valid()){++counts.handRefused;counts.handFault=static_cast<Id>(check.fault);return;}
    ++counts.handAccepted;
    if(!check.parented)++counts.handUnparented;
    if(!(std::abs(check.lane)<=1.01f))++counts.handLane;
}
struct Source {
    Id id{},sent{},drop{};Ptr gun{};int clip{-1};bool on{};
    bool Firing(Ptr nextGun,int tank,bool trigger,Id now){
        if(!nextGun||gun!=nextGun){clip=-1;drop=0;}
        if(tank<=0||(clip>=0&&tank>clip))drop=0;
        else if(nextGun&&clip>=0&&tank<clip)drop=now;
        gun=nextGun;clip=tank;
        return nextGun&&tank>0&&(trigger||(drop&&LocalObservationAge(now,drop)<=Refresh));
    }
    template<class Publish> void Tick(bool fire,Id now,Id& next,Publish publish){
        if(fire==on&&(!fire||LocalObservationAge(now,sent)<Refresh))return;
        const bool start=fire&&!on;
        if(start&&next==UINT64_MAX)return;
        const Id stream=start?next+1:id;
        shot::Event e{};e.kind=shot::Kind::Flame;e.cue=shot::FlamethrowerItem;e.objectId=stream;e.style=fire?1:0;
        if(!stream||!publish(e))return;
        if(start){id=++next;++counts.starts;}else if(fire)++counts.refreshes;else ++counts.stops;
        sent=now;on=fire;
    }
};
struct Receiver {
    Id object{},serial{},until{};
    bool closed{};
    bool Accept(Id stream,Id packet,bool on,unsigned age,Id now){
        if(!stream||!packet||age>=Lease||stream<object||packet<serial||(stream==object&&closed&&on))return false;
        if(packet==serial)return stream==object&&on!=closed;
        object=stream;serial=packet;closed=!on;until=on?now+Lease-age:0;return true;
    }
    bool Active(Id now)const{return until&&now<until&&!closed;}
};
struct SoundPlan {
    enum class Phase {Open,Adopted,Unknown};
    Phase phase{Phase::Open};Id stream{},retryAt{},lastSerial{};unsigned failures{};
    void Select(Id incoming){if(stream!=incoming){*this={};stream=incoming;}}
    bool Due(Id serial,Id now)const{
        return phase==Phase::Open&&now>=retryAt&&(failures<3||serial!=lastSerial);
    }
    void Missing(Id serial,Id now){
        phase=Phase::Open;lastSerial=serial;failures=(std::min)(failures+1,3u);
        constexpr unsigned delays[]{0,100,250,800};retryAt=now+delays[failures];
    }
    void Adopt(){phase=Phase::Adopted;failures=0;}
    void ConfirmedStop(){*this={};}
};
struct Piece {Id handle{},at{};};
template<std::size_t N=8> struct Pieces {
    std::array<Piece,N> rows{};bool suspended{};
    std::size_t Free()const{return std::count_if(rows.begin(),rows.end(),[](const auto& x){return !x.handle;});}
    bool Add(Id h,Id now){
        if(!h||h==UINT64_MAX||!(h>>32))return false;
        if(std::any_of(rows.begin(),rows.end(),[h](const auto& p){return p.handle==h;}))return true;
        for(auto& p:rows)if(!p.handle){p={h,now};return true;}
        return false;
    }
    template<class End> void Retire(Id now,bool all,End end){
        for(auto& p:rows)if(p.handle&&(all||LocalObservationAge(now,p.at)>=PieceLife)){
            if(end(p.handle)){p={};++counts.retired;}
            else {if(!suspended)++counts.killFailed;suspended=true;}
        }
    }
};
inline struct FrameState {
    shot::Context ctx{};shot::BodyPair pair{};Source source{};Receiver rx{};Pieces<> pieces{};
    Id next{},lastPulse{},lastKillTry{},drawn{};SoundPlan plan{};
    bool allowed{};
} frame;
enum class AudioRoute {Generic,Local,Peer,Covered};
struct Token {
    Ptr entry{};unsigned generation{};
    bool operator==(const Token&)const=default;
    std::int64_t State()const{
        Ptr p{},back{};unsigned gen{};std::int64_t state{};
        if(!entry||!generation)return -1;
        if(!actor::Read(entry+8,p))return -2;
        if(!p)return -1;
        if(!actor::Read(p+0x80,back)||!actor::Read(p+0x94,gen))return -2;
        if(back!=entry||gen!=generation)return -1;
        if(!actor::Read(p+0x668,state))return -2;
        return state<0?-1:state;
    }
    static Token From(Ptr process){
        Token t;if(!process||!actor::Read(process+0x80,t.entry)||!actor::Read(process+0x94,t.generation)||t.State()<0)return {};
        return t;
    }
    static Token ByScriptResult(Id generation,bool& absent){
        absent=false;
        if(!generation||generation>UINT32_MAX)return {};
        using Service=Ptr(__fastcall*)(unsigned,unsigned);
        using Find=Ptr(__fastcall*)(Ptr,unsigned,bool);
        __try{
            const auto service=reinterpret_cast<Service>(mem::game+tw::ServiceLookup.rva)(19,0);
            Ptr manager{};
            if(!service||!actor::Read(service+0x220,manager)||!manager)return {};
            const auto process=reinterpret_cast<Find>(mem::game+0x1341ad0)(manager,static_cast<unsigned>(generation),false);
            if(!process){absent=true;return {};}
            Token token;
            if(!actor::Read(process+0x80,token.entry)||!actor::Read(process+0x94,token.generation)||token.generation!=generation)return {};
            const auto state=token.State();
            if(state==-1)absent=true;
            return state>=0?token:Token{};
        }__except(NR_FREEZE_FILTER(113, r15_context::NativeException(GetExceptionCode()))){return {};}
    }
};
inline void NoteStreamSound(gunfire_audio::Result result){
    gunfire_audio::journal.Note({shot::FlamethrowerItem,SoundCue,SoundCue,gunfire_audio::Route::Continuous},result);
}
inline struct AudioState {
    std::mutex mutex;shot::Context ctx{};shot::BodyPair pair{};Token sound{};
    Id claimed{},at{};bool ready{},opening{};
    bool Same(const shot::Context& c,const shot::BodyPair& p)const{return ctx.Same(c)&&ctx.binding==c.binding&&pair==p;}
} audio;
inline AudioRoute RouteSound(const shot::Context& ctx,const shot::BodyPair& pair,Ptr source,Id cue,Id now){
    if(cue!=SoundCue||!pair)return AudioRoute::Generic;
    const auto mine=actor::Resolve(pair.local),peer=actor::Resolve(pair.remote);
    if(!source||!mine||!peer||mine==peer||(source!=mine&&source!=peer)||!Held(source==peer?pair.remote:pair.local,false).gun)
        return AudioRoute::Generic;
    if(source==mine)return AudioRoute::Local;
    std::lock_guard guard(audio.mutex);
    if(audio.Same(ctx,pair)&&(audio.sound.State()!=-1||(audio.opening&&LocalObservationAge(now,audio.at)<120))){
        ++counts.soundCovered;return AudioRoute::Covered;
    }
    // A retained token from a previous binding has to receive its stop before replacing it.
    if(!audio.Same(ctx,pair)&&audio.sound.State()!=-1)return AudioRoute::Generic;
    audio.ctx=ctx;audio.pair=pair;audio.sound={};audio.claimed=0;audio.at=now;audio.ready=false;audio.opening=true;
    return AudioRoute::Peer;
}
inline void SoundSpawned(const shot::Context& ctx,const shot::BodyPair& pair,Ptr process,Id now){
    const auto token=Token::From(process);
    std::lock_guard guard(audio.mutex);
    if(!audio.Same(ctx,pair)||!audio.opening)return;
    audio.opening=false;audio.sound=token;audio.at=now;
    if(token.entry){
        ++counts.soundStarted;
        NoteStreamSound(gunfire_audio::Result::Selected);
    }
}
inline bool ReleaseAudio(void* vm,Id stream,bool force,Id now){
    Token old;
    {
        std::lock_guard guard(audio.mutex);
        if(!audio.sound.entry)return !audio.opening||LocalObservationAge(now,audio.at)>=120;
        if(!force&&((stream&&audio.claimed==stream)||(!audio.claimed&&LocalObservationAge(now,audio.at)<Lease)))return false;
        old=audio.sound;
    }
    Id result{};
    const auto state=old.State();
    if(state==-2||(state>=0&&(!Invoke(Stop,vm,std::array<Id,1>{old.generation},result)||result)))return false;
    std::lock_guard guard(audio.mutex);
    if(audio.sound==old){audio.sound={};audio.claimed=0;audio.ready=false;++counts.soundStopped;return true;}
    return !audio.sound.entry;
}
inline bool AdoptAudio(const shot::Context& c,const shot::BodyPair& p,Id stream,Id now){
    std::lock_guard guard(audio.mutex);
    const auto state=audio.sound.State();
    if(!audio.Same(c,p)||((!audio.opening||LocalObservationAge(now,audio.at)>=120)&&state==-1)||
       (audio.claimed&&audio.claimed!=stream))return false;
    audio.claimed=stream;
    if(!audio.ready&&state==99){
        audio.ready=true;++counts.soundReady;
        NoteStreamSound(gunfire_audio::Result::Ready);
    }
    return true;
}
inline void FromScriptSound(const shot::Context& c,const shot::BodyPair& p,Id stream,Id generation,Id now,bool& absent){
    const auto token=Token::ByScriptResult(generation,absent);if(!token.entry)return;
    std::lock_guard guard(audio.mutex);
    if(audio.sound.State()!=-1)return;
    audio.ctx=c;audio.pair=p;audio.sound=token;audio.claimed=stream;audio.at=now;audio.ready=false;audio.opening=false;
    ++counts.soundStarted;
    NoteStreamSound(gunfire_audio::Result::Selected);
}
inline bool StopPiece(void* vm,Id handle){
    Id result{};return Invoke(Kill,vm,std::array<Id,1>{handle},result)&&!result;
}
inline void ClearFx(void* vm,Id now,bool force){
    if(frame.pieces.suspended&&frame.lastKillTry&&LocalObservationAge(now,frame.lastKillTry)<100)return;
    frame.pieces.Retire(now,force,[vm,now,force](Id h){
        const bool stopped=StopPiece(vm,h);
        cf::effects.Add(now,"retire","particle forced stopped",h,force,stopped);
        return stopped;
    });
    if(frame.pieces.suspended)frame.lastKillTry=now;
    if(frame.pieces.Free()==frame.pieces.rows.size()){frame.pieces.suspended=false;frame.lastKillTry=0;}
}
// One pulse uses the selection that actually passed Held, independent of the
// gear poll. Keep only IDs and outcomes, never the locator or weapon address.
struct VisualAttempt {
    Id stream,serial,actorId,remoteGeneration,item,weaponGeneration;
    bool lookupAttempted{},lookupReturned{},locatorPresent{},poseChecked{},poseValid{};
    void Record(Id now,const char* event,Id group=0,bool returned=false,Id handle=0,bool retained=false)const{
        cf::effects.Add(now,event,"stream serial group returned handle retained actor remoteGeneration item weaponGeneration "
            "joint lookupAttempted lookupReturned locatorPresent poseChecked poseValid",
            stream,serial,group,returned,handle,retained,actorId,remoteGeneration,item,weaponGeneration,
            Hand,lookupAttempted,lookupReturned,locatorPresent,poseChecked,poseValid);
    }
    const char* Failure()const{
        if(!lookupReturned)return "locator failed";
        if(!locatorPresent)return "null locator";
        return poseChecked?"bad hand pose":"invalid locator";
    }
};
inline void Render(void* vm,Id now,const Holder& peer,const Selection& selected){
    const auto stream=frame.rx.object;
    if(!peer.gun||!frame.rx.Active(now)||!vm)return;
    ArmPhysical(frame.ctx,frame.pair,peer,frame.rx.until);
    frame.plan.Select(stream);
    if(AdoptAudio(frame.ctx,frame.pair,stream,now))frame.plan.Adopt();
    else{
        if(frame.plan.phase==SoundPlan::Phase::Adopted)frame.plan.Missing(frame.rx.serial,now);
        if(frame.plan.Due(frame.rx.serial,now)){
            // A call which faults after entering stock is ambiguous and must never be repeated.
            frame.plan.phase=SoundPlan::Phase::Unknown;
            Id generation{};
            const bool returned=Invoke(Play,vm,std::array<Id,5>{SoundCue,frame.pair.remote.id,Hand,0,0},generation);
            cf::effects.Add(now,"play loop","stream serial returned generation",stream,frame.rx.serial,returned,generation);
            bool absent=returned&&!generation;
            if(returned&&generation&&!AdoptAudio(frame.ctx,frame.pair,stream,now))
                FromScriptSound(frame.ctx,frame.pair,stream,generation,now,absent);
            if(AdoptAudio(frame.ctx,frame.pair,stream,now))frame.plan.Adopt();
            else if(absent){
                frame.plan.Missing(frame.rx.serial,now);++counts.soundMissing;
                NoteStreamSound(gunfire_audio::Result::Failed);
            }
        }
    }
    if(frame.lastPulse&&LocalObservationAge(now,frame.lastPulse)<Pulse)return;
    frame.lastPulse=now;
    VisualAttempt attempt{stream,frame.rx.serial,frame.pair.remote.id,frame.pair.remote.generation,
        selected.item,selected.generation};
    cf::effects.Add(now,"pulse","stream serial until soundPhase failures suspended",stream,frame.rx.serial,
        frame.rx.until,frame.plan.phase,frame.plan.failures,frame.pieces.suspended);
    if(frame.pieces.suspended||frame.pieces.Free()<2){
        attempt.Record(now,"piece capacity");return;
    }
    Id loc{};
    const bool located=Invoke(Locator,vm,std::array<Id,2>{frame.pair.remote.id,Hand},loc);
    const auto hand=located?HandPose(loc,peer.body):HandCheck{};
    CountHand(hand);
    attempt.lookupAttempted=true;attempt.lookupReturned=located;attempt.locatorPresent=located&&loc!=0;
    attempt.poseChecked=hand.checked;attempt.poseValid=hand.Valid();
    if(hand.checked)cf::effects.Add(now,"hand","stream serial fault parented distanceBits laneBits",stream,frame.rx.serial,
        static_cast<Id>(hand.fault),hand.parented,std::bit_cast<std::uint32_t>(hand.distance),std::bit_cast<std::uint32_t>(hand.lane));
    if(!hand.Valid()){attempt.Record(now,attempt.Failure());return;}
    for(const Id group:{Muzzle,Shell}){
        Id handle{};
        if(!Current(frame.ctx,frame.pair,GetTickCount64())||actor::Resolve(frame.pair.remote)!=peer.body){
            attempt.Record(now,"binding lost",group);break;
        }
        const bool returned=Invoke(Particle,vm,std::array<Id,3>{group,loc,None},handle);
        const bool kept=returned&&frame.pieces.Add(handle,now);
        attempt.Record(now,"particle",group,returned,handle,kept);
        if(kept){
            if(group==Muzzle)++counts.muzzles;else ++counts.shells;
            frame.drawn=stream;
        }
    }
}
inline Holder Peer(const shot::BodyPair& pair,Id now,Selection& sample){
    const auto peer=Held(pair.remote,false,&sample);
    if(!peer.gun)cf::effects.Add(now,sample.gate,"stream serial remoteGeneration item weaponGeneration",
        frame.rx.object,frame.rx.serial,pair.remote.generation,sample.item,sample.generation);
    return peer;
}
struct Decision {
    Selection selected{};
    int fuel{-1};
    bool queried{},trigger{},firing{},accepted{};
    Id stream{};
    bool operator==(const Decision&)const=default;
};
inline void Observe(Id now,Id serial,const shot::BodyPair& pair,const Decision& d,Id drop){
    if(!cf::On())return;
    static thread_local Decision previous{};
    static thread_local Id last{};
    if(previous==d&&now-last<(d.selected.item==shot::FlamethrowerItem?1000u:10000u))return;
    const bool ending=previous.firing&&!d.firing;
    previous=d;last=now;
    cf::owner.Add(now,d.selected.gate,"frame actor generation item weaponGeneration ammo fuelPlusOne queried trigger firing lastDebit publishedOn stream",
        serial,pair.local.id,pair.local.generation,d.selected.item,d.selected.generation,d.selected.ammo,d.fuel+1,
        d.queried,d.trigger,d.firing,drop,d.accepted,d.stream);
    if(d.firing||ending)cf::Watch(now);
}
inline void Pump(Id now,void* vm,bool allowed,Id serial=0){
    const auto ctx=shot::channel.Current(now);const auto pair=shot::channel.Bodies(now);
    const bool live=allowed&&vm&&ctx.Fresh(now)&&pair&&r15_context::OwnsIdleFrame();
    const bool changed=!frame.ctx.Same(ctx)||frame.ctx.binding!=ctx.binding||frame.pair!=pair;
    if(cf::On()&&(changed||live!=frame.allowed)){
        cf::scopes.Add(now,"binding","frame hostBoot guestBoot host start node sub localLook remoteLook binding local remote allowed vm live changed",
            serial,ctx.link.hostBoot,ctx.link.joinBoot,ctx.link.host,ctx.place.start,ctx.place.node,ctx.place.sub,ctx.localLook,
            ctx.remoteLook,ctx.binding,pair.local.id,pair.remote.id,allowed,vm!=nullptr,live,changed);
    }
    frame.allowed=live;
    if(!live||changed){
        if(frame.source.on&&Current(frame.ctx,frame.pair,now))
            frame.source.Tick(false,now,frame.next,[&](const shot::Event& e){return shot::channel.Publish(frame.ctx,e,now);});
        ArmPhysical({}, {}, {},0);
        ClearFx(vm,now,true);if(ReleaseAudio(vm,0,true,now))frame.plan.ConfirmedStop();
        frame.ctx=ctx;frame.pair=pair;frame.source={};
        if(changed)frame.rx={};else if(frame.rx.object){frame.rx.closed=true;frame.rx.until=0;}
        frame.lastPulse=frame.drawn=0;
        if(!live)return;
    }
    Decision decision{};
    const auto local=Held(pair.local,true,&decision.selected);
    decision.fuel=local.clip;
    auto publish=[&](const shot::Event& e){return shot::channel.Publish(ctx,e,now);};
    if(frame.source.on&&frame.source.gun!=local.gun)frame.source.Tick(false,now,frame.next,publish);
    if(!frame.source.on||frame.source.gun==local.gun){
        const mem::Handle seat{pair.local.entry,pair.local.generation};
        Id value{};
        const bool trigger=local.gun&&tw::image==mem::game&&mem::Seat(0)==seat&&tw::IsLocalContext(local.body)&&
            (decision.queried=tw::Invoke(tw::Fire,vm,nullptr,value))&&(value&255)&&actor::Resolve(pair.local)==local.body&&mem::Seat(0)==seat;
        const bool firing=frame.source.Firing(local.gun,local.clip,trigger,now);
        frame.source.Tick(firing,now,frame.next,publish);
        decision.trigger=trigger;decision.firing=firing;
    }
    decision.accepted=frame.source.on;decision.stream=frame.source.id;
    Observe(now,serial,pair,decision,frame.source.drop);
    const bool active=frame.rx.Active(now);
    Selection selected;
    const auto peer=active?Peer(pair,now,selected):Holder{};
    if(!active&&frame.rx.until){
        cf::effects.Add(now,"lease expired","stream serial until",frame.rx.object,frame.rx.serial,frame.rx.until);
        frame.rx.until=0;++counts.expired;
    }
    if(!active)ArmPhysical({}, {}, {},0);
    if(active&&!peer.gun){
        ArmPhysical({}, {}, {},0);ClearFx(vm,now,true);frame.drawn=frame.lastPulse=0;
        if(ReleaseAudio(vm,0,true,now)&&frame.plan.phase!=SoundPlan::Phase::Unknown)frame.plan.ConfirmedStop();
        return;
    }
    ClearFx(vm,now,!active);
    ReleaseAudio(vm,active?frame.rx.object:0,false,now);
    if(active)Render(vm,now,peer,selected);
}
inline Result Present(const shot::Event& e,const shot::BodyPair& pair,shot::SoundAttempt& pending,void* vm,Id now){
    if(e.kind!=shot::Kind::Flame||!shot::ReadyForWire(e)||!pair)return Result::Dropped;
    if(!vm||!frame.allowed||frame.pair!=pair||!Current(frame.ctx,pair,now)){
        cf::effects.Add(now,"present gate","stream serial vm allowed samePair",e.objectId,pending.serial,vm!=nullptr,frame.allowed,frame.pair==pair);
        return Result::Pending;
    }
    const unsigned age=pending.ageMs+(std::min)(pending.oneWayMs,Lease);
    const auto old=frame.rx.object;
    const bool accepted=frame.rx.Accept(e.objectId,pending.serial,e.style!=0,age,now);
    cf::effects.Add(now,accepted?"lease accepted":"lease refused","stream serial on age current lastSerial closed until",
        e.objectId,pending.serial,e.style,age,frame.rx.object,frame.rx.serial,frame.rx.closed,frame.rx.until);
    if(!accepted)return Result::Dropped;
    cf::Watch(now);
    if(e.objectId!=old&&old){ArmPhysical({}, {}, {},0);ClearFx(vm,now,true);ReleaseAudio(vm,0,true,now);frame.lastPulse=0;}
    if(!e.style){
        ArmPhysical({}, {}, {},0);ClearFx(vm,now,true);const bool stopped=ReleaseAudio(vm,0,true,now);
        if(stopped)frame.plan.ConfirmedStop();
        return stopped&&frame.pieces.Free()==frame.pieces.rows.size()?Result::Played:Result::Pending;
    }
    Selection selected;
    const auto peer=Peer(pair,now,selected);
    if(!peer.gun)return Result::Pending;
    Render(vm,now,peer,selected);
    return frame.drawn==e.objectId?Result::Played:Result::Pending;
}
inline std::string Status(){
    std::ostringstream out;
    out<<"{\"starts\":"<<counts.starts<<",\"refreshes\":"<<counts.refreshes<<",\"stops\":"<<counts.stops
       <<",\"expired\":"<<counts.expired<<",\"muzzle\":"<<counts.muzzles<<",\"shell\":"<<counts.shells
       <<",\"retired\":"<<counts.retired<<",\"killFailed\":"<<counts.killFailed<<",\"soundStarted\":"<<counts.soundStarted
       <<",\"soundReady\":"<<counts.soundReady<<",\"soundMissing\":"<<counts.soundMissing<<",\"soundCovered\":"
       <<counts.soundCovered<<",\"soundStopped\":"<<counts.soundStopped<<",\"physicalSkipped\":"<<counts.physicalSkipped
       <<",\"handAccepted\":"<<counts.handAccepted<<",\"handUnparented\":"<<counts.handUnparented<<",\"handLane\":"<<counts.handLane
       <<",\"handRefused\":"<<counts.handRefused<<",\"handFault\":"<<counts.handFault<<"}";return out.str();
}
}
