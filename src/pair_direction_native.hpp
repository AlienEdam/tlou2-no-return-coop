#pragma once
#include "engaged_native.hpp"
#include "pair_direction.hpp"

namespace standalone::engaged {
inline bool DirectionCandidate(Id name){
    using nr_runner::Sid;
    if(name==Sid("ellie-meatshield-infected-grab-back-enter")||name==Sid("abby-meatshield-infected-grab-back-enter")||
       name==Sid("meatshield-stealth-attack-grab-back")||name==Sid("meatshield-stealth-attack-grab-back-intro"))return false;
    return name&&!ExemptSelection(name)&&name!=r97_melee::PlayerDodgeRoot&&
        !r97_melee::DodgeDirection(name)&&name!=r97_melee::DodgeBackCounter;
}
}

namespace standalone::pair_direction {
namespace mem=native_join::native;
namespace pd=player_dodge;
namespace vr=victim_roots;
inline Target Key(const nr_enemy::View& v,bool host){
    return {v.key.spawner,v.key.occurrence,host?v.peerId:v.key.id,host?v.key.id:v.peerId};
}
inline Observation Local(const nr_enemy::Link& link,U scope,U now){
    const auto body=mem::Player(0);
    const auto player=guest_combat::Identify(body);
    if(!player.id||!player.Matches(body)||mem::Player(1)==body)return {};
    const auto a=pd::StageController(player,body);
    if(!a)return {};
    constexpr Observation exit{Read::Released};
    const auto left=[&]{
        return mem::Player(0)==body&&player.Matches(body)&&pd::StageController(player,body)==a?exit:Observation{};
    };
    if(!a->instance||!engaged::DirectionCandidate(a->name))return left();
    std::array<mem::Handle,4> slots{};
    if(!mem::Read(a->instance+0x1108,slots))return {};
    if(!vr::SameHandle(slots[0],player.handle)||vr::NoActor(slots[1])||
       !vr::NoActor(slots[2])||!vr::NoActor(slots[3]))return left();
    const auto victim=mem::Resolve(slots[1]);
    const auto enemy=guest_combat::Identify(victim);
    if(!enemy.id||!vr::SameHandle(slots[1],enemy.handle)||!enemy.Matches(victim))return {};
    const auto v=enemies::FindActor(enemy);
    if(v.killed||v.peerKilled||v.friendly)return left();
    const pd::Pair p{v.key,v.peerId,player,enemy,body,victim};
    if(!pd::PlayerBound(p,0,link,scope,now))return {};
    const auto b=pd::StageController(enemy,victim);
    if(!b)return {};
    if(!b->instance)return pd::StageController(enemy,victim)==b?left():Observation{};
    const auto tracks=pd::ObservePerformers(p,*a,0,&*b,scope);
    if(!tracks||tracks->player.role!=0){
        // A target on the player's controller is not a commitment by the NPC.
        // A partial role read does not certify an exit either.
        std::array<mem::Handle,2> other{};
        if(mem::Read(b->instance+0x1108,other)&&
           (!vr::SameHandle(other[0],player.handle)||!vr::SameHandle(other[1],enemy.handle))&&
           pd::StageController(enemy,victim)==b)return left();
        return {};
    }
    if(!pd::PlayerBound(p,0,link,scope,now))return {};
    return {Read::Paired,Key(v,link.host),{enemy.handle.slot,enemy.handle.generation,v.key.book},
            {victim,body,player.id,player.handle.generation,a->name,
             {a->instance,a->generation},{b->instance,b->generation}}};
}
inline Observation Resolve(void* context,const nr_enemy::Link& link,Target t){
    const auto v=enemies::book.TrialView(t.spawner,t.occurrence);
    if(!v.key)return {};
    if(v.killed||v.peerKilled||v.friendly||v.key.run!=link.run||v.key.encounter!=link.encounter||
       (v.peerId&&Key(v,link.host)!=t))return {Read::Released};
    if(!r97_melee::Bound(v))return {};
    const auto b=enemies::Resolve(context,v.key);
    const auto enemy=guest_combat::Identify(b.actor);
    if(!b.actor||enemy.id!=v.key.id||enemy.handle.generation!=b.generation||!enemy.Matches(b.actor)||
       !pd::SignedPerformerTarget(b.actor,enemies::scopeVersion.load()))return {};
    if(link.host&&v.observedHostGeneration&&v.observedHostGeneration!=b.generation)return {Read::Released};
    bool grabbed{};
    guest_combat::paired_hit::Registered(b.actor,link.host,nullptr,&grabbed);
    if(grabbed)return {Read::Released};
    return {Read::Paired,t,{enemy.handle.slot,b.generation,v.key.book}};
}
inline void Tick(void* context,U now){
    const auto scope=enemies::scopeVersion.load();
    if(!context||!channel.Active(scope)||native_join::practiceProfile)return;
    const auto link=enemies::CurrentLink();
    if(!r97_melee::SameRoute(link,scope,now))return;
    const auto observed=Local(link,scope,now);
    if(!link.host)enemies::host_root::PhysicalSample(scope,coordinator.version==scope?coordinator.local:Source{},observed,now);
    coordinator.Tick(channel,scope,link.host,now,observed,[&](Target t){return Resolve(context,link,t);});
}
}