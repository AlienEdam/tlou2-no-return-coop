#pragma once
#include "melee_query.hpp"
#include "host_frame_cost.hpp"
#include "paired_body_placement.hpp"
#include <vector>
#include <string_view>

// A decision uses one observation of the two actors and the physical player.
// Playback proofs come from the bound native controllers, never from a move ID alone.
namespace standalone::signed_stage {
using Id=std::uint64_t;
using melee_query::Reading;
using melee_query::FightReadings;
enum class Branch { Wait, Preserve, A, B, C, Expired };
inline const char* Name(Branch b){
    switch(b){
    case Branch::Preserve:return "preserved";
    case Branch::A:return "A";
    case Branch::B:return "B";
    case Branch::C:return "C";
    case Branch::Expired:return "expired";
    default:return "waited";
    }
}
inline bool Start(Branch b){return b==Branch::A||b==Branch::B||b==Branch::C;}
struct Proof {
    bool stable{},playing{},predecessor{},partnerCompatible{},infectedCompatible{},partnerFight{};
};
struct Decision {
    Branch branch{Branch::Wait};
    const char* reason{"awaiting readable controllers"};
    Id actor{};Reading action{};
    const char* physicalRole{};
};
inline bool Names(const Reading& r,Id id){
    return id&&r.valid&&r.move&&(r.attacker==id||r.defender==id);
}
inline bool SameMoveAndRoles(const Reading& a,const Reading& b){
    return a.move==b.move&&a.attacker==b.attacker&&a.defender==b.defender;
}
inline bool Complete(const Reading& r){
    return r.valid&&(r.move?(r.attacker||r.defender):(!r.attacker&&!r.defender));
}
inline Decision Physical(Id actor,const Reading& r,Id physical){
    return {Branch::Preserve,"physical player performing in a stage actor's action",actor,r,
            r.attacker==physical?"attacker":"defender"};
}
inline Decision Decide(const FightReadings& r,const Proof& proof,const char* authority=nullptr){
    if(authority)return {Branch::Preserve,authority};
    if(!r.physical||!r.partner||!r.infected||r.physical==r.partner||r.physical==r.infected||r.partner==r.infected)
        return {Branch::Preserve,"participant identity unavailable or shared"};
    if(Names(r.copy,r.physical))return Physical(r.partner,r.copy,r.physical);
    if(Names(r.enemy,r.physical))return Physical(r.infected,r.enemy,r.physical);
    if(Names(r.local,r.physical)){
        if(Names(r.local,r.partner))return Physical(r.partner,r.local,r.physical);
        if(Names(r.local,r.infected))return Physical(r.infected,r.local,r.physical);
    }
    if(proof.partnerFight&&proof.stable&&Complete(r.copy)&&Complete(r.enemy)&&Complete(r.local)){
        if(proof.playing)return {Branch::A,"signed action already playing"};
        return {Branch::B,"verified partner fight ready for stock transition"};
    }
    // A visible autonomous action is a useful blocker even in an incomplete observation.
    // In particular, a former target or an unrelated physical action cannot preserve it.
    const auto foreign=[&](Id actor){return actor&&actor!=r.partner&&actor!=r.infected;};
    if(r.enemy.valid&&r.enemy.move&&(r.enemy.attacker==r.infected||foreign(r.enemy.attacker)||
       foreign(r.enemy.defender)||!proof.infectedCompatible))
        return {Branch::Wait,"infected native action still active",r.infected,r.enemy};
    if(r.copy.valid&&r.copy.move&&(r.copy.attacker==r.infected||r.copy.defender==r.partner||
       foreign(r.copy.attacker)||foreign(r.copy.defender)||!proof.partnerCompatible))
        return {Branch::Wait,"partner native action still active",r.partner,r.copy};
    if(!Complete(r.copy)||!Complete(r.enemy)||!Complete(r.local)||!proof.stable)return {};
    if(proof.playing)return {Branch::A,"signed action already playing"};
    if(proof.predecessor)return {Branch::B,"verified signed predecessor"};
    return {Branch::C,"clear for guarded native root"};
}
inline Decision PhysicalProof(const Decision& script,const Decision& native,bool linked,bool authoredRole){
    if(native.physicalRole&&(linked||(authoredRole&&script.physicalRole&&script.actor==native.actor&&
       script.action.move==native.action.move&&script.action.attacker==native.action.attacker&&
       script.action.defender==native.action.defender)))return native;
    return {Branch::Wait,"native target has no confirmed physical performer",native.actor,native.action};
}
inline bool InWindow(Id arrival,Id now){return arrival&&now>=arrival&&now-arrival<=500;}
struct Hold {
    Decision blocker{};Id first{},released{};
};
// One record per wire phase. An inventory refusal can follow a successful
// controller check (branch B or C), so capture the effective wait reason too.
struct Admission {
    Id firstWait{},predecessor{},priorPlayed{},released{},firstReady{},firstSolo{},script{},constructor{},returned{};
    Decision blocker{};
    void Release(Id now){
        if(firstWait&&!released&&now>=firstWait)released=now;
    }
    void Block(const Decision& d,const char* reason,Id now,Id prior,Id played){
        if(firstWait)return;
        firstWait=now;predecessor=prior;priorPlayed=played;blocker=d;blocker.reason=reason;
    }
    void Passed(const char* gate,Id now){
        if(firstWait&&blocker.reason&&std::string_view(blocker.reason)==gate)Release(now);
    }
};
struct Trace {
    Admission admission{};
    paired_body::Correction placement{};
    struct Sample {
        FightReadings roles{};
        bool verified{};
        Id playerGeneration{}, enemyGeneration{};
        float horizontal{-1}, rise{-1}, primary{-1}, secondary{-1}, partnerDistance{-1}, physicalDistance{-1};
    };
    Sample first{}, final{};
    bool sampled{};
    void Sampled(const Sample& value){
        if(!sampled)first=value;
        sampled=true;final=value;
    }
    const char* predicate{};
    Id expectedBody{},resolvedBody{},expectedGeneration{},resolvedGeneration{};
    Id previousEpisode{},previousIndex{},previousSerial{},previousMove{};
    int attackMode{-1},playerRole{-1};
    const char* route{},*writer{};
    bool orderChecked{};
    Id receivedPredecessorSerial{},lastReceivedSerial{},lastPlayedSerial{};
    Id skippedEpisode{},skippedIndex{},skippedSerial{};
    Decision last{};
    std::vector<Hold> holds;
    std::vector<std::size_t> openHolds;
    void Read(const FightReadings& r,Id now){
        host_frame::Timer cost(host_frame::Part::Journal192);
        std::erase_if(openHolds,[&](std::size_t index){
            auto& held=holds[index];
            if(!held.blocker.actor)return false;
            const auto& current=held.blocker.actor==r.partner?r.copy:held.blocker.actor==r.infected?r.enemy:r.local;
            if(!Complete(current)||SameMoveAndRoles(current,held.blocker.action))return false;
            held.released=now;
            if(admission.firstWait==held.first&&admission.blocker.actor==held.blocker.actor&&
               (held.blocker.actor==r.partner||held.blocker.actor==r.infected||held.blocker.actor==r.physical)&&
               SameMoveAndRoles(admission.blocker.action,held.blocker.action))admission.Release(now);
            return true;
        });
    }
    void Observe(const Decision& d,Id now){
        last=d;
        if(d.branch!=Branch::Wait)return;
        for(const auto index:openHolds){
            const auto& blocker=holds[index].blocker;
            if(blocker.actor==d.actor&&SameMoveAndRoles(blocker.action,d.action))return;
        }
        openHolds.push_back(holds.size());
        holds.push_back({d,now,0});
    }
};
}
