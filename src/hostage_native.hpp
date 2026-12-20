#pragma once
#include "shield_observe.hpp"

namespace standalone::guest_combat::captive {
inline void Tick(void* context,U now,decltype(&enemies::Resolve) resolve=enemies::Resolve){
    static shield_trace::Held last{};
    static native::Handle holder{};
    const auto scope=enemies::scopeVersion.load();
    const auto link=enemies::CurrentLink();
    const bool ready=context&&shield_trace::verified&&native_join::shared.actorAllowed&&enemies::worldActive&&
        !native_join::practiceProfile&&link.Fresh(now)&&r97_melee::playerDodges.SupportsHostage(scope);
    auto& holds=hostage::channel;
    const auto valid=[&](U body,U gen,const nr_enemy::View& v){
        const auto actor=Identify(body);
        U hp{};float value{};
        return v.key&&v.key.run==link.run&&v.key.encounter==link.encounter&&v.paired&&v.alive&&!v.friendly&&
            !v.peerKilled&&v.peerId&&actor.id==v.key.id&&actor.handle.generation==gen&&shield_trace::Human(body)&&
            (!link.host||!v.observedHostGeneration||v.observedHostGeneration==gen)&&
            ReadHealth(native::game,actor,body,0,hp,value)&&value>0&&actor.Matches(body)&&scope==enemies::scopeVersion.load();
    };
    const auto seat=ready?native::Seat(0):native::Handle{};
    const auto player=seat.slot?native::Resolve(seat):0;
    auto h=player?shield_trace::Holder(player):shield_trace::Held{};
    enemies::host_root::NoteShield(link.host,h);
    const bool bridge=player&&seat==holder&&h.state==shield_trace::Unknown&&last.id;
    if(bridge)h=last;
    const auto v=h.id?enemies::book.SelectionView(h.id):nr_enemy::View{};
    if(h.id&&native::Resolve({h.victim.slot,h.victim.generation,0})==h.victim.live&&
       valid(h.victim.live,h.victim.generation,v)&&seat==native::Seat(0)&&native::Resolve(seat)==player){
        last=bridge?shield_trace::Held{}:h;holder=seat;
        holds.Sample(scope,now,Key(v,link.host),h.victim.generation,v.key.book,bridge);
    }else{last={};holds.Sample(scope,now);}
    const auto q=holds.Pending(scope,now);
    if(!q.number)return;
    const auto row=enemies::book.SelectionView(link.host?q.life.host:q.life.guest);
    const auto copy=ready?resolve(context,row.key):nr_enemy::Binding{};
    const auto body=copy.actor;
    if(!body||Key(row,link.host)!=q.life||!valid(body,copy.generation,row)||
       paired_hit::Registered(body,link.host)==(link.host?paired_hit::Owner::Host:paired_hit::Owner::Guest))return holds.Bind(scope,q);
    // Many copies never enter the shield state. Only a witnessed exit counts.
    const auto seen=shield_trace::Npc(body,player);
    holds.Bind(scope,q,body,copy.generation,row.key.book,seen.flag==shield_trace::Yes,seen.state==shield_trace::No);
}
}
