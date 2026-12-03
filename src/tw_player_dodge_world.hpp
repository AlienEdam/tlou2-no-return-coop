// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "tw_player_dodge_root.hpp"
#include "native-join-run/shared.hpp"

namespace standalone::tw_player_dodge_world {
namespace dodge=tw_player_dodge_root;
namespace mem=native_join::native;
namespace paired=tw_player_paired;
using Id=std::uint64_t;
using Action=victim_roots::Action;

// An independent place on the signed owner's trajectory. Only the observer's
// locator reads this window. Damage, AI, native playback and cancellation
// continue to use their own action and participant proofs.
struct Window {
    Id session{},scope{},episode{},opening{},move{};
    const std::atomic<Id>* currentScope{};
    const std::atomic<bool>* encounterActive{};
    guest_combat::Actor player{},enemy{};
    std::uintptr_t actor{},defender{};
    Action accepted{};
    Action observed{}; // The stock physical getter on this observer's script tick.
    Id serial{};       // Authenticated move serial, independent of the status journal.
    bool operator==(const Window&)const=default;
};
inline Window published{};
inline Id lastEpoch{},expires{};
struct Physical {
    paired::detail::Observation observation{};
    Action action{};std::uintptr_t definition{};
    mem::Handle attacker{},defender{},prior{};
    mem::Handle liveRedirect{};
    bool retiredTarget{};
    bool operator==(const Physical&)const=default;
};
inline Physical permitted{};
inline bool foreignSeen{};
inline mem::Handle priorRedirect{};
inline std::atomic<Id> foreignEpoch{};
enum class Gate : unsigned { Ready,Unverified,Paired,Foreign,Attack,Attachment,Changed,Tracks,Inactive,Count };
enum class End { Active,OwnerEnded,OwnerSuccessor,Expired,BindingLost };
struct Record {
    Id session{},scope{},episode{},serial{},move{},first{},last{};
    std::array<unsigned,static_cast<unsigned>(Gate::Count)> counts{};
    End end{};
};
inline std::array<Record,16> records{};
inline unsigned recordNext{};
inline std::atomic<Id> recordedEpisode{};
inline bool SameWindow(const Window& a,const Window& b){
    return a.session==b.session&&a.scope==b.scope&&a.episode==b.episode&&a.serial==b.serial&&a.move==b.move&&
           a.player==b.player&&a.enemy==b.enemy&&a.actor==b.actor&&a.defender==b.defender;
}
// Called under proofLock. Only records decisions the arbitration already made.
inline void RecordGate(const Window& w,Id now,Gate gate){
    if(!w.episode)return;
    auto* r=&records[(recordNext+records.size()-1)%records.size()];
    if(r->session!=w.session||r->scope!=w.scope||r->episode!=w.episode||r->serial!=w.serial){
        r=&records[recordNext];recordNext=(recordNext+1)%static_cast<unsigned>(records.size());
        *r={w.session,w.scope,w.episode,w.serial,w.move,now,now};
    }
    r->last=now;++r->counts[static_cast<unsigned>(gate)];
}
inline void RecordEnd(Id scope,Id episode,Id now,End reason){
    if(!episode||recordedEpisode.load(std::memory_order_relaxed)!=episode||!TryAcquireSRWLockExclusive(&dodge::proofLock))return;
    auto& r=records[(recordNext+records.size()-1)%records.size()];
    if(r.scope==scope&&r.episode==episode&&r.end==End::Active){
        r.end=reason;r.last=now;recordedEpisode.store(0,std::memory_order_relaxed);
    }
    ReleaseSRWLockExclusive(&dodge::proofLock);
}
inline void Clear(){dodge::worldFrameEpoch.store(0,std::memory_order_release);dodge::worldEpoch.store(0,std::memory_order_release);}
inline Id Revoke(Id epoch,Gate reason,mem::Handle redirect={}){
    // A callback cannot wait for the producer. Preserve the foreign-target
    // veto if the status/offer writer owns the lock at this instant.
    if(reason==Gate::Foreign)foreignEpoch.store(epoch,std::memory_order_release);
    auto expected=epoch;
    const bool invalidated=dodge::worldFrameEpoch.compare_exchange_strong(expected,0,std::memory_order_acq_rel);
    expected=epoch;dodge::worldEpoch.compare_exchange_strong(expected,0,std::memory_order_acq_rel);
    if(invalidated&&
       TryAcquireSRWLockExclusive(&dodge::proofLock)){
        if(lastEpoch==epoch){
            if(reason==Gate::Foreign){foreignSeen=true;priorRedirect=redirect;}
            RecordGate(published,GetTickCount64(),reason);
        }
        ReleaseSRWLockExclusive(&dodge::proofLock);
    }
    return 0;
}
inline void ParentChanged(std::uintptr_t actor,Id session,const dodge::Episode& episode){
    const auto epoch=dodge::worldFrameEpoch.load(std::memory_order_acquire);
    if(!epoch||!TryAcquireSRWLockShared(&dodge::proofLock))return;
    const bool same=lastEpoch==epoch&&published.actor==actor&&published.session==session&&
                    published.scope==episode.scope&&published.episode==episode.number;
    ReleaseSRWLockShared(&dodge::proofLock);
    if(same)Revoke(epoch,Gate::Attachment);
}
inline bool Empty(mem::Handle h){return !h.slot&&!h.generation;}
inline bool Same(mem::Handle a,mem::Handle b){return a.slot&&a.generation&&a.slot==b.slot&&a.generation==b.generation;}
enum class Role { Unknown,Retired,Live };
inline Role HandleRole(mem::Handle h){
    std::uintptr_t occupant{};std::uint32_t generation{};
    if(!h.slot||!h.generation||(h.slot&7)||!mem::Read(h.slot+8,occupant))return Role::Unknown;
    if(!occupant)return Role::Retired;
    if(!mem::Read(occupant+0x94,generation))return Role::Unknown;
    return generation==h.generation?Role::Live:Role::Retired;
}
inline bool Retired(mem::Handle h){return HandleRole(h)==Role::Retired;}
inline bool CurrentActors(const Window& w,std::uintptr_t local){
    return local&&local!=w.actor&&local!=w.defender&&w.actor!=w.defender&&
        mem::Seat(1)==w.player.handle&&w.player.Matches(w.actor)&&w.enemy.Matches(w.defender)&&
        w.currentScope->load()==w.scope&&w.encounterActive->load()&&native_join::shared.actorAllowed.load()&&!mem::Paused();
}
// Some native action controllers retain a target while only the attacker has an
// animation row. An actual partner grab, hit, counter or paired move is different.
inline Gate Observe(const Window& w,Physical& physical){
    auto& o=physical.observation;o=paired::detail::Observe(mem::game,w.actor,true);
    if(o.state==paired::State::Paired)return Gate::Paired;
    if(o.state!=paired::State::Ordinary)return Gate::Unverified;
    if(!o.action.live){
        const mem::Handle h{o.action.slot,o.action.generation};
        return Empty(h)||Retired(h)?Gate::Ready:Gate::Unverified;
    }
    if(o.action.live==w.accepted.instance&&o.action.generation!=w.accepted.generation)return Gate::Changed;
    bool player=false,enemy=false;
    for(const auto& row:o.rows){
        if(!row.address)continue;
        if(!row.process.live){
            const mem::Handle h{row.process.slot,row.process.generation};
            if(!Empty(h)&&!Retired(h))return Gate::Unverified;
        }else if(row.process.live==w.actor&&row.id==w.player.id&&row.process.slot==w.player.handle.slot&&
                 row.process.generation==w.player.handle.generation)player=true;
        else if(row.process.live==w.defender&&row.id==w.enemy.id&&row.process.slot==w.enemy.handle.slot&&
                row.process.generation==w.enemy.handle.generation)enemy=true;
        else return Gate::Foreign;
    }
    std::uintptr_t def{};Id name{};victim_roots::Lineage lineage{};
    if(!mem::Read(o.action.live+0xe90,def)||!def||!mem::Read(def,name)||
       !mem::Read(o.action.live+0xd18,lineage))return Gate::Unverified;
    const Action current{o.action.live,name,lineage,o.action.generation};physical.action=current;physical.definition=def;
    const bool currentDefinition=dodge::CurrentDefinition(current)==def;
    // A script tick has already resolved this exact action with the stock
    // named-action getter. A resource refresh between that tick and render
    // does not change the recorded single-performer layout of a named dodge.
    if(!currentDefinition&&(!player||w.observed!=current||!dodge::MovesPlayer(name)))return Gate::Unverified;
    std::array<std::uintptr_t,3> tracks{};std::uintptr_t expanded{};
    if(!mem::Read(def+0x68,tracks)||!mem::Read(def+0x120,expanded))return Gate::Unverified;
    if(!tracks[0]||tracks[1]||tracks[2]||expanded)return Gate::Tracks;
    std::array<mem::Handle,2> roles{};
    if(!mem::Read(o.action.live+0x1108,roles))return Gate::Unverified;
    roles[0].reserved=roles[1].reserved=0;physical.attacker=roles[0];physical.defender=roles[1];
    if(enemy){
        // The enemy is the only enrolled actor and the definition contains no
        // defender track. Its target can be the partner regardless of bank.
        return !player&&Same(roles[0],w.enemy.handle)&&(Empty(roles[1])||Same(roles[1],w.player.handle)||Retired(roles[1]))?
            Gate::Ready:Gate::Foreign;
    }
    if(!Empty(roles[1])&&!Same(roles[1],w.enemy.handle)){
        const auto role=HandleRole(roles[1]);
        if(role==Role::Unknown)return Gate::Unverified;
        if(role==Role::Live){physical.liveRedirect=roles[1];return Gate::Foreign;}
        physical.retiredTarget=true;
    }
    if((!player&&!Same(roles[0],w.player.handle))||(!Empty(roles[0])&&!Same(roles[0],w.player.handle)))return Gate::Foreign;
    if(Empty(roles[1])||!Same(roles[1],w.enemy.handle)){
        if(!mem::Read(current.instance+0x1128,physical.prior))return Gate::Unverified;
        physical.prior.reserved=0;
        if(!Empty(physical.prior)&&!Same(physical.prior,w.enemy.handle)&&!Retired(physical.prior))return Gate::Foreign;
    }
    // The owner and receiver have different native actions and may select
    // different single-performer branches. World position is still signed
    // by the owner. A genuine local hit, grab, counter or attack owns itself.
    const bool localEvasion=dodge::MovesPlayer(name);
    if(!localEvasion&&(name==r97_melee::DodgeBackCounter||r97_melee::FreeSwingName(name)||
       r97_melee::PlayerMeleeName(name)||r97_melee::StandingGrab(name)||r97_melee::ClickerFrenzy(name)||
       r97_melee::OrdinaryNpcAttack(name)))return Gate::Attack;
    if(!player)return localEvasion&&name==w.move&&current==w.accepted?Gate::Ready:Gate::Unverified;
    // The independent private branch must itself be the currently registered
    // actor returned by the observer's stock query, or the accepted opening.
    return (current==w.observed||(current==w.accepted&&name==w.move)||
            (localEvasion&&currentDefinition&&w.accepted.instance))?Gate::Ready:Gate::Changed;
}
inline void Offer(const Window& window,Id until){
    Physical value{};
    auto reason=Observe(window,value);
    if(!TryAcquireSRWLockExclusive(&dodge::proofLock)){Clear();return;}
    if(!SameWindow(published,window)){foreignSeen=false;priorRedirect={};}
    else if(lastEpoch&&lastEpoch==foreignEpoch.load(std::memory_order_acquire)&&!foreignSeen){
        foreignSeen=true;priorRedirect={};
    }
    if(reason==Gate::Foreign){foreignSeen=true;priorRedirect=value.liveRedirect;}
    if(reason==Gate::Ready&&Same(value.attacker,window.player.handle)&&
       (Same(value.defender,window.enemy.handle)||(value.retiredTarget&&Same(value.defender,priorRedirect)&&
        window.observed.instance&&window.observed==value.action))){
        foreignSeen=false;priorRedirect={};
    }
    if(foreignSeen&&reason==Gate::Ready)reason=Gate::Foreign;
    const bool allow=reason==Gate::Ready;
    RecordGate(window,GetTickCount64(),reason);
    recordedEpisode.store(window.episode,std::memory_order_relaxed);
    if(allow&&(!dodge::worldEpoch.load(std::memory_order_relaxed)||published!=window||value!=permitted))++lastEpoch;
    published=window;permitted=value;expires=until;
    dodge::worldFrameEpoch.store(allow?lastEpoch:0,std::memory_order_release);
    dodge::worldEpoch.store(allow?lastEpoch:0,std::memory_order_release);
    ReleaseSRWLockExclusive(&dodge::proofLock);
}
inline Id Current(std::uintptr_t actor,Id now,Id session,dodge::Episode& episode,bool newFrame=false){
    const auto epoch=dodge::worldFrameEpoch.load(std::memory_order_acquire);
    if(!epoch||!session||!TryAcquireSRWLockShared(&dodge::proofLock))return 0;
    const auto w=published;const auto observed=permitted;
    const bool fresh=epoch==dodge::worldFrameEpoch.load(std::memory_order_relaxed)&&
        w.actor==actor&&w.session==session&&now<expires;
    ReleaseSRWLockShared(&dodge::proofLock);
    if(!fresh)return 0;
    const auto local=mem::Player(0);
    if(!CurrentActors(w,local))return Revoke(epoch,Gate::Inactive);
    Physical first{},second{};
    const auto reason=Observe(w,first);
    if(reason!=Gate::Ready)return Revoke(epoch,reason,first.liveRedirect);
    const auto confirmed=Observe(w,second);
    if(confirmed!=Gate::Ready)return Revoke(epoch,confirmed,second.liveRedirect);
    if(second!=first||mem::Player(0)!=local||!CurrentActors(w,local)||
       dodge::worldFrameEpoch.load(std::memory_order_acquire)!=epoch)return Revoke(epoch,Gate::Changed);
    auto result=epoch;
    if(first!=observed||dodge::worldEpoch.load(std::memory_order_acquire)!=epoch){
        // A previous SET cannot cross a private action/target change. Only a
        // new signed movement frame can issue a different SET from the freshly
        // checked one-body state. A real pair/pause revokes both permissions.
        auto expected=epoch;dodge::worldEpoch.compare_exchange_strong(expected,0,std::memory_order_acq_rel);
        if(!newFrame||!TryAcquireSRWLockExclusive(&dodge::proofLock))return 0;
        if(dodge::worldFrameEpoch.load(std::memory_order_relaxed)!=epoch||foreignSeen||now>=expires){
            ReleaseSRWLockExclusive(&dodge::proofLock);return 0;
        }
        permitted=first;result=++lastEpoch;
        dodge::worldFrameEpoch.store(result,std::memory_order_release);dodge::worldEpoch.store(result,std::memory_order_release);
        ReleaseSRWLockExclusive(&dodge::proofLock);
    }
    episode={w.scope,w.episode,w.move,dodge::Participants::OwnerWorld};
    return result;
}
inline std::string Status(){
    AcquireSRWLockShared(&dodge::proofLock);
    const auto data=records;const auto start=recordNext;
    ReleaseSRWLockShared(&dodge::proofLock);
    std::string out=",\"ownerDodgeWorldDecisions\":[";
    bool any=false;
    for(unsigned i=0;i<data.size();++i){
        const auto& r=data[(start+i)%data.size()];if(!r.episode)continue;
        if(any)out+=',';any=true;
        out+="{\"session\":"+std::to_string(r.session)+",\"scope\":"+std::to_string(r.scope)+",\"episode\":"+
             std::to_string(r.episode)+",\"moveSerial\":"+std::to_string(r.serial)+",\"move\":\""+std::to_string(r.move)+
             "\",\"firstTick\":"+std::to_string(r.first)+",\"lastTick\":"+std::to_string(r.last);
        constexpr const char* names[]{"ready","unverified","paired","foreign","attack","parent","changed","notSingleTrack","inactive"};
        static_assert(std::size(names)==static_cast<unsigned>(Gate::Count));
        for(unsigned k=0;k<r.counts.size();++k)out+=",\""+std::string(names[k])+"\":"+std::to_string(r.counts[k]);
        constexpr const char* ends[]{"active","signed-end","signed-successor","expired","binding-lost"};
        out+=",\"end\":\""+std::string(ends[static_cast<unsigned>(r.end)])+"\"";
        out+='}';
    }
    return out+"]";
}
}
