#pragma once
#include "lib/join-run/native_memory.hpp"

namespace standalone {
// A retiring process may be invisible to Seat() before the engine frees its generation.
template<class Read> bool GenerationGone(native_join::native::Handle h,Read read) {
    if(!h.slot)return true;
    std::uintptr_t object{};std::uint32_t generation{};
    if(!h.generation||(h.slot&7)||!read(h.slot+8,object))return false;
    return !object||(read(object+0x94,generation)&&generation!=h.generation);
}
enum class PartnerAction {Hold,Release,Present};
// R5 paired run: the hideout partner survived into the encounter level with no
// pose until the peer arrived. Its death there sent the retail player-died event,
// which ended the run on both PCs. R6 removes the partner before either PC starts
// travel. Each PC spawns a new one at the peer's own position once both share the
// encounter.
inline PartnerAction PlanPartner(bool owned,bool paired,bool sameAttempt,bool traveling,bool retiring,
                                bool samePlaceReady,bool sameLook) {
    if(owned&&(!paired||!sameAttempt))return PartnerAction::Release;
    if(owned&&traveling)return PartnerAction::Release;
    if(!paired||traveling)return PartnerAction::Hold;
    if(owned&&retiring)return PartnerAction::Release;
    if(!samePlaceReady)return PartnerAction::Hold;
    return owned&&!sameLook?PartnerAction::Release:PartnerAction::Present;
}
// R219 (GOAL 61): the reverse of R5. A partner kept from the encounter into the hideout
// died there 1.5-2.2 s after arrival on both PCs (r217), and retail's buddy check turned
// the won run into "Encounter Failed". Once the statistics page starts, each PC treats the
// encounter as left: it releases its partner and holds until the hideout, where a fresh
// partner is spawned once both PCs share it, exactly as after R6's outbound release.
constexpr bool ReturningFromEncounter(bool encounterScene,std::uint32_t start,std::uint64_t leaving){
    return encounterScene&&start&&start==leaving;
}
// r221 (GOAL 66): fallback when post-flow was missed. A partner placed in an encounter that
// reaches the hideout is released on the first hideout frame, before it can be rebound.
// In r217 that copy died 1.5-2.2 s after arrival and retail failed the won run.
constexpr bool CarriedIntoHub(bool hubScene,bool owned,std::uint32_t ownedStart){
    return hubScene&&owned&&ownedStart!=0;
}
inline bool IsRetainedPartner(native_join::native::Handle owner,native_join::native::Handle partner,
                              native_join::native::Handle localSeat,native_join::native::Handle otherSeat,
                              std::uint32_t index,std::uint64_t expectedLook,std::uint64_t actualLook) {
    return owner.slot&&partner.slot&&owner!=partner&&owner==localSeat&&partner==otherSeat&&
        index==1&&expectedLook&&expectedLook==actualLook;
}
// A PC reports ready for the shared start only after both of these hold. Its pose
// writer is quiet, and the engine has freed the partner it spawned.
constexpr bool ReadyToTravel(bool writesSuspended,bool partnerOwned){return writesSuspended&&!partnerOwned;}
struct Departure {
    enum class Stage {Idle,Draining,Issued,TimedOut};
    Stage stage=Stage::Idle;
    std::uint32_t previous{},seq{},index{},argc{};
    bool reroute{};
    std::uint64_t ticket{},since{},quietFrame=~0ULL;
    unsigned quietFrames{};

    bool Begin(std::uint64_t attempt,std::uint32_t before,std::uint32_t expected,std::uint64_t now,
               std::uint32_t photo,bool branch,std::uint32_t count) {
        if(stage!=Stage::Idle)return false;
        *this={};stage=Stage::Draining;ticket=attempt;previous=before;seq=expected;since=now;
        index=photo;reroute=branch;argc=count;return true;
    }
    std::uint32_t Observe(std::uint32_t current,std::uint64_t now,std::uint64_t frame,bool writesSuspended,bool benchDrained=true) {
        if(stage!=Stage::Draining)return 0;
        // The visit can outlast the normal partner-drain timeout. Never
        // count quiet frames, publish readiness or issue while cleanup waits.
        if(!benchDrained){quietFrame=~0ULL;quietFrames=0;since=now;return 0;}
        if(now<since||now-since>=15000){stage=Stage::TimedOut;return 0;}
        if(!seq&&current!=previous)seq=current;
        if(!writesSuspended){quietFrame=~0ULL;quietFrames=0;}
        else if(quietFrame!=frame){quietFrame=frame;if(quietFrames<2)++quietFrames;}
        return seq&&seq==current&&quietFrames==2?seq:0;
    }
    bool MayIssue(std::uint32_t local,std::uint32_t peer)const {
        return stage==Stage::Draining&&seq&&local==seq&&peer==seq&&quietFrames==2;
    }
};
}
