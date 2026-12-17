#pragma once
#include "grapple_rescue_input.hpp"
#include "rescue_successors_native.hpp"
#include "bystander_performers.hpp"
#include "tw_player_dodge_root.hpp"

namespace standalone::grapple_rescue {
using Action=victim_roots::Action;

inline bool GrabRoles(const Cast& cast,const Action& action){
    std::array<mem::Handle,4> h{};
    return action.instance&&mem::Read(action.instance+0x1108,h)&&SameActor(h[0],cast.actor[2].handle)&&
        SameActor(h[1],cast.actor[1].handle)&&victim_roots::NoActor(h[2])&&victim_roots::NoActor(h[3]);
}
inline bool RoleAction(const Cast& c,unsigned i,const Action& a,const Move& m,Id& clip){
    const unsigned slot=i==2?1:0;
    if(!a.instance||!(i==0?(a.name==m.sync||a.name==m.entry):i==1?a.name==m.victim:a.name==m.sync))return false;
    const auto def=tw_player_dodge_root::CurrentDefinition(a);std::array<mem::Handle,4> handles{};
    const auto expected=i==0&&a.name==m.entry?m.intro:m.clips[i];
    return mem::Read(a.instance+0x1108,handles)&&SameActor(handles[slot],c.actor[i].handle)&&
        (i!=1||(SameActor(handles[1],c.actor[2].handle)&&!handles[2].slot&&!handles[2].generation&&!handles[3].slot&&!handles[3].generation))&&
        (a.name!=m.sync||(SameActor(handles[0],c.actor[0].handle)&&SameActor(handles[1],c.actor[2].handle)))&&
        bystander::DefinitionTrack(def,slot,clip)==bystander::TrackState::Authored&&clip==expected;
}
template<class Clock,class Controller,class Launch>
inline void RetryVictimSolo(Clock clockNow,Controller controller,Launch launch){
    const auto retry=successors::victimRetry.exchange({});
    if(!retry)return;
    // A constructor can publish during this script tick, after its initial clock read.
    const Id now=clockNow();
    const auto& reservation=retry->owner;
    if(victimSync.load()!=reservation||!reservation||now<retry->requested||now-retry->requested>150){
        successors::records.VictimPresentation(retry->event.serial,"rejected selection no longer current",retry->source.move);return;
    }
    auto move=reservation->id.grab.Stock(reservation->family);
    move.entry=reservation->Entry();move.victim=retry->source.move;move.clips[1]=retry->victimClip;
    const auto& cast=reservation->cast;
    const auto current=controller(cast);
    Id clip{};
    if(!retry->CurrentSource()||!current||
       (current->instance&&!RoleAction(cast,1,*current,move,clip)&&
        (!reservation->struggle.Matches(*current)||!GrabRoles(cast,*current)))){
        successors::records.VictimPresentation(retry->event.serial,"intro or saved-player struggle changed",move.victim);return;
    }
    launch(*retry,move,retry->event.serial,retry->requested+150);
}
}
