#pragma once
#include "coop_revive_target.hpp"
#include "victim_roots_native.hpp"
#include "perception_native.hpp"

namespace standalone::coop_revive_target {
struct Pursuit {
    Actor npc{};
    Ptr component{};
    mem::Handle owned{};
    U next{};
    unsigned mask{};
    bool tracking{};
};
inline void ReleasePursuit(Pursuit& p){
    const Ptr body=p.owned.slot?mem::Resolve(p.npc.handle):0;
    Ptr component{};mem::Handle live{};
    if(body&&p.npc.Matches(body)&&mem::Read(body+0x3060,component)&&component&&component==p.component&&
       mem::Read(component+0x20,live)&&SameTarget(live,p.owned)&&SetForced(component,{}))++forcedClears;
    p={};
}
// This runs inside the same stock script callback that sampled the roster.
// The forced-target setter belongs to this NPC, independently of sight records.
template<class Eyes,class Bound,class Visible>
void FollowPursuit(unsigned slot,Pursuit& p,enemies::Game& game,const SeenHostile& enemy,
                   const Eyes& eyes,unsigned down,Bound bound,Visible visible){
    if(!down&&!p.tracking&&!p.owned.slot)return;
    if(p.npc!=enemy.actor)ReleasePursuit(p);
    if(p.mask==down&&p.next&&enemy.sampled<p.next)return;
    p.npc=enemy.actor;p.mask=down;p.next=enemy.sampled+100;
    const auto patientSeat=[&](const mem::Handle& h){
        for(unsigned i=0;i<2;++i)if((down&(1u<<i))&&SameTarget(h,eyes.owners[i].handle))return i;
        return 2u;
    };
    const auto rememberPatient=[&](const mem::Handle& h){
        const unsigned i=patientSeat(h);
        if(i<2)AnchorPose(slot,enemy,eyes.owners[i],i);
        return i<2;
    };
    Ptr component{};mem::Handle forced{};
    if(!bound()){PublishRedirect(slot,{});return;}
    const bool haveForced=mem::Read(enemy.body+0x3060,component)&&component&&mem::Read(component+0x20,forced);
    if(haveForced){
        if(p.component!=component||!SameTarget(p.owned,forced))p.owned={};
        p.component=component;
    }
    bool targeted=rememberPatient(forced),playerOrVacant{};
    if(down){
        mem::Handle selected{},melee{};
        if(StockTarget(stockSelected,enemy.body,selected)){
            playerOrVacant=(!selected.slot&&!selected.generation)||SameTarget(selected,eyes.owners[0].handle)||
                SameTarget(selected,eyes.owners[1].handle);
            if(rememberPatient(selected))targeted=true;
        }
        if(StockTarget(stockMelee,enemy.body,melee)&&rememberPatient(melee))targeted=true;
        victim_roots::Action live{};
        if(victim_roots::ReadCurrent(enemy.actor,enemy.body,live)&&live.instance&&live.generation){
            const auto attack=melee_query::Read(game,enemy.actor.id);
            if(DirectedLiveAttack(attack,live.name,enemy.actor.id,eyes.owners,down)){
                targeted=true;
                const unsigned seat=eyes.owners[0].id==attack.defender?0:1;
                AnchorPose(slot,enemy,eyes.owners[seat],seat);
                if(bound()&&victim_roots::AbortExact(enemy.actor,enemy.body,live))++attacksAborted;
            }
        }
    }
    if(targeted&&!p.tracking)++pursuitTargetsSeen;
    // The casualty's attack may already have released before this VM sample.
    // A known survivor can start a selection from an empty native getter.
    const unsigned seat=StandingSeat(down,targeted||playerOrVacant,visible);
    p.tracking=down&&(targeted||seat<2||p.tracking);
    if(!p.tracking&&!p.owned.slot){PublishRedirect(slot,{});return;}
    const mem::Handle desired=seat<2?eyes.owners[seat].handle:mem::Handle{};
    Ptr current{};mem::Handle before{};
    if(!haveForced||!bound()||!mem::Read(enemy.body+0x3060,current)||current!=component||
       !mem::Read(current+0x20,before)||!SameTarget(before,forced)||
       !MayChangeForced(before,p.owned,patientSeat(before)<2)){PublishRedirect(slot,{});return;}
    if(!SameTarget(before,desired)){
        if(!SetForced(component,desired)){PublishRedirect(slot,{});return;}
        p.owned=desired;
        if(desired.slot)++standingRedirects;else ++forcedClears;
    }
    PublishRedirect(slot,seat<2?Redirect{enemy,eyes.owners[seat],seat}:Redirect{});
    if(!down)p={};
}
}
