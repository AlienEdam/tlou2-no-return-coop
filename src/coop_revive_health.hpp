#pragma once
#include "encounter_scoreboard.hpp"
#include "paired_kill_trace.hpp"
#include "coop_revive.hpp"
#include "coop_death_scene.hpp"
#include "patient_life.hpp"
#include "death_choice.hpp"
#include "coop_revive_environment.hpp"
#include "enemies.hpp"
#include "animation_native.hpp"
#include "actors.hpp"
#include "script_context.hpp"
#include "retail_pins.hpp"
#include "paired_down.hpp"
#include "partner_health.hpp"

namespace standalone::coop_revive_health {
namespace mem=native_join::native;
using U=std::uint64_t;
using Ptr=std::uintptr_t;
using SetFn=void(__fastcall*)(void*,int);
using PredictFn=std::uint8_t(__fastcall*)(void*,float,std::uint8_t,std::uint8_t,std::uint8_t);
using DeliverFn=void(__fastcall*)(Ptr,const void*,std::uint8_t);
using DeadFn=bool(__fastcall*)(Ptr);
using Pin=encounter_start_pin::Target;
inline constexpr Pin DieDelivery{"retail actor event before the script and player death controller",0x1afe4f0,222,0x55f90d1dc4acfa7aULL};
inline constexpr Pin KillPlayer{"kill-player VM native",0xc94680,297,0xc3f3a6c528d26b37ULL};
inline constexpr Pin PhysicalGetter{"physical player for kill-player",0xdabea0,135,0x5987fea7657ee89fULL};
inline constexpr Pin CurrentHp{"retail effective current health",0x1fec030,149,0x8f053e39976b60a1ULL};
inline constexpr Pin MaximumHp{"retail maximum health",0x1fec2c0,10,0xf97e1b226db3544cULL};
inline constexpr Pin WorldService{"retail service lookup",0x1270a80,14,0xa5a5ddf8cfb071fcULL};
inline constexpr Pin TimerReady{"retail health grace expiry query",0x156f370,42,0x3cf7c8902be0e7ebULL};
inline constexpr Pin KillThunk{"zero HP tail-call to the hooked setter",0x1fecb50,15,0xcd80d5aefe7b1bb3ULL};
inline constexpr Pin SceneTask{"current native No Return task",0x1b73b10,32,0x35594c143e8c4767ULL};
inline constexpr Pin CharacterDead{"player's native death predicate",0xb0dde0,0x6f,0x5844f7cca36c3d4bULL};
inline constexpr Pin DownState{"owner's secondary down-state health accessor",0x90a110,8,0xd68b8de0b387fd44ULL};
inline constexpr Pin ComponentDead{"component signed HP death test",0x1feca60,0x17,0xcc16436e6599df0dULL};
inline constexpr std::array EnvironmentPins{
    Pin{"Shambler cloud damage builds kind 3",0x35ffda,0xe0,0xd5aca4032dfebf83ULL},
    Pin{"fire damage builds kind 4",0x36030b,0xd3,0x2b850fe1a20f2fc2ULL},
    Pin{"one borrowed AttackInfo sent to the affected actor",0x3951f0,0x165,0x43c2d07479bb6a48ULL},
    Pin{"retail Event symbol, typed arguments and count",0xb744f0,0x83,0x22c207d20a3c2d46ULL}
};
inline constexpr U DieSymbol=nr_runner::Sid("die");
inline constexpr Ptr PlayerTable=0x2cfc988;
inline bool Verify(Ptr base){
    if(!base)return false;
    namespace floorPins=::standalone::retail::partner_floor;
    if(paired_down::enabled&&!pin_match::Matches(base,retail::paired_kill::FinisherDebit))return false;
    for(const auto& pin:floorPins::Pins)if(!pin_match::Matches(base,pin))return false;
    if(!pin_match::Matches(base,::standalone::retail::failed_results::Named))return false;
    for(const auto& pin:EnvironmentPins)if(!enemies::Matches(base,pin))return false;
    for(const auto& pin:{DieDelivery,KillPlayer,PhysicalGetter,CurrentHp,MaximumHp,WorldService,TimerReady,KillThunk,SceneTask,CharacterDead,DownState,ComponentDead})
        if(!enemies::Matches(base,pin))return false;
    return tw_player_locator::MatchImagePointers(base,[&](Ptr image){
        const auto slot=[&](Ptr table,Ptr offset,Ptr expected){
            Ptr value{};return mem::Read(base+table+offset,value)&&value==image+expected;
        };
        constexpr auto hp=guest_combat::HealthVtable;
        return slot(hp,0x130,floorPins::SetMode.rva)&&
            slot(hp,0x18,0x1feb9a0)&&slot(hp,0x20,0x1feb7d0)&&slot(hp,0x30,KillThunk.rva)&&
            slot(hp,0x58,0x1fecf70)&&slot(hp,0xb8,CurrentHp.rva)&&slot(hp,0xc8,MaximumHp.rva)&&
            slot(hp,0x28,ComponentDead.rva)&&slot(PlayerTable,0xf0,DieDelivery.rva)&&slot(PlayerTable,0x70,0xb750d0)&&
            slot(PlayerTable,0xce0,CharacterDead.rva)&&slot(PlayerTable,0x1178,DownState.rva);
    });
}
struct Seat {
    guest_combat::Actor actor{};
    Ptr body{},component{};
};
struct Pair {
    Seat physical{},partner{};
    nr_enemy::Link link{};
    U version{},binding{};
    Card place{};
    bool detached{};
};
inline std::mutex pairMutex;
inline Pair bound;
inline std::atomic<Ptr> ownerComponent{},ownerBody{},partnerBody{};
inline auto& partnerComponent=partner_health::cachedPrimary;
inline std::atomic<U> releaseClaim{},releaseAt{},acknowledgedKill{},confirmedKill{},secondaryReleases{},restores{},terminalCalls{},lethalDebits{},lethalSets{},actorDies{},replicaHolds{},downedHitsIgnored{},lateFloors{};
inline std::atomic<bool> installed{},watchPatientComponent{};
inline SetFn stockSet{};
inline DeliverFn stockDelivery{};
inline DeadFn stockDead{};
inline std::atomic<DWORD> vmThread{};
inline Pair Snapshot(){std::lock_guard guard(pairMutex);return bound;}
// The network can retire its link before the next VM frame republishes the seats.
// The detached branch of Current still checks the physical actor, generation,
// encounter card and scene. Never carry the old partner into that branch.
inline Pair Snapshot(const coop_revive::View& view){
    auto pair=Snapshot();
    if(!view.binding||!pair.binding||(!view.localDown&&!view.terminal))return pair;
    // One or more transport rebinds can also precede the VM. The owner record
    // spans them only for this injury, this physical character and this card.
    const bool retained=view.firstPatientBinding&&pair.binding>=view.firstPatientBinding&&pair.binding<view.binding&&
        pair.link.run==view.run&&pair.link.encounter==view.encounter;
    if(retained||(view.detached&&view.binding==pair.binding)){
        pair.binding=view.binding;pair.detached=true;pair.partner={};
    }
    return pair;
}
inline void Publish(const Pair& next){
    std::lock_guard guard(pairMutex);bound=next;
    ownerComponent.store(next.physical.component);partnerComponent.store(next.partner.component);
    ownerBody.store(next.physical.body);partnerBody.store(next.partner.body);
}
inline void Reset(){watchPatientComponent=false;Publish({});}
inline Ptr Physical(){
    using Fn=Ptr(__fastcall*)();
    __try{return reinterpret_cast<Fn>(mem::game+PhysicalGetter.rva)();}
    __except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
inline Seat ReadSeat(unsigned index){
    const auto handle=mem::Seat(index);const auto body=mem::Resolve(handle);
    const auto actor=guest_combat::Identify(body);Ptr table{},component{},healthTable{};
    if(!actor.id||actor.handle!=handle||!mem::Read(body,table)||table!=mem::game+PlayerTable||
       !mem::Read(body+0x610,component)||!component||!mem::Read(component,healthTable)||
       healthTable!=mem::game+guest_combat::HealthVtable||!actor.Matches(body))return {};
    return {actor,body,component};
}
inline bool SeatCurrent(const Seat& seat,bool owner){
    if(!seat.body||!seat.component||mem::Seat(owner?0:1)!=seat.actor.handle||!seat.actor.Matches(seat.body))return false;
    Ptr component{},table{};
    return mem::Read(seat.body+0x610,component)&&component==seat.component&&mem::Read(component,table)&&
        table==mem::game+guest_combat::HealthVtable&&(!owner||Physical()==seat.body);
}
inline Card CurrentCard(){
    using Select=Ptr(__fastcall*)(void*,bool,bool);
    Card c{};unsigned phase{};
    __try {
        c.task=reinterpret_cast<Select>(mem::game+SceneTask.rva)(reinterpret_cast<void*>(mem::game+0x933c850),false,false);
        if(!c.task||!mem::Read(c.task+0x120,c.definition)||!c.definition||!mem::Read(c.definition+0x6c,phase)||phase!=1||
           !mem::Read(c.definition+8,c.node)||!mem::Read(c.task+8,c.sub))return {};
        c.start=actors::encounterStart.load();return c;
    }__except(EXCEPTION_EXECUTE_HANDLER){return {};}
}
inline bool Closing(std::uint32_t start,bool detached=false){
    const auto current=actors::encounterStart.load();
    return !start||(current!=start&&(!detached||current))||actors::departing||encounter_outcome::journal.ClosingStart()==start;
}
#include "partner_health_native.inl"
inline bool Dead(const Seat& seat,bool& dead){
    __try{dead=(stockDead?stockDead:reinterpret_cast<DeadFn>(mem::game+CharacterDead.rva))(seat.body);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline bool Current(const Pair& pair,const Seat& seat,bool owner){
    if(!pair.version||Closing(pair.place.start,pair.detached)||!SeatCurrent(seat,owner))return false;
    if(pair.detached)return owner&&pair.place.Matches(CurrentCard(),true)&&mem::CurrentScene()==native_join::Scene::Encounter;
    return pair.version==enemies::scopeVersion.load()&&native_join::shared.actorAllowed&&
        enemies::CurrentLink().Same(pair.link)&&(owner||animation::OwnedEncounterPartner(seat.actor.handle,seat.body,pair.link.run));
}
#include "patient_life_native.inl"
inline const char* BindRefusal(U now){
    if(!installed){Reset();return "health hooks unavailable";}
    vmThread.store(GetCurrentThreadId(),std::memory_order_relaxed);
    const auto version=enemies::scopeVersion.load();const auto link=enemies::CurrentLink();
    const auto view=coop_revive::channel.Inspect(now);
    const auto old=Snapshot();
    watchPatientComponent=view.ProtectsFromHits(old.binding,true);
    const bool patient=old.binding&&view.binding&&(view.localDown||view.terminal);
    const auto unavailable=[&](const char* why){if(!patient)Reset();return why;};
    if(!patient&&(!native_join::shared.actorAllowed||!link.run||!link.encounter))return unavailable("actor link unavailable");
    const auto place=CurrentCard();
    const bool online=version&&link.run&&link.encounter&&link.Fresh(now)&&native_join::shared.actorAllowed&&!view.detached;
    if(!online){
        // A lost peer can retire the *partner* and clear the transport's card and
        // generation. Keep only the injured physical body and original local
        // task until bleed-out. Hub, new card, avatar reuse and abort revoke it.
        if(RetainOwner(view,old.binding,old.place,place,SeatCurrent(old.physical,true),Closing(old.place.start,true))&&
           mem::CurrentScene()==native_join::Scene::Encounter){
            auto pending=old;pending.partner={};pending.detached=true;Publish(pending);
        }else return unavailable("injury link unavailable");
        return "detached patient";
    }
    auto owner=ReadSeat(0),peer=ReadSeat(1);
    Pair next{owner,peer,link,version,view.binding,place};
    if(!place.Matches(place,false))return unavailable("encounter card incomplete");
    if(place.start!=link.run)return unavailable("encounter start differs");
    if(Closing(place.start))return unavailable("encounter closing");
    if(view.localDown||view.terminal){
        if(!old.binding)return unavailable("patient binding missing");
        if(old.link.run!=link.run)return unavailable("patient run changed");
        if(old.link.encounter!=link.encounter)return unavailable("patient encounter changed");
        if(old.link.host!=link.host)return unavailable("patient seat changed");
        if(!owner.body)return unavailable("patient physical seat unreadable");
        if(old.physical.actor.id!=owner.actor.id)return unavailable("patient actor changed");
        if(old.physical.actor.handle!=owner.actor.handle)return unavailable("patient actor handle changed");
        if(old.physical.component!=owner.component&&
           !SameInjuredOwner(view,old.binding,old.physical,owner,old.place,place))
            return unavailable("patient health component changed");
        if(!old.place.Matches(place,false)){
            if(old.place.task!=place.task)return unavailable("patient card task changed");
            if(old.place.definition!=place.definition)return unavailable("patient card definition changed");
            if(old.place.node!=place.node)return unavailable("patient card node changed");
            if(old.place.sub!=place.sub)return unavailable("patient card sublocation changed");
            return unavailable("patient card start changed");
        }
    }
    if(!Current(next,owner,true))return unavailable("physical health binding unavailable");
    const bool complete=peer.body&&owner.body!=peer.body&&owner.component!=peer.component&&Current(next,peer,false);
    if(!complete)next.partner={};
    Publish(next);
    if(!complete)return "partner health binding unavailable";
    if(!enemies::worldActive)return "enemy world inactive";
    return link.Fresh(now)?nullptr:"enemy link expired";
}
inline bool Vitals(Ptr c,Health& hp){
    using Get=int(__fastcall*)(Ptr);
    __try {
        hp.current=reinterpret_cast<Get>(mem::game+CurrentHp.rva)(c);
        hp.maximum=reinterpret_cast<Get>(mem::game+MaximumHp.rva)(c);
        return mem::Read(c+0x44,hp.fraction)&&mem::Read(c+0x68,hp.armor)&&
            mem::Read(c+0xb0,hp.multiplier)&&mem::Read(c+0x154,hp.difficulty)&&hp.Valid();
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
// The retail predictor has three flag arguments. The real debit has a fourth
// which bypasses protection on forced hits. Read the same grace timers/mode as
// the pinned debit before the first real HP write, including native last chance.
inline bool Protection(Ptr h,std::uint8_t a,std::uint8_t b,std::uint8_t force,std::uint8_t modeTwo,DamageProtection& out){
    using Service=Ptr(__fastcall*)(int,int);
    using Ready=bool(__fastcall*)(Ptr,Ptr);
    __try {
        const auto clock=reinterpret_cast<Service>(mem::game+WorldService.rva)(1,0);
        const auto ready=reinterpret_cast<Ready>(mem::game+TimerReady.rva);
        std::int64_t gameTime{},switchTime{},lastChanceTick{};std::uint8_t applies{},disabled{},allowed{},available{};Ptr gameState{};
        float grace{};
        if(!clock||!mem::Read(clock+0x48,gameTime)||!mem::Read(h+0x80,switchTime)||
           !mem::Read(h+(gameTime>switchTime?0x70:0x88),out.mode)||
           !mem::Read(h+(gameTime>switchTime?0x78:0x90),applies)||!mem::Read(h+0x74,out.floor))return false;
        out.modeApplies=applies||!b;out.respectHitGrace=a!=0;out.force=force!=0;out.respectModeTwo=modeTwo!=0;
        if(!a)return true;
        if(!force){
            if(!mem::Read(h+0xec,grace)||(grace<0.f&&!mem::Read(h+0xe8,grace))||!std::isfinite(grace))return false;
            out.immunityActive=grace>0.f&&!ready(h+0xf0,0);
        }
        if(!mem::Read(h+0x108,available)||!mem::Read(h+0x10a,allowed))return false;
        if(!available||!allowed)return true;
        if(!mem::Read(mem::game+0x360e560,gameState)||!gameState||
           !mem::Read(gameState+0x2b,disabled)||!mem::Read(h+0x100,lastChanceTick))return false;
        out.stockLastChance=!disabled&&(lastChanceTick<=0||ready(h+0x100,0));
        return true;
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
#include "death_choice_health.inl"
struct Target {
    Pair pair{};
    bool owner{};
    const Seat& Body()const{return owner?pair.physical:pair.partner;}
};
// A stock hit can arrive on the replacement component before the next VM sample.
inline bool PossibleComponent(Ptr component){
    if(!component)return false;
    if(component==ownerComponent.load()||component==partnerComponent.load())return true;
    if(!watchPatientComponent.load(std::memory_order_relaxed))return false;
    const auto body=mem::Player(0);Ptr current{};
    return body&&mem::Read(body+0x610,current)&&current==component;
}
inline bool Resolve(Ptr component,U now,Target& target){
    if(!PossibleComponent(component))return false;
    const auto view=coop_revive::channel.Inspect(now);
    target.pair=Snapshot(view);
    if(component!=target.pair.physical.component&&component!=target.pair.partner.component){
        const auto owner=ReadSeat(0);
        if(owner.component!=component||
           !SameInjuredOwner(view,target.pair.binding,target.pair.physical,owner,target.pair.place,CurrentCard()))return false;
        target.pair.physical=owner;
    }
    target.owner=component==target.pair.physical.component;
    return target.Body().component==component&&target.pair.binding&&view.binding==target.pair.binding&&
        !view.terminal&&(view.armed||view.localDown||view.remoteDown||view.negotiated)&&Current(target.pair,target.Body(),target.owner);
}
inline bool Hold(const Target& target,U now){
    if(!Current(target.pair,target.Body(),target.owner)||
       !ClaimDown(coop_revive::channel,now,target.pair.binding,target.owner))return false;
    if(target.owner)watchPatientComponent=true;else ++replicaHolds;
    return true;
}
inline std::atomic<bool> downedNoTarget{true};
inline std::atomic<U> nativePatientContacts{},signedPatientContacts{},patientResponses{};
// Consult the injury directly: a lethal contact can precede the VM's next sight sample.
inline bool PatientContactTarget(Ptr body,U now){
    if(!downedNoTarget.load(std::memory_order_relaxed)||!body)return false;
    const bool owner=body==ownerBody.load()||
        (watchPatientComponent.load(std::memory_order_relaxed)&&body==mem::Player(0));
    if(!owner&&body!=partnerBody.load())return false;
    const auto view=coop_revive::channel.Inspect(now);
    if(!view.ProtectsFromHits(view.binding,owner))return false;
    auto pair=Snapshot(view);
    if(owner&&!SeatCurrent(pair.physical,true)){
        const auto replacement=ReadSeat(0);
        if(!SameInjuredOwner(view,pair.binding,pair.physical,replacement,pair.place,CurrentCard()))return false;
        pair.physical=replacement;
    }
    const auto& seat=owner?pair.physical:pair.partner;
    return view.ProtectsFromHits(pair.binding,owner)&&seat.body==body&&Current(pair,seat,owner);
}
struct ExposureHit {Target target{};Exposure cause{};ExposureWindow window{};bool deferred{};Ptr secondary{};dc::Row parent{};};
using EnvironmentDelivery=DeliveryScope<ExposureHit>;
using ActorDelivery=DeliveryScope<Ptr>;
using Replay=DeliveryScope<Seat>;
inline bool Replaying(Ptr pool){return Replay::current&&Replay::current->component==pool;}
inline thread_local ExposureHit pendingExposure{};
inline thread_local bool insideFloor{};
struct DamageNote {U at{},binding{};std::uint32_t run{},encounter{},count{};Exposure cause{};const char* result{};bool owner{},deferred{};};
inline std::array<DamageNote,24> damageNotes{};
inline std::mutex damageNotesMutex;
inline unsigned nextDamageNote{};
inline std::array<std::atomic<U>,3> exposureEvents{};
inline void NoteDamage(const ExposureHit& hit,U now,const char* result){
    const auto& p=hit.target.pair;
    std::lock_guard guard(damageNotesMutex);
    for(auto& n:damageNotes){
        if(n.result==result&&n.cause==hit.cause&&n.binding==p.binding&&n.run==p.link.run&&n.encounter==p.link.encounter&&
           n.owner==hit.target.owner&&n.deferred==hit.deferred){n.at=now;++n.count;return;}
    }
    damageNotes[nextDamageNote++%damageNotes.size()]={now,p.binding,p.link.run,p.link.encounter,1,hit.cause,result,hit.target.owner,hit.deferred};
}
inline bool CurrentExposure(const Target& target){
    const Pair& p=target.pair;
    return stockSet&&vmThread.load(std::memory_order_relaxed)==GetCurrentThreadId()&&
        (enemies::worldActive||p.detached)&&Current(p,target.Body(),target.owner)&&
        p.place.Matches(CurrentCard(),p.detached)&&mem::CurrentScene()==native_join::Scene::Encounter;
}
inline bool SetLivingFloor(const Seat& seat){
    __try{stockSet(reinterpret_cast<void*>(seat.component),1);return SeatCurrent(seat,true);}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline bool PhysicalFloor(const ExposureHit& hit,U now){
    const auto& target=hit.target;const auto& seat=target.Body();
    if(insideFloor||!target.owner)return false;
    struct FloorScope {FloorScope(){insideFloor=true;}~FloorScope(){insideFloor=false;}} guard;
    if(!CurrentExposure(target))return false;
    const auto life=TraceLife(seat.body);
    dc::Continuation exposure(hit.parent,life);
    dc::Scope floor(life,"exposure",{U(hit.cause),hit.deferred,hit.secondary});
    bool dead{};if(!Dead(seat,dead)||!dead)return false;
    const auto status=coop_revive::channel.Inspect(now);
    if(status.terminal||status.deathVerdict.cause!=coop_revive::Cause::None){NoteDamage(hit,now,"terminal");return false;}
    // Do not call a hooked callback or the channel under its own mutex. The
    // exact stock setter and two-pool readback are synchronous at this point.
    const auto result=CoverPhysicalDeath(coop_revive::channel,now,target.pair.binding,[&]{
        return !Closing(target.pair.place.start,target.pair.detached)&&SeatCurrent(seat,true)&&
            target.pair.place.Matches(CurrentCard(),target.pair.detached);
    },[&]()->std::optional<bool>{if(!Dead(seat,dead))return {};return dead;},[&]{return SetLivingFloor(seat);});
    dc::Record(life,"exposure-result",{U(result),dead},true);
    Pools(TraceLife(seat.body),"exposure-after",true);
    NoteDamage(hit,now,result==DeathFloor::Covered?(status.localDown?"held-patient":"first-down"):
        result==DeathFloor::Failed?"floor-failed":"ineligible");
    return result==DeathFloor::Covered;
}
inline bool __fastcall PlayerDead(Ptr actor){
    const bool dead=stockDead(actor);
    if(dead&&!insideFloor&&dc::enabled){
        const auto error=GetLastError();
        dc::Record(TraceLife(actor),"dead-test",{dead,reinterpret_cast<Ptr>(_ReturnAddress())-mem::game},true);
        SetLastError(error);
    }
    if(!dead||insideFloor)return dead;
    const auto active=EnvironmentDelivery::current;
    const auto& hit=active?*active:pendingExposure;
    if(hit.cause==Exposure::None||!hit.target.owner||actor!=hit.target.Body().body)return true;
    const auto saved=GetLastError();const auto now=GetTickCount64();
    Ptr secondary{};
    const bool valid=active||(!ActorDelivery::current&&
        hit.window.Current(now,native_join::shared.frames.load(std::memory_order_relaxed))&&
        mem::Read(actor+0x2010,secondary)&&secondary==hit.secondary);
    const bool held=valid&&PhysicalFloor(hit,now);
    dc::Record(TraceLife(actor),"dead-return",{dead,!held,valid},true);
    if(!active&&(!valid||held))pendingExposure={};
    SetLastError(saved);return !held;
}
inline void ForgetUnrelatedDamage(Ptr component){
    if(!EnvironmentDelivery::current&&pendingExposure.cause!=Exposure::None&&
       (pendingExposure.target.Body().component==component||pendingExposure.secondary==component))
        pendingExposure={};
}
inline bool EnvironmentalDeathNotice(U now,bool npc,mem::Handle sender,U victim){
    const auto hit=EnvironmentDelivery::current;
    if(!hit||!hit->target.owner)return false;
    const auto& actor=hit->target.Body().actor;
    if(!OwnsDamageNotice(npc,actor.id,actor.handle.slot,actor.handle.generation,victim,sender.slot,sender.generation))return false;
    // A stock death publisher can run inside Attack before the handler returns.
    // Suppress it only if this exact physical body genuinely died in that call
    // and its authenticated injury and living HP floor have both been secured.
    return PhysicalFloor(*hit,now);
}
inline bool ProtectedOwner(U now,mem::Handle sender,U victim=0){
    const auto view=coop_revive::channel.Inspect(now);const auto p=Snapshot(view);const auto& s=p.physical;
    if(!view.localDown||view.terminal||!p.binding||p.binding!=view.binding||!s.actor.id||
       (!sender.slot&&(!victim||sender.generation))||(sender.slot&&sender!=s.actor.handle)||(victim&&victim!=s.actor.id)||
       !Current(p,s,true)||!p.place.Matches(CurrentCard(),p.detached)||
       (p.detached&&mem::CurrentScene()!=native_join::Scene::Encounter))return false;
    bool dead{};return Dead(s,dead)&&!dead;
}
inline bool SpectatorVitals(Ptr component,U now,Health& hp){
    if(component!=ownerComponent.load()||!coop_death::channel.ProtectObserver(now))return false;
    const auto pair=Snapshot();const auto death=coop_death::channel.State();
    return death.mode==coop_death::Mode::Observer&&pair.physical.component==component&&
        pair.link.hostBoot==death.key.hostBoot&&pair.link.joinBoot==death.key.guestBoot&&
        pair.link.run==death.key.run&&pair.link.encounter==death.key.encounter&&
        SeatCurrent(pair.physical,true)&&pair.place.Matches(CurrentCard(),false)&&Vitals(component,hp)&&hp.current>0;
}
inline bool Set(void* component,int& hp,U now){
    ForgetUnrelatedDamage(reinterpret_cast<Ptr>(component));
    if(reinterpret_cast<Ptr>(component)==ownerComponent.load()&&
       PatientGuard(reinterpret_cast<Ptr>(component),now,PatientWrite::Set)){hp=1;return true;}
    Health watching{};
    if(SpectatorVitals(reinterpret_cast<Ptr>(component),now,watching)&&hp<watching.current){hp=watching.current;return true;}
    Target target{};if(!Resolve(reinterpret_cast<Ptr>(component),now,target))return false;
    const auto view=coop_revive::channel.Inspect(now);
    if(view.binding!=target.pair.binding||view.terminal)return false;
    if(hp>0){
        if(target.owner&&view.localDown){hp=1;return true;}
        return false;
    }
    if(!Hold(target,now))return false;
    hp=1;++lethalSets;return true;
}
inline bool HoldPrediction(void* component,U now){
    if(PatientGuard(reinterpret_cast<Ptr>(component),now,PatientWrite::Prediction))return true;
    Health watching{};if(SpectatorVitals(reinterpret_cast<Ptr>(component),now,watching))return true;
    Target target{};if(!Resolve(reinterpret_cast<Ptr>(component),now,target))return false;
    const auto view=coop_revive::channel.Inspect(now);
    return view.binding==target.pair.binding&&!view.terminal&&(target.owner?(view.armed||view.localDown):view.negotiated);
}
template<class Stock> void Debit(void* component,float amount,std::uint8_t a,std::uint8_t b,std::uint8_t c,std::uint8_t d,
                                 PredictFn stockPredict,Stock next,Ptr caller=0){
    const auto h=reinterpret_cast<Ptr>(component);const auto incoming=GetLastError();
    ForgetUnrelatedDamage(h);
    if(amount>0.f&&std::isfinite(amount)&&PatientGuard(h,GetTickCount64(),PatientWrite::Debit)){
        dc::Record(TraceLife(ownerBody.load()),"held-debit",{h,dc::Bits(amount)});
        ++downedHitsIgnored;SetLastError(incoming);return;
    }
    if(!(amount>0.f)||!std::isfinite(amount)||!PossibleComponent(h)){SetLastError(incoming);next();return;}
    const auto now=GetTickCount64();Target target{};Health before{};
    if(SpectatorVitals(h,now,before)){SetLastError(incoming);return;}
    if(!Resolve(h,now,target)){SetLastError(incoming);next();return;}
    const auto token=target.pair.binding;const auto view=coop_revive::channel.Inspect(now);
    // A swing can already be in flight when the target goes down. Both the physical
    // patient and its current signed copy keep their full rescue window. The standing
    // helper, a restored player and the final stock death use the ordinary path.
    if(view.ProtectsFromHits(token,target.owner)){
        ++downedHitsIgnored;SetLastError(incoming);return;
    }
    if(!stockSet||!stockPredict||!Vitals(h,before)||before.current<=0){
        SetLastError(incoming);next();return;
    }
    const auto loss=HealthLoss(before,amount);
    if(view.binding==token&&!view.terminal&&loss.candidate){
        DamageProtection p{};
        const bool described=Protection(h,a,b,c,d,p);
        const bool lethal=described?(!p.IgnoresDamage()&&!p.HoldsFloor()&&!p.stockLastChance):
                                   stockPredict(component,amount,a,b,d)!=0;
        if(target.owner&&death_choice::enabled)dc::Record(TraceLife(target.Body().body),"prediction",
            {h,dc::Bits(amount),dc::Bits(loss.points),described,lethal,U(p.mode),U(p.floor),p.modeApplies,
             p.immunityActive,p.stockLastChance,p.force,p.respectModeTwo},lethal);
        if(lethal&&target.owner&&paired_down::Request({paired_down::Signal::Debit,caller,amount,{a,b,c,d}},h,now)){
            SetLastError(incoming);return;
        }
        if(lethal&&Hold(target,now)){
            if(target.owner)dc::Record(TraceLife(target.Body().body),"debit-floor",{h,1},true);
            ++lethalDebits;SetLastError(incoming);stockSet(component,1);return;
        }
    }
    SetLastError(incoming);next();const auto outgoing=GetLastError();
    Health after{};
    if(Current(target.pair,target.Body(),target.owner)&&Vitals(h,after)){
        // A concurrent change to grace/armor can invalidate the preflight. The
        // pinned retail debit returns here before its caller can commit death.
        if(after.current<=0&&Hold(target,now)){
            if(target.owner)dc::Record(TraceLife(target.Body().body),"late-floor",{h,1},true);
            ++lateFloors;stockSet(component,1);
        }
        else if(target.owner&&(after.current<before.current||after.armor<before.armor||
                              (after.current==before.current&&after.fraction<before.fraction)))
            coop_revive::channel.InterruptHelp(now,token);
    }
    SetLastError(outgoing);
}
inline void DeliverActor(Ptr actor,const void* event,std::uint8_t deferred,const ExposureHit* parent){
    if(pendingExposure.cause!=Exposure::None&&pendingExposure.target.Body().body==actor)pendingExposure={};
    if(!actor||(actor!=ownerBody.load()&&actor!=partnerBody.load())){
        if(actor&&!ownerBody.load()&&native_join::shared.actorAllowed){
            // A missing current seat binding is itself evidence. Observe only
            // a retail Attack on the real physical player, without granting HP.
            const auto saved=GetLastError();const auto packet=reinterpret_cast<Ptr>(event);U symbol{};
            if(mem::Read(packet,symbol)&&symbol==AttackSymbol&&mem::Player(0)==actor){
                const auto cause=ReadExposure(mem::game,packet,[](Ptr addr,auto& value){return mem::Read(addr,value);});
                if(cause!=Exposure::None&&Physical()==actor){
                    ExposureHit missing{};missing.cause=cause;missing.deferred=deferred!=0;missing.target.owner=true;
                    missing.target.pair.link=enemies::CurrentLink();++exposureEvents[static_cast<unsigned>(cause)];
                    NoteDamage(missing,GetTickCount64(),"missing-physical-binding");
                }
            }
            SetLastError(saved);
        }
        stockDelivery(actor,event,deferred);return;
    }
    const auto saved=GetLastError();const auto packet=reinterpret_cast<Ptr>(event);U symbol{};Ptr component{};
    if(!mem::Read(packet,symbol)||(symbol!=DieSymbol&&symbol!=AttackSymbol)||!mem::Read(actor+0x610,component)){
        SetLastError(saved);stockDelivery(actor,event,deferred);return;
    }
    const auto now=GetTickCount64();
    if(symbol==DieSymbol){
        const bool related=parent&&parent->target.Body().body==actor;
        const auto state=coop_revive::channel.Inspect(now);
        // The original immediate 'die' behavior stays in place. A deferred die
        // can belong to a stock terminal flow, so require the typed damage
        // callback or a patient this machine already knows about.
        if(!deferred||related||state.ProtectsFromHits(state.binding,actor==ownerBody.load())){
            Target target{};Health watching{};
            if(actor==ownerBody.load()&&SpectatorVitals(component,now,watching)){SetLastError(saved);return;}
            if(stockSet&&Resolve(component,now,target)&&target.Body().body==actor){
                bool protectedDie{};
                if((related||deferred)&&target.owner){
                    const auto& seat=target.Body();bool dead{};
                    protectedDie=CurrentExposure(target)&&coop_revive::channel.CoverNativeDeath(now,target.pair.binding,[&]{
                        return !Closing(target.pair.place.start,target.pair.detached)&&SeatCurrent(seat,true)&&
                            target.pair.place.Matches(CurrentCard(),target.pair.detached)&&SetLivingFloor(seat)&&Dead(seat,dead)&&!dead;
                    });
                }else if(Hold(target,now)){
                    SetLastError(saved);stockSet(reinterpret_cast<void*>(component),1);protectedDie=true;
                }
                if(protectedDie){
                    ++actorDies;if(related)NoteDamage(*parent,now,"die-held");
                    SetLastError(saved);return;
                }
            }
        }
        pendingExposure={};SetLastError(saved);stockDelivery(actor,event,deferred);return;
    }
    const auto cause=ReadExposure(mem::game,packet,[](Ptr address,auto& value){return mem::Read(address,value);});
    if(cause==Exposure::None){SetLastError(saved);stockDelivery(actor,event,deferred);return;}
    ++exposureEvents[static_cast<unsigned>(cause)];
    const auto frame=native_join::shared.frames.load(std::memory_order_relaxed);
    ExposureHit hit{{},cause,{now,frame},deferred!=0};hit.parent=dc::active;hit.target.pair=Snapshot();hit.target.owner=actor==ownerBody.load();
    if(!Resolve(component,now,hit.target)||hit.target.Body().body!=actor){
        const auto view=coop_revive::channel.Inspect(now);
        const char* reason=view.terminal||view.deathVerdict.cause!=coop_revive::Cause::None?"terminal":
            !view.binding?"missing-binding":!view.negotiated?"unarmed":"stale-actor";
        NoteDamage(hit,now,reason);SetLastError(saved);stockDelivery(actor,event,deferred);return;
    }
    if(!CurrentExposure(hit.target)){
        const bool otherThread=GetCurrentThreadId()!=vmThread.load(std::memory_order_relaxed);
        NoteDamage(hit,now,otherThread?"other-thread":"inactive-card");SetLastError(saved);stockDelivery(actor,event,deferred);return;
    }
    auto state=coop_revive::channel.Inspect(now);
    if(state.ProtectsFromHits(hit.target.pair.binding,hit.target.owner)&&state.deathVerdict.cause==coop_revive::Cause::None){
        // Prevent all secondary effects of another gas tick reaching the patient.
        // Verify a living physical floor before withholding a tick on a zero-HP body.
        bool dead{};if(!hit.target.owner||(Dead(hit.target.Body(),dead)&&(!dead||PhysicalFloor(hit,now)))){
            ++downedHitsIgnored;NoteDamage(hit,now,"patient-tick");SetLastError(saved);return;
        }
    }
    bool dead{};
    if(!hit.target.owner||!state.armed||!Dead(hit.target.Body(),dead)||dead){
        NoteDamage(hit,now,dead?"already-dead":"stock");SetLastError(saved);stockDelivery(actor,event,deferred);return;
    }
    // The retail callback runs in full, including armor, last chance and
    // nonlethal damage. Cover a real death at its query or before returning.
    Health before{};
    const bool measured=Vitals(component,before)&&before.current>0;
    SetLastError(saved);EnvironmentDelivery::Invoke(&hit,[&]{stockDelivery(actor,event,deferred);});
    const auto outgoing=GetLastError();
    const auto after=GetTickCount64();
    if(!PhysicalFloor(hit,after)&&measured&&coop_revive::channel.Inspect(after).armed){
        Health remaining{};Ptr secondary{},table{};
        if(Vitals(component,remaining)&&remaining.current==0&&Dead(hit.target.Body(),dead)&&
           mem::Read(actor+0x2010,secondary)&&secondary&&secondary!=component&&mem::Read(secondary,table)&&
           table==mem::game+guest_combat::HealthVtable&&DepletedPrimary(before.current,remaining.current,dead,true)){
            hit.secondary=secondary;pendingExposure=hit;
        }
    }
    SetLastError(outgoing);
}
inline void __fastcall ActorEvent(Ptr actor,const void* event,std::uint8_t deferred){
    const auto incomingError=GetLastError();
    U observedSymbol{};
    const auto observed=TraceLife(actor);
    if(observed.body&&event)mem::Read(reinterpret_cast<Ptr>(event),observedSymbol);
    const auto packet=reinterpret_cast<Ptr>(event);
    dc::Scope delivery(observed,"actor",{observedSymbol,deferred,packet});
    if(observed.body&&observedSymbol==AttackSymbol){
        std::int16_t count{};std::uint16_t tag{};Ptr info{};
        if(mem::Read(packet+0x128,count)&&count==1&&mem::Read(packet+0x34,tag)&&tag==0x18&&mem::Read(packet+0x28,info))
            AttackInputs(observed,info,0,0,0,0);
        Pools(observed,"attack-before",false);
    }
    SetLastError(incomingError);
    if(event&&paired_kill::stamp){
        const auto error=GetLastError();U symbol{};
        if(mem::Read(reinterpret_cast<Ptr>(event),symbol)&&(symbol==DieSymbol||symbol==nr_runner::Sid("die-no-anim")))
        {
            const auto serial=paired_kill::Request(symbol==DieSymbol?paired_kill::Kind::Die:paired_kill::Kind::DieQuiet,
                paired_kill::Match::Actor,actor,symbol,deferred,_ReturnAddress());
            dc::Record(observed,"delivery",{serial,symbol,deferred},true);
        }
        SetLastError(error);
    }
    if(actor&&actor==ownerBody.load()&&event){
        const auto saved=GetLastError();U symbol{},hp{};
        const bool protectedDeath=mem::Read(reinterpret_cast<Ptr>(event),symbol)&&
            (symbol==DieSymbol||symbol==nr_runner::Sid("die-no-anim"))&&mem::Read(actor+0x610,hp)&&
            PatientGuard(hp,GetTickCount64(),PatientWrite::ActorDeath);
        SetLastError(saved);
        if(protectedDeath){dc::Record(observed,"held-death",{symbol},true);++actorDies;SetLastError(saved);return;}
    }
    // An actor death symbol alone has no attacker or animation identity.
    if(paired_down::enabled&&Replay::current&&Replay::current->body==actor){
        stockDelivery(actor,event,deferred);return;
    }
    const auto parent=EnvironmentDelivery::current;
    const auto owner=ownerBody.load(std::memory_order_relaxed);
    if(!parent&&pendingExposure.cause==Exposure::None&&actor!=owner&&actor!=partnerBody.load(std::memory_order_relaxed)&&
       (owner||!native_join::shared.actorAllowed)){stockDelivery(actor,event,deferred);return;}
    ActorDelivery::Invoke(&actor,[&]{EnvironmentDelivery::Invoke(nullptr,[&]{DeliverActor(actor,event,deferred,parent);});});
}
inline bool Install(Ptr base,SetFn setter){
    if(!setter||!Verify(base))return false;
    stockSet=setter;
    const bool ok=MH_CreateHook(reinterpret_cast<void*>(base+DieDelivery.rva),reinterpret_cast<void*>(&ActorEvent),
        reinterpret_cast<void**>(&stockDelivery))==MH_OK&&
        MH_CreateHook(reinterpret_cast<void*>(base+CharacterDead.rva),reinterpret_cast<void*>(&PlayerDead),
        reinterpret_cast<void**>(&stockDead))==MH_OK;
    installed.store(ok);return ok;
}
inline const char* LivingPatientRefusal(const Pair& pair,Health& hp){
    bool dead{};
    if(Closing(pair.place.start))return "patient encounter closing";
    if(!pair.place.Matches(CurrentCard(),false))return "patient restore card differs";
    if(!SeatCurrent(pair.physical,true))return "patient restore seat differs";
    if(!Dead(pair.physical,dead))return "patient death predicate unreadable";
    if(dead)return "stock patient is dead";
    if(!Vitals(pair.physical.component,hp))return "patient vitals unreadable";
    return hp.current>0?nullptr:"patient has no health";
}
inline bool LivingPatient(const Pair& pair,Health& hp){return !LivingPatientRefusal(pair,hp);}
inline bool RestoreOwner(U now){
    const auto view=coop_revive::channel.Inspect(now);const auto p=Snapshot(view);
    if(!view.restorePending||!view.localEpisode||!p.binding||view.binding!=p.binding||p.detached||!stockSet||
       !Current(p,p.physical,true))return false;
    const bool committed=coop_revive::channel.ApplyRestore(now,view.localEpisode,p.binding,[&]{
        Health hp{};
        if(!LivingPatient(p,hp))return false;
        const auto restored=RestoredHealth(hp.maximum);
        stockSet(reinterpret_cast<void*>(p.physical.component),restored);
        return SeatCurrent(p.physical,true)&&Vitals(p.physical.component,hp)&&hp.current==restored;
    });
    if(!committed)return false;
    dc::Record(TraceLife(p.physical.body),"restored",{p.physical.component,view.localEpisode},true);
    scoreboard::ledger.Restore(scoreboard::From(p.link),view.localEpisode);
    ++restores;return true;
}
inline void FinishSecondary(const Pair& p,U now){
    if(!stockSet||acknowledgedKill.load()!=p.binding)return;
    bool dead{};Health main{},down{};Ptr component{},table{},again{};
    if(!SeatCurrent(p.physical,true)||!Dead(p.physical,dead)||dead||!Vitals(p.physical.component,main)||main.current!=0||
       !mem::Read(p.physical.body+0x2010,component)||!component||component==p.physical.component||
       !mem::Read(component,table)||table!=mem::game+guest_combat::HealthVtable||!Vitals(component,down)||
       !NeedsSecondaryDeath(true,!dead,main.current,down.current))return;
    const auto view=coop_revive::channel.Inspect(now);
    if(!view.terminal||view.binding!=p.binding||!Current(p,p.physical,true)||
       !mem::Read(p.physical.body+0x2010,again)||again!=component)return;
    // The pinned CharacterDead queries +0x610 AND the native +0x2010 down
    // component. A stock kill can clear the first while the second is alive.
    // Only a still-confirmed local wipe may settle that remaining native pool.
    stockSet(reinterpret_cast<void*>(component),0);++secondaryReleases;
    const auto error=GetLastError();
    const auto life=TraceLife(p.physical.body);
    dc::Record(life,"secondary-release",{component,view.localEpisode,view.binding},true);
    Pools(life,"secondary-after",true);
    SetLastError(error);
}
inline bool ReleaseTerminal(U now,void* context){
    const auto view=coop_revive::channel.Inspect(now);const auto p=Snapshot(view);
    const auto scene=coop_death::From(view);
    if(scene.Valid()?scene.VictimHost()!=view.deathRoom.link.host:
       !view.localEpisode||view.localEpisode==view.localRescuedEpisode)return false;
    if(!context||!view.terminal||!p.binding||view.binding!=p.binding||!Current(p,p.physical,true)||
       !p.place.Matches(CurrentCard(),p.detached)||(p.detached&&mem::CurrentScene()!=native_join::Scene::Encounter))return false;
    if(confirmedKill.load()==p.binding)return true;
    const auto confirmed=[&]{
        bool dead{};
        if(!SeatCurrent(p.physical,true)||!Dead(p.physical,dead)||!dead)return false;
        if(confirmedKill.exchange(p.binding)!=p.binding)++terminalCalls;
        return true;
    };
    if(confirmed())return true;
    auto prior=releaseClaim.load();
    if(prior==p.binding){
        const auto last=releaseAt.load();
        if(!last||now<=last||now-last<750)return false;
        if(!releaseClaim.compare_exchange_strong(prior,0))return false;
        prior=0;
    }
    if(!releaseClaim.compare_exchange_strong(prior,p.binding))return false;
    releaseAt.store(now);
    FinishSecondary(p,now);
    if(confirmed())return true;
    const auto latest=coop_revive::channel.Inspect(now);
    if(!latest.terminal||latest.binding!=p.binding||!Current(p,p.physical,true))return false;
    std::uint64_t out[2]{};
    const auto kill=reinterpret_cast<nr_enemy::Native>(mem::game+KillPlayer.rva);
    // The stock wrapper returns success for sending 'die'. It can be ignored by
    // a native scripted protection. Only the physical death predicate confirms.
    const bool acknowledged=nr_enemy::GuardedNative(kill,out,0,nullptr,context)&&out[0];
    if(acknowledged)acknowledgedKill.store(p.binding);
    return acknowledged&&confirmed();
}
inline std::string Status(){
    std::ostringstream env;
    if(paired_down::enabled){
        namespace pending=paired_down;
        env<<",\"pairedKillDown\":{\"accepted\":"<<pending::accepted.load()<<",\"duplicates\":"<<pending::repeated.load()
           <<",\"aborted\":"<<pending::aborted.load()<<",\"timeouts\":"<<pending::expired.load()
           <<",\"handbacks\":"<<pending::handbacks.load()<<",\"unconfirmed\":"<<pending::unconfirmed.load()
           <<",\"cancelled\":"<<pending::cancelled.load()<<",\"downs\":"<<pending::downs.load()
           <<",\"stockReplays\":"<<pending::replays.load()<<",\"unreadable\":"<<pending::unreadable.load()
           <<",\"floorFailures\":"<<pending::floorFailures.load()<<",\"restoreRetries\":"<<pending::retried.load()
           <<",\"restored\":"<<pending::restored.load()<<",\"abandoned\":"<<pending::abandoned.load()
           <<",\"skipped\":"<<pending::skipped.load()<<",\"receipts\":"<<pending::receipts.load()
           <<",\"lastSignal\":"<<pending::lastSignal.load()<<",\"lastMove\":"<<pending::lastMove.load()
           <<",\"lastWaitMs\":"<<pending::lastWait.load()<<",\"binding\":"<<pending::lastBinding.load()<<"}";
    }
    std::array<DamageNote,24> recent;
    {std::lock_guard guard(damageNotesMutex);recent=damageNotes;}
    {bool comma=false;
        env<<",\"gasEvents\":"<<exposureEvents[1].load()<<",\"fireEvents\":"<<exposureEvents[2].load()<<",\"environmentDeaths\":[";
        for(const auto& n:recent)if(n.result){
            if(comma)env<<',';comma=true;
            env<<"{\"at\":"<<n.at<<",\"run\":"<<n.run<<",\"encounter\":"<<n.encounter<<",\"binding\":"<<n.binding
               <<",\"owner\":"<<(n.owner?"true":"false")<<",\"deferred\":"<<(n.deferred?"true":"false")
               <<",\"cause\":\""<<(n.cause==Exposure::ShamblerGas?"shambler-gas":"fire")<<"\",\"result\":\""
               <<n.result<<"\",\"count\":"<<n.count<<'}';
        }
        env<<']';
    }
    return "{\"hooks\":"+std::string(installed?"true":"false")+",\"lethalDebits\":"+std::to_string(lethalDebits.load())+
        ",\"lethalSets\":"+std::to_string(lethalSets.load())+",\"actorDiesHeld\":"+std::to_string(actorDies.load())+
        ",\"replicaHolds\":"+std::to_string(replicaHolds.load())+",\"downPoolHits\":0,\"downedHitsIgnored\":"+std::to_string(downedHitsIgnored.load())+
        ",\"lateFloors\":"+std::to_string(lateFloors.load())+",\"restores\":"+std::to_string(restores.load())+
        ",\"secondaryPoolReleases\":"+std::to_string(secondaryReleases.load())+",\"stockWipes\":"+std::to_string(terminalCalls.load())+env.str()+
        ",\"partnerModeApplied\":"+std::to_string(modeApplied.load())+
        ",\"partnerModeRestored\":"+std::to_string(modeRestored.load())+
        ",\"partnerModeRefused\":"+std::to_string(modeRefused.load())+
        ",\"partnerModeAttempts\":"+std::to_string(modeAttempts.load())+
        ",\"partnerModeNoIdentity\":"+std::to_string(modeNoIdentity.load())+
        ",\"partnerModeNoVm\":"+std::to_string(modeNoVm.load())+
        ",\"partnerModeUnreadable\":"+std::to_string(modeUnreadable.load())+
        ",\"partnerModeSelective\":"+std::to_string(modeSelective.load())+
        ",\"partnerModeUncovered\":"+std::to_string(modeUncovered.load())+
        ",\"protectedSecondary\":"+std::to_string(heldSecondary.load())+",\"deathChoice\":"+dc::Status()+
        ",\"partnerAuthority\":"+partner_health::journal.Status()+"}";
}
}
