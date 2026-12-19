// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "replica_bound_frame.hpp"
#include "rescue_alignment.hpp"
#include "playback_options.hpp"
#include "player_traversal.hpp"
#include "tw_player_paired.hpp"
#include "tw_player_dodge_root.hpp"
#include "tw_player_dodge_world.hpp"
#include "player_dodge_placements.hpp"
#include "lib/join-run/shared.hpp"
#include "players.hpp"

namespace standalone::tw_player_root_owner {
namespace commit=tw_player_root_commit;
namespace mem=native_join::native;
using native_join::Body;
using Id=std::uint64_t;
using Pin=tw_player_locator::Pin;

// Per-class character-is-dead? and the concrete down-state component getter.
inline constexpr Pin CharacterDead{"playable character death predicate",0xb0dde0,0x6f,0x5844f7cca36c3d4bULL};
inline constexpr Pin DownState{"playable down-state health accessor",0x90a110,8,0xd68b8de0b387fd44ULL};
inline constexpr std::uintptr_t HealthTable=0x2fc1050;
inline constexpr Pin LifePins[]{CharacterDead,DownState,
    {"component death compares signed health with zero",0x1feca60,0x17,0xcc16436e6599df0dULL},
    {"current health reads base and caps it at maximum",0x1fec030,0x2d,0x7bc525079140e18bULL},
    {"maximum health sums the three components",0x1fec2c0,10,0xf97e1b226db3544cULL}
};
inline bool HealthSlots(std::uintptr_t base,std::uintptr_t pointers){
    constexpr tw_player_locator::Slot slots[]{
        {tw_player_locator::PlayerVtable+0xce0,CharacterDead.rva},{tw_player_locator::PlayerVtable+0x1178,DownState.rva},
        {HealthTable+0x28,0x1feca60},{HealthTable+0xb8,0x1fec030},{HealthTable+0xc8,0x1fec2c0}
    };
    for(const auto& item:slots){
        std::uintptr_t entry{};
        if(!mem::Read(base+item.offset,entry)||entry!=pointers+item.rva)return false;
    }
    return true;
}
inline bool Verify(Id base){
    if(!base||!tw_player_paired::Verify(base))return false;
    for(const auto& pin:LifePins)if(!tw_player_inputs::detail::Matches(base,pin))return false;
    for(const auto& pin:tw_player_dodge_root::DefinitionPins)if(!tw_player_inputs::detail::Matches(base,pin))return false;
    return tw_player_locator::MatchImagePointers(base,[base](auto pointers){return HealthSlots(base,pointers);});
}
struct Health {
    std::array<std::uintptr_t,2> component{};
    bool operator==(const Health&)const=default;
};
inline bool PositiveHealth(std::uintptr_t object,std::uintptr_t& component){
    std::uintptr_t vt{};
    std::int32_t integer{};
    std::array<std::int32_t,3> parts{};
    if(!mem::Read(object,component)||!component||!mem::Read(component,vt)||vt!=mem::game+HealthTable||
       !mem::Read(component+0x40,integer)||integer<=0||!mem::Read(component+0x4c,parts))return false;
    const std::int64_t maximum=static_cast<std::int64_t>(parts[0])+parts[1]+parts[2];
    return maximum>0&&maximum<=INT32_MAX;
}
inline bool HasLife(std::uintptr_t actor,Health& state){
    const bool main=PositiveHealth(actor+0x610,state.component[0]);
    const bool down=PositiveHealth(actor+0x2010,state.component[1]);
    return main||down;
}
inline bool NativeAlive(std::uintptr_t actor){
    using IsDead=bool(__fastcall*)(std::uintptr_t);
    __try{return !reinterpret_cast<IsDead>(mem::game+CharacterDead.rva)(actor);}
    __except(NR_FREEZE_FILTER(192, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool AliveAtFrame(std::uintptr_t actor,mem::Handle expected){
    std::uintptr_t table{};
    return actor&&mem::Resolve(expected)==actor&&mem::Read(actor,table)&&table==mem::game+tw_player_locator::PlayerVtable&&
           NativeAlive(actor)&&mem::Resolve(expected)==actor;
}
enum class RootMode {Blocked,Ordinary,ContextualDodge,CoverImpact,KnifeImpact,Traversal,Owner};
struct RootAccess {
    RootMode mode{RootMode::Blocked};
    Id epoch{};
    tw_player_dodge_root::Episode dodge{};
    bool afterImpactDeath{};
    player_traversal::Witness traversal{};
    bool operator==(const RootAccess&)const=default;
    template<class Fn> void ApplyOrdinary(Fn&& fn)const{if(mode==RootMode::Ordinary)fn();}
};
using PartnerImpactReader=RootAccess(*)(std::uintptr_t,Id,Id,bool) noexcept;
inline std::atomic<PartnerImpactReader> readPartnerImpact{};
inline std::atomic<Id> coverImpactPlacements{},knifeImpactPlacements{},afterDeathImpactPlacements{};
struct Target {
    Id serial{},expires{},look{};
    std::uintptr_t actor{};
    mem::Handle local{},partner{};
    Health life{};
    commit::Frame frame{};
    RootAccess access{};
    std::uint32_t lowerSeq{},upperSeq{};
};
inline std::atomic<std::uintptr_t> passActor{};
inline Target target{};
// Both fields and the target share the commit lock. The local attempt can be
// observed on two different connections; the session serial fences old frames.
inline Id activeTicket{},activeSession{};
inline std::atomic<Id> sessionForDodge{},dodgePlacements{};
inline Id Session(Id ticket){
    Id session{};
    commit::Change([&]{
        target={};passActor.store(0,std::memory_order_release);activeTicket=ticket;session=++activeSession;
        sessionForDodge.store(ticket?session:0,std::memory_order_release);
    });
    return session;
}
inline bool MatchesSession(Id ticket,Id session){
    return ticket&&session&&ticket==activeTicket&&session==activeSession;
}
inline std::atomic<Id> published{},rejected{},expired{};
inline bool Fresh(Id now,Id received){
    return received&&now>=received&&now-received<=native_join::ReplicaReportMs;
}
inline void Release(){commit::Change([]{target={};passActor.store(0,std::memory_order_release);});}
// The last accepted placement stays in force through the next observation.
// Revoke it before starting a new SET, or as we leave an ineligible frame.
class PreviousPlacement {
    bool pending_=true;
public:
    PreviousPlacement()=default;
    PreviousPlacement(const PreviousPlacement&)=delete;
    PreviousPlacement& operator=(const PreviousPlacement&)=delete;
    void Retire(){if(pending_){Release();pending_=false;}}
    ~PreviousPlacement(){Retire();}
};
inline bool StillOrdinary(std::uintptr_t actor,Id now){
    return !r97_players::Held(actor,now)&&tw_player_paired::Ordinary(actor);
}
inline RootAccess LegacyAccess(std::uintptr_t actor,Id now,bool newFrame,player_traversal::Gate* refusal){
    using Gate=player_traversal::Gate;
    auto blocked=[&](Gate reason){if(refusal)*refusal=reason;return RootAccess{};};
    if(r97_players::NonDodgeHeld(actor,now)){tw_player_dodge_world::Clear();return blocked(Gate::SignedHold);}
    const bool held=r97_players::Held(actor,now);
    tw_player_dodge_root::Episode dodge{};
    const auto session=sessionForDodge.load(std::memory_order_acquire);
    if(session){
        const auto read=readPartnerImpact.load(std::memory_order_acquire);
        const auto contact=read?read(actor,now,session,held):RootAccess{};
        if(contact.epoch){
            commit::Parent parent{};
            if(mem::Read(actor+0x100,parent)&&commit::Unparented(parent))
                return contact;
            return blocked(Gate::Parent);
        }
    }
    auto epoch=tw_player_dodge_root::Current(actor,now,session,&dodge);
    Gate reason=held?Gate::Held:Gate::Unverified;
    if(!held&&(!epoch||dodge.participants!=tw_player_dodge_root::Participants::IndependentSolo)){
        const auto state=tw_player_paired::Classify(mem::game,actor);
        if(state==tw_player_paired::State::Ordinary)return {RootMode::Ordinary,0};
        if(state==tw_player_paired::State::Paired)reason=Gate::Paired;
        epoch=0;
    }
    if(!epoch)epoch=tw_player_dodge_world::Current(actor,now,session,dodge,newFrame);
    commit::Parent parent{};
    if(!epoch)return blocked(reason);
    if(!mem::Read(actor+0x100,parent)||!commit::Unparented(parent)){
        if(dodge.participants==tw_player_dodge_root::Participants::OwnerWorld)
            tw_player_dodge_world::Revoke(epoch,tw_player_dodge_world::Gate::Attachment);
        else tw_player_dodge_world::ParentChanged(actor,session,dodge);
        return blocked(Gate::Parent);
    }
    return {RootMode::ContextualDodge,epoch,dodge};
}
// Only the locator may use a positively identified solo non-PlayerRow. The ordinary
// animation path and all signed root owners retain their original eligibility checks.
inline RootAccess WithTraversal(std::uintptr_t actor,Id now,RootAccess legacy,player_traversal::Gate reason,
        const player_traversal::Witness& witness,player_traversal::Gate* outcome=nullptr){
    namespace tr=player_traversal;
    auto decline=[&](tr::Gate gate){if(outcome)*outcome=gate;return RootAccess{};};
    if(tr::mode.load(std::memory_order_relaxed)!=tr::Mode::Owner||!witness.signal)return legacy;
    if(legacy.mode!=RootMode::Ordinary&&legacy.mode!=RootMode::Blocked)return legacy;
    if(legacy.mode==RootMode::Blocked&&reason!=tr::Gate::Unverified)return legacy;
    if(!witness.Fresh(actor,now))return decline(tr::Gate::Stale);
    if(!witness.signal.solo||r97_players::ExclusiveFrame(actor)||r97_players::NonDodgeHeld(actor,now))
        return decline(tr::Gate::SignedHold);
    if(r97_players::Held(actor,now))return decline(tr::Gate::Held);
    const auto state=tw_player_paired::Classify(mem::game,actor,true);
    if(state!=tw_player_paired::State::Ordinary)
        return decline(state==tw_player_paired::State::Paired?tr::Gate::Paired:tr::Gate::Unverified);
    commit::Parent parent{};
    if(!mem::Read(actor+0x100,parent)||!commit::Unparented(parent))return decline(tr::Gate::Parent);
    if(legacy.mode==RootMode::Blocked)legacy.mode=RootMode::Traversal;
    legacy.traversal=witness;
    if(outcome)*outcome=tr::Gate::Ordinary;
    return legacy;
}
inline bool OwnerMayPlace(player_traversal::Gate gate,bool referenceSelected,bool referenceOwns){
    using G=player_traversal::Gate;
    return !referenceOwns&&(referenceSelected||(gate!=G::SignedHold&&gate!=G::Paired));
}
enum class PartnerWriter {Legacy, Owner, Reference};
inline PartnerWriter ChooseWriter(bool owner,bool referenceSelected,bool referenceOwns,player_traversal::Gate gate){
    if(referenceOwns)return PartnerWriter::Reference;
    return owner&&OwnerMayPlace(gate,referenceSelected,false)?PartnerWriter::Owner:PartnerWriter::Legacy;
}
inline std::array<std::atomic<Id>,std::size(player_traversal::Gates)> ownerFrames{},ownerSubmitted{},ownerReadBack{};
inline std::atomic<Id> referenceYields{},nativePairYields{},cachedOwnerFrames{};
inline RootAccess GeneralAccess(std::uintptr_t actor,Id now,RootAccess legacy,player_traversal::Gate gate,player_traversal::Gate* finalGate=nullptr){
    using G=player_traversal::Gate;
    const bool reference=playback_options::reference.load();
    if(!reference&&(gate==G::Held||gate==G::Parent)&&tw_player_paired::Classify(mem::game,actor,true)==tw_player_paired::State::Paired)
        gate=G::Paired;
    if(finalGate)*finalGate=gate;
    const auto writer=ChooseWriter(true,reference,playback_options::Holds(actor,now),gate);
    if(rescue_alignment::Watching()){
        rescue_alignment::Row row("writer selection",3,writer==PartnerWriter::Reference?"reference":player_traversal::Gates[static_cast<unsigned>(gate)]);
        row.detail=static_cast<unsigned>(writer);row.op=rescue_alignment::currentOp;rescue_alignment::journal.Add(row,actor,false,true);
    }
    if(writer==PartnerWriter::Reference)return {};
    if(writer==PartnerWriter::Legacy)return legacy;
    if(legacy.mode==RootMode::Blocked)legacy.mode=RootMode::Owner;
    return legacy;
}
inline RootAccess Access(std::uintptr_t actor,Id now,bool newFrame=false,player_traversal::Gate* refusal=nullptr,
        const player_traversal::Witness& witness={}){
    auto reason=player_traversal::Gate::Unverified;
    const auto legacy=LegacyAccess(actor,now,newFrame,&reason);
    if(refusal)*refusal=reason;
    if(playback_options::ownerRoot.load(std::memory_order_relaxed))return GeneralAccess(actor,now,legacy,reason,refusal);
    if(playback_options::Holds(actor,now)){
        if(rescue_alignment::Watching()){
            rescue_alignment::Row row("permission refusal",3,"reference held");row.op=rescue_alignment::currentOp;
            rescue_alignment::journal.Add(row,actor,false,true);
        }
        return {};
    }
    return WithTraversal(actor,now,legacy,reason,witness,refusal);
}
inline bool StillPermitted(std::uintptr_t actor,Id now,const RootAccess& access){
    auto reason=player_traversal::Gate::Unverified;
    const auto live=Access(actor,now,false,&reason,access.traversal);
    // The world-space setter itself can take a copy off a parent. Finish its admitted
    // write when that is the only state transition. Signed and special roles still recheck exactly.
    const bool allowed=live==access||(playback_options::ownerRoot&&access.mode==RootMode::Owner&&live.mode==RootMode::Ordinary);
    if(rescue_alignment::Watching()){
        rescue_alignment::Row row("permission recheck",3,allowed?"allowed":live.mode==access.mode?"access identity changed":
            live.mode==RootMode::Blocked?player_traversal::Gates[static_cast<unsigned>(reason)]:"root mode changed");
        row.detail=static_cast<unsigned>(live.mode);row.sequence=static_cast<unsigned>(access.mode);
        row.op=rescue_alignment::currentOp;rescue_alignment::journal.Add(row,actor,false,true);
    }
    return allowed;
}
inline RootMode Mode(std::uintptr_t actor,Id now){return Access(actor,now).mode;}
inline bool __fastcall Select(std::uintptr_t actor,std::uint32_t generation,commit::Selection& selected) noexcept{
    // Called with the adapter's nonblocking reader lock inside the stock cache update.
    // Only direct memory reads and atomics belong here. Never call a game method.
    const auto& current=target;
    const auto reject=[](unsigned why){commit::selectionReason=why;return false;};
    if(!current.serial)return reject(1);
    if(current.actor!=actor)return reject(2);
    if(current.partner.generation!=generation)return reject(3);
    const auto now=GetTickCount64();
    if(now>current.expires){++expired;return reject(4);}
    Health live{};
    std::uint64_t look{},pending{};std::uint8_t changing{};
    if(!native_join::shared.actorAllowed.load(std::memory_order_acquire))return reject(5);
    if(current.local==current.partner)return reject(6);
    if(mem::Seat(1)!=current.partner)return reject(7);
    if(mem::Seat(0)!=current.local)return reject(8);
    if(mem::Resolve(current.partner)!=actor)return reject(9);
    if(!mem::Resolve(current.local)||mem::Resolve(current.local)==actor)return reject(10);
    if(!StillPermitted(actor,now,current.access))return reject(11);
    if(!mem::Read(actor+0x180,look)||look!=current.look)return reject(12);
    if(!mem::Read(actor+0x5230,pending)||pending)return reject(13);
    if(!mem::Read(actor+0x5239,changing)||changing)return reject(14);
    if(!HasLife(actor,live)||live!=current.life)return reject(15);
    selected={current.serial,current.frame,current.lowerSeq,current.upperSeq};return true;
}
inline bool Publish(Id ticket,Id session,Id serial,Id now,Id received,Id look,std::uintptr_t actor,mem::Handle local,
                    mem::Handle partner,const Health& life,const Body& desired,RootAccess access={RootMode::Ordinary,0},std::uint32_t lower=0,std::uint32_t upper=0){
    if(!root_write::Current(root_write::Writer::PartnerCache,actor&&mem::Resolve(partner)==actor,actor)||!Fresh(now,received)||!serial||!look||access.mode==RootMode::Blocked||!StillPermitted(actor,now,access))return false;
    Target update{serial,received+native_join::ReplicaReportMs,look,actor,local,partner,life,{},access,lower,upper};
    if(!commit::ReadAccepted(actor,desired,update.frame)){++rejected;return false;}
    bool admitted=false;
    commit::Change([&]{
        if(MatchesSession(ticket,session)&&native_join::shared.actorAllowed.load()&&local!=partner&&mem::Seat(0)==local&&
           mem::Resolve(partner)==actor&&mem::Seat(1)==partner){
            target=update;passActor.store(actor,std::memory_order_release);++published;admitted=true;
            if(access.mode==RootMode::CoverImpact)++coverImpactPlacements;
            if(access.mode==RootMode::KnifeImpact)++knifeImpactPlacements;
            if(access.afterImpactDeath)++afterDeathImpactPlacements;
            if(access.mode==RootMode::ContextualDodge){
                ++dodgePlacements;
                player_dodge_placements::Note(session,access.dodge,now,update.frame.local);
            }
        }
    });
    return admitted;
}
inline std::string Status(){
    std::string states="[";
    for(unsigned i=0;i<ownerFrames.size();++i){
        if(i)states+=",";
        states+="{\"state\":\""+std::string(player_traversal::Gates[i])+"\",\"frames\":"+std::to_string(ownerFrames[i].load())+
            ",\"submitted\":"+std::to_string(ownerSubmitted[i].load())+",\"readBack\":"+std::to_string(ownerReadBack[i].load())+"}";
    }
    return "{\"rootWriteRefusals\":"+root_write::Status()+",\"preJobBoundFrames\":"+replica_bound_frame::Status()+",\"partnerRoot\":\""+std::string(playback_options::ownerRoot?"owner":"legacy")+"\",\"ownerStates\":"+states+
        "],\"referenceYields\":"+std::to_string(referenceYields.load())+",\"nativePairYields\":"+std::to_string(nativePairYields.load())+
        ",\"cachedOwnerFrames\":"+std::to_string(cachedOwnerFrames.load())+",\"admittedFrames\":"+std::to_string(published.load())+",\"admissionReadbackMisses\":"+std::to_string(rejected.load())+
        ",\"nativeCorrections\":"+std::to_string(commit::corrected.load())+",\"nativeAlreadyMatched\":"+std::to_string(commit::same.load())+
        ",\"repairedInvalidCacheInputs\":"+std::to_string(commit::repairedInvalid.load())+
        ",\"cacheBlockedBinding\":"+std::to_string(commit::blockedCacheBinding.load())+
        ",\"cacheBlockedRead\":"+std::to_string(commit::blockedCacheRead.load())+
        ",\"cacheBlockedParent\":"+std::to_string(commit::blockedCacheParent.load())+
        ",\"cacheBlockedLocal\":"+std::to_string(commit::blockedCacheLocal.load())+
        ",\"foreignParentPasses\":"+std::to_string(commit::foreignParent.load())+",\"staleRechecks\":"+std::to_string(commit::stale.load())+
        ",\"networkSetPasses\":"+std::to_string(commit::ownSet.load())+",\"busyPasses\":"+std::to_string(commit::busy.load())+
        ",\"expiredPasses\":"+std::to_string(expired.load())+",\"contextualDodgeLocatorFrames\":"+std::to_string(dodgePlacements.load())+
        ",\"coverImpactPartnerPlacements\":"+std::to_string(coverImpactPlacements.load())+
        ",\"knifeImpactPartnerPlacements\":"+std::to_string(knifeImpactPlacements.load())+
        ",\"postDeathImpactPartnerPlacements\":"+std::to_string(afterDeathImpactPlacements.load())+
        player_dodge_placements::Status()+tw_player_dodge_world::Status()+"}";
}
}
