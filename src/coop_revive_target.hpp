#pragma once
#include "coop_revive_health.hpp"
#include "coop_revive_target_policy.hpp"
#include <intrin.h>

namespace standalone::coop_revive_target {
namespace mem=native_join::native;
using Ptr=std::uintptr_t;
using U=std::uint64_t;
using Pin=encounter_start_pin::Target;
using Actor=guest_combat::Actor;
using HiddenFn=std::uint8_t(__fastcall*)(Ptr);
using SingleFn=std::uint8_t(__fastcall*)(Ptr,Ptr);
using TargetFn=mem::Handle*(__fastcall*)(Ptr,mem::Handle*);
inline constexpr Pin Hidden{"native actor exclusion used by NPC sensors",0x1b05bf0,0x3c,0xcfac92d19fdae085ULL};
inline constexpr Pin Single{"NPC + candidate individual sight filter and success exit",0x5dc220,0x82,0xbef66e9ab3871ca5ULL};
inline constexpr Pin BulkObserver{"bulk scanner resolves and stores its own NPC handle",0x5dc456,0x3d,0xe149d7801f309681ULL};
inline constexpr Pin Bulk{"NPC bulk sight filter and same native result bit",0x5dd1a9,0x6e,0x2c85b0f5255520a1ULL};
inline constexpr Pin Selected{"NPC authoritative target getter, including perception fallback",0x489510,0x12a,0xb8ee94096033bf6cULL};
inline constexpr Pin Melee{"NPC melee target including cached-target fast path",0x4892d0,0x6b,0x8e5e8ef84f46bddfULL};
inline constexpr Pin NamedGetter{"npc-get-target virtual call",0x63b94b,6,0x465b3c3201e0784eULL};
inline constexpr Pin InvisibleFlag{"set-invisible-to-npcs actor flag assignment",0x425395,0x15,0x3fbe075f2a023723ULL};
inline constexpr Pin RawMelee{"melee target cache falling back to the raw virtual getter",0x489270,0x54,0xf473958ac5f9631aULL};
inline constexpr Pin RawTarget{"stack size, selected handle and generation-checked raw target",0x4894d0,0x3e,0x0229ee4c5291a98aULL};
inline constexpr Pin StrafePoses{"committed strafe reads the NPC and its target world poses",0x553b05,0x2e,0x71a0c38d4bf56713ULL};
inline constexpr Pin ForcedCaller{"npc-force-target selects the NPC targeting component",0x638921,0x22,0x6f9140510e6291caULL};
inline constexpr Pin ForcedSetter{"npc-force-target stores its argument on the target component",0x6d2770,10,0x3bfcadf6c3e1245cULL};
inline HiddenFn stockHidden{};
inline SingleFn stockSingle{};
inline TargetFn stockSelected{},stockMelee{};
inline std::atomic<U> sightExcluded{},selectedReleased{},meleeReleased{},movesPrevented{},preferencesCleared{};
inline std::atomic<U> strafePoseTargetsKept{},unverifiedRawTargetsKept{};
inline std::atomic<U> pursuitTargetsSeen{},standingRedirects{},forcedClears{},attacksAborted{},staleReplays{};
struct Patient{Actor actor{};Ptr body{};};
struct Frame{
    Patient patients[2]{};
    U sampled{},version{};
    unsigned mask{},run{},encounter{};
    bool detached{};
};
inline SRWLOCK frameLock=SRWLOCK_INIT;
inline Frame frame{};
inline std::atomic<unsigned> active{};
struct SeenHostile{Actor actor{};Ptr body{};U version{},sampled{};unsigned run{},encounter{};};
inline SRWLOCK seenLock=SRWLOCK_INIT;
inline std::array<SeenHostile,encounter_join::MaxEnemies> seenHostiles{};
struct Redirect{SeenHostile enemy{};Actor standing{};unsigned seat{};};
inline std::array<Redirect,encounter_join::MaxEnemies> redirects{};
struct StrafeAnchor{SeenHostile enemy{};Actor patient{};unsigned seat{};};
inline std::array<StrafeAnchor,encounter_join::MaxEnemies> strafeAnchors{};
inline std::atomic<U> lastAnchor{};
inline void AnchorPose(unsigned slot,const SeenHostile& enemy,const Actor& patient,unsigned seat){
    AcquireSRWLockExclusive(&seenLock);strafeAnchors[slot]={enemy,patient,seat};ReleaseSRWLockExclusive(&seenLock);
    lastAnchor.store(enemy.sampled,std::memory_order_release);
}
inline mem::Handle CommittedPose(Ptr body){
    StrafeAnchor anchor{};
    AcquireSRWLockShared(&seenLock);
    for(const auto& a:strafeAnchors)if(a.enemy.body==body&&a.patient.id){anchor=a;break;}
    ReleaseSRWLockShared(&seenLock);
    // A resident strafe can outlive several awareness passes. This is only a pose
    // read. Release by actor/scene identity, independently of the targeting lease.
    if(!anchor.patient.id||anchor.seat>1||anchor.enemy.version!=enemies::scopeVersion.load()||
       !anchor.enemy.actor.Matches(body)||!SameTarget(mem::Seat(anchor.seat),anchor.patient.handle)||
       !anchor.patient.Matches(mem::Resolve(anchor.patient.handle)))return {};
    return anchor.patient.handle;
}
inline void PublishRedirect(unsigned slot,const Redirect& value){
    AcquireSRWLockExclusive(&seenLock);redirects[slot]=value;ReleaseSRWLockExclusive(&seenLock);
}
inline void Remember(unsigned slot,const SeenHostile& source){
    if(slot>=seenHostiles.size())return;
    AcquireSRWLockExclusive(&seenLock);seenHostiles[slot]=source;
    if(!source.body)redirects[slot]={};
    if(source.body&&strafeAnchors[slot].enemy.actor!=source.actor)strafeAnchors[slot]={};
    ReleaseSRWLockExclusive(&seenLock);
}
inline void Revoke(const Actor& actor,Ptr body){
    AcquireSRWLockExclusive(&seenLock);
    for(auto& seen:seenHostiles)if(seen.body==body&&seen.actor==actor)seen={};
    ReleaseSRWLockExclusive(&seenLock);
}
inline void Store(const Frame& value){
    AcquireSRWLockExclusive(&frameLock);
    frame=value;active.store(value.mask,std::memory_order_release);
    ReleaseSRWLockExclusive(&frameLock);
}
inline void Clear(){if(active.load(std::memory_order_acquire))Store({});}
inline void Publish(const coop_revive_health::Pair& pair,const coop_revive::View& state,U now){
    if(!coop_revive_health::downedNoTarget.load()||!pair.binding||pair.binding!=state.binding||state.terminal||(!state.localDown&&!state.remoteDown)||
       !pair.place.start||state.run!=pair.link.run||state.encounter!=pair.link.encounter){Clear();return;}
    Frame next{};next.sampled=now;next.version=pair.version;next.run=pair.place.start;
    next.encounter=pair.link.encounter;next.detached=pair.detached;
    for(unsigned i=0;i<2;++i){
        const auto& seat=i?pair.partner:pair.physical;
        const bool down=i?(state.remoteDown&&state.remoteEpisode):(state.localDown&&state.localEpisode);
        if(!down||!coop_revive_health::Current(pair,seat,i==0))continue;
        next.patients[i]={seat.actor,seat.body};next.mask|=1u<<i;
    }
    Store(next);
}
inline Frame CurrentFrame(U now){
    if(!active.load(std::memory_order_acquire))return {};
    AcquireSRWLockShared(&frameLock);const Frame copy=frame;ReleaseSRWLockShared(&frameLock);
    if(!Fresh(copy.sampled,now)||coop_revive_health::Closing(copy.run,copy.detached)||
       (!copy.detached&&(copy.version!=enemies::scopeVersion.load()||!native_join::shared.actorAllowed)))return {};
    return copy;
}
inline bool IsPatient(const Frame& f,unsigned seat,Ptr body){
    const auto& p=f.patients[seat];
    return (f.mask&(1u<<seat))&&body&&p.body==body&&mem::Seat(seat)==p.actor.handle&&p.actor.Matches(body);
}
inline bool IsPatient(const Frame& f,const mem::Handle& who){
    for(unsigned i=0;i<2;++i){
        const auto& p=f.patients[i];
        if((f.mask&(1u<<i))&&p.actor.handle.slot==who.slot&&p.actor.handle.generation==who.generation&&
           IsPatient(f,i,p.body))return true;
    }
    return false;
}
inline mem::Handle StandingFor(const Frame& current,Ptr npc,U now){
    if(!current.mask)return {};
    Redirect found{};
    AcquireSRWLockShared(&seenLock);
    for(const auto& r:redirects)if(r.enemy.body==npc&&r.standing.id){found=r;break;}
    ReleaseSRWLockShared(&seenLock);
    const auto& e=found.enemy;
    if(!found.standing.id||found.seat>1||(current.mask&(1u<<found.seat))||e.version!=current.version||
       e.run!=current.run||e.encounter!=current.encounter||!Fresh(e.sampled,now)||!e.actor.Matches(npc)||
       !SameTarget(mem::Seat(found.seat),found.standing.handle)||!found.standing.Matches(mem::Resolve(found.standing.handle)))return {};
    return found.standing.handle;
}
inline bool StockTarget(TargetFn fn,Ptr body,mem::Handle& out){
    if(!fn||!body)return false;
    __try{return fn(body,&out)==&out;}
    __except(NR_FREEZE_FILTER(294,EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool SetForced(Ptr component,const mem::Handle& target){
    if(!component||!mem::game)return false;
    using Set=void(__fastcall*)(Ptr,const mem::Handle*);
    __try{reinterpret_cast<Set>(mem::game+ForcedSetter.rva)(component,&target);}
    __except(NR_FREEZE_FILTER(294,EXCEPTION_EXECUTE_HANDLER)){return false;}
    mem::Handle written{};return mem::Read(component+0x20,written)&&SameTarget(written,target);
}
inline unsigned Mask(const Frame& f,const std::array<Actor,2>& owners){
    unsigned mask{};
    for(unsigned i=0;i<2;++i)if((f.mask&(1u<<i))&&f.patients[i].actor==owners[i]&&IsPatient(f,i,f.patients[i].body))mask|=1u<<i;
    return mask;
}
inline bool Hostile(const Frame& f,Ptr npc){
    if(!f.mask||!npc)return false;
    const auto actor=guest_combat::Identify(npc);
    if(!actor.id)return false;
    nr_enemy::View v{};
    if(enemies::book.TryLocal(actor.id,v)){
        if(!v.AdmitsBody(actor.id,actor.handle.slot,actor.handle.generation)||!LocalThreat(v,f)){
            Revoke(actor,npc);return false;
        }
        if(!actor.Matches(npc))return false;
        Remember(v.slot,{actor,npc,f.version,GetTickCount64(),f.run,f.encounter});return true;
    }
    // Retail can ask for its current target inside an existing roster operation.
    // Never wait on that lock. The VM already proved the binding on normal sensing.
    const auto now=GetTickCount64();bool known{};
    AcquireSRWLockShared(&seenLock);
    for(const auto& seen:seenHostiles){
        if(seen.body==npc&&seen.actor==actor&&seen.version==f.version&&seen.run==f.run&&
           seen.encounter==f.encounter&&Fresh(seen.sampled,now)){known=true;break;}
    }
    ReleaseSRWLockShared(&seenLock);return known&&actor.Matches(npc);
}
inline std::uint8_t __fastcall SingleHook(Ptr observer,Ptr actor){
    const auto stock=stockSingle(observer,actor);
    if(stock||!active.load(std::memory_order_acquire))return stock;
    const auto error=GetLastError();const auto f=CurrentFrame(GetTickCount64());
    const bool excluded=(IsPatient(f,0,actor)||IsPatient(f,1,actor))&&Hostile(f,observer);
    if(excluded)++sightExcluded;
    SetLastError(error);return excluded?1:stock;
}
inline __declspec(noinline) std::uint8_t __fastcall HiddenHook(Ptr actor){
    const auto stock=stockHidden(actor);
    if(stock||!active.load(std::memory_order_acquire))return stock;
    const auto caller=reinterpret_cast<Ptr>(_ReturnAddress());
    if(caller!=mem::game+0x5dd1b1)return stock;
    const auto error=GetLastError();const auto f=CurrentFrame(GetTickCount64());
    // Return address occupies eight bytes below the caller's RSP. The immediately
    // following pinned instruction reloads the verified NPC from [RSP+0x58].
    Ptr observer{};
    const bool excluded=(IsPatient(f,0,actor)||IsPatient(f,1,actor))&&
        mem::Read(reinterpret_cast<Ptr>(_AddressOfReturnAddress())+sizeof(Ptr)+0x58,observer)&&Hostile(f,observer);
    if(excluded)++sightExcluded;
    SetLastError(error);return excluded?1:stock;
}
template<class Usage> inline mem::Handle* Held(TargetFn stock,Ptr npc,mem::Handle* out,std::atomic<U>& counter,Usage use){
    auto* result=stock(npc,out);
    if(!out||result!=out)return result;
    if(!out->slot||!out->generation){
        const bool down=active.load(std::memory_order_acquire)!=0;
        if(!down&&!lastAnchor.load(std::memory_order_acquire))return result;
        const auto error=GetLastError();
        const auto usage=use();
        const auto now=GetTickCount64();
        if(down&&!out->slot&&!out->generation&&usage!=HeldResult::KeptForUnknownRawCaller){
            const auto frameNow=CurrentFrame(now);
            const auto standing=StandingFor(frameNow,npc,now);
            if(standing.slot&&Hostile(frameNow,npc))*out=standing;
        }
        if(!out->slot&&usage==HeldResult::KeptForStrafe){
            const auto pose=CommittedPose(npc);
            if(pose.slot){*out=pose;++strafePoseTargetsKept;}
        }
        SetLastError(error);return result;
    }
    if(!active.load(std::memory_order_acquire))return result;
    const auto error=GetLastError();const auto f=CurrentFrame(GetTickCount64());
    const auto decision=FilterHeld(result,out,[&](const auto& h){return IsPatient(f,h);},[&]{return Hostile(f,npc);},use);
    if(decision==HeldResult::Released){*out=StandingFor(f,npc,GetTickCount64());++counter;}
    if(decision==HeldResult::KeptForStrafe){
        const auto standing=StandingFor(f,npc,GetTickCount64());
        if(standing.slot)*out=standing;else ++strafePoseTargetsKept;
    }
    if(decision==HeldResult::KeptForUnknownRawCaller)++unverifiedRawTargetsKept;
    SetLastError(error);return result;
}
inline __declspec(noinline) mem::Handle* __fastcall SelectedHook(Ptr npc,mem::Handle* out){
    // The raw getter reserves 0x38 bytes. Its own caller's return address is
    // therefore 0x40 above ours. Only this strafe pose read requires a body.
    const auto caller=reinterpret_cast<Ptr>(_ReturnAddress());
    const auto slot=reinterpret_cast<Ptr>(_AddressOfReturnAddress());
    return Held(stockSelected,npc,out,selectedReleased,[&]{
        return PatientTargetUse(mem::game,caller,[&](Ptr& outer){return mem::Read(slot+RawTargetOuterOffset,outer);});
    });
}
inline mem::Handle* __fastcall MeleeHook(Ptr npc,mem::Handle* out){
    return Held(stockMelee,npc,out,meleeReleased,[]{return HeldResult::Released;});
}
inline bool BlockMove(Ptr params){
    if(!params||!active.load(std::memory_order_acquire))return false;
    const auto error=GetLastError();const auto f=CurrentFrame(GetTickCount64());
    const Ptr list=params+0x40;
    unsigned count{};
    const bool block=f.mask&&mem::Read(list+0x49c0,count)&&DirectedPatient<mem::Handle>(count,[&](unsigned i,auto& role,auto& actor){
        const Ptr row=list+static_cast<Ptr>(i)*0x1270;
        return mem::Read(row+0x1260,role)&&mem::Read(row+0x140,actor);
    },[&](const auto& h){return IsPatient(f,h);},[&](const auto& h){return Hostile(f,mem::Resolve(h));});
    if(block)++movesPrevented;
    SetLastError(error);return block;
}
inline bool Verify(Ptr base){
    for(const auto& p:{Hidden,Single,BulkObserver,Bulk,Selected,Melee,NamedGetter,InvisibleFlag,RawMelee,RawTarget,StrafePoses,ForcedCaller,ForcedSetter})
        if(!enemies::Matches(base,p))return false;
    return tw_player_locator::MatchImagePointers(base,[&](Ptr image){
        Ptr raw{},target{};
        return mem::Read(base+r20_off_guard::InfectedTable+0x1480,raw)&&raw==image+RawTarget.rva&&
               mem::Read(base+r20_off_guard::InfectedTable+0x1490,target)&&target==image+Selected.rva;
    });
}
template<class Hook>bool Prepare(Hook hook){
    return hook(Hidden.rva,&HiddenHook,stockHidden)&&hook(Single.rva,&SingleHook,stockSingle)&&
        hook(Selected.rva,&SelectedHook,stockSelected)&&hook(Melee.rva,&MeleeHook,stockMelee);
}
inline std::string Json(){
    std::ostringstream o;o<<"{\"downedNoTarget\":"<<std::boolalpha<<coop_revive_health::downedNoTarget.load()
        <<",\"nativeContactsRefused\":"<<coop_revive_health::nativePatientContacts
        <<",\"playerResponsesRefused\":"<<coop_revive_health::patientResponses
        <<",\"signedContactsRefused\":"<<coop_revive_health::signedPatientContacts
        <<",\"patientSeats\":"<<active.load()<<",\"npcSightSkips\":"<<sightExcluded
        <<",\"targetResultsReleased\":"<<selectedReleased<<",\"committedStrafePoseTargetsKept\":"<<strafePoseTargetsKept
        <<",\"unverifiedRawTargetsKept\":"<<unverifiedRawTargetsKept<<",\"meleeCacheResultsReleased\":"<<meleeReleased
        <<",\"newPatientMovesBlocked\":"<<movesPrevented<<",\"patientPreferencesCleared\":"<<preferencesCleared
        <<",\"confirmedPatientPursuits\":"<<pursuitTargetsSeen<<",\"standingTargetRedirects\":"<<standingRedirects
        <<",\"patientPursuitClears\":"<<forcedClears<<",\"activePatientAttacksAborted\":"<<attacksAborted
        <<",\"patientReplaysRetired\":"<<staleReplays<<'}';return o.str();
}
}
