#pragma once
#include "engaged_interrupt.hpp"
#include "terminal_tracks.hpp"
#include "grapple_rescue_input.hpp"
#include "infected_melee_draw.hpp"
#include "player_shot_wire.hpp"

namespace standalone::engaged {
namespace mem=native_join::native;
struct Contact {
    Window window{};
    guest_combat::Actor enemy{};
    bool attackerHost{};
};
inline Contact Bind(Id body,mem::Handle source,Id now,GateSample* trace=nullptr){
    const Id scope=enemies::scopeVersion.load();
    if(!scope||!enemies::worldActive||native_join::practiceProfile)return {};
    const bool host=state.hostScope.load()==scope||stage_priority::decisions.hostScope.load()==scope;
    Id local{};
    if(!mem::Read(body+0xc0,local))return {};
    if(trace)trace->local=local;
    auto w=state.Find(scope,host,local,now,trace);
    const auto priority=stage_priority::decisions.Find(scope,host,local,now);
    if(priority.verdict.winner()!=stage_priority::Winner::Unknown){
        const auto v=enemies::FindLocal(local);
        const auto& t=priority.verdict.target;
        if(v.key.spawner==t.spawner&&v.key.occurrence==t.occurrence&&v.peerId==(host?t.guestId:t.hostId)&&v.alive&&v.paired){
            // Only adjudicate the guest's contact against the enemy. Joel's ordinary actions retain stock ownership.
            if(mem::Resolve(source)==mem::Player(host?1:0))
                w={t,priority.through,priority.verdict.winner()==stage_priority::Winner::Enemy,w.hold,w.terminal,true};
        }
    }
    if(!w.target)return {};
    if(trace)trace->reason="infected type";
    if(!r20_off_guard::Infected(body)&&!(w.priority&&enemy_animation::Family(body)==2))return {};
    if(trace)trace->reason="source seat";
    const auto attacker=mem::Resolve(source);
    const auto physical=mem::Player(0),partner=mem::Player(1);
    if(!attacker||!physical||!partner||physical==partner||(attacker!=physical&&attacker!=partner))return {};
    const auto seat=unsigned(attacker==partner);
    const bool owner=host!=(seat!=0);
    const auto enemy=guest_combat::Identify(body);
    if(trace){trace->attacker=int(owner);trace->reason="engagement owner";}
    if(w.ownerHost==owner)return {};
    if(trace)trace->reason="generation or body identity";
    if(source.generation!=mem::Seat(seat).generation||enemy.id!=local)return {};
    return {w,enemy,owner};
}
// A nested damage response has the helper's weapon identity, even during a
// stock save. Require its actual two-role sync on both live controllers.
inline bool BuddySaveSync(Id body,mem::Handle helper,const guest_combat::Actor& enemy){
    const auto handle=infected_melee_draw::CurrentHandle(mem::game,body);
    const auto instance=mem::Resolve(handle);
    Id cached{},name{};
    if(!instance||!mem::Read(instance+0xe90,cached)||!cached||!mem::Read(cached,name))return false;
    const auto& moves=grapple_rescue::Moves;
    const auto move=std::find_if(moves.begin(),moves.end(),[&](const auto& m){return m.sync==name;});
    if(move==moves.end())return false;
    victim_roots::Action action{instance,name};
    std::array<mem::Handle,4> roles{};
    if(!mem::Read(instance+0xd18,action.lineage)||tw_player_dodge_root::CurrentDefinition(action)!=cached||
       !mem::Read(instance+0x1108,roles)||!grapple_rescue::SyncDefinition(cached,roles,helper,enemy.handle,*move))return false;
    const auto active=tw_player_paired::detail::Observe(mem::game,mem::Resolve(helper),true);
    return active.state==tw_player_paired::State::Paired&&active.action.live==instance&&active.action.generation==handle.generation&&
        infected_melee_draw::CurrentHandle(mem::game,body)==handle&&enemy.Matches(body);
}
inline bool OutsideReaction(Id body,mem::Handle source,const char* path){
    if(!guest_combat::paired_hit::Enabled())return false;
    if(BuddySaveSync(body,source,guest_combat::Identify(body)))return false;
    return guest_combat::paired_hit::OtherPlayer(body,source,path);
}
// This callback only selects the reaction. The health callbacks apply the
// same participant check to actual writes, independent of nominal damage.
inline bool Reaction(Id controller,Id event){
    if(!controller||!event)return false;
    const bool legacy=state.activeScope.load()||stage_priority::decisions.activeScope.load();
    if(!legacy&&!guest_combat::activeHost&&!guest_combat::activeGuest)return false;
    Id body{},weapon{};mem::Handle source{};unsigned kind{};float amount{};
    const auto* origin=guest_combat::reactionSource.Get();
    const bool trace=traceGates.load(std::memory_order_relaxed);
    if(!mem::Read(controller+8,body)||!body)return false;
    const auto now=GetTickCount64(),scope=state.activeScope.load();
    GateSample sample{scope,0,now,0,0,"stock reaction","scope or identity"};
    if(!origin||body!=origin->victim){
        if(const auto* f=guest_combat::physicalBlow.Get();f&&f->incomingTarget==body&&
           guest_combat::NativeCause(mem::game,f->incomingEvent,true)==hits::Cause::MeasuredMelee&&
           mem::Read(f->incomingEvent+0x20,weapon)&&guest_combat::paired_hit::Weapon(weapon)&&
           mem::Read(f->incomingEvent+8,source)&&OutsideReaction(body,source,"paired melee reaction"))return true;
        if(!legacy)return false;
        if(trace&&mem::Read(body+0xc0,sample.local)){
            const auto w=state.Find(scope,state.hostScope.load()==scope,sample.local,now,&sample);
            if(w.target){
                sample.reason=origin?"origin victim differs":"no reaction source";
                gateJournal.Note(sample);
            }
        }
        return false;
    }
    // The reaction controller takes a different descriptor from NPC damage.
    // Join the reaction to the same victim inside the stock attack's fiber.
    event=origin->attack;
    if(!mem::Read(event+0x18,kind)||kind!=1||!mem::Read(event+0x20,weapon)||
       guest_combat::ImpactItem(weapon)||player_shots::IsThrownItem(weapon)||weapon==player_shots::TrapMineItem||
       weapon==player_shots::ArrowExplosion||
       !mem::Read(event+8,source)||!mem::Read(event+0x40,amount)||!std::isfinite(amount)||amount<=0)return false;
    if(OutsideReaction(body,source,"paired melee reaction"))return true;
    if(!legacy)return false;
    const auto c=Bind(body,source,now,trace?&sample:nullptr);
    if(!c.window.target){if(trace)gateJournal.Note(sample);return false;}
    if(BuddySaveSync(body,source,c.enemy)){
        if(trace){sample.reason="stock buddy save sync";gateJournal.Note(sample);}return false;
    }
    Id component{};float hp{};
    if(!guest_combat::ReadHealth(mem::game,c.enemy,body,0,component,hp)){
        if(trace){sample.reason="health unavailable";gateJournal.Note(sample);}return false;
    }
    // Stock settles death independently of this local animation. A surviving
    // victim after an actual debit cannot be made lethal by the nominal amount.
    const bool suppressed=Suppress(c.window,c.attackerHost,Input::Melee,hp<=0);
    if(trace){sample.reason=suppressed?"suppressed":hp<=0?"lethal":"passed";gateJournal.Note(sample);}
    return suppressed;
}
// Reject before the shared constructor. Returning failure here lets the
// stock selector try its ordinary swing, without taking any player locks.
inline bool ClosedPair(const std::array<mem::Handle,2>& actors,Id name){
    if(!guest_combat::paired_hit::Enabled()||native_join::practiceProfile)return false;
    const auto first=mem::Player(0),second=mem::Player(1);
    for(unsigned role=0;role<2;++role){
        const Id player=mem::Resolve(actors[role]);
        if(!player||(player!=first&&player!=second))continue;
        const Id body=mem::Resolve(actors[1-role]);
        if(!body||body==first||body==second)continue;
        const auto actor=guest_combat::Identify(body);
        if(!actor.id||!actor.Matches(body))continue;
        const auto life=enemies::book.SelectionFor(actor.id);
        if(!life.version||!guest_combat::paired_hit::OrdinaryTarget(life.spawner,body))continue;
        Id component{};float hp{};
        if(!life.Closed()&&(!guest_combat::ReadHealth(mem::game,actor,body,0,component,hp)||hp>0))continue;
        if(!life.Closed())enemies::book.CloseObserved(life,actor.id,GetTickCount64());
        if(traceGates)gateJournal.Note({enemies::scopeVersion.load(),actor.id,GetTickCount64(),0,0,
            "native pair commit",life.Closed()?"closed life":"zero health",-1,int((player==first)==guest_combat::activeHost.load()),name,1});
        return true;
    }
    return false;
}
inline bool Selection(Id descriptor){
    const bool legacy=state.activeScope.load()||stage_priority::decisions.activeScope.load();
    if(!descriptor||(!legacy&&!guest_combat::activeHost&&!guest_combat::activeGuest))return false;
    Id def{},name{};std::array<mem::Handle,2> actors{};
    if(!mem::Read(descriptor,def)||!def||!mem::Read(def,name)||!mem::Read(descriptor+8,actors))return false;
    if(ClosedPair(actors,name))return true;
    const bool reaction=r97_melee::RecordedInfectedReaction(name);
    std::array<mem::Handle,2> extras{};
    if(!mem::Read(descriptor+40,extras)||mem::Resolve(extras[0])||mem::Resolve(extras[1]))return false;
    std::array<Id,2> clips{};
    const bool terminal=victim_roots::RoleClip(def,0,clips[0])&&victim_roots::RoleClip(def,1,clips[1])&&terminal_tracks::Matches(clips);
    if(reaction){
        // Stock can select the victim's flinch independently of its damage response.
        // Identify the victim in either ordered role before the constructor publishes a stage.
        for(unsigned role=0;role<actors.size();++role){
            const Id victim=mem::Resolve(actors[role]);
            if(!victim||(!r20_off_guard::Infected(victim)&&enemy_animation::Family(victim)!=2))continue;
            const Id now=GetTickCount64();
            const bool trace=traceGates.load(std::memory_order_relaxed);
            GateSample sample{state.activeScope.load(),0,now,0,0,"native reaction commit","scope or identity"};
            if(OutsideReaction(victim,actors[role^1u],"paired melee reaction commit"))return true;
            if(!legacy)return false;
            const auto c=Bind(victim,actors[role^1u],now,trace?&sample:nullptr);
            bool blocked=false;
            if(c.window.target&&BuddySaveSync(victim,actors[role^1u],c.enemy)){
                sample.reason="stock buddy save sync";
            }else if(c.window.target){
                Id component{};float hp{};
                if(guest_combat::ReadHealth(mem::game,c.enemy,victim,0,component,hp)){
                    const bool lethal=terminal||c.window.terminal||hp<=0;
                    blocked=Suppress(c.window,c.attackerHost,Input::Melee,lethal);
                    sample.reason=blocked?"suppressed":lethal?"lethal":"passed";
                }else sample.reason="health unavailable";
            }
            if(trace){sample.move=name;sample.blocked=int(blocked);gateJournal.Note(sample);}
            return blocked;
        }
        return false;
    }
    const auto body=mem::Resolve(actors[1]);if(!body)return false;
    const bool finisher=terminal||player_dodge::FinisherStage(name,def)||player_dodge::SignedFinisher(name);
    if(!finisher&&(!clips[0]||!clips[1]||!r97_melee::PlayerMeleeName(name)))return false;
    const auto now=GetTickCount64();
    const bool trace=traceGates.load(std::memory_order_relaxed);
    GateSample sample{state.activeScope.load(),0,now,0,0,"native finisher commit","scope or identity"};
    const auto actor=guest_combat::Identify(body);
    const auto life=enemies::book.SelectionFor(actor.id);
    const bool ordinary=guest_combat::paired_hit::OrdinaryTarget(life.spawner,body);
    if((ordinary||(finisher&&guest_combat::activeHost))&&OutsideReaction(body,actors[0],"paired melee finisher commit"))return true;
    if(!finisher)return false;
    if(!legacy)return false;
    const auto c=Bind(body,actors[0],now,trace?&sample:nullptr);
    auto window=c.window;
    auto attacker=c.attackerHost;
    if(ordinary&&actor.id&&actor.Matches(body)&&!native_join::practiceProfile){
        const bool host=guest_combat::activeHost.load();
        const auto source=mem::Resolve(actors[0]);
        const auto scope=enemies::scopeVersion.load();
        const auto remembered=state.LastOwner(scope,host,actor.id,now);
        if(source&&source==mem::Player(0)&&remembered.target&&!remembered.hold&&
           (!life.version||(life.spawner==remembered.target.spawner&&life.occurrence==remembered.target.occurrence))&&
           remembered.ownerHost!=host&&!window.target){
            window=remembered;attacker=host;
            sample.local=actor.id;sample.owner=int(window.ownerHost);sample.attacker=int(host);
            sample.through=window.through;sample.reason="waiting for owner end";
        }
    }
    const bool blocked=!(terminal&&!ordinary)&&Suppress(window,attacker,Input::Finisher,terminal);
    if(trace){
        sample.move=name;sample.blocked=int(blocked);
        if(c.window.target)sample.reason=blocked?"suppressed":terminal?"lethal":"passed";
        gateJournal.Note(sample);
    }
    return blocked;
}
}

