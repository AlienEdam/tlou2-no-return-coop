#pragma once
#include "bystander_attack_route.hpp"
#include "terminal_tracks.hpp"

namespace standalone::bystander {
inline bool ChainRoles(const melee::Move& m,const melee::NativePair& roles){
    return melee::ValidPerformers(roles,m.name)&&roles.player.role==0&&roles.infected.role==1&&
        !terminal_tracks::Matches({roles.player.clip,roles.infected.clip});
}
inline bool ChainTicket(const melee::Move& m,const Stage& s,bool observerHost){
    if(!m.serial||s.ticket.playerWire!=m.serial||s.target!=SignedTarget(m)||
       s.victim!=1||s.move!=m.name||!s.enemyMove||!s.clips[0]||!s.clips[1]||
       !s.ticket.generation[0]||!s.ticket.generation[1]||terminal_tracks::Matches(s.clips))return false;
    // P1's signed player stream uses the original move form. Its authenticated paired frame
    // supplies the owner allocations. Both observer controllers must still verify the tracks.
    if(!m.performers)return !observerHost;
    const auto& pair=*m.performers;
    return ChainRoles(m,pair)&&pair.infected.move==s.enemyMove&&
        s.clips==std::array<Id,2>{pair.player.clip,pair.infected.clip}&&
        s.ticket.generation==std::array<std::uint32_t,2>{pair.player.generation,pair.infected.generation};
}
// Both native clips keep running. Transport only the motion between the owner's
// measured layer phase and the observer's current phase onto the signed world root.
template<class Curve>
inline std::optional<Pose> ImpactRoleTarget(const MeasuredTerminal& owner,unsigned role,
                                          float local,float seconds,Curve curve){
    if(role>=2||!owner.wire||!owner.render||!ValidPose(owner.world[role])||!Duration(seconds)||
       !(local>=0.f&&local<=1.f)||!(owner.phase[role]>=0.f&&owner.phase[role]<=1.f))return {};
    const float delta=std::abs(local-owner.phase[role])*seconds;
    if(delta>.15f)return {};
    if(delta<=.0167f)return owner.world[role];
    Pose first{},last{},target{};
    if(!curve(owner.phase[role],first)||!curve(local,last)||
       !RoleCalibration{owner.world[role],first,owner.wire}.At(last,target))return {};
    return target;
}
struct ChainEntry {
    Id scope{},handledWire{};
    enum class Decision { Wait, Aligned, Place };
    Decision Select(Id room,Id wire,const MeasuredTerminal& owner,const Roots& shown,
                    float localPhase,float seconds)const{
        if(!room||!wire||(scope==room&&wire<=handledWire)||!Duration(seconds)||
           !(localPhase>=0.f&&localPhase<=1.f)||!(owner.phase[1]>=0.f&&owner.phase[1]<=1.f)||
           std::abs(localPhase-owner.phase[1])*seconds>.0334f||
           !ValidPose(owner.world[1])||!ValidPose(shown[1])||
           !pair_alignment::SamePlayerPose(shown[0],owner.world[0],.09f,.99144486f))return Decision::Wait;
        return pair_alignment::SamePlayerPose(shown[1],owner.world[1],.0144f,.99862953f)?Decision::Aligned:Decision::Place;
    }
    void Handled(Id room,Id wire){scope=room;handledWire=wire;}
};
}
