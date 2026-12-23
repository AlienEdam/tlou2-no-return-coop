#pragma once
#include "tw_player_dodge_root.hpp"
#include "tw_player_paired.hpp"
#include "off_guard.hpp"
#include "stalker_swings.hpp"
#include "clicker_grab_takeover.hpp"
#include <iomanip>
#include <shared_mutex>
#include <sstream>
#include <unordered_map>

namespace standalone::infected_melee_draw {
namespace mem=native_join::native;
namespace vr=victim_roots;
using Id=std::uint64_t;
constexpr std::uintptr_t InfectedGetter=0x4d1c90,ControllerTable=0x2bc2c70,ActionGetter=melee_getter::NpcControllerAction;
constexpr encounter_start_pin::Target Pins[]{
    {"infected current melee controller",InfectedGetter,33,0x4bdf129177db03daULL},
    {"NPC current melee action handle",ActionGetter,43,0xc5bfc72874cb7e39ULL},
    {"NPC controller installs the selected action",0x624984,51,0x6d77b7639fda9bb3ULL},
    {"NPC controller clears the finished action",0x62419a,28,0xae6da56720373a01ULL}
};
enum class Kind : unsigned { Flinch, Finisher, Impact };
// Retail's wall and low-cover hit definitions have two authored performers.
// Their one-player approach animations have a different type.
inline constexpr Id ContextualImpactKind=0x28b55e5402d2c47cULL;
inline bool ImpactDefinition(std::uintptr_t definition,Id name){
    Id kind{},declaredName{};
    std::array<std::uintptr_t,3> tracks{};
    std::uintptr_t expanded{};
    if(!definition||!mem::Read(definition+0x10,kind))return false;
    // The recorded stun-breaker bash has two authored performers under the
    // retail "unsorted" type. The ordinary club and knife hits use synced-hit.
    const bool impact=kind==nr_runner::Sid("melee-player-synced-hit")||
        (kind==ContextualImpactKind&&name&&mem::Read(definition,declaredName)&&declaredName==name)||
        (kind==nr_runner::Sid("unsorted")&&name==nr_runner::Sid("switchblade-stun-breaker-bash-hit"));
    return impact&&mem::Read(definition+0x68,tracks)&&tracks[0]&&tracks[1]&&!tracks[2]&&
           mem::Read(definition+0x120,expanded)&&!expanded;
}
struct Proof {
    Id scope{},episode{};
    unsigned seat{};
    vr::Pair pair{};
    vr::Action action{};
    Kind kind{};
    bool host{};
    unsigned phase{};
    std::uintptr_t impactDefinition{};
    bool operator==(const Proof&)const=default;
};

// The stock getter marks the process used. Animation workers only need the
// result of its handle comparison. All reads here are observational.
inline std::uintptr_t ControllerActionSlot(std::uintptr_t base,std::uintptr_t body){
    std::uintptr_t table{},getter{},agent{},data{},controller{};
    if(!base||!mem::Read(body,table)||table!=base+r20_off_guard::InfectedTable||
       !mem::Read(table+0xe90,getter)||getter!=base+InfectedGetter||
       !mem::Read(body+0x1bc8,agent)||!agent||!mem::Read(agent+8,data)||!data||
       !mem::Read(data+0x28,controller)||!controller||!mem::Read(controller,table)||table!=base+ControllerTable||
       !mem::Read(table+0xe8,getter)||getter!=base+ActionGetter)return 0;
    return controller+0x18;
}
inline mem::Handle CurrentHandle(std::uintptr_t base,std::uintptr_t body){
    const auto slot=ControllerActionSlot(base,body);
    mem::Handle handle{};
    if(!slot||!mem::Read(slot,handle))return {};
    handle.reserved=0;
    return handle;
}
struct SignedEntryBinding {
    Id scope{},wire{},episode{},move{},until{};
    vr::Pair pair{};
};
inline std::array<std::atomic<std::shared_ptr<const SignedEntryBinding>>,2> signedEntries{};
inline void BindSignedEntry(unsigned seat,Id scope,const vr::Move& move,const vr::Pair& pair,Id until){
    if(seat>=signedEntries.size()||!scope||!move.serial||!move.episode||move.ended||!pair.defender.handle.generation)return;
    auto& signedEntry=signedEntries[seat];
    auto old=signedEntry.load();
    if(old&&old->scope==scope&&old->wire>=move.serial)return;
    const auto next=std::make_shared<const SignedEntryBinding>(SignedEntryBinding{scope,move.serial,move.episode,move.name,until,pair});
    do{
        if(signedEntry.compare_exchange_weak(old,next))return;
    }while(!old||old->scope!=scope||old->wire<move.serial);
}
inline void RetireSignedEntry(unsigned seat,Id scope,const vr::Move& end){
    if(seat>=signedEntries.size()||!scope||!end.ended||!end.episode||!end.serial)return;
    auto& signedEntry=signedEntries[seat];
    auto current=signedEntry.load();
    while(current&&current->scope==scope&&current->episode==end.episode&&current->wire<end.serial){
        const auto& pair=current->pair;
        const bool samePeers=(pair.defender.id==end.hostId&&pair.peer==end.guestId)||
                             (pair.defender.id==end.guestId&&pair.peer==end.hostId);
        if(!samePeers||pair.enemy.spawner!=end.spawner||pair.enemy.occurrence!=end.ordinal)return;
        const auto ended=std::make_shared<const SignedEntryBinding>(SignedEntryBinding{scope,end.serial,end.episode,0,0,{}});
        if(signedEntry.compare_exchange_strong(current,ended))return;
    }
}
inline bool CurrentSignedEntry(const SignedEntryBinding& entry,const enemy_animation::Map& map,mem::Handle copy){
    const auto& pair=entry.pair;
    return entry.scope==map.scope&&pair.attacker.handle==copy&&pair.defenderBody==map.actor&&
           pair.defender.id==map.id&&pair.defender.handle.slot==map.handle&&pair.defender.handle.generation==map.generation&&
           pair.enemy.spawner==map.spawner&&pair.enemy.occurrence==map.occurrence&&pair.peer==map.peerId;
}
inline enemies::EntryStamps EntryStampsFor(const enemy_animation::Map& map){
    enemies::EntryStamps stamps{};
    for(unsigned seat=0;seat<2;++seat){
        const auto entry=signedEntries[seat].load(std::memory_order_acquire);
        if(entry&&CurrentSignedEntry(*entry,map,mem::Seat(seat))){
            stamps[2*seat]=entry->wire;stamps[2*seat+1]=entry->until;
        }
    }
    return stamps;
}
// This predicate also runs on animation workers. All controller/registration reads
// are passive, including the final handle read after inspecting the two ordered slots.
inline enemies::ClickerPerformer ClickerPerformerFor(const enemy_animation::Map& map,unsigned slot){
    using State=enemies::ClickerPerformer;
    const guest_combat::Actor npc{{map.handle,map.generation,0},map.id};
    const auto player=mem::Seat(0);
    const auto body=mem::Resolve(player);
    if(slot>=vr::sources.size()||!map.scope||map.scope!=enemies::scopeVersion.load()||!body||body==map.actor||
       !npc.Matches(map.actor))return State::Unknown;
    // The signed bystander writer publishes before requesting either authored
    // layer. Keep its infected body off the chase clock even on the first draw.
    if(const auto stage=bystander::Enemy(map.actor)){
        const auto& target=stage->stage.target;
        if(stage->scope==map.scope&&stage->infectedHandle==npc.handle&&stage->enemyId==map.id&&
           stage->playerHandle==mem::Seat(1)&&stage->copy&&mem::Resolve(stage->playerHandle)==stage->copy&&
           target.spawner==map.spawner&&target.occurrence==map.occurrence&&
           ((target.host==map.id&&target.guest==map.peerId)||(target.guest==map.id&&target.host==map.peerId)))
            return State::Committed;
    }
    const auto now=GetTickCount64();
    const auto ownerEntry=signedEntries[0].load(std::memory_order_acquire);
    if(ownerEntry&&now<=ownerEntry->until&&CurrentSignedEntry(*ownerEntry,map,player)&&
       ownerEntry->pair.attackerBody==body&&ownerEntry->pair.attacker.Matches(body)&&npc.Matches(map.actor))
        return State::Committed;
    const auto copy=mem::Seat(1);
    const auto copyBody=mem::Resolve(copy);
    const auto entry=signedEntries[1].load(std::memory_order_acquire);
    if(entry&&CurrentSignedEntry(*entry,map,copy)&&copyBody&&copyBody!=body&&copyBody!=map.actor&&
       entry->pair.attackerBody==copyBody&&entry->pair.attacker.Matches(copyBody)&&npc.Matches(map.actor)){
        if(now<=entry->until)return State::Committed;
        const auto other=tw_player_paired::detail::Observe(mem::game,copyBody,true);
        if(other.state!=tw_player_paired::State::Unverified&&other.action.live){
            std::array<mem::Handle,2> roles{};
            if(!mem::Read(other.action.live+0x1108,roles))return State::Unknown;
            const bool both=(vr::SameHandle(roles[0],npc.handle)&&vr::SameHandle(roles[1],copy))||
                            (vr::SameHandle(roles[1],npc.handle)&&vr::SameHandle(roles[0],copy));
            std::uintptr_t definition{};Id move{};
            if(both&&mem::Read(other.action.live+0xe90,definition)&&definition&&mem::Read(definition,move)&&
               move==entry->move&&npc.Matches(map.actor)&&mem::Seat(1)==copy&&mem::Resolve(copy)==copyBody&&
               tw_player_paired::detail::Observe(mem::game,copyBody,true)==other)return State::Committed;
        }
    }
    std::uintptr_t sourceAction{};unsigned sourceGeneration{};bool sourceKnown{};
    {
        std::unique_lock guard(vr::sourcesLock,std::try_to_lock);
        if(guard){
            sourceKnown=true;
            const auto& row=vr::sources[slot];
            if(row.scope==map.scope&&row.pair.attacker==npc&&row.pair.defender.handle==player&&row.pair.peer==map.peerId&&
               row.move.episode&&!row.move.ended&&row.action.instance&&row.action.generation){
                if(row.last&&now>=row.last&&now-row.last<=100&&row.pair.attacker.Matches(map.actor))return State::Committed;
                sourceAction=row.action.instance;sourceGeneration=row.action.generation;
            }
        }
    }
    const auto address=ControllerActionSlot(mem::game,map.actor);
    tw_player_paired::detail::Process enemy{};
    if(!address||!tw_player_paired::detail::Resolve(address,enemy))return State::Unknown;
    const auto physical=tw_player_paired::detail::Observe(mem::game,body,true);
    if(physical.state==tw_player_paired::State::Unverified)return State::Unknown;
    if(enemy.live&&enemy==physical.action)return State::Committed;
    for(const auto action:{enemy.live,physical.action.live}){
        if(!action)continue;
        std::array<mem::Handle,2> roles{};
        if(!mem::Read(action+0x1108,roles))return State::Unknown;
        if((vr::SameHandle(roles[0],npc.handle)&&vr::SameHandle(roles[1],player))||
           (vr::SameHandle(roles[1],npc.handle)&&vr::SameHandle(roles[0],player)))return State::Committed;
    }
    if(sourceAction&&sourceAction==enemy.live&&sourceGeneration==enemy.generation)return State::Committed;
    if(!sourceKnown)return State::Unknown;
    tw_player_paired::detail::Process after{};
    return npc.Matches(map.actor)&&mem::Seat(0)==player&&mem::Resolve(player)==body&&
        tw_player_paired::detail::Resolve(address,after)&&after==enemy&&
        tw_player_paired::detail::Observe(mem::game,body,true)==physical?State::Free:State::Unknown;
}
// The near-guest runner remains ordinary AI. Both player controllers can acquire
// a two-character action, including when the other PC initiated the finisher.
inline bool OnlyReplicaTarget(const std::array<mem::Handle,2>& roles,const mem::Handle& npc,
                              const mem::Handle& physical,const mem::Handle& replica){
    if(vr::NoActor(physical)||vr::NoActor(replica)||vr::SameHandle(physical,replica))return false;
    return (vr::SameHandle(roles[0],npc)&&vr::SameHandle(roles[1],replica))||
           (vr::SameHandle(roles[1],npc)&&vr::SameHandle(roles[0],replica));
}
inline runner_guest_position::Action IndependentAction(std::uintptr_t body,Id id,std::uint32_t generation,
                                                      bool runnerSwingOnly,bool protectSelectedTarget=false,Id* soloMove=nullptr,Id* observedMove=nullptr,
                                                      bool verifySelectedTarget=false,bool verifiedDog=false,
                                                      tw_player_paired::detail::Process* participant=nullptr,bool* otherPlayer=nullptr){
    using Stage=runner_guest_position::Action;
    const auto base=mem::game;
    const auto slotFor=[&]()->std::uintptr_t{
        // A verified dog may share the two pinned NPC accessors. Do not infer a dog class from them.
        if(!verifiedDog&&enemy_animation::Family(body)!=2)return ControllerActionSlot(base,body);
        std::uintptr_t table{},agent{},data{},ctl{},method{};
        if(!mem::Read(body,table)||!mem::Read(table+0xe90,method)||method!=base+0x4d1c90||
           !mem::Read(body+0x1bc8,agent)||!agent||!mem::Read(agent+8,data)||!data||!mem::Read(data+0x28,ctl)||!ctl||
           !mem::Read(ctl,table)||!mem::Read(table+0xe8,method)||method!=base+0x623810)return 0;
        return ctl+0x18;
    };
    const auto slot=slotFor();
    tw_player_paired::detail::Process action{};
    const auto identity=guest_combat::Identify(body);
    if(!slot||!id||identity.id!=id||identity.handle.generation!=generation||!identity.Matches(body)||
       !tw_player_paired::detail::Resolve(slot,action))return Stage::Unreadable;
    if(participant)*participant=action;
    std::optional<tw_player_paired::detail::Observation> soloRows;
    std::optional<std::array<mem::Handle,2>> replicaRoles;
    const auto registered=[&]{
        tw_player_paired::detail::Observation seed{};seed.action=action;
        return tw_player_paired::detail::ObserveRows(base,body,seed,true);
    };
    if(action.live){
        std::uintptr_t def{};Id name{};
        if(!mem::Read(action.live+0xe90,def)||!def||!mem::Read(def,name)||!name)return Stage::Unreadable;
        if(observedMove)*observedMove=name;
        if(soloMove){
            *soloMove=name;
            std::array<mem::Handle,2> roles{};
            if(!mem::Read(action.live+0x1108,roles))return Stage::Unreadable;
            for(const auto& role:roles){
                if(!role.slot||vr::SameHandle(role,identity.handle))continue;
                if(!verifySelectedTarget)return Stage::Engaged;
                if(protectSelectedTarget){
                    if(!OnlyReplicaTarget(roles,identity.handle,mem::Seat(0),mem::Seat(1)))return Stage::Engaged;
                    replicaRoles=roles;
                }
                soloRows=registered();
                if(!bystander::OnlyRegisteredClicker(*soloRows,{body,id,identity.handle.slot,generation})){
                    if(otherPlayer)*otherPlayer=!vr::SameHandle(role,mem::Seat(0));
                    return Stage::Engaged;
                }
                break;
            }
        }
        if(runnerSwingOnly&&!runner_guest_position::SoloSwing(name))return Stage::Engaged;
    }
    for(unsigned seat=0;seat<2;++seat){
        const auto handle=mem::Seat(seat);
        const auto player=mem::Resolve(handle);
        if(!player||player==body)return Stage::Unreadable;
        const auto view=tw_player_paired::detail::Observe(base,player,true);
        if(view.state==tw_player_paired::State::Unverified||mem::Seat(seat)!=handle)return Stage::Unreadable;
        if(action.live&&view.action.live==action.live){
            if(otherPlayer)*otherPlayer=seat!=0;
            return Stage::Engaged;
        }
        for(const auto& row:view.rows)if(row.process.live==body){
            if(participant)*participant=view.action;
            if(otherPlayer)*otherPlayer=seat!=0;
            return Stage::Engaged;
        }
        // Protect the local player's target before the paired animation begins.
        // On the guest the host's solo lead-in can still follow the host clicker.
        if(protectSelectedTarget&&seat==0&&view.action.live){
            mem::Handle defender{};
            if(!mem::Read(view.action.live+0x1118,defender))return Stage::Unreadable;
            if(vr::SameHandle(defender,identity.handle)){
                if(participant)*participant=view.action;
                return Stage::Engaged;
            }
        }
    }
    tw_player_paired::detail::Process after{};
    if(replicaRoles){
        std::array<mem::Handle,2> current{};
        if(!mem::Read(action.live+0x1108,current)||current!=*replicaRoles||
           !OnlyReplicaTarget(current,identity.handle,mem::Seat(0),mem::Seat(1)))return Stage::Unreadable;
    }
    if((soloRows&&registered()!=*soloRows)||!identity.Matches(body)||slotFor()!=slot||
       !tw_player_paired::detail::Resolve(slot,after)||after!=action)return Stage::Unreadable;
    return action.live?Stage::Swing:Stage::Chase;
}
inline enemy_motion::RootAction DogController(std::uintptr_t body,Id id,std::uint32_t generation){
    using A=runner_guest_position::Action;using R=enemy_motion::RootAuthority;
    Id move{};
    const auto state=IndependentAction(body,id,generation,false,true,&move,nullptr,false,true);
    return {state==A::Chase?R::AI:state==A::Engaged?R::Participant:state==A::Swing?R::Combat:R::Unreadable,move};
}
inline enemy_motion::RootAction HostRootController(std::uintptr_t body,Id id,std::uint32_t generation){
    using A=runner_guest_position::Action;using R=enemy_motion::RootAuthority;
    Id move{};
    tw_player_paired::detail::Process participant{};
    bool otherPlayer{};
    const auto state=IndependentAction(body,id,generation,false,false,&move,nullptr,true,false,&participant,&otherPlayer);
    if(state==A::Unreadable)return {R::Unreadable,move};
    if(state==A::Engaged)return {R::Participant,move,participant.slot,participant.generation,participant.live,otherPlayer};
    return {state==A::Chase?R::AI:R::Solo,move};
}
inline enemy_motion::RootAction OrdinaryRootController(std::uintptr_t body,Id id,std::uint32_t generation){
    using R=enemy_motion::RootAuthority;
    using A=runner_guest_position::Action;
    Id move{};
    // Confirm a replica-only nomination before yielding. The physical player
    // can own the fight even while only the NPC is registered on its track.
    const auto state=IndependentAction(body,id,generation,false,true,&move,nullptr,enemy_animation::Family(body)==2);
    if(state==A::Unreadable)return {R::Unreadable,move};
    if(state==A::Engaged)return {R::Participant,move};
    if(state==A::Chase)return {R::AI};
    if(runner_guest_position::SoloSwing(move)||runner_swing::Part(move)!=runner_swing::ContactPart::Other||
       move==r97_melee::FrenzyAnnounce)return {R::Combat,move};
    for(const auto& sweep:stalker_swings::Sweeps)
        if(move==sweep.idle||move==sweep.approach||move==sweep.strike||move==sweep.tell||move==sweep.combo)return {R::Combat,move};
    return {R::Solo,move};
}
inline runner_guest_position::Action IndependentRunner(std::uintptr_t body,Id id,std::uint32_t generation){
    return IndependentAction(body,id,generation,true);
}
inline runner_guest_position::Action NavigationAction(std::uintptr_t body,Id id,std::uint32_t generation){
    return IndependentAction(body,id,generation,false);
}
inline enemy_motion::Navigation SetterNavigation(std::uintptr_t body,Id id,std::uint32_t generation){
    using A=runner_guest_position::Action;
    Id move{};
    const auto action=IndependentAction(body,id,generation,false,enemy_animation::Family(body)==1,nullptr,&move);
    switch(action){
        case A::Chase:return {"Chase",0};
        case A::Swing:return {"Swing",move};
        case A::Engaged:return {"Engaged",move};
        default:return {};
    }
}
inline runner_guest_position::Action NavigationForSpawner(std::uintptr_t body,Id id,std::uint32_t generation,Id spawner){
    (void)spawner;
    return IndependentAction(body,id,generation,false,enemy_animation::Family(body)==1);
}
// The owner recorded a single authored NPC track at the native start. A
// navigation worker only observes handles; it never invokes script getters.
inline enemies::ClickerOpening SoloClickerOpening(const enemy_animation::Map& m,unsigned slot){
    if(slot>=vr::sources.size()||m.scope!=enemies::scopeVersion.load()||enemy_animation::host||
       !infected_archetype::Clicker(m.spawner))return {};
    vr::Pair pair;vr::Action action;Id began{};
    {
        std::unique_lock guard(vr::sourcesLock,std::try_to_lock);if(!guard)return {};
        const auto& row=vr::sources[slot];
        if(row.scope!=m.scope||!row.move.episode||row.move.ended||row.move.phase.index||!row.soloClip||
           row.action.name!=r97_melee::FrenzyAnnounce||row.pair.peer!=m.peerId||row.pair.enemy.spawner!=m.spawner||
           row.pair.enemy.occurrence!=m.occurrence||row.pair.attackerBody!=m.actor||row.pair.attacker.id!=m.id||
           row.pair.attacker.handle.slot!=m.handle||row.pair.attacker.handle.generation!=m.generation)return {};
        pair=row.pair;action=row.action;began=row.started;
    }
    const auto at=GetTickCount64();
    if(r97_melee::Owns(m.scope,m.id,at)||paired_melee::channel.Protect(m,at)||
       mem::Seat(0)!=pair.defender.handle||mem::Resolve(pair.defender.handle)!=pair.defenderBody||
       !pair.defender.Matches(pair.defenderBody)||!pair.attacker.Matches(m.actor)||
       IndependentAction(m.actor,m.id,m.generation,false,true)!=runner_guest_position::Action::Swing)return {};
    const auto defender=tw_player_paired::detail::Observe(mem::game,pair.defenderBody,true);
    if(defender.state==tw_player_paired::State::Unverified||defender.action.live)return {};
    const auto addr=ControllerActionSlot(mem::game,m.actor);tw_player_paired::detail::Process enemy{};
    if(!addr||!tw_player_paired::detail::Resolve(addr,enemy)||!enemy.live||enemy.live!=action.instance||
       enemy.generation!=action.generation)return {};
    return {enemy.live,enemy.generation,began};
}
// Compare the two game-owned current actions at the guest's position writer.
inline enemies::SharedAction PhysicalAction(const enemy_animation::Map& map){
    if(!native_join::shared.actorAllowed.load(std::memory_order_relaxed))return {};
    const auto base=mem::game;
    const auto npc=CurrentHandle(base,map.actor);
    const auto action=mem::Resolve(npc);
    if(!action)return {};
    const auto seat=mem::Seat(0);
    const auto player=mem::Resolve(seat);
    const auto victim=guest_combat::Identify(map.actor);
    if(!player||!victim.id||victim.id!=map.id||victim.handle.generation!=map.generation)return {};
    const auto view=tw_player_paired::detail::Observe(base,player);
    if(view.state==tw_player_paired::State::Unverified||view.action.live!=action)return {};
    const bool performing=std::any_of(view.rows.begin(),view.rows.end(),[&](const auto& row){
        return row.table==base+tw_player_paired::PlayerRow&&row.process.live==player&&
               row.process.slot==seat.slot&&row.process.generation==seat.generation;
    });
    if(!performing)return {};
    std::uintptr_t def{};Id name{};
    if(mem::Read(action+0xe90,def)&&def)mem::Read(def,name);
    if(CurrentHandle(base,map.actor)!=npc||mem::Resolve(npc)!=action||mem::Seat(0)!=seat||
       !victim.Matches(map.actor)||tw_player_paired::detail::Observe(base,player)!=view)return {};
    return {true,name,npc.slot,npc.generation,action};
}
// Only the confirmed two-actor stock impact can keep drawing through a
// native allocation change. Both controllers, authored tracks and current
// performer identities are checked again at the guest's actual draw.
inline bool ImpactAttached(std::uintptr_t base,const Proof& p,std::uintptr_t body,mem::Handle npc,bool allowReplacement){
    const auto& pair=p.pair;
    const auto instance=mem::Resolve(npc);
    if(!instance||!npc.generation)return false;
    const bool original=instance==p.action.instance;
    if(original?npc.generation!=p.action.generation:(!allowReplacement||!p.action.lineage.Valid()))return false;
    std::uintptr_t slot{};
    vr::Action action{instance,p.action.name,{},npc.generation};
    if(!mem::Read(instance+0x80,slot)||slot!=npc.slot||!mem::Read(instance+0xd18,action.lineage)||
       action.lineage!=p.action.lineage||!p.impactDefinition)return false;
    const auto player=mem::Player(p.seat);
    if(!pair.attacker.Matches(player))return false;
    const auto obs=tw_player_paired::detail::Observe(base,player,true);
    if(obs.state==tw_player_paired::State::Unverified||obs.action.live!=instance||
       obs.action.slot!=npc.slot||obs.action.generation!=npc.generation)return false;
    bool sawPlayer=false,sawEnemy=false;
    for(const auto& row:obs.rows){
        if(!row.address)continue;
        if(row.process.live==player&&!sawPlayer&&row.id==pair.attacker.id&&
           row.process.generation==pair.attacker.handle.generation)sawPlayer=true;
        else if(row.process.live==body&&!sawEnemy&&row.id==pair.defender.id&&
                row.process.generation==pair.defender.handle.generation)sawEnemy=true;
        else return false;
    }
    if(!original&&(!sawPlayer||!sawEnemy))return false;
    const auto selected=[&]{
        std::array<mem::Handle,3> roles{};
        return tw_player_dodge_root::CurrentDefinition(action)==p.impactDefinition&&ImpactDefinition(p.impactDefinition,action.name)&&
               mem::Read(instance+0x1108,roles)&&roles[0].generation==pair.attacker.handle.generation&&
               roles[1].generation==pair.defender.handle.generation&&mem::Resolve(roles[0])==player&&
               mem::Resolve(roles[1])==body&&vr::NoActor(roles[2]);
    };
    return selected()&&CurrentHandle(base,body)==npc&&mem::Resolve(npc)==instance&&
           mem::Player(p.seat)==player&&pair.attacker.Matches(player)&&pair.defender.Matches(body)&&
           tw_player_paired::detail::Observe(base,player,true)==obs&&selected();
}
inline bool Attached(std::uintptr_t base,const Proof& p,std::uintptr_t body,bool allowReplacement=false){
    const auto& pair=p.pair;
    if(!p.scope||!p.episode||p.seat>1||!p.action.instance||!p.action.generation||
       !pair.defender.Matches(body)||!pair.attacker.Matches(mem::Player(p.seat)))return false;
    const auto handle=CurrentHandle(base,body);
    if(p.kind==Kind::Impact)return ImpactAttached(base,p,body,handle,allowReplacement);
    std::uintptr_t slot{};
    if(handle.generation!=p.action.generation||mem::Resolve(handle)!=p.action.instance||
       !mem::Read(p.action.instance+0x80,slot)||slot!=handle.slot)return false;
    const auto def=tw_player_dodge_root::CurrentDefinition(p.action);
    std::array<mem::Handle,2> roles{};
    if(!def||!mem::Read(p.action.instance+0x1108,roles)||!vr::SameHandle(roles[1],pair.defender.handle)||
       (!vr::SameHandle(roles[0],pair.attacker.handle)&&(p.kind==Kind::Finisher||!vr::NoActor(roles[0]))))return false;
    return CurrentHandle(base,body)==handle&&mem::Resolve(handle)==p.action.instance&&
           tw_player_dodge_root::CurrentDefinition(p.action)==def&&pair.defender.Matches(body);
}

struct Stage {
    Proof proof{};
    vr::Move move{};
    nr_enemy::Link link{};
    bool evaluated{},allowReplacement{};
};
struct Plays {std::array<Stage,2> recent{};};
inline std::shared_mutex lock;
inline std::unordered_map<Id,Plays> plays;
inline Id tableScope{};
inline std::atomic<Id> activeScope{};
#include "infected_cover_trace.inl"
struct Counts {std::atomic<Id> accepted{},commands{},core{};};
inline std::array<Counts,6> counts;
inline Counts& Count(const Proof& p){return counts[p.seat*3+static_cast<unsigned>(p.kind)];}

// The selected native allocation may finish naturally. A later allocation
// can inherit its draw only while the signed impact is still the active stage.
inline void AdvanceImpact(Id scope,unsigned seat,const vr::Move& m,const nr_enemy::Link& link){
    if(!m.witnessedPair||!m.episode||!scope||activeScope.load(std::memory_order_acquire)!=scope)return;
    coverTrace.Advance(scope,seat,m,link,GetTickCount64());
    const auto id=link.host?m.hostId:m.guestId,peer=link.host?m.guestId:m.hostId;
    std::unique_lock guard(lock);
    const auto found=plays.find(id);
    if(tableScope!=scope||found==plays.end())return;
    for(auto& stage:found->second.recent){
        const auto& p=stage.proof;
        if(!stage.allowReplacement||p.seat!=seat||p.host!=link.host||p.pair.peer!=peer||
           p.pair.enemy.spawner!=m.spawner||p.pair.enemy.occurrence!=m.ordinal)continue;
        const bool ended=m.episode==p.episode&&m.phase.index==p.phase&&m.ended&&m.name==p.action.name;
        if(ended||m.episode>p.episode||(m.episode==p.episode&&m.phase.index>p.phase))stage.allowReplacement=false;
    }
}

inline void Remember(const Proof& p,const vr::Move& move,const nr_enemy::Link& link){
    if(!p.scope||!p.episode||p.seat>1||!p.pair.enemy||!p.pair.peer||!p.pair.attacker.id||
       !p.pair.defender.id||p.pair.defender.id!=p.pair.enemy.id||p.pair.attacker.id==p.pair.defender.id||
       !p.action.instance||!p.action.generation||!r20_off_guard::Infected(p.pair.defenderBody))return;
    std::unique_lock guard(lock);
    if(p.scope!=enemies::scopeVersion.load(std::memory_order_acquire))return;
    if(tableScope!=p.scope){plays.clear();tableScope=p.scope;activeScope.store(p.scope,std::memory_order_release);}
    if(plays.size()>=encounter_join::MaxEnemies&&!plays.contains(p.pair.defender.id)){
        std::erase_if(plays,[](const auto& row){
            for(const auto& stage:row.second.recent){
                const auto& candidate=stage.proof;
                if(!candidate.episode)continue;
                const auto body=mem::Resolve(candidate.pair.defender.handle);
                if(body&&Attached(mem::game,candidate,body,stage.allowReplacement))return false;
            }
            return true;
        });
        if(plays.size()>=encounter_join::MaxEnemies)return;
    }
    auto& recent=plays[p.pair.defender.id].recent;
    if(recent[0].proof==p||recent[1].proof==p)return;
    recent[1]=recent[0];recent[0]={p,move,link,false,p.kind==Kind::Impact};++Count(p).accepted;
    if(p.kind==Kind::Impact)coverTrace.Begin(p,move,link,GetTickCount64());
}
// The actor controllers can detach before the network END arrives. Keep the
// identity of the stage we actually accepted separate from its current attachment.
inline std::optional<Proof> RecordedImpact(Id scope,unsigned seat,const nr_enemy::Link& link,
                                          const vr::Move& m,const vr::Pair& pair,const vr::Action& action){
    if(!scope||scope!=activeScope.load()||scope!=enemies::scopeVersion.load()||
       !enemies::worldActive.load()||!native_join::shared.actorAllowed.load()||
       !action.instance||!action.generation||action.name!=m.name)return {};
    std::shared_lock guard(lock);
    const auto found=plays.find(pair.enemy.id);
    if(tableScope!=scope||found==plays.end())return {};
    for(const auto& stage:found->second.recent){
        const auto& p=stage.proof;
        if(p.kind!=Kind::Impact||p.scope!=scope||p.seat!=seat||p.host!=link.host||p.episode!=m.episode||
           p.action!=action||!p.impactDefinition||p.pair.enemy!=pair.enemy||p.pair.peer!=pair.peer||
           p.pair.attacker!=pair.attacker||p.pair.defender!=pair.defender||stage.move.phase!=m.phase||
           !r97_melee::ValidContactFrames(stage.move)||!r97_melee::SameVictimEpisode(stage.move,m)||
           (seat==1&&stage.move.contactFrames!=m.contactFrames)||
           stage.link.hostBoot!=link.hostBoot||stage.link.joinBoot!=link.joinBoot||
           stage.link.run!=link.run||stage.link.encounter!=link.encounter)continue;
        auto proof=p;
        proof.pair=pair;
        return proof;
    }
    return {};
}
template<class Visit> inline bool WithAttached(const r97_roots::Key& key,std::uintptr_t body,Id id,Id peer,
                                              std::uint32_t generation,bool host,bool firstFrame,Visit visit){
    const auto scope=key.scope;
    if(!scope||scope!=activeScope.load(std::memory_order_acquire)||scope!=enemies::scopeVersion.load()||
       !enemies::worldActive.load()||!native_join::shared.actorAllowed.load())return false;
    Plays candidates{};
    {
        std::shared_lock guard(lock);
        const auto found=plays.find(id);
        if(tableScope!=scope||found==plays.end())return false;
        candidates=found->second;
    }
    for(const auto& stage:candidates.recent){
        const auto& p=stage.proof;
        if((firstFrame&&stage.evaluated)||p.host!=host||p.scope!=scope||p.pair.enemy.spawner!=key.spawner||p.pair.enemy.occurrence!=key.occurrence||
           p.pair.peer!=peer||p.pair.defender.handle.generation!=generation||
           !Attached(mem::game,p,body,stage.allowReplacement)||enemies::scopeVersion.load()!=scope)continue;
        if(stage.allowReplacement){
            std::shared_lock guard(lock);
            const auto found=plays.find(id);
            if(tableScope!=scope||found==plays.end()||std::none_of(found->second.recent.begin(),found->second.recent.end(),
               [&](const Stage& live){return live.proof==p&&live.allowReplacement;}))continue;
        }
        visit(stage);
        return true;
    }
    return false;
}
inline bool Owns(const r97_roots::Key& key,std::uintptr_t body,Id id,Id peer,std::uint32_t generation,bool core){
    return WithAttached(key,body,id,peer,generation,false,false,[&](const Stage& stage){
        auto& counter=Count(stage.proof);
        if(core)++counter.core;else ++counter.commands;
    });
}
inline void Evaluated(const r97_roots::Key& key,std::uintptr_t body,Id id,Id peer,std::uint32_t generation,bool host){
    WithAttached(key,body,id,peer,generation,host,true,[&](const Stage& sample){
        const auto& proof=sample.proof;
        const auto selected=CurrentHandle(mem::game,body);
        const auto bound=[&]{
            return enemies::worldActive.load()&&enemies::scopeVersion.load()==key.scope&&
                native_join::shared.actorAllowed.load()&&selected.generation&&
                vr::SameHandle(selected,CurrentHandle(mem::game,body))&&
                proof.pair.attackerBody==mem::Player(proof.seat)&&proof.pair.attacker.Matches(proof.pair.attackerBody)&&
                Attached(mem::game,proof,body,sample.allowReplacement);
        };
        const auto positions=vr::MeasureBodies(sample.link,proof.seat,body,proof.pair.attackerBody,
                                                bound,enemies::PlayerPosition,GetTickCount64);
        {
            std::unique_lock guard(lock);
            const auto row=plays.find(id);
            if(row==plays.end()||tableScope!=key.scope)return;
            auto& entries=row->second.recent;
            const auto match=std::find_if(entries.begin(),entries.end(),[&](const Stage& e){return e.proof==sample.proof;});
            if(match==entries.end()||match->evaluated||(sample.allowReplacement&&!match->allowReplacement))return;
            match->evaluated=true;
        }
        player_dodge::playerMeleeJournal.Note(sample.move,proof.seat?"copy-infected-action-evaluated":"owner-infected-action-evaluated",
                                              sample.link,0,nullptr,0,positions);
    });
}
inline std::string Status(){
    std::string out="{";
    constexpr const char* labels[]{"physicalFlinch","physicalFinisher","physicalImpact","partnerFlinch","partnerFinisher","partnerImpact"};
    for(unsigned i=0;i<counts.size();++i){
        const auto& c=counts[i];
        if(i)out+=",";
        out+="\""+std::string(labels[i])+"\":{\"accepted\":"+std::to_string(c.accepted.load())+
             ",\"nativeCommandJobs\":"+std::to_string(c.commands.load())+",\"withheldSkeletonWrites\":"+std::to_string(c.core.load())+"}";
    }
    return out+",\"contextualImpacts\":true,\"coverContactTrace\":"+coverTrace.Json()+"}";
}
}
