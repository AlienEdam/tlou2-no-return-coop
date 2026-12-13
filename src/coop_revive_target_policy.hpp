#pragma once
#include <cstdint>

namespace standalone::coop_revive_target {
inline constexpr std::uint64_t TargetFreshMs=440;
inline bool Fresh(std::uint64_t sampled,std::uint64_t now){
    return sampled&&now>=sampled&&now-sampled<=TargetFreshMs;
}
// A local hostile can keep a native target before its peer body binds, or after
// the peer body dies. Clearing that local threat needs no remote NPC identity.
template<class View,class Link>
bool LocalThreat(const View& enemy,const Link& room){
    return enemy.key&&enemy.key.run==room.run&&enemy.key.encounter==room.encounter&&
        enemy.alive&&!enemy.killed&&!enemy.friendly;
}
template<class Sight,class Current>
void ClearDownedAwareness(const Sight& sight,unsigned down,Current current){
    for(unsigned seat=0;seat<2;++seat){
        if(!(down&(1u<<seat)))continue;
        const auto entry=sight.Read(seat);
        if(entry.level>=1&&entry.level<=4&&current())sight.Apply(seat,entry,0,false);
    }
}
template<class Sight> void MaskSight(Sight& sight,bool host,unsigned localMask){
    for(unsigned player=0;player!=2;++player){
        const unsigned seat=host?player:1-player;
        if(!(localMask&(1u<<seat)))continue;
        sight.player[player]=0;
        if(sight.target==player)sight.target=0xff;
    }
}
// Raw strafe pose reads require a real body even after gameplay targeting changes.
inline constexpr std::uintptr_t RawTargetReturn=0x4894e2,StrafePoseReturn=0x553b0a;
inline constexpr std::uintptr_t RawTargetOuterOffset=0x40;
enum class HeldResult { Unchanged, Released, KeptForStrafe, KeptForUnknownRawCaller };
template<class ReadOuter>
HeldResult PatientTargetUse(std::uintptr_t base,std::uintptr_t caller,ReadOuter readOuter){
    if(!base||caller!=base+RawTargetReturn)return HeldResult::Released;
    std::uintptr_t outer{};
    if(!readOuter(outer))return HeldResult::KeptForUnknownRawCaller;
    return outer==base+StrafePoseReturn?HeldResult::KeptForStrafe:HeldResult::Released;
}
template<class Handle,class IsPatient,class IsHostile,class Usage>
HeldResult FilterHeld(Handle* stock,Handle* output,IsPatient patient,IsHostile hostile,Usage use){
    if(!output||stock!=output||!output->slot||!output->generation||
       !patient(*output)||!hostile())return HeldResult::Unchanged;
    const auto decision=use();
    if(decision==HeldResult::Released)*output={};
    return decision;
}
// A retained external stock preference may describe another actor. Clear
// only a patient, after rechecking the exact component + ID in the native.
template<class API,class Actor>
bool ClearPatientPreference(API& api,const Actor& npc,const Actor& p1,const Actor& p2,unsigned down){
    std::uintptr_t component{};std::uint64_t selected{};
    if(!down||!api.ReadPreference(npc,component,selected)||!component||!selected)return false;
    if(!((down&1)&&selected==p1.id)&&!((down&2)&&selected==p2.id))return false;
    if(!api.RestorePreference(npc,component,selected,Actor{}))return false;
    std::uintptr_t after{};std::uint64_t readback{};
    return api.ReadPreference(npc,after,readback)&&after==component&&readback==0;
}
template<class Handle,class Read,class Patient,class Hostile>
bool DirectedPatient(unsigned count,Read read,Patient patient,Hostile hostile){
    if(count!=2)return false;
    Handle attacker{},defender{};
    for(unsigned i=0;i<count;++i){
        std::uint8_t role{};Handle who{};
        if(!read(i,role,who)||!who.slot||!who.generation)return false;
        if(role==1&&!attacker.slot)attacker=who;
        else if(role==2&&!defender.slot)defender=who;
        else return false;
    }
    return attacker.slot&&defender.slot&&patient(defender)&&hostile(attacker);
}
// A replay that targeted a patient while down must stay retired when old packets
// arrive after recovery. Episode counters increase independently on each route.
struct RetiredAttack {
    std::uint64_t scope{},localEnemy{},peerEnemy{},last{};
    bool Reject(std::uint64_t room,std::uint64_t local,std::uint64_t peer,std::uint64_t episode,bool patient){
        if(!room||!local||!peer||!episode)return patient;
        if(room!=scope||local!=localEnemy||peer!=peerEnemy)*this={room,local,peer,0};
        if(patient&&episode>last)last=episode;
        return patient||(last&&episode<=last);
    }
};
template<class Handle> bool SameTarget(const Handle& a,const Handle& b){
    return a.slot==b.slot&&a.generation==b.generation;
}
// Only replace a patient or our own previous forced target. A stock script's
// unrelated target takes precedence, including when a patient gets back up.
template<class Handle> bool MayChangeForced(const Handle& live,const Handle& owned,bool liveIsPatient){
    return (!live.slot&&!live.generation)||liveIsPatient||(owned.slot&&SameTarget(live,owned));
}
// Levels 2 through 4 are the native opponent-awareness levels accepted by
// the sight reconciler. Suspicion alone leaves the stock search in control.
inline bool KnownOpponent(unsigned level){return level>=2&&level<=4;}
template<class Sight> bool SignedStanding(const Sight& sight,unsigned seat){
    const unsigned player=1-seat;
    return sight.target==player||KnownOpponent(sight.player[player]);
}
template<class Visible> unsigned StandingSeat(unsigned down,bool eligible,Visible visible){
    if(!eligible||(down!=1&&down!=2))return 2;
    const unsigned seat=down==1?1:0;
    return visible(seat)?seat:2;
}
template<class Attack,class Actors>
bool DirectedLiveAttack(const Attack& attack,std::uint64_t name,std::uint64_t npc,const Actors& actors,unsigned down){
    if(!attack.valid||!name||attack.move!=name||!npc||attack.attacker!=npc)return false;
    for(unsigned i=0;i<2;++i)if((down&(1u<<i))&&actors[i].id&&attack.defender==actors[i].id)return true;
    return false;
}
}
