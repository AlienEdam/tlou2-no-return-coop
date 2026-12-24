#pragma once
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <span>
#include <string>
#include <vector>
#include "roots.hpp"
#include "enemy_death_presentation.hpp"
#include "ordinary_animation.hpp"
#include "ordinary_binding.hpp"
#include "dog_presentation.hpp"

namespace standalone::r97_commands {
struct Actor{
    r97_roots::Key key{};
    std::uintptr_t actor{};
    std::uint64_t id{},look{};
    std::uint32_t generation{};
    bool human{},ownedHere{};
    std::uint64_t peerId{};
    enemy_death::Room room{};std::uint64_t deathEpoch{};
    bool ordinaryTwin{};
    bool waitForPeer{};
    std::uintptr_t nativeHandle{};
    ordinary_binding::Ticket admission{};
    bool humanAiHandoff{};
    dog::Token dog{};
};
struct Participant {
    std::uint64_t id{};std::uintptr_t actor{};std::uint32_t generation{};
    explicit operator bool()const{return id&&actor&&generation;}
    bool operator==(const Participant&)const=default;
};
struct Phase {
    r97_roots::Key key{};
    std::uint64_t name{},hostId{},guestId{};
    std::uintptr_t actor{};
    std::uint32_t generation{};
    bool host{};
    Participant player{};
    bool operator==(const Phase&) const=default;
    bool Matches(const Actor& a,bool localHost)const{
        return !a.dog&&key.episode&&name&&hostId&&guestId&&actor&&generation&&host==localHost&&
               key.scope==a.key.scope&&key.spawner==a.key.spawner&&key.occurrence==a.key.occurrence&&
               actor==a.actor&&generation==a.generation&&
               (host?hostId:guestId)==a.id&&(host?guestId:hostId)==a.peerId;
    }
};
struct Record{
    std::uint64_t spawner{};
    std::uint16_t ordinal{};
    std::uint32_t sequence{},captureUs{};
    std::vector<std::uint8_t> payload;
    std::uint64_t completed{},episode{},name{},hostId{},guestId{};
    std::uint32_t rootUs{};
    r97_roots::Pose root{};
    bool playerRelative{};
};
inline bool ValidRoot(const r97_roots::Pose& root){
    for(float x:root.position)if(!std::isfinite(x)||std::fabs(x)>100000.f)return false;
    float norm{};for(float x:root.rotation){if(!std::isfinite(x))return false;norm+=x*x;}
    return norm>.98f&&norm<1.02f;
}
inline bool SameWindow(const Record& r,const Phase& p){
    return r.episode&&r.episode==p.key.episode&&r.name==p.name&&r.hostId==p.hostId&&r.guestId==p.guestId&&
           r.spawner==p.key.spawner&&r.ordinal==p.key.occurrence;
}
inline bool CloseTimestamps(std::uint32_t a,std::uint32_t b){
    return a-b<=150000u||b-a<=150000u;
}
inline std::uint64_t Fingerprint(std::span<const std::uint8_t> payload){
    std::uint64_t hash=0xcbf29ce484222325ULL;
    for(auto x:payload)hash=(hash^x)*0x100000001b3ULL;
    return hash;
}
std::uint64_t PlayerWatch(std::uintptr_t actor);
void PresentedPlayerRoot(std::uint64_t watch,std::uintptr_t actor,std::uint32_t generation,std::uint64_t sourceUs,std::uint64_t now,
                         const r97_roots::Pose& actual);
void NotePhaseRoot(const Phase& phase,const r97_roots::Pose& root,std::uint32_t capturedUs,std::uint64_t now,bool playerRelative=false);
struct PairDraw {r97_roots::Pose player{},victim{};std::uint64_t sourceUs{};};
bool AlignedVictim(const Phase& phase,const r97_roots::Draw& draw,std::uint64_t now,PairDraw& result);
void NoteAlignedDraw();
unsigned ReceiverSkeleton(std::uintptr_t actor);
dog::Rig ReceiverRig(std::uintptr_t actor);
bool OwnsThrownStunJob(unsigned slot,std::uintptr_t actor,std::uint64_t binding);
bool Install(std::uintptr_t game);
enum class Arrival { Refused,Buffered,Stored };
constexpr std::uint64_t EarlyMs=200;
void RejectEpisode(std::uint64_t scope,std::uint64_t episode);
Arrival ReceiveAuthenticated(std::uint64_t scope,const Record& record,const Phase& phase,std::uint64_t now);
void EnableDeathPresentation(std::uintptr_t base,bool ordinary);
std::uint64_t DeathBinding(const Actor& body,std::uint64_t now);
void SetActors(std::span<const Actor> actors,bool host,std::uint64_t scope,std::uint64_t now,Participant player={},
               std::span<const ordinary_animation::Slot> roster={},const char* unavailable=nullptr);
// The guest AI owns a human while its body is played locally, and also while the
// host's pose is still drawn during the AI handoff. Neither has an ordinary
// playback slot. A signed discharge must not wait for the handoff to finish.
inline bool HumanWithoutSlot(std::span<const ordinary_animation::Slot> roster,std::span<const Actor> actors,
                             std::uint64_t scope,std::uint64_t spawner,std::uint16_t ordinal,bool* handoff=nullptr){
    if(handoff)*handoff=false;
    for(const auto& row:roster)if(row.spawner==spawner&&row.ordinal==ordinal){
        if(row.state.life==ordinary_animation::Life::Local)return true;
        break;
    }
    for(const auto& a:actors)if(a.human&&a.humanAiHandoff&&a.key.scope==scope&&a.key.spawner==spawner&&a.key.occurrence==ordinal){
        if(handoff)*handoff=true;
        return true;
    }
    return false;
}
bool LocalHumanOwner(std::uint64_t scope,std::uint64_t spawner,std::uint16_t ordinal,std::uint64_t now,bool* handoff=nullptr);
unsigned OrdinaryFrameActors(std::uint64_t scope,std::span<Actor> out);
void Refresh(std::uint64_t scope,std::uint64_t now,const Phase& phase={},bool traceHostRetirement=false);
bool Take(unsigned slot,std::uint64_t scope,std::uint64_t nowUs,Record& record,const Phase* current=nullptr,
          const enemy_death::Room* transportRoom=nullptr);
bool Store(std::uint64_t scope,const Record& record,const Phase& phase={});
void Sent(const Record& record);
std::uint64_t SenderBinding(unsigned slot,std::uint64_t scope,const enemy_death::Room& room,const Phase& phase);
void RefreshSendTable(unsigned slot);
bool Drawn(r97_roots::Key key,std::uintptr_t actor,std::uint64_t id,std::uint32_t generation,std::uint64_t now,r97_roots::Draw& out);
std::uint64_t StoredLists();
using NativeVictimPose=bool(*)(const r97_roots::Key&,std::uintptr_t,std::uint64_t,std::uint64_t,std::uint32_t,bool);
inline std::atomic<NativeVictimPose> nativeVictimPose{};
using EvaluatedVictim=void(*)(const r97_roots::Key&,std::uintptr_t,std::uint64_t,std::uint64_t,std::uint32_t,bool);
inline std::atomic<EvaluatedVictim> evaluatedVictim{};
struct InfectedPoseWindow {
    std::uint64_t binding{}, completed{};
    std::uint32_t skeleton{}, hierarchy{}, sourceUs{};
    std::uint64_t meleeHandbackAt{};
    explicit operator bool() const { return binding!=0; }
    bool operator==(const InfectedPoseWindow&) const=default;
};
InfectedPoseWindow InfectedPoseFor(std::uint64_t scope,std::uintptr_t actor,std::uint64_t id,std::uint64_t peer,
                                   std::uint32_t generation,bool publisher,std::uint64_t now);
std::string Status();
}
