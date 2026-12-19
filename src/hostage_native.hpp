#pragma once
#include "shield_observe.hpp"

namespace standalone::guest_combat::captive {
inline void Tick(void* context,U now){
    const auto scope=enemies::scopeVersion.load();
    const auto link=enemies::CurrentLink();
    const bool ready=context&&shield_trace::verified&&native_join::shared.actorAllowed&&enemies::worldActive&&
        !native_join::practiceProfile&&link.Fresh(now)&&r97_melee::playerDodges.SupportsHostage(scope);
    if(!ready&&!localBody&&!peerBody)return;
    const auto incoming=hostage::channel.Pending(scope,now);
    const auto sample=[&](bool peer,U body,U id,U generation){
        const auto actor=Identify(body);
        const auto v=enemies::book.SelectionView(id);
        const auto life=Key(v,link.host);
        U component{};float hp{};
        if(!id||actor.id!=id||actor.handle.generation!=generation||!shield_trace::Human(body)||
           !v.key||v.key.run!=link.run||v.key.encounter!=link.encounter||!v.paired||!v.alive||v.friendly||
           (link.host&&v.observedHostGeneration&&v.observedHostGeneration!=generation)||v.peerKilled||!v.peerId||(peer&&life!=incoming.life)||!ReadHealth(native::game,actor,body,0,component,hp)||hp<=0)return false;
        // A real pair already committed on this copy gets to finish first.
        const bool otherHost=peer==link.host;
        if(!hostage::channel.Held(scope,life,generation,v.key.book,!peer,now)&&
           paired_hit::Registered(body,link.host)==(otherHost?paired_hit::Owner::Host:paired_hit::Owner::Guest))return false;
        if(!actor.Matches(body)||scope!=enemies::scopeVersion.load())return false;
        hostage::channel.Sample(scope,now,life,generation,v.key.book,peer,incoming.number);return true;
    };
    const auto seat=ready?native::Seat(0):native::Handle{};
    const auto player=seat.slot?native::Resolve(seat):0;
    const auto h=player?shield_trace::Holder(player):shield_trace::Held{};
    if(h.state==shield_trace::Yes&&seat==native::Seat(0)&&native::Resolve(seat)==player&&
       sample(false,h.victim.live,h.id,h.victim.generation))localBody=h.victim.live;
    else{hostage::channel.Sample(scope,now,{},0,0);localBody=0;}
    if(ready&&incoming.number){
        const auto id=link.host?incoming.life.host:incoming.life.guest;
        const auto binding=enemies::Resolve(context,enemies::book.SelectionView(id).key);
        if(sample(true,binding.actor,id,binding.generation)){peerBody=binding.actor;return;}
    }
    hostage::channel.Sample(scope,now,{},0,0,true,incoming.number);peerBody=0;
}
}
