#pragma once
#include "native_melee_action.hpp"
#include "melee_submission.hpp"
#include <optional>

namespace standalone::r97_melee {
using Id=std::uint64_t;
struct SoloStrike {
    Id clip{},observedAt{},sequence{};
    std::uint32_t step{},context{},previousGeneration{},actionGeneration{},bodyGeneration{};
    bool hasDefender{};
    bool operator==(const SoloStrike&)const=default;
    static constexpr unsigned Bytes=45;
};
}

namespace standalone::victim_roots {
struct SoloEdge {
    using U=std::uint64_t;
    U episode{},serial{},root{},previous{},name{},phase{};
    std::optional<r97_melee::SoloStrike> role{};
    template<class Move> static SoloEdge Read(const Move& m){
        return {m.episode,m.serial,m.phase.index?m.phase.root:m.name,m.phase.previous,m.name,m.phase.index,m.solo};
    }
    bool Same(const SoloEdge& m)const{
        return episode==m.episode&&root==m.root&&previous==m.previous&&name==m.name&&phase==m.phase&&role==m.role;
    }
    bool Before(const SoloEdge& m)const{
        if(!serial||serial>=m.serial||!episode||episode!=m.episode||root!=m.root||name!=m.previous||
           phase+1!=m.phase||!m.role)return false;
        if(!role)return true;
        const auto& next=*m.role;
        return role->bodyGeneration==next.bodyGeneration&&role->actionGeneration==next.previousGeneration&&
            role->sequence==next.sequence&&role->context==next.context&&role->step!=UINT32_MAX&&
            role->step+1==next.step&&role->observedAt<=next.observedAt;
    }
};
enum class SoloResult { Reject, Wait, Repeat, Adopt, Release };
// Only an already verified local action can be the predecessor. A receipt is
// never playback evidence. Serial numbers may skip unrelated channel traffic.
inline SoloResult SoloDecision(const SoloEdge& prior,const Action& action,const SoloEdge& edge,
        bool end,const Action& live,bool available,bool exactRole){
    if(!available||!edge.role||!action.instance||!action.generation||prior.name!=action.name||
       !prior.serial||edge.serial<prior.serial)return SoloResult::Reject;
    if(prior.Same(edge)){
        if(live!=action||!exactRole)return SoloResult::Reject;
        if(end)return edge.serial>prior.serial?SoloResult::Release:SoloResult::Reject;
        return SoloResult::Repeat;
    }
    if(end||!prior.Before(edge)||!action.lineage.Valid())return SoloResult::Reject;
    if(!live.instance||live==action)return SoloResult::Wait;
    if(!live.generation||live.name!=edge.name||!Follows(live.lineage,action.lineage))return SoloResult::Reject;
    return exactRole?SoloResult::Adopt:SoloResult::Reject;
}
struct SoloWindow {
    using U=std::uint64_t;
    SoloEdge edge{};
    U first{},tried{};
    bool pending{},ended{};
    bool Begin(const SoloEdge& next,U seen,U now){
        if(!edge.Same(next)){
            if(edge.serial&&next.serial<=edge.serial)return false;
            edge=next;first=seen;ended=false;
        }else if(ended||next.serial<edge.serial)return false;
        else edge.serial=next.serial;
        pending=false;tried=now;
        return signed_stage::InWindow(first,now);
    }
    void End(const SoloEdge& last){
        if(edge.Same(last)&&last.serial>edge.serial){edge.serial=last.serial;pending=false;ended=true;}
    }
    bool Due(U now)const{return pending&&tried!=now&&signed_stage::InWindow(first,now);}
};
}
