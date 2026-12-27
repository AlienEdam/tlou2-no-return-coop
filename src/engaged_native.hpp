#pragma once
#include "engaged_interrupt.hpp"
#include "terminal_tracks.hpp"
#include "grapple_rescue_input.hpp"
#include "infected_melee_draw.hpp"
#include "player_shot_wire.hpp"
#include "captive_entry.hpp"
#include "fight_shove.hpp"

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
    if(!w.committed&&priority.verdict.winner()!=stage_priority::Winner::Unknown){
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
    if(enemies::book.HasNamedBodies()){
        nr_enemy::View row{};
        if(!enemies::book.TryObserveLocal(local,row)||!row.AdmitsBody(local,enemy.handle.slot,enemy.handle.generation))return {};
    }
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
    if(guest_combat::captive::Source(body,source))return true;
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
    auto* origin=guest_combat::reactionSource.Get();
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
    // A dispatch is scoped to this victim and event on the current fiber.
    // Do not merge different attacks merely because their clips or ticks match.
    const auto gate=[&](bool refused){
        if(!guest_combat::paired_hit::Enabled()||!r20_off_guard::Infected(body))return refused;
        return origin->reaction.Block(refused);
    };
    if(OutsideReaction(body,source,"paired melee reaction"))return gate(true);
    if(!legacy)return gate(false);
    const auto c=Bind(body,source,now,trace?&sample:nullptr);
    if(!c.window.target){if(trace)gateJournal.Note(sample);return gate(false);}
    if(BuddySaveSync(body,source,c.enemy)){
        if(trace){sample.reason="stock buddy save sync";gateJournal.Note(sample);}return false;
    }
    Id component{};float hp{};
    if(!guest_combat::ReadHealth(mem::game,c.enemy,body,0,component,hp)){
        if(trace){sample.reason="health unavailable";gateJournal.Note(sample);}return gate(c.window.committed);
    }
    // Stock settles death independently of this local animation. A surviving
    // victim after an actual debit cannot be made lethal by the nominal amount.
    const bool suppressed=Suppress(c.window,c.attackerHost,Input::Melee,hp<=0);
    if(trace){sample.reason=suppressed?"suppressed":hp<=0?"lethal":"passed";gateJournal.Note(sample);}
    return gate(suppressed);
}
inline bool ShieldFinish(Id name){
    using nr_runner::Sid;
    constexpr std::array shields{
        Sid("meatshield-abby-neck-break-quick-kill"),Sid("meatshield-abby-pistol-whip-finisher"),
        Sid("meatshield-ellie-back-stab-finisher"),Sid("meatshield-ellie-neck-slit-finisher"),
        Sid("meatshield-ellie-pistol-whip-finisher"),Sid("meatshield-shiv-inf-stealth-finisher"),
        Sid("meatshield-shiv-stealth-finisher"),Sid("meatshield-switchblade-human-stealth-neck-jab-finisher"),
        Sid("meatshield-switchblade-human-stealth-neck-n-chest-upgraded-finisher"),
        Sid("meatshield-switchblade-infected-stealth-head-stab-upgraded-finisher"),
        Sid("meatshield-switchblade-infected-stealth-neck-gouge-finisher")};
    return std::find(shields.begin(),shields.end(),name)!=shields.end();
}
inline bool ExemptSelection(Id name){
    return ShieldFinish(name)||std::any_of(grapple_rescue::Moves.begin(),grapple_rescue::Moves.end(),[&](const auto& m){
            return name==m.entry||name==m.sync||name==m.victim||name==m.intro;
        })||r28_grab::VictimOwned(r28_grab::Classify(name))||r97_melee::EnemyDirectedDodge(name);
}
// Check the running action, not a recent selection or a pair timeout.
// The stock synchronized second part appends "-sync" to the opening SID.
inline bool OwnSuccessor(const std::array<mem::Handle,2>& actors,Id body,Id name,bool host){
    namespace ph=guest_combat::paired_hit;
    ph::rows::Process action{};
    const auto own=host?ph::Owner::Host:ph::Owner::Guest;
    if(ph::Registered(body,host,&action)!=own)return false;
    const auto player=mem::Resolve(actors[0]);
    Id definition{},opening{};
    std::array<mem::Handle,2> roles{};
    if(!player||ph::rows::Observe(mem::game,player,true).action!=action||
       !mem::Read(action.live+0x1108,roles)||!victim_roots::SameHandle(roles[0],actors[0])||
       !victim_roots::SameHandle(roles[1],actors[1])||!mem::Read(action.live+0xe90,definition)||
       !definition||!mem::Read(definition,opening)||!opening)return false;
    for(char c:std::string_view("-sync"))opening=nr_runner::Append(opening,c);
    return opening==name&&ph::Participants(body).action==action&&
        ph::rows::Observe(mem::game,player,true).action==action;
}
inline bool RefuseLocal(const std::array<mem::Handle,2>& actors,Id body,Id name,bool terminal,bool finisher,Id now){
    namespace gc=guest_combat;
    const bool host=gc::activeHost.load();
    if(host==gc::activeGuest.load()||native_join::practiceProfile||
       !victim_roots::SameHandle(actors[0],mem::Seat(0))||!mem::Resolve(actors[0])||
       player_dodge::replay.Current()||victim_roots::expected.Current()||
       (ExemptSelection(name)&&!ShieldFinish(name)))return false;
    const auto enemy=gc::Identify(body);
    if(!enemy.id||!enemy.Matches(body)||!victim_roots::SameHandle(actors[1],enemy.handle))return false;
    const auto scope=enemies::scopeVersion.load();
    nr_enemy::View v{};
    if(gc::FinishedTarget(enemy.id,enemy,&v)){
        if(OwnSuccessor(actors,body,name,host)&&!gc::PartnerFinished(v,enemy)&&!v.terminalFinisher)return false;
        if(v.key&&!v.killed&&gc::PartnerFinished(v,enemy))fight_shove::Ask(enemy.id,now);
        if(traceGates)gateJournal.Note({scope,enemy.id,now,0,0,"native pair commit","host confirmed death",
                                        -1,int(host),name,1});
        return true;
    }
    if(!gc::paired_hit::Enabled()||ShieldFinish(name))return false;
    if(r20_off_guard::Infected(body)){
        const auto kind=infected_archetype::registry.Find(v.key.spawner);
        if(kind<infected_archetype::Kind::Runner||kind>infected_archetype::Kind::Shambler)return false;
    }else if(enemy_animation::Family(body)!=2)return false;
    Id component{};float hp{};
    const bool zero=gc::ReadHealth(mem::game,enemy,body,0,component,hp,nullptr,true)&&hp<=0;
    const bool bound=!host||!v.observedHostGeneration||v.observedHostGeneration==enemy.handle.generation;
    const char* reason=zero?"zero health":!host&&v.peerKilled?"host roster death":
        bound&&v.killed?"native death":nullptr;
    if(reason&&OwnSuccessor(actors,body,name,host)){
        if(!gc::PartnerFinished(v,enemy)){
            if(traceGates)gateJournal.Note({scope,enemy.id,now,0,0,"native pair commit",
                "own successor, kill source unverified",-1,int(host),name,0});
            return false;
        }
        reason="partner killed before successor";
    }
    if(!reason&&terminal&&v.paired&&bound){
        const Target t{v.key.spawner,v.key.occurrence,host?v.peerId:enemy.id,host?enemy.id:v.peerId};
        // The host's live registration already runs in OutsideReaction.
        // A living physical pair may continue through a crossing wire.
        if(r97_melee::playerDodges.OtherPlayerPaired(scope,t,now)&&
           gc::paired_hit::Registered(body,host)!=(host?gc::paired_hit::Owner::Host:gc::paired_hit::Owner::Guest))
            reason="signed partner pair";
    }
    // An enemy the partner just killed still stands until its death plays here.
    bool shove=reason&&(std::string_view(reason)=="signed partner pair"||
        (v.key&&!v.killed&&gc::PartnerFinished(v,enemy)));
    if(!reason&&bound){
        fight_owner::Fight row{};
        const auto fight=gc::paired_hit::FightOwner(body,&row);
        // The knife finishers open with a stage of their own before the kill.
        if(gc::paired_hit::Paired(fight)&&fight!=(host?gc::paired_hit::Owner::Host:gc::paired_hit::Owner::Guest))
            reason=row.finishing||(row.move&&player_dodge::SignedFinisher(row.move))?"partner is finishing":
                finisher?"partner owns the fight":nullptr;
        shove=reason!=nullptr;
    }
    if(shove&&enemy.Matches(body))fight_shove::Ask(enemy.id,now);
    if(!reason||!enemy.Matches(body))return false;
    if(traceGates)gateJournal.Note({scope,enemy.id,now,0,0,"native pair commit",reason,-1,int(host),name,1});
    return true;
}
inline bool Selection(Id descriptor){
    const bool legacy=state.activeScope.load()||stage_priority::decisions.activeScope.load();
    if(!descriptor||(!legacy&&!guest_combat::activeHost&&!guest_combat::activeGuest))return false;
    Id def{},name{};std::array<mem::Handle,2> actors{};
    if(!mem::Read(descriptor,def)||!def||!mem::Read(def,name)||!mem::Read(descriptor+8,actors))return false;
    if(guest_combat::captive::Source(mem::Resolve(actors[1]),actors[0]))return true;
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
    if(victim_roots::SameHandle(actors[0],mem::Seat(0))&&!ExemptSelection(name)&&
       r97_melee::PlayerMeleeName(name)&&fight_shove::StopsPress(GetTickCount64())){
        ++fight_shove::stoppedPresses;return true;
    }
    const auto body=mem::Resolve(actors[1]);if(!body)return false;
    const bool finisher=terminal||player_dodge::FinisherStage(name,def)||player_dodge::SignedFinisher(name);
    const auto now=GetTickCount64();
    // A rescuer may take the grabber only via the stock rescue action.
    if(!ExemptSelection(name)&&(finisher||r97_melee::PlayerMeleeName(name))&&
       victim_roots::SameHandle(actors[0],mem::Seat(0))&&guest_combat::paired_hit::OutsideGrab(body,guest_combat::activeHost.load()))return true;
    if(!finisher&&carry::RefuseOpening(actors,body,def,now)){
        fight_shove::Ask(guest_combat::Identify(body).id,now);
        return true;
    }
    if((finisher||ShieldFinish(name)||r97_melee::PlayerMeleeName(name))&&RefuseLocal(actors,body,name,terminal,finisher,now))return true;
    if(!finisher)return false;
    const bool trace=traceGates.load(std::memory_order_relaxed);
    GateSample sample{state.activeScope.load(),0,now,0,0,"native finisher commit","scope or identity"};
    if(guest_combat::activeHost&&OutsideReaction(body,actors[0],"paired melee finisher commit"))return true;
    if(!legacy)return false;
    const auto c=Bind(body,actors[0],now,trace?&sample:nullptr);
    const bool blocked=Suppress(c.window,c.attackerHost,Input::Finisher,terminal);
    if(trace){
        sample.move=name;sample.blocked=int(blocked);
        if(c.window.target)sample.reason=blocked?"suppressed":terminal?"lethal":"passed";
        gateJournal.Note(sample);
    }
    return blocked;
}
}

