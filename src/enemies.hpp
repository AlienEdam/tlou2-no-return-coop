#pragma once
#include "coop_profile.hpp"
#include "limb_record.hpp"
#include "combat_history.hpp"
#include "shield_state.hpp"
#include "finisher_draw_guard.hpp"
#include "rescue_alignment.hpp"
#include "finisher_presentation.hpp"
#include "paired_corpse_trace.hpp"
#include "human_root_rules.hpp"
#include "thrown_stun_owner.hpp"
#include "human_motion_stance.hpp"
#include "lib/method6/enemy/human_ground.hpp"
#include "lib/method6/enemy/human_stream.hpp"
#include "prototype_decisions.hpp"
#include "search_capture.hpp"
#include "rescue_damage.hpp"
#include "enemy_shots.hpp"
#include "tw_player_root_commit.hpp"
#include "start_report.hpp"
#include "encounter_scaling.hpp"
#include "encounter_outcome.hpp"
#include "spawn_choices.hpp"
#include "fall_guard.hpp"
#include "infected_motion_counts.hpp"
#include "runner_trace.hpp"
#include "third_party/minhook/include/MinHook.h"
#include <mutex>
#include <iomanip>
#include "enemy_transport.hpp"
#include "enemy_ping_stock_pins.hpp"
#include "enemy_wound_pins.hpp"
#include "enemy_wound_fiber.hpp"
#include "enemy_death_native.hpp"
#include "enemy_root_follow.hpp"
#include "animation_native.hpp"
#include "infected_position_recovery.hpp"
#include "infected_navigation.hpp"
#include "ordinary_locator.hpp"
#include "enemy_puppet_motion.hpp"
#include "host_motion.hpp"
#include "host_motion_timing.hpp"
#include "host_motion_feet.hpp"
#include "playback_options.hpp"
#include "tw_player_locator.hpp"
#include "host_hit_reach.hpp"
#include "human_state_native.hpp"
#include "retail_pins.hpp"
#include "lib/run-join/encounter-join/pins.hpp"
#include "lib/enemy/group.hpp"
#include "lib/enemy/native.hpp"
#include "lib/enemy/pins.hpp"
#include "practice_room.hpp"
#include "victim_dodge.hpp"
#include "melee_query.hpp"
#include "victim_roots.hpp"
#include "melee_getter.hpp"
#include "status_writer.hpp"
#include "grab.hpp"
#include "player_dodge.hpp"
#include "infected_finisher_order.hpp"
#include "arcade_roster.hpp"

namespace standalone::enemies {
inline void Configure(bool host){
    book.Configure(host?encounter_join::Role::Host:encounter_join::Role::Join,true,encounter_join::EnemyFollow::On,
        [](const nr_enemy::Key& key,unsigned slot,std::uint64_t peer,std::uint32_t generation,std::uint64_t now){
            return infected_finisher_order::NoticeVisual(r97_melee::playerDodges,infected_finisher_order::observer,
                                                        scopeVersion.load(),now,key,slot,peer,generation);
        });
    book.HostAuthority(true,encounter_join::GuestDeathAuthority::PlayerLethal);
    channel.SetCapabilities(nr_enemy::CapAuthority|nr_enemy::CapHits);
}
namespace ep=encounter_join_pin;
using nr_enemy::Native;
using encounter_join::EnemyReading;
inline std::uintptr_t base{};
inline std::atomic<Native> originalSpawn{};
inline std::atomic<bool> installed{},worldActive{};
inline std::atomic<std::uint64_t> repaired{},repairRefused{},adopted{},missingTerminal{},rootsApplied{},rootRefused{};
inline std::atomic<unsigned> owned{},parked{},activePairs{};
inline nr_enemy::Group group;
inline std::recursive_mutex spawnCalls;
struct RepairedBody {nr_enemy::Key key{};std::uintptr_t actor{};guest_combat::Actor identity{};};
inline std::array<RepairedBody,encounter_join::MaxEnemies> repairedBodies{}; // accessed under spawnCalls
inline enemy_wound_fiber::ReplayIdentity applyingHostHealth;
struct HealthScope{
    enemy_wound_fiber::ReplayIdentity::Scope owner;
    explicit HealthScope(std::uint64_t id):owner(applyingHostHealth,id){}
};

struct Game {
    void* context{};
    bool held{},faulted{};
    std::span<const std::uint64_t> rootCandidates{};
    bool Faulted()const{return faulted;}
    std::uintptr_t WaveActor(std::uint64_t id)const{
        return base&&context?nr_enemy::Adapter(base,context).IdentityBinding(id).actor:0;
    }
    bool HostWillDriveRoot(std::uint64_t id,std::uint64_t now);
    std::uint64_t Tick()const{return GetTickCount64();}
    std::uint64_t Call(const encounter_start_pin::Target& target,std::uint64_t count,const std::uint64_t* args){
        std::uint64_t out[2]{};
        if(!context||!nr_enemy::GuardedNative(reinterpret_cast<Native>(base+target.rva),out,count,args,context))faulted=true;
        return out[0];
    }
    bool Paused(){return held||Call(encounter_start_pin::Paused,0,nullptr)!=0;}
    bool InHub(){return Call(encounter_start_pin::InHub,0,nullptr)!=0;}
    std::uint64_t Faction(std::uint64_t id){return Call(ep::ObjectFaction,1,&id);}
    std::optional<EnemyReading> ReadHeldEnemyLife(std::uint64_t id,std::uint32_t generation);
    EnemyReading ReadEnemyLife(std::uint64_t id){
        EnemyReading reading;
        reading.alive=Call(ep::NpcAlive,1,&id)!=0;
        if(!reading.alive)reading.killed=Call(ep::NpcKilled,1,&id)!=0;
        return reading;
    }
    void ReleaseKilledHumanGrab(std::uint64_t id);
    EnemyReading ReadEnemy(std::uint64_t id){
        auto reading=ReadEnemyLife(id);
        if(!reading.alive)return reading;
        const auto pointer=Call(ep::ObjectPosition,1,&id);
        std::array<float,3> point{};
        if(nr_enemy::Read(pointer,point)&&std::isfinite(point[0])&&std::isfinite(point[1])&&std::isfinite(point[2])){
            reading.located=true;reading.x=point[0];reading.y=point[1];reading.z=point[2];
        }
        const auto health=std::bit_cast<float>(static_cast<std::uint32_t>(Call(ep::ObjectHealth,1,&id)));
        reading.health=std::isfinite(health)?health:0.0f;
        return reading;
    }
    bool FollowMelee(unsigned slot,std::uint64_t id,EnemyReading& reading,std::uint64_t now);
    encounter_join::MeleeBody MeleeBinding(std::uint64_t id,std::uintptr_t actor)const;
    encounter_join::PairOwner RegisteredPartner(std::uint64_t id,std::uintptr_t& actor)const;
    encounter_join::PeerDeath PeerDeathState(std::uint64_t id)const{
        using State=encounter_join::PeerDeath;
        namespace mem=native_join::native;
        const auto seat=mem::Seat(0);
        const auto player=guest_combat::Identify(mem::Resolve(seat));
        if(!context||!id||!player.id||player.id==id)return State::Unavailable;
        // A transient query failure postpones this enemy only. It must not stop roster polling.
        Game query{context};
        const auto enemyAction=melee_query::Read(query,id);
        if(melee_query::Pairs(enemyAction,player.id,id))return State::Paired;
        if(!enemyAction.valid)return State::Unavailable;
        const auto playerAction=melee_query::Read(query,player.id);
        if(!playerAction.valid||!player.Matches(mem::Resolve(mem::Seat(0))))return State::Unavailable;
        return melee_query::Pairs(playerAction,player.id,id)?State::Paired:State::Ready;
    }
    template<class Current> encounter_join::DeathAttempt MirrorPeerDeath(std::uint64_t id,std::uint64_t peer,
        const encounter_join::DeathAction& previous,Current current);
    bool Die(std::uint64_t id){
        if(practice::Exact(id))return false;
        const HealthScope scope(id);
        const std::uint64_t args[5]={id,0,0,0,1};Call(ep::NpcDie,5,args);
        return !Faulted();
    }
    static bool ScriptedHealth(std::uint64_t id){
        const auto place=boss_infected::current.load();
        return boss_infected::ScriptRoom(place.sub)&&boss_infected::ExactRole(place.sub,id);
    }
    void ObserveRosterHealth(std::uint64_t id,float before,float requested)const{
        rescue_damage::Roster(scopeVersion.load(),GetTickCount64(),id,before,requested);
    }
    void SetHealth(std::uint64_t id,float health){
        const HealthScope scope(id);const std::uint64_t args[2]={id,std::bit_cast<std::uint32_t>(health)};Call(ep::SetHealth,2,args);
    }
    std::uint64_t Locator(std::uint64_t location){
        const std::uint64_t args[2]={location,1};
        const auto frame=Call(ep::SpawnerLocator,2,args);
        std::array<float,3> point{};
        if(!frame||!nr_enemy::Read(frame+0x30,point)||point==std::array<float,3>{})return 0;
        for(float value:point)if(!std::isfinite(value)||std::fabs(value)>100000)return 0;
        return frame;
    }
    bool MoveTo(std::uint64_t id,std::uint64_t location){
        const auto frame=Locator(location);
        if(!id||!nr_enemy::ValidLocator(frame,root_write::Writer::Teleport))return false;
        const std::uint64_t args[2]={id,frame};Call(ep::TeleportTo,2,args);return !faulted;
    }
    std::uintptr_t Place(std::uint64_t id,float x,float y,float z,root_write::Writer writer){
        if(!id||!nr_enemy::ValidPoint({x,y,z},writer))return 0;
        const auto frame=Call(ep::ObjectLocator,1,&id);
        if(!nr_enemy::ValidLocator(frame,writer))return 0;
        alignas(16) const float point[4]={x,y,z,1.f};
        const std::uint64_t args[2]={frame,reinterpret_cast<std::uintptr_t>(point)};
        Call(ep::SetLocatorPosition,2,args);
        return !faulted&&nr_enemy::ValidLocator(frame,writer)?frame:0;
    }
    bool WalkTo(std::uint64_t id,float x,float y,float z){
        const auto frame=Place(id,x,y,z,root_write::Writer::ScriptLocator);if(!frame)return false;
        const std::uint64_t args[8]={id,frame,0,0,0,0,0,0};Call(ep::NpcMoveTo,8,args);return !faulted;
    }
    bool LeashTo(std::uint64_t id,float x,float y,float z){
        const auto frame=Place(id,x,y,z,root_write::Writer::Teleport);if(!frame)return false;
        const std::uint64_t args[2]={id,frame};Call(ep::TeleportTo,2,args);return !faulted;
    }
    bool OnScreen(float x,float y,float z){
        alignas(16) const float point[4]={x,y,z,1.0f};
        const std::uint64_t args[2]={reinterpret_cast<std::uintptr_t>(point),0};return Call(ep::IsOnScreen,2,args)!=0;
    }
};

inline constexpr encounter_start_pin::Target RosterSet{"is-level-set-loaded?",0xd4bb50,190,0xd04f4275aa507004ULL},
    RosterLevel{"is-level-loaded?",0xd4ba80,197,0xd206f64c1ba9485bULL},
    RosterSpawner{"spawner-exists?",0xd61720,135,0xa7fa0016f59df788ULL};
inline std::atomic<bool> rosterPins{};
inline wave_roster::Proof RosterResidency(Game& game,std::size_t type,std::uint64_t recipe){
    if(!rosterPins||!base||!game.context)return wave_roster::Proof::Unchecked;
    auto query=[&](const auto& pin,std::uint64_t arg){return !game.Faulted()&&game.Call(pin,1,&arg)==1;};
    const auto proof=wave_roster::Resident(type,recipe,[&](auto id){return query(RosterSet,id);},
        [&](auto id){return query(RosterLevel,id);},[&](auto id){return query(RosterSpawner,id);});
    return game.Faulted()?wave_roster::Proof::Unchecked:proof;
}
inline void PlaceNewWave(Game&,const encounter_join::EnemyBook::SpawnReservation&,std::uint64_t);
inline void PlaceLateHuman(Game&,const encounter_join::EnemyBook::SpawnReservation&,std::uint64_t);
inline void CancelReleasedMotion(std::uintptr_t body);
inline void PlaceSignedBirth(Game&,wave_spawns::Scope,const wave_spawns::Birth&,wave_spawns::LocalBody,std::uint64_t);
inline std::atomic<std::uint64_t> signedBirthReadbacks{},signedBirthCorrections{},ordinaryGapRecoveries{};
inline std::atomic<std::uint64_t> lateHumanRoots{},initialRoots{},hostLocators{},commandRoots{},drawTimedRoots{},projectionReads{};
inline std::atomic<std::uint64_t> hostRootSequence{};
inline nr_enemy::View FindLocal(std::uint64_t id){return book.Local(id);}
inline nr_enemy::View FindActor(const guest_combat::Actor& actor){
    const auto v=book.Local(actor.id);
    if(v.enrolledHandle&&(!v.AdmitsBody(actor.id,actor.handle.slot,actor.handle.generation)||
       !actor.Matches(native_join::native::Resolve(actor.handle))))return {};
    return v;
}
inline nr_enemy::Binding Resolve(void* context,const nr_enemy::Key& key){
    const auto view=book.TrialView(key.spawner,key.occurrence);
    if(!context||!key||view.key!=key||!view.paired||!view.alive||view.friendly)return {};
    const auto b=nr_enemy::Adapter(base,context).IdentityBinding(key.id);
    return guest_combat::EnrolledBody(view,b.actor,b.id,b.generation)?b:nr_enemy::Binding{};
}
inline std::uintptr_t AudioBody(const nr_enemy::View& row,const nr_enemy::Binding& bound){
    const auto who=guest_combat::Identify(bound.actor);
    if(!who.id||who.id!=row.key.id||who.handle.generation!=bound.generation||
       !row.AdmitsBody(who.id,who.handle.slot,who.handle.generation)||!who.Matches(bound.actor))return 0;
    return bound.actor;
}
inline bool World(Game& game){
    std::uint8_t mode{},run{};
    return nr_enemy::Read(base+0x4169f98,mode)&&mode==1&&nr_enemy::Read(base+0x4162d50,run)&&run==1&&!game.InHub()&&!game.Faulted();
}
inline r97_look::Key LookKey(const encounter_join::EnemyBook::SpawnReservation& k,const nr_enemy::Link& link,std::uint64_t version){
    const bool active=link.connected&&link.enabled&&k.run==link.run&&(!link.encounter||k.encounter==link.encounter);
    return {k.run,k.encounter,k.generation,k.spawner,k.occurrence,{version,link.hostBoot,link.joinBoot,k.run,k.encounter,active,link.host}};
}
struct BirthDeadline {std::uint64_t version{},spawner{};};
inline thread_local BirthDeadline birthDeadline{};
inline bool ConsumeBirthDeadline(std::uint64_t version,std::uint64_t spawner){
    const auto deadline=birthDeadline;birthDeadline={};
    return deadline.version==version&&deadline.spawner==spawner;
}
#include "spore_cloud_native.inl"
inline evidence::Point SpawnPosition(std::uintptr_t actor){
    nr_enemy::pose::NativePose pose{};
    return actor&&enemy_animation::ReadRoot(actor,pose)?evidence::Point::From(pose.position):evidence::Point{};
}
template<class Key> inline void SpawnEvidence(const Key& key,std::uint64_t id,std::uintptr_t actor,bool host,std::uint64_t other=0,bool repair=false){
    if(!id||!actor||guest_combat::Identify(actor).id!=id)return;
    if(!trace_options::placement){
        if(host)encounter_scaling::hunted.Spawn(id);
        return;
    }
    evidence::Spawn e{scopeVersion.load(),key.spawner,key.occurrence,host?id:other,id,GetTickCount64(),0,host,SpawnPosition(actor)};
    if(host){
        encounter_scaling::hunted.Spawn(id);
        e.p1=SpawnPosition(native_join::native::Player(0));e.p2=SpawnPosition(native_join::native::Player(1));
    }
    if(host)evidence::spawns.Note(e);
    else evidence::spawns.Constructor(e,repair);
}
#include "wave_spawn_native.inl"
#include "boss_infected_native.inl"
#include "theater_native.inl"
#include "arcade_native.inl"
inline bool WaveGate(std::uint64_t spawner,std::uint64_t vmFrame,std::uint64_t now,std::uint64_t scriptFrame){
    birthDeadline={};
    const auto version=scopeVersion.load();
    auto link=channel.Raw();
    auto* attempt=wave_trace::active;
    auto* trace=attempt?&attempt->row:nullptr;
    if(trace){
        attempt->guest=!link.host;trace->vm=vmFrame;trace->scope=version;trace->frame=scriptFrame;
        trace->room={link.hostBoot,link.joinBoot,link.run,link.encounter};trace->end="stale link";
    }
    if(link.host||!link.connected||!link.enabled||!link.hostBoot||!link.joinBoot||!link.run||
       !link.at||LocalObservationAge(now,link.at)>nr_enemy::LinkFreshMs){
        if(!link.host)waveOrders.CancelLater(WaveScope(link),vmFrame);
        return false;
    }
    if(trace)trace->end="bypass";
    book.EnterStandaloneEncounter();
    if(OrderedWave(link,spawner)){
        if(!worldActive.load()){waveOrders.CancelLater(WaveScope(link),vmFrame);return false;}
        const auto s=WaveScope(link);
        const auto ordinal=assault_director::director.Ordinal(s);
        const bool managed=ordinal&&assault_director::director.GuestEnabled(s);
        const auto state=managed?assault_director::director.Current(s):std::nullopt;
        if(trace)trace->tick=now;
        const auto pick=managed?waveMembers.Next(s,ordinal,state,false,state&&state->test!=wave_test::Counts{}?spawner:0,trace):assault_members::Pick{};
        const auto choice=managed?pick.choice:DirectorChoice(s);
        if(trace){
            trace->room=wave_trace::Of(s);trace->known=true;trace->managed=managed;trace->ordinal=ordinal;
            wave_trace::Choice(*trace,choice.birth);trace->gateSlot=choice.birth.slot;
            trace->end=choice?"ready":"bypass";trace->terminal=choice.terminal;
        }
        const bool open=choice&&!choice.terminal&&!HostClosedSlot(s,choice);
        const bool missingLook=open&&!choice.body&&r97_look::Wait(LookKey(WaveKey(s,choice.birth),link,version),true);
        const auto kind=infected_archetype::registry.Find(choice?choice.birth.spawner:spawner);
        if(infected_archetype::OrdinaryRoot(kind)){
            const bool unsignedBirth=!choice&&!pick.exhausted;
            const bool missing=unsignedBirth||missingLook||(open&&!managed&&!choice.signature&&waveOrders.AwaitingSignature(s,choice,now));
            const bool wait=waveOrders.Wait(s,now,vmFrame,spawner,missing,open?r97_look::RecipeWaitMs:r97_look::BirthWaitMs);
            if(trace){
                waveOrders.TraceFrontier(s,*trace);attempt->waiting=wait;
                if(missing){trace->reason=unsignedBirth?"infected birth":"infected recipe";if(!wait)trace->end="timeout";}
            }
            if(unsignedBirth&&!wait)birthDeadline={version,spawner};
            if(missing||managed||!open||!choice.body)return wait;
        }
        if(managed){
            if(trace){
                waveOrders.TraceFrontier(s,*trace);attempt->waiting=missingLook;
                trace->reason=missingLook?"look":!choice?"managed bypass":"none";
            }
            return missingLook;
        }
        const bool awaitingBody=open&&choice.body&&!SameWaveBody(choice.body)&&
            !book.WaveTerminal(WaveKey(s,choice.birth),choice.body.id,false);
        // Managed requests returned above. Negotiation alone is normal in Hunted.
        const auto peer=!choice?channel.Context(now):nr_enemy::Link{};
        const bool hunted=!choice&&!managed&&vmFrame&&kind==infected_archetype::Kind::Unknown&&
            scopeVersion.load()==version&&version&&encounter_scaling::observedRuleMode.load()==version*8+2&&
            link.Fresh(now)&&peer.Same(link)&&!peer.host&&peer.Fresh(now)&&worldActive.load();
        const bool wait=waveOrders.Wait(s,now,missingLook,awaitingBody?choice.body:wave_spawns::LocalBody{},trace,
                                        hunted?spawner:0,vmFrame,scriptFrame);
        if(attempt)attempt->waiting=wait;
        return wait;
    }
    const auto key=book.PeekNaturalSpawn(spawner);
    if(key.run!=link.run||!key.encounter||(link.encounter&&key.encounter!=link.encounter)||scopeVersion.load()!=version)return false;
    const bool expected=(practice::ActiveRoom()&&spawner==practice::Runner&&!key.occurrence)||book.HostWave(key,now).has_value();
    return r97_look::Wait(LookKey(key,link,version),expected);
}
inline bool WaitForLook(std::uint64_t spawner,std::uint64_t vmFrame){
    return WaveGate(spawner,vmFrame,GetTickCount64(),WaveFrame());
}
// A refused inspection reaches stock without passing through WaveGate.
inline void UngatedWave(wave_trace::Attempt& a,const nr_enemy::Link& link,std::uint64_t version,std::uint64_t frame){
    a.row.scope=version;a.row.room=wave_trace::Of(WaveScope(link));a.row.frame=frame;
    if(!link.host&&a.row.vm)waveOrders.RefusedInspection(WaveScope(link),a.row.vm,frame);
}
inline std::uint64_t* SpawnImpl(std::uint64_t* out,std::uint64_t count,const std::uint64_t* argv,void* context,std::uintptr_t caller){
    const auto original=originalSpawn.load(std::memory_order_acquire);
    const auto n=static_cast<std::uint32_t>(count);
    const auto version=scopeVersion.load();const auto scope=channel.Raw();
    if(auto* a=wave_trace::active;a&&caller==encounter_join::VmCallSite&&n==5){
        a->guest=!scope.host;
        if(!a->row.scope)UngatedWave(*a,scope,version,WaveFrame());
    }
    if(caller==encounter_join::VmCallSite&&out&&argv&&context&&n==5&&practice::ActiveRoom()&&(!scope.connected||!scope.enabled)){
        std::array<std::uint64_t,5> request{};const bool wave=nr_enemy::Read(reinterpret_cast<std::uintptr_t>(argv),request)&&
            request[0]==practice::Runner&&!request[2]&&!request[3]&&request[4]==1;
        auto* result=r97_look::Call(nullptr,original,out,count,argv,context);const auto error=GetLastError();
        if(wave&&result&&*result){const auto actor=*result;const auto identity=guest_combat::Identify(actor);
            practice::room.Remember(request[0],actor,identity.id,base);}
        SetLastError(error);return result;
    }
    if(caller!=encounter_join::VmCallSite||!out||!argv||!context||n<2)
        return r97_look::Call(nullptr,original,out,count,argv,context);
    std::uint64_t source{};
    if(!nr_enemy::Read(reinterpret_cast<std::uintptr_t>(argv),source))return r97_look::Call(nullptr,original,out,count,argv,context);
    // These exact authored lives are verified once by the script census, including
    // Scar names which also appear in a different room's ordinary wave templates.
    const auto bossPlace=boss_infected::current.load();
    if(boss_infected::ScriptRoom(bossPlace.sub)&&bossPlace.Matches(scope.run)&&
       (boss_rooms::Find(bossPlace.sub)->Find(source)||boss_infected::ExactRole(bossPlace.sub,source)))
        return r97_look::Call(nullptr,original,out,count,argv,context);
    // Arcade owns these sources at the successful spawn-entity return.
    // A nested constructor must not allocate an earlier, unverified ordinal.
    if(source!=boss_rooms::Bloater&&(arcade::Source(source)||boss_infected::ArcadeRole(source))&&
       (boss_infected::current.load().sub==boss_rooms::Arcade||bossCensus.Active(version,boss_rooms::Arcade)||
        arcade::arrivals.With([&](const auto& s){return version&&s.scope==version&&
            s.room==arcade::Room{scope.hostBoot,scope.joinBoot,scope.run,scope.encounter};})))
        return r97_look::Call(nullptr,original,out,count,argv,context);
    const auto ticket=TheaterTicket(source);
    const bool optional=ticket&&ticket.row.request.copy;
    if(optional&&!TheaterAllowed(ticket,scope)){*out=0;return out;}
    if(!scope.connected||!scope.enabled){
        // Presence can lapse while a previously requested wave is in flight.
        // The disconnected path bypasses GuestWave and has no host assignment.
        if(!scope.host&&n==5){
            std::array<std::uint64_t,5> request{};
            if(nr_enemy::Read(reinterpret_cast<std::uintptr_t>(argv),request)&&
               wave_spawns::WaveTemplate(request[0])&&!request[2]&&!request[3]&&request[4]==1&&
               (RetireUnsignedWave(scope)||r97_melee::playerDodges.PairedHoldout(version))){
                *out=0;return out;
            }
        }
        // A lost network roster must not erase locally completed Hunted births.
        std::uint64_t spawner{};
        const bool observe=!native_join::practiceProfile&&encounter_scaling::hunted.HostActive()&&
            nr_enemy::Read(reinterpret_cast<std::uintptr_t>(argv),spawner)&&spawner;
        auto* result=r97_look::Call(nullptr,original,out,count,argv,context);
        const auto error=GetLastError();
        if(observe&&result&&*result){
            const auto actor=*result;
            nr_enemy::Key key{};key.spawner=spawner;
            SpawnEvidence(key,guest_combat::Identify(actor).id,actor,true);
        }
        SetLastError(error);return result;
    }
    std::array<std::uint64_t,2> initial{};
    if(!nr_enemy::Read(reinterpret_cast<std::uintptr_t>(argv),initial)||!initial[0])return r97_look::Call(nullptr,original,out,count,argv,context);
    Game game{context};
    if(!World(game)){
        if(optional){*out=0;return out;}
        return r97_look::Call(nullptr,original,out,count,argv,context);
    }
    book.EnterStandaloneEncounter();
    // c-spawn-npc itself returns synchronously. The wave script yields after
    // this native. Serialize same-key repairs and retail requests across VM threads.
    std::lock_guard guard(spawnCalls);
    std::array<std::uint64_t,5> args{};
    const bool wave=n==args.size()&&nr_enemy::Read(reinterpret_cast<std::uintptr_t>(argv),args)&&!args[2]&&!args[3]&&args[4]==1;
    const bool ordered=wave&&OrderedWave(scope,initial[0]);
    if(wave&&!ordered&&!scope.host&&wave_spawns::WaveTemplate(initial[0])&&
       (RetireUnsignedWave(scope)||r97_melee::playerDodges.PairedHoldout(version))){
        *out=0;return out;
    }
    if(wave&&(scope.host||!ordered)&&!TestConstructorAllowed(game,WaveScope(scope),initial[0],ordered)){*out=0;return out;}
    if(ordered&&!scope.host){
        const auto s=WaveScope(scope);
        const auto ordinal=assault_director::director.Ordinal(s);
        const bool managed=ordinal&&assault_director::director.GuestEnabled(s);
        if(auto* a=wave_trace::active){
            a->row.managed=managed;a->row.known=true;a->row.ordinal=ordinal;
            if(!a->row.vm)waveOrders.TraceFrontier(s,a->row);
        }
        if(managed)
            return GuestDirectorWave(game,original,out,count,args,scope,ordinal);
        auto* result=GuestWave(game,original,out,count,args,scope,DirectorChoice(s),false);
        const auto error=GetLastError();
        if(result&&*result){
            const auto body=WaveBody(*result);assault_director::director.LocalMember(s,body);
            if(ordinal){
                const auto now=game.Tick();waveMembers.Returned(s,ordinal,0,args[0],body,now);
                waveMembers.Service(s,book,now,&waveOrders,&WaveFrame);
            }
        }
        SetLastError(error);return result;
    }
    const bool authored=ordered&&scope.host&&encounter_scaling::doorways.Has(version,initial[1]);
    if(authored&&waveOrders.Contiguous(WaveScope(scope))>=wave_spawns::Capacity){
        encounter_scaling::RecordCap(wave_spawns::Capacity+1,wave_spawns::Capacity);*out=0;return out;
    }
    // Do not consume a script ordinal on a failed optional allocation. A
    // skipped extra cannot turn a later original into its network identity.
    // Originals always use the ordinary roster, even after a refusal.
    const bool tracked=ticket&&!wave&&source==initial[0]&&ticket.scope==version;
    if(optional&&!tracked){*out=0;return out;}
    const auto request=optional?encounter_join::EnemyBook::WaveSpawn{book.PeekNaturalSpawn(initial[0])}:book.NaturalSpawn(initial[0]);
    if(!scope.host&&wave&&request.key.run){
        if(request.terminal){*out=0;++missingTerminal;return out;}
        if(request.existingId){
            const auto row=book.Local(request.existingId);
            nr_enemy::Binding b{};
            if(row.key&&row.slot<repairedBodies.size()){
                const auto& saved=repairedBodies[row.slot];
                if(saved.key==row.key&&saved.identity.id==request.existingId&&saved.identity.Matches(saved.actor))
                    nr_enemy::RawBinding(saved.actor,b);
            }
            if(!b){r15_context::Scope nativeWork;if(nativeWork)b=nr_enemy::Adapter(base,context).IdentityBinding(request.existingId);}
            if(b&&b.id==request.existingId){*out=b.actor;if(practice::ActiveRoom())practice::room.Remember(initial[0],b.actor,b.id,base);++adopted;return out;}
            // An unreadable copy might have moved between native updates. A
            // second successful allocation here would create a second enemy.
            *out=0;++repairRefused;return out;
        }
    }
    // Just as in r97, the wave script retains its own VM argument storage.
    // Reconcile a different guest location against the host's actual live body.
    auto placement=HostWavePlacement(scope,initial[0],ordered);
    const bool claimOffered=placement.impose;
    placement.authoredOnly=authored;
    r97_look::Spawn look;r97_look::Begin(look,LookKey(request.key,scope,version),ordered?&placement:nullptr,!scope.host&&wave?request.hostId:0);
    if(optional&&!TheaterAllowed(ticket,scope)){
        r97_look::Commit(look,false,0,false);*out=0;return out;
    }
    auto* result=r97_look::Call(&look,original,out,count,argv,context);
    const auto error=GetLastError();std::uint64_t recordedId{};unsigned hostSlot{};
    if(result&&*result&&!request.key.run){
        const auto body=WaveBody(*result);
        boss_infected::reservations.Set(version,body.id,boss_infected::Registration::Refused);
    }
    if(result&&*result&&request.key.run){
        const auto process=*result;
        // The original get-process-user-id returns +0xc0. A resolved native
        // handle authenticates that value without pushing another script frame.
        const auto identity=guest_combat::Identify(process);
        auto id=identity.id;
        if(!id){r15_context::Scope nativeWork;if(nativeWork)id=game.Call(ep::UserId,1,&process);}
        if(ordered&&scope.host){
            wave_trace::Row r{};r.event=wave_trace::Event::Construction;r.host=true;r.tick=game.Tick();
            r.scope=version;r.room=wave_trace::Of(WaveScope(scope));r.spawner=request.key.spawner;
            r.occurrence=request.key.occurrence;r.hostId=id;r.generation=identity.handle.generation;
            r.marker=initial[1];r.point=placement.captured||placement.applied;r.returned=true;
            r.claimOffered=claimOffered;r.claimApplied=placement.applied&&placement.result==process;
            wave_trace::journal.Note(r);
        }
        const bool reserve=boss_infected::Known(id);
        if(reserve){
            boss_infected::reservations.Set(version,id,wave?boss_infected::Registration::Wave:boss_infected::Registration::Pending);
            if(!wave&&identity.id==id&&bossCensus.Active(version,boss_infected::Rattler)&&
               boss_infected::current.load().sub==boss_infected::Rattler&&enemy_animation::Family(process)==1)
                bossCensus.Offer(version,{id,identity.handle.slot,identity.handle.generation},true,game.Tick());
        }
        const bool exact=!tracked||(id==ticket.row.id&&identity.id==id&&identity.handle.slot&&identity.handle.generation&&
            request.key.occurrence==ticket.row.ordinal&&enemy_animation::Family(process)==1&&identity.Matches(process));
        if(id&&(!optional||exact)&&!game.faulted&&book.RecordSpawn(request.key,optional?0:initial[1],id,wave?encounter_join::WaveSpawnRecipe:0,
                false,game.Tick(),optional,0,true,identity.id==id?identity.handle.generation:0,
                ordered&&scope.host&&assault_director::director.Ordinal(WaveScope(scope)),0,optional?identity.handle.slot:0)){
            recordedId=id;
            SpawnEvidence(request.key,id,process,scope.host);
            if(!wave&&identity.id==id&&bossCensus.Enabled()==version&&boss_infected::current.load().sub!=boss_infected::Rattler&&
               bossCensus.Accepts(version,enemy_animation::Family(process)))
                bossCensus.Offer(version,{id,identity.handle.slot,identity.handle.generation},true,game.Tick());
            if(ordered&&scope.host)hostSlot=PublishWaveBirth(request.key,WaveScope(scope),initial[1],id,process,placement);
            if(!scope.host){r15_context::Scope nativeWork;if(nativeWork){if(wave)PlaceNewWave(game,request.key,id);else PlaceLateHuman(game,request.key,id);}}
        }
        if(reserve&&!wave)boss_infected::reservations.Set(version,id,recordedId?
            boss_infected::Registration::Recorded:boss_infected::Registration::Refused);
        if(tracked)TheaterReceipt(ticket,n,initial[1],process,id,identity.handle.generation,exact&&recordedId!=0);
        if(wave&&practice::ActiveRoom())practice::room.Remember(initial[0],process,game.faulted?0:id,base);
    }
    if(tracked&&(!result||!*result||!request.key.run))
        theater::arrivals.Constructed({ticket,n,initial[1]});
    if(ordered&&scope.host&&result&&*result){
        const auto s=WaveScope(scope);const auto state=assault_director::director.Current(s);
        if(state&&state->ordinal)waveMembers.Returned(s,state->ordinal,hostSlot,initial[0],VmWaveBody(*result),game.Tick(),
                                                      nullptr,hostSlot&&!state->members.Has(hostSlot));
    }
    r97_look::Commit(look,recordedId&&book.SpawnRecorded(request.key,recordedId),recordedId,result&&*result);
    SetLastError(error);
    return result;
}
inline std::uint64_t* __fastcall Spawn(std::uint64_t* out,std::uint64_t count,const std::uint64_t* argv,void* context){
    const auto caller=reinterpret_cast<std::uintptr_t>(_ReturnAddress())-base;
    auto* result=SpawnImpl(out,count,argv,context,caller);
    if(auto* a=wave_trace::active;a&&a->guest&&caller==encounter_join::VmCallSite&&count==5){
        const auto error=GetLastError();
        a->row.returned=result&&*result;
        if(a->row.returned){
            const auto body=WaveBody(*result);a->row.guestId=body.id;a->row.generation=body.generation;
        }
        SetLastError(error);
    }
    return result;
}
inline void RepairMissing(Game& game,std::uint64_t now,CanBackfill canBackfill){
    const auto version=scopeVersion.load();const auto link=channel.Raw();
    std::unique_lock guard(spawnCalls,std::try_to_lock);if(!guard.owns_lock())return;
    // The VM also calls the symbol native from ProcessMgr::WalkTree while
    // holding this lock. Never create another native process from that pass.
    if(!SpawnManagerFree())return;
    const bool ordered=!practice::ActiveRoom()&&waveOrders.Active(WaveScope(link),false);
    if(ordered){
        const auto scope=WaveScope(link);
        const auto pending=waveOrders.PendingPlacement(scope,now);
        if(pending)PlaceSignedBirth(game,scope,pending.birth,pending.body,now);
        SettleDirectorMember(game,scope,now);MaintainWave(game,link,now,canBackfill);
    }
    if(game.Faulted())return;
    const auto request=book.MissingWave(now,ordered?&wave_spawns::WaveTemplate:nullptr);
    if(!request.key.run)return;
    if(practice::ActiveRoom()&&(request.key.spawner!=practice::Runner||request.key.occurrence||practice::room.HasSpawn()))return;
    // Look up both names on this PC. The signed host process id and any host
    // memory address never enter the native spawn call.
    // The stock native checks its own schema lookup for null before using it.
    // Templates may sit at the origin, but the actual destination may not.
    if(!game.Locator(request.location)){++repairRefused;return;}
    const std::uint64_t args[5]={request.key.spawner,request.location,0,0,1};
    std::uint64_t out[2]{};
    if(link.host||!link.Fresh(now)||link.run!=request.key.run||link.encounter!=request.key.encounter||scopeVersion.load()!=version)return;
    const auto key=LookKey(request.key,link,version);
    if(r97_look::Wait(key,true))return;
    if(!TestConstructorAllowed(game,WaveScope(link),request.key.spawner,false)){++repairRefused;return;}
    r97_look::Spawn look;r97_look::Begin(look,key);
    if(!r97_look::Guarded(look,originalSpawn.load(std::memory_order_acquire),out,5,args,game.context)||!out[0]){
        r97_look::Commit(look,false,0,false);++repairRefused;return;
    }
    const auto id=game.Call(ep::UserId,1,out);
    if(practice::ActiveRoom())practice::room.Remember(request.key.spawner,out[0],game.faulted?0:id,base);
    if(!game.faulted&&id&&book.RecordSpawn(request.key,request.location,id,encounter_join::WaveSpawnRecipe,true,now)){
        const auto row=book.Local(id);
        if(row.key&&row.slot<repairedBodies.size())repairedBodies[row.slot]={row.key,out[0],guest_combat::Identify(out[0])};
        SpawnEvidence(request.key,id,out[0],false,request.hostId,true);
        ++repaired;PlaceNewWave(game,request.key,id);
    }
    else ++repairRefused;
    r97_look::Commit(look,id&&book.SpawnRecorded(request.key,id),id,true);
}

struct Track {
    nr_enemy::Binding binding{};
    nr_enemy::Sample prior{},current{};
    nr_enemy::Key key{};
    std::uint64_t version{},observed{},ownership{},boundAt{},firstMotionSequence{};
    std::uint32_t firstMotionUs{};
    unsigned rosterSlot{};
    nr_enemy::Group::Acquisition acquisition{};
    ordinary_binding::Ticket admission{};
    std::uint64_t peerId{};
    bool ordinaryInfected{},selecting{};

    const Track* BindFrom(std::span<const Track> active,std::uint64_t now,std::uint64_t& nextOwnership){
        for(const auto& priorTrack:active){
            if(version!=priorTrack.version||key!=priorTrack.key||peerId!=priorTrack.peerId||
               acquisition!=priorTrack.acquisition)continue;
            if(binding!=priorTrack.binding){
                // Group has re-resolved this leased actor by ID. Keep the host sample times
                // only while both observations refer to the same ordinary infected.
                if(!ordinaryInfected||!priorTrack.ordinaryInfected||!acquisition.serial||!peerId||
                   !binding||!priorTrack.binding||binding.actor==priorTrack.binding.actor||
                   binding.id!=priorTrack.binding.id||binding.generation!=priorTrack.binding.generation||
                   binding.look!=priorTrack.binding.look||!observed||!priorTrack.observed||
                   observed<priorTrack.observed||observed-priorTrack.observed>nr_enemy::LinkFreshMs)continue;
            }
            ownership=priorTrack.ownership;
            boundAt=priorTrack.boundAt;
            firstMotionSequence=priorTrack.firstMotionSequence;
            firstMotionUs=priorTrack.firstMotionUs;
            return &priorTrack;
        }
        ownership=++nextOwnership;
        boundAt=now;
        return nullptr;
    }
};
inline nr_enemy::Pose Interpolate(const Track& t,std::uint64_t now){
    const auto& a=t.prior;const auto& b=t.current;
    if(!a.sequence||b.received<=a.received||b.received-a.received>300||now<b.received||nr_enemy::Distance2(a.pose,b.pose)>36.0f)return b.pose;
    const float alpha=(std::min)(1.f,float(now-b.received)/float(b.received-a.received));
    nr_enemy::Pose pose{};
    float dot{},norm{};
    for(unsigned i=0;i<4;++i)dot+=a.pose.rotation[i]*b.pose.rotation[i];
    for(unsigned i=0;i<3;++i)pose.position[i]=a.pose.position[i]+alpha*(b.pose.position[i]-a.pose.position[i]);
    for(unsigned i=0;i<4;++i){
        const auto q=dot<0?-b.pose.rotation[i]:b.pose.rotation[i];
        pose.rotation[i]=a.pose.rotation[i]+alpha*(q-a.pose.rotation[i]);norm+=pose.rotation[i]*pose.rotation[i];
    }
    if(!std::isfinite(norm)||norm<.00001f)return b.pose;
    const auto inv=1.f/std::sqrt(norm);for(auto& v:pose.rotation)v*=inv;
    return pose;
}
inline SRWLOCK tracksLock=SRWLOCK_INIT;
inline std::array<Track,encounter_join::MaxEnemies> tracks{};
inline unsigned trackCount{};
inline std::atomic<unsigned> publishedRoots{};
struct OrdinaryLease {
    enemy_animation::Map identity{};
    nr_enemy::Key key{};
    enemy_animation::Map original{};nr_enemy::Key occurrence{};
    std::uint64_t acquisition{},pass{};
    unsigned rig{},originalRig{},serial{};
    ordinary_binding::Gate gate;
    ordinary_binding::Ticket Ticket(){return {&gate,serial};}
    void Close(){gate.Close();identity={};rig=0;}
};
inline std::array<OrdinaryLease,encounter_join::MaxEnemies> ordinaryLeases{};
struct SelectingBody {nr_enemy::Key key;nr_enemy::Binding binding;unsigned slot;};
using SelectionBodies=std::span<const SelectingBody>;
enum class ClickerPerformer {Unknown,Free,Committed};
using ClickerPerformerReader=ClickerPerformer(*)(const enemy_animation::Map&,unsigned);
inline std::atomic<ClickerPerformerReader> readClickerPerformer{};
using EntryStamps=std::array<std::uint64_t,4>; // owner wire/expiry, copy wire/expiry
inline std::atomic<EntryStamps(*)(const enemy_animation::Map&)> readEntryStamps{};
inline bool MayPresentOrdinary(bool infected,ClickerPerformer state){
    return !infected||state==ClickerPerformer::Free;
}
inline ClickerPerformer OrdinaryPerformer(const Track& track,const enemy_animation::Map& map){
    if(!track.ordinaryInfected||!enemy_animation::nativeCommands||native_join::practiceProfile)return ClickerPerformer::Free;
    const auto read=readClickerPerformer.load(std::memory_order_acquire);
    return read?read(map,track.rosterSlot):ClickerPerformer::Unknown;
}
inline bool PerformerAllows(const Track& track,const enemy_animation::Map& map){
    return MayPresentOrdinary(track.ordinaryInfected,OrdinaryPerformer(track,map));
}
inline bool InfectedClock(std::uintptr_t actor){
    return actor&&enemy_animation::nativeCommands&&!native_join::practiceProfile&&enemy_animation::Family(actor)==1;
}
inline void PublishRoots(const nr_enemy::Link& link,std::uint64_t now,bool observing,SelectionBodies selecting={}){
    static std::array<Track,encounter_join::MaxEnemies> next{};
    static std::uint64_t nextOwnership{};
    const auto version=scopeVersion.load();
    unsigned n{},waiting{};
    const auto publish=[&](const nr_enemy::Key& key,const nr_enemy::Binding& binding,nr_enemy::Group::Acquisition acquisition,bool selection){
        const auto view=book.TrialView(key.spawner,key.occurrence);
        if(view.key!=key||!view.paired||!view.alive||!view.peerAlive||view.friendly||
           !guest_combat::EnrolledBody(view,binding.actor,binding.id,binding.generation))return;
        if(n==next.size())return;
        if(InfectedClock(binding.actor))acquisition={view.slot,binding.generation};
        auto& target=next[n++];target={};target.binding=binding;target.key=key;target.version=version;target.selecting=selection;
        target.rosterSlot=view.slot;target.acquisition=acquisition;target.peerId=view.peerId;target.observed=observing?now:0;
        auto& lease=ordinaryLeases[view.slot];
        const bool enrolled=lease.identity.actor==binding.actor&&lease.key==key&&lease.identity.scope==version&&
                            lease.acquisition==acquisition.serial&&lease.gate.word.load();
        if(enrolled)target.admission=lease.Ticket();
        target.ordinaryInfected=observing&&enemy_animation::nativeCommands&&!native_join::practiceProfile&&
                                (enrolled||enemy_animation::Family(binding.actor)==1);
        const auto* previous=target.BindFrom(std::span(tracks).first(trackCount),now,nextOwnership);
        if(!observing)return;
        const auto sample=channel.IncomingFor(key.spawner,key.occurrence);
        if(!sample||!sample->poseReady||!nr_enemy::Fits(*sample,link)||!nr_enemy::Fresh(*sample,now)){++waiting;return;}
        target.current=*sample;
        if(!target.firstMotionSequence&&sample->received>=target.boundAt){
            target.firstMotionSequence=sample->sequence;target.firstMotionUs=sample->capturedUs;
        }
        if(previous)target.prior=sample->sequence==previous->current.sequence?previous->prior:previous->current;
    };
    if(!link.host&&worldActive.load()){
        group.ForPreparedBindings([&](const auto& key,const auto& body,nr_enemy::Group::Acquisition acquisition){publish(key,body,acquisition,false);});
        for(const auto& entry:selecting)publish(entry.key,entry.binding,{entry.slot,entry.binding.generation},true);
    }
    AcquireSRWLockExclusive(&tracksLock);
    std::copy_n(next.begin(),n,tracks.begin());trackCount=n;
    ReleaseSRWLockExclusive(&tracksLock);
    publishedRoots.store(observing?n:0);parked.store(waiting);
}
using RootPose=nr_enemy::pose::NativePose;
using RootWriter=void(__fastcall*)(void*,const RootPose*);
inline RootWriter writeNativeRoot{};
inline bool SetRoot(std::uintptr_t actor,native_join::native::Handle handle,const RootPose& pose){
    constexpr auto writer=root_write::Writer::EnemyWorld;
    if(!writeNativeRoot||!root_write::Pose(writer,nr_enemy::pose::Finite(pose)&&std::isfinite(pose.position[3]),actor)||
       !root_write::Current(writer,actor&&native_join::native::Resolve(handle)==actor,actor))return false;
    __try{writeNativeRoot(reinterpret_cast<void*>(actor),&pose);return root_write::Current(writer,native_join::native::Resolve(handle)==actor,actor);}
    __except(NR_FREEZE_FILTER(52, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline std::atomic<std::uint64_t> deadPlacementRefusals{},unknownLifePlacementRefusals{};
// A native death can precede the next roster observation on this PC.
inline bool SetOrdinaryRoot(std::uint64_t spawner,const nr_enemy::Binding& binding,std::uintptr_t slot,const RootPose& pose){
    const native_join::native::Handle handle{slot,binding.generation,0};
    if(!root_write::Current(root_write::Writer::EnemyWorld,binding.actor&&native_join::native::Resolve(handle)==binding.actor,binding.actor))return false;
    if(boss_schedule::ScriptPlacement(binding.id))return false;
    if(boss_infected::RattlerKey(spawner,binding.id)&&!IndependentRootSpace(binding.actor))return false;
    if(infected_recovery::Supported(spawner)){
        const auto life=enemy_death::retail::ReadBound(enemy_animation::game,binding.actor,binding.id,binding.generation);
        if(life!=enemy_death::Life::Alive){
            auto& refused=life==enemy_death::Life::Dead?deadPlacementRefusals:unknownLifePlacementRefusals;
            refused.fetch_add(1,std::memory_order_relaxed);
            return false;
        }
    }
    return SetRoot(binding.actor,handle,pose);
}
// A transient family read cannot revoke an enrolled runner. Check its pinned death predicate
// against the same live handle and health component before using the last committed locator.
inline bool LiveHeldBody(const enemy_animation::Map& m,const nr_enemy::Binding& b,const ordinary_binding::Ticket& ticket){
    const auto current=[&]{
        bool readable{};const auto family=enemy_animation::ReadFamily(m.actor,readable);
        return ticket.Holding()&&(!readable||family==1)&&m.handle&&native_join::native::Resolve({m.handle,m.generation,0})==m.actor&&
               worldActive&&scopeVersion.load()==m.scope&&enemy_animation::GuestControls(m,b);
    };
    std::uintptr_t hp{},same{};
    if(!current()||!native_join::native::Read(m.actor+0x610,hp)||!hp)return false;
    const auto dead=enemy_death::retail::Invoke(enemy_animation::game,m.actor);
    return dead&&!*dead&&current()&&native_join::native::Read(m.actor+0x610,same)&&same==hp;
}
inline bool RootMatches(const RootPose& a,const RootPose& b){
    float distance{},dot{},aa{},bb{};
    for(unsigned i=0;i<3;++i){const auto d=a.position[i]-b.position[i];distance+=d*d;}
    for(unsigned i=0;i<4;++i){dot+=a.rotation[i]*b.rotation[i];aa+=a.rotation[i]*a.rotation[i];bb+=b.rotation[i]*b.rotation[i];}
    return distance<=.000001f&&dot*dot>=.99999f*aa*bb;
}
inline void RememberOrdinaryLanding(const nr_enemy::View&,const enemy_animation::Map&,const RootPose&,std::uint64_t);
namespace host_root {inline void Birth(const nr_enemy::View&,std::uint64_t);}
inline void PlaceSignedBirth(Game& game,wave_spawns::Scope scope,const wave_spawns::Birth& birth,
                            wave_spawns::LocalBody body,std::uint64_t now){
    const auto seen=waveOrders.PlacementBinding(scope,birth,body);
    if(!seen||now<seen||!birth.hasPoint||!body.id||!body.handle||!body.generation)return;
    const auto key=WaveKey(scope,birth);
    const auto version=scopeVersion.load();
    const auto current=[&]{
        const auto link=channel.Raw();
        return !link.host&&WaveScope(link)==scope&&link.Fresh(game.Tick())&&version==scopeVersion.load()&&
            worldActive&&native_join::shared.actorAllowed&&body.actor!=native_join::native::Player(0)&&
            body.actor!=native_join::native::Player(1)&&SameWaveBody(body)&&book.SpawnRecorded(key,body.id)&&
            waveOrders.PlacementBinding(scope,birth,body)&&!r97_melee::Owns(version,body.id,game.Tick())&&
            !r97_melee::defense.MayOwn(body.actor)&&!r97_melee::visual.MayOwn(body.actor);
    };
    if(!current()||enemy_death::retail::ReadBound(base,body.actor,body.id,body.generation)!=enemy_death::Life::Alive)return;
    RootPose actual{};
    if(!enemy_animation::ReadRoot(body.actor,actual))return;
    RootPose target=actual;
    const auto sample=channel.IncomingFor(birth.spawner,birth.occurrence);
    const bool live=sample&&sample->poseReady&&sample->spawner==birth.spawner&&sample->occurrence==birth.occurrence&&
        nr_enemy::Fits(*sample,channel.Raw())&&nr_enemy::Fresh(*sample,now)&&nr_enemy::Valid(sample->pose);
    if(now-seen>500){
        if(!live)return;
        target.position={sample->pose.position[0],sample->pose.position[1],sample->pose.position[2],1};
        target.rotation=sample->pose.rotation;
    }else{
        target.position={birth.point[0],birth.point[1],birth.point[2],1};
        if(wave_spawns::BirthRotation(birth.rotation))target.rotation=birth.rotation;
        else if(live)target.rotation=sample->pose.rotation;
    }
    if(!nr_enemy::pose::Finite(target))return;
    const bool correct=!RootMatches(actual,target);
    const auto birthBefore=ordinary_transition::Position(actual.position);
    if(correct){
        r15_context::Scope allow;
        if(!allow||game.PeerDeathState(body.id)!=encounter_join::PeerDeath::Ready||!current()||
           !SetRoot(body.actor,{body.handle,body.generation,0},target)||!enemy_animation::ReadRoot(body.actor,actual)||!RootMatches(actual,target))return;
    }
    const wave_spawns::PlacementReadback verified{game.Tick(),{actual.position[0],actual.position[1],actual.position[2]},correct,now-seen>500};
    if(current()&&waveOrders.PlacementBinding(scope,birth,body,&verified)){
        evidence::spawns.Landing(version,key,body.id,birth.hostId,verified.tick,actual.position);
        ++signedBirthReadbacks;
        if(requestHostMotion.load())host_root::Birth(book.TrialView(birth.spawner,birth.occurrence),enemy_animation::Micros());
        if(correct){
            CancelReleasedMotion(body.actor);
            const auto view=book.TrialView(birth.spawner,birth.occurrence);
            std::uint64_t look{};
            if(view.key.id==body.id&&view.key.run==scope.run&&view.key.encounter==scope.encounter&&
               nr_enemy::Read(body.actor+0x180,look)&&current())
                RememberOrdinaryLanding(view,{body.actor,body.id,look,birth.spawner,version,body.generation,
                    birth.occurrence,birth.hostId,body.handle},actual,verified.tick);
            ++signedBirthCorrections;++initialRoots;
            const auto subject=enemy_motion::GuestActor(birth.spawner,birth.occurrence,birth.hostId,body.id,body.generation,
                static_cast<unsigned>(infected_archetype::registry.Find(birth.spawner)));
            if(subject.room==enemy_motion::Room{scope.host,scope.guest,scope.run,scope.encounter})
                enemy_motion::journal.Relocated({subject,WaveFrame(),enemy_motion::Micros(tw_movement::NowMs()),
                    "signed birth","birth placement",birthBefore,ordinary_transition::Position(actual.position),
                    ordinary_transition::Position(target.position)});
            infected_motion_counts::counts.Note(infected_archetype::registry.Find(birth.spawner),
                infected_motion_counts::Event::SignedBirth,enemy_animation::Family(body.actor)==2);
        }
    }
}
// Called on a newly allocated stock body before the spawn native returns to its caller.
inline void PlaceNewWave(Game& game,const encounter_join::EnemyBook::SpawnReservation& key,std::uint64_t id){
    if(!enemy_animation::nativeCommands||!id||!book.SpawnRecorded(key,id))return;
    const auto now=game.Tick(),version=scopeVersion.load();
    const auto link=channel.Context(now);
    if(link.host||!link.Fresh(now)||key.run!=link.run||key.encounter!=link.encounter)return;
    auto native=nr_enemy::Adapter(base,game.context);
    const auto binding=native.IdentityBinding(id);
    if(!binding||binding.id!=id||!enemy_animation::Family(binding.actor))return;
    const auto identity=guest_combat::Identify(binding.actor);
    if(identity.id!=id||identity.handle.generation!=binding.generation)return;
    RootPose nativePose{};
    if(!enemy_animation::ReadRoot(binding.actor,nativePose))return;
    RootPose target=nativePose;
    r97_roots::Display display{};bool usedLocator=false;
    if(r97_roots::Sample({version,key.spawner,key.occurrence},enemy_animation::Micros(),display)){
        target.position=display.pose.position;target.rotation=display.pose.rotation;
    }else{
        const auto wave=book.HostWave(key,now);if(!wave)return;
        if(wave->x||wave->y||wave->z)target.position={wave->x,wave->y,wave->z,1};
        else{
            const auto locator=game.Locator(wave->location);std::array<float,3> point{};
            if(!locator||!nr_enemy::Read(locator+0x30,point))return;
            target.position={point[0],point[1],point[2],1};usedLocator=true;
        }
    }
    if(!nr_enemy::pose::Finite(target)||version!=scopeVersion.load()||!book.SpawnRecorded(key,id)||
       native.IdentityBinding(id)!=binding)return;
    RootPose actual{};
    if(SetRoot(binding.actor,identity.handle,target)&&enemy_animation::ReadRoot(binding.actor,actual)&&RootMatches(actual,target)){
        evidence::spawns.Landing(version,key,id,0,game.Tick(),actual.position);
        ++initialRoots;if(usedLocator)++hostLocators;
    }
}
inline bool IndependentRootSpace(std::uintptr_t actor);
// The ordinary stream starts only after both PCs exchange IDs, several draws later.
// The host's position is already here by name. Use it before the first draw, so the
// copy does not appear at its old spawn point and then jump.
inline void PlaceLateHuman(Game& game,const encounter_join::EnemyBook::SpawnReservation& key,std::uint64_t id){
    if(!enemy_animation::nativeCommands||native_join::practiceProfile||!id||boss_infected::Known(id)||
       boss_schedule::ScriptPlacement(id)||!worldActive||!native_join::shared.actorAllowed)return;
    const auto now=game.Tick(),version=scopeVersion.load();
    const auto link=channel.Context(now);
    if(link.host||!link.Fresh(now)||key.run!=link.run||key.encounter!=link.encounter)return;
    const auto actor=game.WaveActor(id);
    const auto identity=guest_combat::Identify(actor);
    const auto sample=channel.IncomingFor(key.spawner,key.occurrence);
    RootPose actual{};
    if(!sample||identity.id!=id||!identity.Matches(actor)||enemy_animation::Family(actor)!=2||
       !enemy_animation::ReadRoot(actor,actual)||
       !nr_enemy::LateSpawn(*sample,link,now,{actual.position[0],actual.position[1],actual.position[2]})||
       !IndependentRootSpace(actor)||
       enemy_death::retail::ReadBound(base,actor,id,identity.handle.generation)!=enemy_death::Life::Alive)return;
    RootPose target=actual;const auto before=ordinary_transition::Position(actual.position);
    target.position={sample->pose.position[0],sample->pose.position[1],sample->pose.position[2],1};
    target.rotation=sample->pose.rotation;
    // The position can outlive the enemy. Follow only one the roster still reports alive.
    const auto host=book.LivingHost(key,now);
    if(!host||(sample->sourceId&&sample->sourceId!=host))return;
    if(!nr_enemy::pose::Finite(target)||version!=scopeVersion.load()||!book.SpawnRecorded(key,id)||
       !SetRoot(actor,identity.handle,target)||!enemy_animation::ReadRoot(actor,actual)||!RootMatches(actual,target))return;
    ++initialRoots;++lateHumanRoots;
    enemy_motion::journal.Relocated({enemy_motion::GuestActor(key.spawner,key.occurrence,host,id,identity.handle.generation,enemy_motion::Human),
        WaveFrame(),enemy_motion::Micros(tw_movement::NowMs()),"late spawn","birth placement",before,
        ordinary_transition::Position(actual.position),ordinary_transition::Position(target.position)});
}
using HumanStance=nr_enemy::HumanStance;
inline HumanStance HumanStanceAt(unsigned slot,std::uintptr_t actor,std::uint64_t scope,std::uint64_t id,
                                unsigned generation,std::uint64_t now,bool leasedFollower=false);
inline void CaptureHostMotion(const enemy_animation::Map& map,const RootPose& root,std::uint64_t now,std::uint32_t us,
                              const nr_enemy::AttackRoot& attack,bool deathHandoff=false){
    const auto link=channel.Raw();
    if(!link.host||!link.Fresh(now)||map.scope!=scopeVersion.load())return;
    nr_enemy::Sample sample{};sample.hostBoot=link.hostBoot;sample.joinBoot=link.joinBoot;sample.run=link.run;
    sample.encounter=link.encounter;sample.spawner=map.spawner;sample.occurrence=map.occurrence;sample.look=map.look;
    sample.sequence=++hostRootSequence;sample.capturedUs=us;sample.poseReady=true;sample.attack=attack;
    sample.sourceId=map.id;sample.targetId=map.peerId;sample.sourceGeneration=map.generation;
    if(channel.WantsBoundMotion(now))sample.sourceSkeleton=r97_commands::ReceiverSkeleton(map.actor);
    if(deathHandoff)sample.humanStance=HumanStance::Protected;
    else if(channel.WantsHumanMotion(now)){
        nr_enemy::View view{};
        if(book.TryLocal(map.id,view)&&view.key.spawner==map.spawner&&view.key.occurrence==map.occurrence&&view.peerId==map.peerId)
            sample.humanStance=HumanStanceAt(view.slot,map.actor,map.scope,map.id,map.generation,now);
    }
    sample.pose.position={root.position[0],root.position[1],root.position[2]};sample.pose.rotation=root.rotation;
    if(book.HasNamedBodies()){
        bool busy{};
        const auto v=book.TryTrialView(map.spawner,map.occurrence,&busy);
        if(busy)return;
        if(v.enrolledHandle&&(!v.alive||v.friendly||v.key.run!=link.run||v.key.encounter!=link.encounter||
           v.key.spawner!=map.spawner||v.key.occurrence!=map.occurrence||v.peerId!=map.peerId||
           !v.AdmitsBody(map.id,map.handle,map.generation)||
           !guest_combat::EnrolledBody(v,map.actor,map.id,map.generation)))return;
    }
    if(boss_infected::RattlerKey(map.spawner,map.id)&&(!map.peerId||
       !boss_infected::Released(map.scope,{map.id,map.handle,map.generation},now)))return;
    channel.Capture(sample,now);++projectionReads;r97_roots::Wake();
}
inline void CaptureCommandRoot(const enemy_animation::Map& map,const RootPose& root,std::uint64_t now,std::uint32_t us){
    CaptureHostMotion(map,root,now,us,{});
}
inline void CaptureAttackRoot(const enemy_animation::Map& map,const RootPose& body,const r97_melee::VisualPhase& phase,
                              const r97_roots::Pose& relative,std::uint64_t now,std::uint32_t us){
    if(!phase.host||!map.actor||phase.enemyActor!=map.actor||phase.enemyGeneration!=map.generation||
       phase.scope!=map.scope||phase.spawner!=map.spawner||phase.ordinal!=map.occurrence||
       phase.hostId!=map.id||phase.guestId!=map.peerId||!worldActive.load()||!pair_alignment::Valid(relative))return;
    const nr_enemy::AttackRoot attack{phase.episode,phase.name,phase.hostId,phase.guestId,map.generation,us,
        {{relative.position[0],relative.position[1],relative.position[2]},relative.rotation}};
    if(attack.episode&&nr_enemy::Valid(attack))CaptureHostMotion(map,body,now,us,attack);
}
inline bool CurrentTrack(const Track& track,const enemy_animation::Map& map,std::uint64_t now){
    return track.key&&track.binding&&track.version==map.scope&&track.key.spawner==map.spawner&&track.key.occurrence==map.occurrence&&track.key.id==map.id&&
        track.binding.actor==map.actor&&track.binding.id==map.id&&track.binding.generation==map.generation&&track.binding.look==map.look&&
        track.peerId==map.peerId&&
        track.rosterSlot<encounter_join::MaxEnemies&&track.observed&&now>=track.observed&&now-track.observed<=nr_enemy::LinkFreshMs;
}
inline bool SelectRoot(const Track& track,const enemy_animation::Map& map,const RootPose* visual,std::uint64_t now,RootPose& out){
    if(!CurrentTrack(track,map,now))return false;
    if(visual){if(!nr_enemy::pose::Finite(*visual))return false;out=*visual;return true;}
    if(!track.current.poseReady||!nr_enemy::Fresh(track.current,now))return false;
    const auto p=Interpolate(track,now);if(!nr_enemy::Valid(p))return false;
    out={{p.position[0],p.position[1],p.position[2],1},p.rotation};return true;
}
inline std::atomic<std::uint64_t> visualRoots{},fallbackRoots{},rootWrites{},rootBoundaries{},ordinaryJumpGlides{};
inline std::atomic<std::uint64_t> boundedRoots{},hostRelocations{},nativeHandoffs{},shortRootHolds{},maxCorrectionMm{},defenseRoots{};
inline std::atomic<std::uint64_t> infectedPlacementCarries{},timedTargetRefusals{};
// A physical two-character action may start between network or script polls.
struct SharedAction { bool attached{}; std::uint64_t name{},slot{}; std::uint32_t generation{}; std::uintptr_t instance{}; };
using PhysicalActionReader=SharedAction(*)(const enemy_animation::Map&);
inline std::atomic<PhysicalActionReader> readPhysicalAction{};
struct RootHistory {
    ClickerPerformer navigationPerformer{ClickerPerformer::Unknown};
    std::uint64_t navigationCheck{}, navigationFrame{};
    enemy_roots::GapFollow gapFollow{};
    SRWLOCK lock=SRWLOCK_INIT;
    enemy_animation::Map actor{};nr_enemy::Key key{};std::uint64_t ownership{};enemy_roots::Follow follow{};
    infected_navigation::Playback navigation{};
    ordinary_locator::Entrance bufferedNavigation{};
    ordinary_locator::RootBlend rootBlend{};
    enemy_puppet::Playback puppet{};
    ordinary_locator::Return jumpGlide{};
    enemy_roots::OrdinaryDisplay display{};
    RootPose lastCommitted{};
    bool navigationShared{};
    bool committed{};std::uint32_t committedSource{};ordinary_binding::Id committedAdmission{};
    ordinary_binding::Ticket admission{};
    enemy_animation::Map displayActor{};
    nr_enemy::Key displayKey{};
    void Committed(const RootPose& root,std::uint32_t stamp,ordinary_binding::Id accepted=0){
        lastCommitted=root;committedSource=stamp;committedAdmission=accepted;committed=true;
    }
    bool PresentationFor(const enemy_animation::Map& map,const ordinary_binding::Ticket& ticket,ordinary_binding::Id word)const{
        return committed&&word&&actor==map&&admission==ticket&&committedAdmission==word&&
               ordinary_binding::Gate::State(word)==ordinary_binding::Mode::Ready&&ticket.Read()==word;
    }
    bool FollowingGap(std::uint64_t now)const{return gapFollow.Active(now)&&follow.RecentlyShown(now);}
    bool HeldFor(const ordinary_binding::Ticket& ticket)const{return committed&&ticket==admission&&ticket.Holding();}
    std::uint64_t sharedSince{},lastPhysicalDraw{};bool performerOwned{};
    // A continuous ordinary shared melee action owns native placement for up to ten seconds.
    // Explicit grab/defense ownership has its own release conditions.
    SharedAction Physical(const Track& track,const enemy_animation::Map& map,std::uint64_t now){
        const auto read=readPhysicalAction.load(std::memory_order_acquire);
        const auto action=track.ordinaryInfected&&read?read(map):SharedAction{};
        if(!action.attached){sharedSince=0;return {};}
        if(!sharedSince||now<sharedSince)sharedSince=now;
        return now-sharedSince<10000?action:SharedAction{};
    }
    void YieldPhysical(const enemy_animation::Map& map,const RootPose& native,SharedAction action,std::uint64_t now){
        puppet={};
        rootBlend={};
        follow.Local(native,now);navigation.Released(native,now);bufferedNavigation.Stock(now);jumpGlide={};display={};gapFollow={};lastPhysicalDraw=now;
        infected_playback_trace::journal.Note(map,false,infected_playback_trace::Stage::SharedMeleeRoot,{now,0},action.name);
    }
    void Select(const Track& track,const enemy_animation::Map& map,std::uint64_t now){
        if(key==track.key&&actor==map&&ownership==track.ownership&&admission==track.admission)return;
        admission=track.admission;committed=false;
        puppet={};
        rootBlend={};
        navigationCheck=navigationFrame=0;navigationPerformer=ClickerPerformer::Unknown;
        sharedSince=lastPhysicalDraw=0;performerOwned=false;navigation={};bufferedNavigation={};jumpGlide={};navigationShared=false;
        if(displayActor!=map||displayKey!=track.key){display={};gapFollow={};displayActor=map;displayKey=track.key;}
        auto relocated=actor;
        relocated.actor=map.actor;
        if(track.ordinaryInfected&&track.ownership&&ownership==track.ownership&&key==track.key&&
           actor.actor&&map.actor&&actor.actor!=map.actor&&relocated==map&&follow.RecentlyShown(now)){
            ++infectedPlacementCarries;
        }else follow={};
        key=track.key;actor=map;ownership=track.ownership;
    }
};
inline std::array<RootHistory,encounter_join::MaxEnemies> rootHistory{};
struct ReleaseRoot {SRWLOCK* lock;~ReleaseRoot(){ReleaseSRWLockExclusive(lock);}};
inline std::uint64_t OrdinaryFrame(){
    const auto clock=ordinary_transition::frameClock.load();
    return clock?clock():WaveFrame();
}
inline void RememberOrdinaryLanding(const nr_enemy::View& view,const enemy_animation::Map& map,const RootPose& landing,std::uint64_t now){
    if(view.slot>=rootHistory.size())return;
    auto& h=rootHistory[view.slot];
    AcquireSRWLockExclusive(&h.lock);
    const ReleaseRoot release{&h.lock};
    const auto frame=OrdinaryFrame();
    if(!frame||scopeVersion!=map.scope||native_join::native::Resolve({map.handle,map.generation,0})!=map.actor)return;
    h.displayActor=map;h.displayKey=view.key;h.gapFollow={};
    h.display.Place(landing,landing,frame,now,true);h.rootBlend={};
    h.puppet={};
    if(h.actor==map&&h.key==view.key){
        h.follow.Local(landing,now);h.bufferedNavigation={};h.jumpGlide={};h.navigation={};
        if(h.committed)h.lastCommitted=landing;
    }
}
inline bool LookupTrack(const enemy_animation::Map& map,std::uint64_t now,Track& chosen,
                        prototype_decisions::Binding* refusal=nullptr){
    using B=prototype_decisions::Binding;
    if(refusal){
        const auto fail=[&](B why){*refusal=why;return false;};
        if(!publishedRoots.load(std::memory_order_relaxed))return fail(B::Unpublished);
        if(!map.actor)return fail(B::MissingBody);
        if(!worldActive.load(std::memory_order_relaxed))return fail(B::World);
        if(!TryAcquireSRWLockShared(&tracksLock))return fail(B::TrackBusy);
        bool found=false;
        for(unsigned i=0;i<trackCount;++i)if(tracks[i].binding.actor==map.actor){chosen=tracks[i];found=true;break;}
        ReleaseSRWLockShared(&tracksLock);
        if(!found)return fail(B::TrackMissing);
        if(map.scope!=scopeVersion.load()||chosen.version!=map.scope)return fail(B::Scope);
        if(!chosen.observed||now<chosen.observed||now-chosen.observed>nr_enemy::LinkFreshMs)return fail(B::StaleTrack);
        if(!CurrentTrack(chosen,map,now))return fail(B::Identity);
        return true;
    }
    if(!publishedRoots.load(std::memory_order_relaxed)||!map.actor||!worldActive.load(std::memory_order_relaxed))return false;
    if(!TryAcquireSRWLockShared(&tracksLock))return false;
    for(unsigned i=0;i<trackCount;++i)if(tracks[i].binding.actor==map.actor){chosen=tracks[i];break;}
    ReleaseSRWLockShared(&tracksLock);
    return map.scope==scopeVersion.load()&&CurrentTrack(chosen,map,now);
}
inline void ObserveLocalRoot(const enemy_animation::Map& map,std::uint64_t now){
    Track track;RootPose actual{};
    if(!LookupTrack(map,now,track)||!enemy_animation::CurrentMap(map))return;
    auto& h=rootHistory[track.rosterSlot];if(!TryAcquireSRWLockExclusive(&h.lock))return;
    const ReleaseRoot release{&h.lock};
    if(!enemy_animation::ReadRoot(map.actor,actual)||!enemy_animation::CurrentMap(map))return;
    h.Select(track,map,now);
    if(h.Physical(track,map,now).attached){h.navigation.Released(actual,now);h.lastPhysicalDraw=now;}
    h.follow.Local(actual,now);h.gapFollow={};++nativeHandoffs;
    if(runner_trace::Runner(map.id))runner_trace::Push(runner_trace::Kind::Root,4,map.id,map.spawner,map.occurrence,
        {actual.position[0],actual.position[1],actual.position[2],actual.position[0],actual.position[1],actual.position[2],0.f,actual.rotation[3]});
}
inline bool DefenseSample(const Track& t,const enemy_animation::Map& m,const nr_enemy::Link& link,std::uint64_t now){
    const auto& s=t.current;
    return !link.host&&link.Fresh(now)&&CurrentTrack(t,m,now)&&t.firstMotionSequence&&s.sequence>=t.firstMotionSequence&&
        s.received>=t.boundAt&&s.poseReady&&s.spawner==m.spawner&&s.occurrence==m.occurrence&&nr_enemy::Fits(s,link)&&
        nr_enemy::Fresh(s,now)&&s.age+now-s.received<=150&&nr_enemy::Valid(s.pose);
}
inline bool OrdinaryHostPair(const Track& t,const enemy_animation::Map& m,const nr_enemy::Link& link,std::uint64_t now){
    return t.ordinaryInfected&&t.prior.sequence>=t.firstMotionSequence&&t.prior.look==m.look&&t.current.look==m.look&&
        DefenseSample(t,m,link,now)&&enemy_roots::Corroborated(t.prior,t.current,link,t.boundAt,now);
}
inline std::atomic<bool> experimentalInfectedRoot{};
inline std::atomic<ordinary_locator::CopyMotion> copyMotion{ordinary_locator::CopyMotion::Local};
inline std::atomic<bool> matchedTiming{};
inline std::mutex motionSettingMutex;
inline std::string unknownMotionSetting;
inline std::string MotionStatus(){
    const auto mode=copyMotion.load();
    const char* selected=infected_matcher::enabled.load()?"hybrid":mode==ordinary_locator::CopyMotion::Host?"host":mode==ordinary_locator::CopyMotion::Puppet?"puppet":"local";
    const bool configured=mode==ordinary_locator::CopyMotion::Host;
    const auto link=channel.Raw();
    const bool following=configured&&!native_join::practiceProfile&&!link.host&&link.connected&&channel.HasBoundMotion(GetTickCount64(),host_motion::FreshUs/1000);
    const char* why=!configured?"explicit setting":native_join::practiceProfile?"practice mode":
        link.host?"host simulates its own actors":!link.connected?"waiting for peer":
        !following?"no fresh bound motion at status sampling time":"fresh authenticated bound motion";
    const char* effective=!configured?selected:following?"host":"local";
    std::string unknown;
    {std::lock_guard guard(motionSettingMutex);unknown=unknownMotionSetting;}
    return std::string(",\"hostMotionTiming\":\"")+(matchedTiming.load()?"matched":"newest")+
        "\",\"hostMotionTimingActive\":"+(following?"true":"false")+
        ",\"acceptedBoundMotionPackets\":"+std::to_string(channel.acceptedBoundMotion.load())+
        ",\"acceptedHumanMotionPackets\":"+std::to_string(channel.acceptedHumanMotion.load())+
        ",\"humanHostMotion\":"+ (host_timing::humanAllStates.load()?"true":"false")+
        ",\"retiredHostMotionBlends\":{\"started\":"+std::to_string(host_timing::retired.started.load())+
        ",\"finished\":"+std::to_string(host_timing::retired.finished.load())+",\"cutShort\":"+std::to_string(host_timing::retired.cut.load())+
        ",\"largeCorrections\":"+std::to_string(host_timing::retired.large.load())+",\"missingRig\":"+std::to_string(host_timing::retired.missing.load())+
        "},\"enemyCopyMotion\":\""+selected+"\",\"infectedMotionEffective\":\""+effective+
        "\",\"infectedMotionReason\":\""+why+"\",\"unknownEnemyCopyMotion\":"+
        (unknown.empty()?"null":("\""+unknown+"\""))+infected_matcher::PipelineStatus(infected_matcher::enabled.load(),infected_matcher::producerReady.load());
}
inline bool PuppetKind(infected_archetype::Kind kind){
    return copyMotion.load(std::memory_order_relaxed)==ordinary_locator::CopyMotion::Puppet&&infected_archetype::OrdinaryRoot(kind);
}
namespace host_root {
inline void AnimationRefusal(std::uint64_t,std::uint64_t,unsigned,std::uint64_t,unsigned,unsigned,unsigned);
inline void Offer(std::uint64_t,std::uint64_t,unsigned,std::uint64_t,std::uint64_t,std::uint64_t,bool,bool);
}
namespace host_root {
inline bool NativeHumanStage(std::uintptr_t,host_motion::Time,unsigned,bool requireOrdinary=false);
inline host_motion::Time ReplayClock(std::uintptr_t,host_motion::Time,unsigned,bool&);
inline void Shown(host_motion::Time,host_motion::Time,unsigned,host_motion::Time,host_motion::Time,unsigned,host_motion::Time,std::uint32_t);
inline void ClipStored(host_motion::Time,host_motion::Time,unsigned,host_motion::Time,host_motion::Time,unsigned,host_motion::Time,host_motion::Time,std::uint32_t);
}
inline void ReadRootLocatorOption(const wchar_t* ini){
    wchar_t value[16]{};
    GetPrivateProfileStringW(coop_profile::Section(ini),L"ExperimentalInfectedRoot",L"0",value,16,ini);
    experimentalInfectedRoot.store(std::wstring_view(value)==L"1");
    std::wstring setting(64,L'\0');
    while(GetPrivateProfileStringW(coop_profile::Section(ini),L"EnemyCopyMotion",L"",setting.data(),static_cast<DWORD>(setting.size()),ini)==setting.size()-1&&setting.size()<32768)
        setting.resize(setting.size()*2);
    setting.resize(std::wcslen(setting.c_str()));
    using M=ordinary_locator::CopyMotion;
    const auto mode=_wcsicmp(setting.c_str(),L"local")==0?M::Local:_wcsicmp(setting.c_str(),L"puppet")==0?M::Puppet:M::Host;
    // Release default (2026-12-23, user): a missing or empty value selects hybrid, the tested mode.
    const bool hybrid=setting.empty()||_wcsicmp(setting.c_str(),L"hybrid")==0;
    infected_matcher::enabled.store(hybrid);
    std::ostringstream unknown;
    if(mode==M::Host&&!hybrid&&!setting.empty()&&_wcsicmp(setting.c_str(),L"host")!=0){
        for(wchar_t c:setting){
            if(c>=32&&c<127&&c!=L'"'&&c!=L'\\')unknown<<static_cast<char>(c);
            else unknown<<"\\u"<<std::hex<<std::setw(4)<<std::setfill('0')<<static_cast<unsigned>(c);
        }
    }
    {std::lock_guard guard(motionSettingMutex);unknownMotionSetting=unknown.str();}
    copyMotion.store(mode);requestHostMotion.store(mode==M::Host);
    wchar_t timing[32]{};
    finisher_presentation::stageFirst=GetPrivateProfileIntW(coop_profile::Section(ini),L"FinisherStageFirst",1,ini)==1;
    finisher_presentation::ownsDeath=GetPrivateProfileIntW(coop_profile::Section(ini),L"FinisherOwnsDeath",1,ini)==1;
    partner_packages::enabled=GetPrivateProfileIntW(coop_profile::Section(ini),L"PartnerLoadPackages",1,ini)==1;
    partner_clips::resolve=GetPrivateProfileIntW(coop_profile::Section(ini),L"PartnerClipResolve",0,ini)==1;
    finisher_presentation::noEmptyPose=GetPrivateProfileIntW(coop_profile::Section(ini),L"PartnerNoEmptyPose",0,ini)==1;
    GetPrivateProfileStringW(coop_profile::Section(ini),L"HostMotionTiming",L"matched",timing,32,ini);
    const bool matched=_wcsicmp(timing,L"matched")==0;
    matchedTiming.store(matched);
    humanFreeMotion=matched&&mode==M::Host&&GetPrivateProfileIntW(coop_profile::Section(ini),L"HumanFreeMotion",1,ini)==1;
    traceHumanStance=GetPrivateProfileIntW(coop_profile::Section(ini),L"TraceHumanStance",0,ini)==1;
    const bool allHumans=mode==M::Host&&GetPrivateProfileIntW(coop_profile::Section(ini),L"HumanHostMotion",1,ini)==1;
    host_timing::humanAllStates=allHumans;
    host_timing::humanEnabled=allHumans||humanFreeMotion.load();
    host_timing::nativeHumanJob.store(allHumans?&host_root::NativeHumanStage:nullptr);
    host_timing::readClock.store((matched||allHumans)&&mode==M::Host?&host_root::ReplayClock:nullptr);
    host_timing::drawStamp.store((matched||allHumans)&&mode==M::Host?&host_root::Shown:nullptr);
    host_timing::storeStamp.store((matched||allHumans)&&mode==M::Host?&host_root::ClipStored:nullptr);
    host_motion::refused.store(mode==M::Host?&host_root::AnimationRefusal:nullptr);
    host_motion::offered.store(mode==M::Host?&host_root::Offer:nullptr);
}
inline bool RootLocatorEnabled(infected_archetype::Kind kind){
    return kind==infected_archetype::Kind::Stalker ||
        (experimentalInfectedRoot.load() && infected_archetype::OrdinaryRoot(kind));
}
using SetterNavigationReader=enemy_motion::Navigation(*)(std::uintptr_t,std::uint64_t,std::uint32_t);
inline std::atomic<SetterNavigationReader> readSetterNavigation{};
using RootControllerReader=enemy_motion::RootAction(*)(std::uintptr_t,std::uint64_t,std::uint32_t);
inline std::atomic<RootControllerReader> readRootController{};
inline enemy_motion::RootAction OrdinaryRootOwner(const Track* t,const enemy_animation::Map& m,std::uint64_t now){
    using R=enemy_motion::RootAuthority;
    if(!enemy_animation::host&&pair_direction::GuestRoot(m,now))return {R::Signed};
    if(r97_melee::Owns(m.scope,m.id,now)||paired_melee::channel.Protect(m,now)||
       r97_melee::defense.MayOwn(m.actor)||r97_melee::visual.MayOwn(m.actor)||bystander::Enemy(m.actor))return {R::Signed};
    // Reference playback can own the infected without acquiring a native paired-action lease.
    if(copyMotion.load(std::memory_order_relaxed)==ordinary_locator::CopyMotion::Puppet&&
       playback_options::Holds(m.actor,now))return {R::Signed};
    const auto physical=readPhysicalAction.load();
    const auto reader=readRootController.load();
    if(!physical||!reader)return {R::Unreadable};
    if(physical(m).attached)return {R::Attached};
    if(!t)return {R::Unreadable};
    if(thrown_stun::guest.Holds({m.scope,m.actor,m.id,m.generation},OrdinaryFrame()))return {R::Combat};
    const auto state=OrdinaryPerformer(*t,m);
    if(state==ClickerPerformer::Unknown)return {R::Unreadable};
    if(state==ClickerPerformer::Committed)return {R::Performer};
    return reader(m.actor,m.id,m.generation);
}
inline enemy_motion::RootAction OrdinaryRootOwner(const Track& t,const enemy_animation::Map& m,std::uint64_t now){
    return OrdinaryRootOwner(&t,m,now);
}
inline enemy_motion::RootSample SampleRootState(const enemy_motion::Actor& a,std::uint64_t now,
                                              bool navigation=true,bool ownership=true,std::uint64_t frame=0){
    enemy_motion::RootSample state{};
    enemy_animation::Map m{};
    unsigned slot{};
    if(a.host||!enemy_animation::Find(a.bodyAddress,0,0,slot,m)||m.scope!=scopeVersion.load()||
       m.handle!=a.handle||m.id!=a.guestId||m.generation!=a.generation||m.peerId!=a.hostId||
       m.spawner!=a.spawner||m.occurrence!=a.occurrence)return state;
    if(navigation){
        if(const auto nav=readSetterNavigation.load())state.navigation=nav(m.actor,m.id,m.generation);
        if(frame){
            const auto ctx=ordinary_transition::journal.MotionContext(m.scope,m.actor,m.id,m.generation,frame);
            if(ctx.navFrame==frame)state.solver=ctx.nav;
        }
    }
    Track t{};
    if(ownership){
        const bool tracked=LookupTrack(m,now,t)&&t.key.run==a.room.run&&t.key.encounter==a.room.encounter;
        state.owner=OrdinaryRootOwner(tracked?&t:nullptr,m,now);
    }
    return enemy_animation::StillMapped(m,m.handle)&&m.scope==scopeVersion.load()?state:enemy_motion::RootSample{};
}
inline bool IndependentRootSpace(std::uintptr_t actor){
    tw_player_root_commit::Parent parent{};
    return native_join::native::Read(actor+0x100,parent)&&tw_player_root_commit::Unparented(parent);
}
inline bool FreeOpening(const wave_spawns::LocalBody& body,boss_infected::Row& row,std::uint64_t now){
    const auto read=readRootController.load();
    const auto reason=read?read(body.actor,body.id,body.generation).reason:enemy_motion::RootAuthority::Unreadable;
    const bool independent=IndependentRootSpace(body.actor);
    const auto owner=independent?enemy_motion::RootReasons[static_cast<unsigned>(reason)]:"parent or unreadable";
    row.restraint=owner;
    if(!independent||reason!=enemy_motion::RootAuthority::AI){
        if(!row.held)row.held=now;
        return false;
    }
    if(!row.released)row.released=now;
    return true;
}
inline bool FreshRootPair(const Track& t,const enemy_animation::Map& m,const nr_enemy::Link& link,std::uint64_t now){
    return t.key.run==link.run&&t.key.encounter==link.encounter&&OrdinaryHostPair(t,m,link,now)&&
        t.prior.age<=t.prior.received-t.boundAt&&t.current.age<=t.current.received-t.boundAt&&
        (channel.PeerCapabilities()&nr_enemy::CapAuthority);
}
inline enemy_roots::Sample HostMotionSample(const Track& t,const enemy_animation::Map& m,std::uint64_t now){
    const auto& s=t.current;
    if(!t.firstMotionSequence||s.sequence<t.firstMotionSequence||s.received<t.boundAt||!s.poseReady||
       s.spawner!=m.spawner||s.occurrence!=m.occurrence||!nr_enemy::Fresh(s,now)||!nr_enemy::Valid(s.pose))return {};
    return {{{s.pose.position[0],s.pose.position[1],s.pose.position[2],1},s.pose.rotation},s.spawner,s.occurrence,
            static_cast<std::uint32_t>(s.sequence),s.capturedUs};
}
inline std::atomic<std::uint64_t> defensePrepared{},defenseHandoffs{},defenseAnimated{};
inline bool PresentDefenseRoot(enemy_animation::Slot& slot,const enemy_animation::Map& m,std::uintptr_t handle,
                               std::uint64_t now,void* job,bool before){
    auto& d=slot.defense;
    if(r97_melee::OwnsGrabRoot(m.scope,m.id,m.actor,m.generation,now)){
        d={};
        return false;
    }
    r97_melee::VisualPhase phase{};std::uint64_t observed{};bool carry{};
    if(!enemy_animation::DefensePhase(slot,m,now,phase,observed,carry)){
        if(d.observed&&now>=d.observed&&now-d.observed>enemy_animation::DefenseReleaseMs)d={};
        return false;
    }
    Track track{};nr_enemy::Binding physical{};
    if(!LookupTrack(m,now,track)||!DefenseSample(track,m,channel.Raw(),now)||
       (carry&&d.ownership!=track.ownership)||!enemy_animation::Family(m.actor)||
       !nr_enemy::RawBinding(m.actor,physical)||physical!=track.binding||nr_enemy::lookup.Foreign(physical))return false;
    auto& h=rootHistory[track.rosterSlot];if(!TryAcquireSRWLockExclusive(&h.lock))return false;
    const ReleaseRoot release{&h.lock};
    RootPose actual{};
    if(!enemy_animation::ReadRoot(m.actor,actual))return false;
    const r97_roots::Key key{m.scope,m.spawner,m.occurrence};const auto& s=track.current;
    r97_roots::Display display{};
    const bool timed=r97_roots::Sample(key,enemy_animation::Micros(),display)&&
        static_cast<std::int32_t>(static_cast<std::uint32_t>(display.sourceUs)-track.firstMotionUs)>=0;
    const auto us=timed?static_cast<std::uint32_t>(display.sourceUs):s.capturedUs;
    const RootPose target=timed?RootPose{display.pose.position,display.pose.rotation}:
        RootPose{{s.pose.position[0],s.pose.position[1],s.pose.position[2],1},s.pose.rotation};
    h.Select(track,m,now);auto next=h.follow;bool warped{};
    if(!next.AcceptsSource(us,now,true))return false;
    const auto desired=next.Next(actual,target,HostMotionSample(track,m,now),now,warped,true,us,true);
    const auto stillOwnsDefense=[&](){
        r97_melee::VisualPhase current{};std::uint64_t stamp{};bool releasing{};
        return worldActive.load()&&native_join::shared.actorAllowed.load()&&scopeVersion.load()==m.scope&&enemy_animation::StillMapped(m,handle)&&
            enemy_animation::DefensePhase(slot,m,now,current,stamp,releasing)&&current==phase&&carry==releasing;
    };
    if(!stillOwnsDefense())return false;
    if(!RootMatches(actual,desired)&&(!SetRoot(m.actor,{m.handle,m.generation,0},desired)||!enemy_animation::ReadRoot(m.actor,actual)||
       !RootMatches(actual,desired)||!stillOwnsDefense()))return false;
    next.Verified(actual);h.follow=next;
    if(d.ownership!=track.ownership||d.phase!=phase)d={};
    d.ownership=track.ownership;d.phase=phase;
    if(d.sourceLook!=s.look||d.lookSinceSequence!=s.lookSinceSequence)d.authoredAt=0;
    d.sourceLook=s.look;d.lookSinceSequence=s.lookSinceSequence;
    if(!carry){d.observed=observed;enemy_animation::defenseReleaseUntil.store(observed+enemy_animation::DefenseReleaseMs,std::memory_order_relaxed);}
    if(before){d.preparedJob=job;d.preparedAt=now;++defensePrepared;return true;}
    const bool prepared=job==d.preparedJob&&now>=d.preparedAt&&now-d.preparedAt<100;
    d.preparedJob=nullptr;
    const auto body=pair_alignment::FromNative(actual.position,actual.rotation);
    r97_roots::Pose joint{};bool measured{};
    // The host appearance and this local rig have independent lifetimes. A source-time
    // hold may not reach back across either the local binding or the host look change.
    const auto firstJointUs=s.lookSinceSequence>track.firstMotionSequence?s.lookSinceUs:track.firstMotionUs;
    const bool authored=enemy_animation::DrawAttackJoint(slot,m,handle,phase,carry,body,s.look,us,firstJointUs,now,joint,measured);
    ++defenseRoots;if(carry)++defenseHandoffs;if(authored)++defenseAnimated;
    if(runner_trace::Runner(m.id)){
        const auto flags=64u|128u|(timed?16u:0u)|(warped?2u:0u)|(carry?256u:0u)|(authored?512u:0u);
        const auto residual=enemy_roots::Distance(actual,target);
        runner_trace::Push(runner_trace::Kind::Root,flags,m.id,m.spawner,m.occurrence,
            {actual.position[0],actual.position[1],actual.position[2],target.position[0],target.position[1],target.position[2],residual,actual.rotation[3]});
        runner_trace::Push(runner_trace::Kind::Orientation,flags,m.id,m.spawner,m.occurrence,
            {actual.rotation[0],actual.rotation[1],actual.rotation[2],actual.rotation[3],target.rotation[0],target.rotation[1],target.rotation[2],target.rotation[3]});
        if(measured&&now>=d.traceAt&&now-d.traceAt>=30){
            float dot{},a{},b{};for(unsigned i=0;i<4;++i){dot+=actual.rotation[i]*target.rotation[i];a+=actual.rotation[i]*actual.rotation[i];b+=target.rotation[i]*target.rotation[i];}
            const auto mode=(carry?2u:1u)|(prepared?4u:0u)|(authored?8u:0u);
            if(runner_trace::Push(runner_trace::Kind::RunnerMotion,mode,m.spawner,phase.episode,us,
               {actual.position[0],actual.position[1],actual.position[2],joint.position[0],joint.position[1],joint.position[2],residual,std::clamp(std::fabs(dot)/std::sqrt(a*b),0.f,1.f)}))d.traceAt=now;
        }
        RootPose local{};r97_melee::VisualPhase current{};std::array<float,8> spacing{};
        if(!carry&&now>=slot.spacingAt&&now-slot.spacingAt>=30&&enemy_animation::ReadRoot(phase.playerActor,local)&&
           enemy_animation::CurrentDefense(m,now,current)&&current==phase&&
           victim_root::Spacing(pair_alignment::FromNative(local.position,local.rotation),body,spacing)&&
           runner_trace::Push(runner_trace::Kind::PairSpacing,2,m.spawner,phase.episode,us,spacing))slot.spacingAt=now;
    }
    return true;
}
inline std::optional<ordinary_locator::Pose> PreviousDisplayed(const enemy_animation::Map&,std::uint64_t frame);
inline std::optional<ordinary_locator::Pose> PriorOrdinaryDraw(const enemy_animation::Map&,std::uint64_t frame);
// The object setter can run after the animation job. Its body and the completed rig
// are independently observable on that boundary. Only the latter is a display origin.
inline bool OrdinaryPlacement(const RootHistory& h,enemy_roots::OrdinaryDisplay& display,const enemy_animation::Map& map,std::uint64_t frame,std::uint64_t now,
                              RootPose& target,bool spatial,bool finalWriter,const char*& source,ordinary_locator::RootBlend* handoff=nullptr){
    if(!frame||h.displayActor!=map||!map.handle||!enemy_animation::StillMapped(map,map.handle))return false;
    if(frame<display.frame||!nr_enemy::pose::Finite(target))return false;
    if(spatial||display.warpFrame==frame){target=*display.Select({},target,frame,now,spatial,finalWriter);return true;}
    std::optional<ordinary_locator::Pose> rig;
    bool measured=false;
    if(!finalWriter)rig=PriorOrdinaryDraw(map,frame);
    if(!rig){
        tw_movement::Locator live{};
        if(animation::TraceSkeleton(map.actor,live)){
            ordinary_locator::Pose pose{{live.position[0],live.position[1],live.position[2],1.f},live.rotation};
            if(bystander::ValidPose(pose)){rig=pose;measured=true;}
        }
    }
    if(!rig&&finalWriter)rig=PriorOrdinaryDraw(map,frame);
    if(!rig)rig=PreviousDisplayed(map,frame);
    if(OrdinaryFrame()!=frame||!enemy_animation::StillMapped(map,map.handle))return false;
    if(handoff){
        if(!rig)return false;
        const auto& blended=handoff->Target(*rig,{target.position,target.rotation},frame,now);
        std::copy_n(blended.position.begin(),3,target.position.begin());
    }
    const bool bounded=readRootController.load()&&RootLocatorEnabled(infected_archetype::registry.Find(map.spawner));
    const auto selected=display.Select(rig?std::optional{RootPose{rig->position,rig->rotation}}:std::nullopt,
                                       target,frame,now,false,measured&&finalWriter,bounded);
    if(!selected)return false;
    source=measured?"rig at ordinary frame write":rig?"previous evaluated draw":"held last ordinary placement";
    target=*selected;
    return true;
}
// set-object-locator builds an unparented BoundFrame, sets the whole frame, then
// calls the actual receiver's +0x1f0 completion. The playable's completion is seat-specific.
template<class Current> inline bool SetFrameLocator(const enemy_animation::Map& m,const RootPose& pose,Current current){
    namespace locator=tw_player_locator;
    namespace mem=native_join::native;
    const auto game=locator::preparedBase.load();
    std::uintptr_t table{},finish{};
    if(!game||game!=mem::game||!root_write::Current(root_write::Writer::EnemyLocator,m.actor&&mem::Resolve({m.handle,m.generation,0})==m.actor,m.actor)||!current()||!mem::Read(m.actor,table)||!table||!mem::Read(table+0x1f0,finish)||!finish)return false;
    const auto bound=[&]{
        std::uintptr_t live{},call{};
        return mem::Resolve({m.handle,m.generation,0})==m.actor&&current()&&mem::Resolve({m.handle,m.generation,0})==m.actor&&mem::Read(m.actor,live)&&live==table&&
               mem::Read(live+0x1f0,call)&&call==finish;
    };
    native_join::Body world{};
    std::copy_n(pose.position.begin(),3,world.v.begin());world.v[3]=1;
    std::copy(pose.rotation.begin(),pose.rotation.end(),world.v.begin()+4);
    const locator::detail::Calls calls{reinterpret_cast<locator::detail::InitParent>(game+locator::ParentConstructor.rva),
        reinterpret_cast<locator::detail::MakeFrame>(game+locator::FrameConstructor.rva),
        reinterpret_cast<locator::detail::SetFrame>(game+locator::ObjectSetter.rva),reinterpret_cast<locator::detail::Finish>(finish)};
    struct Mark {
        bool previous=ordinary_transition::ordinaryFrameSetter;
        Mark(){ordinary_transition::ordinaryFrameSetter=true;}
        ~Mark(){ordinary_transition::ordinaryFrameSetter=previous;}
    } mark;
    ordinary_transition::WriterBracket bracket(m.actor,"ordinary locator and completion",0);
    return locator::detail::ApplyTo(m.actor,world,calls,bound,[]{return true;},nullptr,root_write::Writer::EnemyLocator);
}
#include "enemy_puppet_writer.inl"
inline HumanStance HumanStanceAt(unsigned slot,std::uintptr_t actor,std::uint64_t scope,std::uint64_t id,
                                unsigned generation,std::uint64_t now,bool leasedFollower){
    if(slot>=enemy_motion::humanSamples.size()||enemy_animation::Family(actor)!=2)return HumanStance::Unknown;
    const auto state=enemy_motion::humanSamples[slot].load();
    if(state.scope!=scope||state.id!=id||state.generation!=generation||!state.tick||
       now<state.tick||now-state.tick>100)return HumanStance::Protected;
    if(state.flags&enemy_motion::Cover)return HumanStance::Cover;
    if(enemy_animation::host&&!state.travelling)return HumanStance::Protected;
    const auto behavior=human_state::native::Behavior(actor);
    std::uintptr_t movement{},agent{},data{};
    unsigned kind{},coverHandle{};
    if(!IndependentRootSpace(actor)||!behavior||!nr_enemy::Read(actor+0x1bc0,movement)||!movement||!nr_enemy::Read(movement+0x7cc,kind)||
       (kind==2&&(!nr_enemy::Read(movement+0x7c8,coverHandle)||coverHandle!=UINT32_MAX))||
       !nr_enemy::Read(actor+0x1bc8,agent)||!agent||!nr_enemy::Read(agent+8,data)||!data)return HumanStance::Protected;
    namespace ground=nr_enemy::segmented::ground;
    namespace body=nr_enemy::segmented::human;
    static const bool layout=body::GroundLayout(base,[](auto at,auto& value){return nr_enemy::Read(at,value);});
    RootPose root{};ground::Point floor{};
    if(!layout||!enemy_animation::ReadRoot(actor,root)||!nr_enemy::Read(actor+body::GroundPointOffset,floor)||
       !ground::Valid(ground::Measure(root.position,floor)))return HumanStance::Protected;
    const auto move=human_state::native::Melee(base,actor,data);
    const auto fire=enemy_motion::emissions[slot].load();
    const auto stance=human_motion::Classify(state,*behavior,!move||*move,
        fire.scope==scope&&fire.id==id&&fire.generation==generation&&fire.frame==WaveFrame(),leasedFollower);
    if(stance==HumanStance::Free&&enemy_animation::host){
        const auto owner=readRootController.load();const auto physics=ReadPuppetPhysics(actor);
        if(!owner||owner(actor,id,generation).reason!=enemy_motion::RootAuthority::AI||!physics||
           physics->motion==retail::motion_writer::PhysicsDriven||bystander::Enemy(actor)||
           r97_melee::Owns(scope,id,now)||enemy_death::retail::ReadBound(base,actor,id,generation)!=enemy_death::Life::Alive)
            return HumanStance::Protected;
    }
    return stance;
}
#include "human_root.inl"
#include "dog_native.inl"
#include "host_motion_native.inl"
#include "infected_matcher_native.inl"
inline bool PresentRoot(const enemy_animation::Map& map,const RootPose* visual,std::uint64_t now,const nr_enemy::pose::Frame* source,
                        const r97_commands::Actor* frameActor,const RootPose* setterProposal=nullptr){
    if(dog::Recipe(map.spawner)||boss_schedule::ScriptPlacement(map.id))return false;
    if(host_root::Enabled()&&infected_archetype::OrdinaryRoot(infected_archetype::registry.Find(map.spawner))){
        host_root::Body body{};enemy_animation::Map resolved{};
        return host_root::ForActor(map.actor,body,resolved)&&resolved.actor&&host_root::Present(body,resolved,now);
    }
    if(boss_infected::RattlerKey(map.spawner,map.id)&&!IndependentRootSpace(map.actor))return false;
    if(!setterProposal&&host_timing::humanEnabled.load()&&enemy_animation::Family(map.actor)==2){
        host_root::Body body{};enemy_animation::Map bound{};
        if(host_root::ForActor(map.actor,body,bound)&&body.human&&bound.actor){
            const bool wrote=host_root::Present(body,bound,now);
            if(wrote||host_timing::humanAllStates.load())return wrote;
        }
    }
    if(copyMotion.load(std::memory_order_relaxed)==ordinary_locator::CopyMotion::Puppet){
        const auto kind=infected_archetype::registry.Find(map.spawner);
        if(PuppetKind(kind)&&!enemy_animation::host&&enemy_animation::nativeCommands&&!native_join::practiceProfile){
            const auto decision=DrivePuppet(map,kind,enemy_puppet::Site::Presenter,now,[]{return GetTickCount64();},
                [&](const RootPose& pose,const auto& current){
                    if(frameActor&&(frameActor->actor!=map.actor||frameActor->generation!=map.generation||
                       frameActor->admission.Read()==0))return false;
                    return SetFrameLocator(map,pose,current);
                },nullptr,frameActor);
            if(enemy_puppet::Driven(decision)){enemy_animation::Presented(map,now);++rootsApplied;return true;}
            if(decision!=enemy_puppet::Decision::Signed)return false;
        }
    }
    ++rootBoundaries;Track chosen;
    if(r97_melee::Owns(map.scope,map.id,now)||paired_melee::channel.Protect(map,now)||!LookupTrack(map,now,chosen))return false;
    auto& h=rootHistory[chosen.rosterSlot];if(!TryAcquireSRWLockExclusive(&h.lock))return false;
    const ReleaseRoot release{&h.lock};
    RootPose target{},actual{};
    if(!enemy_animation::GuestControls(map,chosen.binding)||!enemy_animation::ReadRoot(map.actor,actual)){++rootRefused;return false;}
    const auto bodyBefore=ordinary_transition::Position(actual.position);
    if(!enemy_animation::GuestControls(map,chosen.binding)||paired_melee::channel.Protect(map,now))return false;
    h.Select(chosen,map,now);
    if(const auto action=h.Physical(chosen,map,now);action.attached){
        h.YieldPhysical(map,actual,action,now);
        return false;
    }
    const auto admission=chosen.admission.Read();
    if(chosen.admission.gate&&!admission)return false;
    const auto frame=OrdinaryFrame();
    const auto sameOrdinary=[&]{
        Track live{};
        return OrdinaryFrame()==frame&&LookupTrack(map,(std::max)(now,GetTickCount64()),live)&&live.key==chosen.key&&
            live.binding==chosen.binding&&live.ownership==chosen.ownership&&live.rosterSlot==chosen.rosterSlot&&
            live.admission==chosen.admission&&live.admission.Read()==admission&&PerformerAllows(live,map);
    };
    const auto frameOwns=[&]{
        const auto at=GetTickCount64();
        const auto link=channel.Raw();
        return frameActor&&sameOrdinary()&&frameActor->admission==chosen.admission&&admission&&
            frameActor->room==enemy_death::Room{link.hostBoot,link.joinBoot,link.run,link.encounter,chosen.key.book}&&
            !link.host&&link.Fresh(at)&&scopeVersion==map.scope&&worldActive&&native_join::shared.actorAllowed&&
            enemy_animation::StillMapped(map,map.handle)&&enemy_animation::GuestControls(map,chosen.binding)&&
            !r97_melee::Owns(map.scope,map.id,at)&&!paired_melee::channel.Protect(map,at)&&
            !r97_melee::defense.MayOwn(map.actor)&&!r97_melee::visual.MayOwn(map.actor)&&!h.Physical(chosen,map,at).attached;
    };
    const auto performer=OrdinaryPerformer(chosen,map);
    if(performer!=ClickerPerformer::Free){
        h.rootBlend={};
        if(performer==ClickerPerformer::Committed){h.performerOwned=true;h.display={};h.gapFollow={};}
        return false;
    }
    if(frameActor&&!frameOwns())return false;
    if(h.performerOwned){
        if(const auto shown=PreviousDisplayed(map,ordinary_transition::Frame())){
            h.follow.Local({shown->position,shown->rotation},now);
            h.bufferedNavigation.Stock(now);
        }
        h.performerOwned=false;
    }
    if(chosen.admission.Holding()){
        if(human_root::setterInstalled.load(std::memory_order_acquire)&&enemy_animation::Family(map.actor)==2)return false;
        h.rootBlend={};h.bufferedNavigation.Stock(now);
        if(!h.HeldFor(chosen.admission)||!LiveHeldBody(map,chosen.binding,chosen.admission))return false;
        auto held=h.lastCommitted;
        auto display=h.display;const char* origin{};
        if(chosen.ordinaryInfected&&(!OrdinaryPlacement(h,display,map,frame,now,held,false,frameActor!=nullptr,origin)||!sameOrdinary()))return false;
        bool matched=false;
        const bool placed=frameActor?SetFrameLocator(map,held,[&]{return frameOwns()&&LiveHeldBody(map,chosen.binding,chosen.admission);}):
            (matched=RootMatches(actual,held))||SetRoot(map.actor,{map.handle,map.generation,0},held);
        if(placed){h.display=display;h.lastCommitted=held;
            if(!matched)ordinary_transition::Journal::HostWriteCompleted(map,frame);
            ordinary_transition::journal.Root(map,frame,"held committed root",h.committedSource,ordinary_transition::Position(held.position));}
        return placed;
    }
    const bool hostPair=!visual&&h.follow.AcceptsSource(chosen.current.capturedUs,now,true)&&
        OrdinaryHostPair(chosen,map,channel.Raw(),now);
    const bool tracking=hostPair&&h.gapFollow.Active(now);
    const auto outside=[&](const RootPose& proposed){
        return hostPair&&enemy_roots::OutsideHostPair(chosen.prior,chosen.current,actual,proposed);
    };
    if(!admission&&chosen.ordinaryInfected&&h.navigation.Recent(now)&&RootMatches(actual,h.navigation.last)&&!tracking&&!outside(actual)){
        ordinary_transition::journal.Root(map,ordinary_transition::Frame(),"recent navigation",h.navigation.sourceUs,
            ordinary_transition::Position(actual.position));
        return true;
    }
    if(h.lastPhysicalDraw){
        RootPose exitPose=actual;
        if(const auto shown=PreviousDisplayed(map,ordinary_transition::Frame()))exitPose={shown->position,shown->rotation};
        h.follow.Local(exitPose,(std::min)(h.lastPhysicalDraw,now));
        h.lastPhysicalDraw=0;
    }
    auto next=h.follow;bool warped{};
    r97_roots::Display display{};
    const r97_roots::Key timeline{map.scope,map.spawner,map.occurrence};r97_roots::Draw draw{};
    if(rescue_alignment::Watching()&&chosen.current.poseReady)
        rescue_alignment::Value("infected receive",map.actor,chosen.current.pose,true,0,
            chosen.current.age+(now>=chosen.current.received?now-chosen.current.received:0),chosen.current.capturedUs);
    const auto floor=chosen.admission.gate?chosen.admission.gate->Floor(chosen.admission.lease):0;
    const bool firstAfterFence=floor&&h.committedAdmission!=admission;
    const bool drawn=enemy_animation::nativeCommands&&!visual&&r97_commands::Drawn(timeline,map.actor,map.id,map.generation,now,draw)&&
                     ordinary_binding::AfterFloor(draw.sequence,floor)&&r97_roots::AtDraw(timeline,draw,now,display,draw.heldPose&&!native_join::practiceProfile&&enemy_animation::Family(map.actor)==1?
                                       enemy_animation::Micros():0)&&next.AcceptsSource(static_cast<std::uint32_t>(display.sourceUs),now,true);
    if(firstAfterFence&&!drawn)return false;
    bool timed=drawn||(enemy_animation::nativeCommands&&!visual&&r97_roots::Sample(timeline,enemy_animation::Micros(),display)&&
                       next.AcceptsSource(static_cast<std::uint32_t>(display.sourceUs),now,true));
    if(timed&&chosen.current.poseReady&&nr_enemy::Fresh(chosen.current,now)&&
       !enemy_roots::AgreesWithSource(display.pose.position,chosen.current.pose.position)){
        timed=false;++timedTargetRefusals;
        if(firstAfterFence)return false;
    }
    if(timed){target.position=display.pose.position;target.rotation=display.pose.rotation;}
    const auto sourceUs=timed?static_cast<std::uint32_t>(display.sourceUs):visual&&source?source->capturedUs:chosen.current.capturedUs;
    const bool fresh=timed||(next.AcceptsSource(sourceUs,now,true)&&SelectRoot(chosen,map,visual,now,target));
    RootPose desired{};
    if(fresh){
        const auto sample=source&&visual&&source->spawner==map.spawner&&source->occurrence==map.occurrence?
            enemy_roots::Capture(source):HostMotionSample(chosen,map,now);
        desired=next.Next(actual,target,sample,now,warped,timed,sourceUs,true);
    }
    else if(!next.Missing(actual,now,desired,true)){h.follow=next;return false;}
    // Follow operates on the network trajectory. Entrance and hand-back offsets are display-only.
    // Feeding their output back into Follow adds the same offset again on the next draw.
    const RootPose followed=desired;
    if(!fresh&&chosen.ordinaryInfected&&h.committed)desired=h.lastCommitted;
    if(admission&&!tracking){
        if(!fresh||!timed)h.bufferedNavigation.Stock(now);
        else{
            auto entrance=h.bufferedNavigation;
            auto stock=ordinary_locator::Pose{actual.position,actual.rotation};
            if(frameActor&&!entrance.buffered){
                if(const auto displayed=PreviousDisplayed(map,ordinary_transition::Frame()))stock=*displayed;
            }
            const auto shown=entrance.Draw(stock,{desired.position,desired.rotation},now);
            desired={shown.position,shown.rotation};
            if(chosen.admission.Read()!=admission)return false;
            h.bufferedNavigation=entrance;
        }
    }
    const auto rootKind=infected_archetype::registry.Find(map.spawner);
    // The setter can replace a stock proposal only with two corroborated host poses.
    // This presenter also has an already-accepted host destination of its own. Keep
    // that destination's authority and approach it from the same displayed position.
    const auto rootLink=channel.Raw();
    const bool pairSource=hostPair&&FreshRootPair(chosen,map,rootLink,now);
    const auto presentationSource=[&](const Track& t,const nr_enemy::Link& route,std::uint64_t at){
        return t.key.run==route.run&&t.key.encounter==route.encounter&&(channel.PeerCapabilities()&nr_enemy::CapAuthority)&&
            DefenseSample(t,map,route,at)&&t.current.look==map.look&&t.current.age<=t.current.received-t.boundAt;
    };
    const bool capable=fresh&&!visual&&!warped&&readRootController.load()&&RootLocatorEnabled(rootKind);
    const auto rootSource=ordinary_locator::SelectRootSource(capable,true,capable&&presentationSource(chosen,rootLink,now),pairSource);
    const bool stream=rootSource==ordinary_locator::RootSource::HostPair||rootSource==ordinary_locator::RootSource::HostPresentation;
    const auto rootAction=stream?OrdinaryRootOwner(chosen,map,now):enemy_motion::RootAction{};
    if(stream&&!rootAction.Allowed()){h.rootBlend={};return false;}
    if(!stream&&!visual)h.rootBlend={};
    // The r217 jumps came from the host's timed draw clock leaping ahead (skipped commands).
    // Other sources keep their own bounded follow and physical hand-back.
    if(!stream&&fresh&&timed&&!tracking&&(visual||!chosen.ordinaryInfected||!infected_archetype::Stalker(map.spawner))){
        // Arm only where the body still stands on the rig drawn for this binding. A newly
        // resolved allocation has no drawn rig yet and is placed on its target at once, and
        // a body another writer already moved keeps the existing bounded hand-back.
        const ordinary_locator::Pose body{actual.position,actual.rotation};
        const auto drawnRig=PreviousDisplayed(map,ordinary_transition::Frame());
        const auto displayed=drawnRig&&frameActor?*drawnRig:
            drawnRig&&ordinary_locator::Metres(*drawnRig,body)<.3f?body:ordinary_locator::Pose{};
        const auto proposed=ordinary_transition::Position(desired.position);
        ordinary_locator::Pose shown{};bool started{};
        if(ordinary_locator::GuardJump(h.jumpGlide,displayed,{desired.position,desired.rotation},warped,static_cast<double>(now),shown,&started,frameActor&&drawnRig.has_value()))
            desired={shown.position,shown.rotation};
        if(started){
            ++ordinaryJumpGlides;
            const bool human=enemy_animation::Family(map.actor)==2;
            if(infected_archetype::OrdinaryRoot(rootKind)||human){
                if(!human)++enemy_motion::journal.infectedRoots[static_cast<unsigned>(rootKind)].legacyGlideStarts;
                const auto subject=enemy_motion::GuestActor(map.spawner,map.occurrence,map.peerId,map.id,map.generation,human?enemy_motion::Human:static_cast<unsigned>(rootKind));
                if(subject.room.run==chosen.key.run&&subject.room.encounter==chosen.key.encounter&&scopeVersion==map.scope)
                    enemy_motion::journal.StartedGlide({subject,frame,enemy_motion::Micros(tw_movement::NowMs()),
                        ordinary_transition::Position(displayed.position),proposed,ordinary_transition::Position(shown.position)});
            }
            infected_motion_counts::counts.Note(infected_archetype::registry.Find(map.spawner),
                infected_motion_counts::Event::Glide,enemy_animation::Family(map.actor)==2);
        }
    }
    const char* recoverySource="current host sample";
    auto gap=h.gapFollow;
    if(warped)gap={};
    const auto step=fresh&&!warped?gap.Select(now,hostPair,outside(desired)):enemy_roots::GapStep::None;
    const bool followingGap=step!=enemy_roots::GapStep::None;
    const bool beganGap=step==enemy_roots::GapStep::Begin;
    const auto recoverySafe=[&]{
        const auto physical=readPhysicalAction.load(std::memory_order_acquire);
        const auto at=(std::max)(now,GetTickCount64());
        return OrdinaryHostPair(chosen,map,channel.Raw(),at)&&physical&&!physical(map).attached&&!r97_melee::defense.MayOwn(map.actor)&&!r97_melee::visual.MayOwn(map.actor)&&
            enemy_death::retail::ReadBound(base,map.actor,map.id,map.generation)==enemy_death::Life::Alive&&
            enemy_animation::GuestControls(map,chosen.binding)&&!paired_melee::channel.Protect(map,GetTickCount64())&&
            !r97_melee::Owns(map.scope,map.id,GetTickCount64());
    };
    if(warped)desired=followed;
    else if(followingGap){
        if(!recoverySafe())return false;
        const auto& p=chosen.current.pose;
        target=desired={{p.position[0],p.position[1],p.position[2],1},p.rotation};
    }
    auto blend=h.rootBlend;
    if(stream){
        if(!IndependentRootSpace(map.actor)||enemy_death::retail::ReadBound(base,map.actor,map.id,map.generation)!=enemy_death::Life::Alive)return false;
        if(rootSource==ordinary_locator::RootSource::HostPair)std::copy_n(chosen.current.pose.position.begin(),3,desired.position.begin());
        else std::copy_n(target.position.begin(),3,desired.position.begin());
    }
    const auto streamCurrent=[&]{
        if(!stream)return true;
        const auto at=(std::max)(now,GetTickCount64());
        Track live{};
        return LookupTrack(map,at,live)&&live.key==chosen.key&&live.binding==chosen.binding&&live.ownership==chosen.ownership&&
            live.admission==chosen.admission&&live.current.sequence==chosen.current.sequence&&rootLink.Same(channel.Raw())&&
            (rootSource==ordinary_locator::RootSource::HostPair?FreshRootPair(live,map,rootLink,at):presentationSource(live,rootLink,at))&&IndependentRootSpace(map.actor)&&
            OrdinaryRootOwner(live,map,at)==rootAction&&enemy_death::retail::ReadBound(base,map.actor,map.id,map.generation)==enemy_death::Life::Alive;
    };
    auto displayBudget=h.display;
    if(chosen.ordinaryInfected&&(!OrdinaryPlacement(h,displayBudget,map,frame,now,desired,warped,frameActor!=nullptr,recoverySource,stream?&blend:nullptr)||
       !sameOrdinary()||!streamCurrent()))return false;
    if(frameActor||!RootMatches(actual,desired)||(setterProposal&&!RootMatches(*setterProposal,desired))){
        if(!worldActive.load()||scopeVersion.load()!=map.scope||!enemy_animation::GuestControls(map,chosen.binding)||
           r97_melee::Owns(map.scope,map.id,now)||paired_melee::channel.Protect(map,now))return false;
        // The game can attach the two actors while the host sample is being selected.
        if(const auto action=h.Physical(chosen,map,now);action.attached){
            if(enemy_animation::ReadRoot(map.actor,actual))h.YieldPhysical(map,actual,action,now);
            return false;
        }
        if(admission&&chosen.admission.Read()!=admission)return false;
        if(human_root::setterInstalled.load(std::memory_order_acquire)&&enemy_animation::Family(map.actor)==2){
            if(!fresh||!streamCurrent()||!PerformerAllows(chosen,map)||!sameOrdinary()||(followingGap&&!recoverySafe()))return false;
            // A later presenter can accept another source. Only a returned native
            // setter supplies an observed body and a completed rig for this frame.
            if(human_root::Authorize(map,chosen,desired,frame,now))h.follow=next;
            return false;
        }
        enemy_motion::StreamWriter streamWriter(map.actor);
        rescue_alignment::Operation op(frameActor?"infected frame":"infected stream",map.actor);
        op.Pose("asked",desired);
        const auto issue=[&]{
            op.Pose("issued",desired);
            if(!frameActor)return SetOrdinaryRoot(map.spawner,chosen.binding,map.handle,desired);
            return SetFrameLocator(map,desired,[&]{
                return frameOwns()&&streamCurrent()&&(!followingGap||recoverySafe())&&enemy_death::retail::ReadBound(enemy_animation::game,map.actor,map.id,map.generation)==enemy_death::Life::Alive;
            });
        };
        const bool wrote=(frameActor||(streamCurrent()&&PerformerAllows(chosen,map)&&
            (!chosen.ordinaryInfected||sameOrdinary())&&(!followingGap||recoverySafe())))&&issue();
        op.Emit("finished",{},wrote);
        if(wrote&&fresh)ordinary_transition::Journal::HostWriteCompleted(map,frame);
        if(!wrote||!enemy_animation::ReadRoot(map.actor,actual)){++rootRefused;return false;}
        op.Pose("readback",actual);
        if(!RootMatches(actual,desired)){++rootRefused;return false;}
        ++rootWrites;
    }
    if(!worldActive.load()||scopeVersion.load()!=map.scope||!enemy_animation::GuestControls(map,chosen.binding)||
       (admission&&chosen.admission.Read()!=admission))return false;
    h.display=displayBudget;
    if(stream){
        auto& counts=enemy_motion::journal.infectedRoots[static_cast<unsigned>(rootKind)];
        if(h.rootBlend.frame!=frame)++counts.presentationFrames;
        if(!h.rootBlend.Recent(frame,now)&&blend.largeEntrance)++counts.largeBufferedEntrances;
        h.rootBlend=blend;h.jumpGlide={};
    }
    h.gapFollow=gap;
    const auto committedSource=followingGap?chosen.current.capturedUs:sourceUs;
    if(followingGap)next.TrackSource(target,now,committedSource);
    else next.Verified(fresh&&chosen.ordinaryInfected?followed:actual);
    if(beganGap){
        h.navigation.Recovered(actual,now,committedSource);
        h.lastPhysicalDraw=0;
        h.jumpGlide={};h.bufferedNavigation={};h.bufferedNavigation.buffered=true;h.bufferedNavigation.frameAt=now;
        const auto stamps=readEntryStamps.load();
        ordinary_transition::journal.Recovery(map,ordinary_transition::Frame(),now,static_cast<unsigned>(performer),
            h.navigationFrame,h.navigationCheck,static_cast<unsigned>(h.navigationPerformer),stamps?stamps(map):EntryStamps{},
            recoverySource);
        ++ordinaryGapRecoveries;
    }
    h.follow=next;
    if(fresh){
        h.Committed(actual,committedSource,admission);
        ordinary_transition::journal.Root(map,ordinary_transition::Frame(),beganGap?"fresh host relocation":followingGap?"following corroborated host motion":(drawn&&timed)?"draw clock":timed?"root timeline":"host motion",
            committedSource,ordinary_transition::Position(actual.position),{},chosen.current.poseReady?std::optional{chosen.current.pose.position}:std::nullopt,
            drawn&&draw.heldPose&&static_cast<std::uint32_t>(draw.time)!=sourceUs);
    }
    if(timed){++commandRoots;if(drawn)++drawTimedRoots;}
    if(!fresh){++shortRootHolds;return false;}
    const auto remaining=enemy_roots::Distance(actual,target);
    if(enemy_animation::nativeCommands&&!native_join::practiceProfile&&std::isfinite(remaining)&&remaining>=0.f)
        infected_playback_trace::journal.Note(map,false,infected_playback_trace::Stage::Root,{now,sourceUs},
                                              static_cast<std::uint64_t>(remaining*1000.f));
    if(remaining>.01f){++boundedRoots;enemy_animation::Peak(maxCorrectionMm,static_cast<std::uint64_t>(remaining*1000.f));}
    if(warped||beganGap){
        ++hostRelocations;
        const auto subject=enemy_motion::GuestActor(map.spawner,map.occurrence,map.peerId,map.id,map.generation,
            static_cast<unsigned>(infected_archetype::registry.Find(map.spawner)));
        if(subject.room.run==chosen.key.run&&subject.room.encounter==chosen.key.encounter&&scopeVersion==map.scope){
            const auto context=ordinary_transition::journal.MotionContext(map.scope,map.actor,map.id,map.generation,frame);
            enemy_motion::journal.Relocated({subject,frame,enemy_motion::Micros(tw_movement::NowMs()),
                warped?"confirmed host teleport":"corroborated ordinary gap",context.nav,bodyBefore,
                ordinary_transition::Position(actual.position),ordinary_transition::Position((warped?followed:target).position),context.navFrame});
        }
        infected_motion_counts::counts.Note(infected_archetype::registry.Find(map.spawner),
            infected_motion_counts::Event::Relocation,enemy_animation::Family(map.actor)==2);
    }
    if(runner_trace::Runner(map.id)){
        const auto flags=(visual?1u:0u)|(warped?2u:0u)|(drawn?8u:0u)|(timed?16u:0u);
        runner_trace::Push(runner_trace::Kind::Root,flags,map.id,map.spawner,map.occurrence,
            {actual.position[0],actual.position[1],actual.position[2],target.position[0],target.position[1],target.position[2],remaining,actual.rotation[3]});
        runner_trace::Push(runner_trace::Kind::Orientation,flags,map.id,map.spawner,map.occurrence,
            {actual.rotation[0],actual.rotation[1],actual.rotation[2],actual.rotation[3],target.rotation[0],target.rotation[1],target.rotation[2],target.rotation[3]});
    }
    enemy_animation::Presented(map,now);++rootsApplied;if(visual)++visualRoots;else ++fallbackRoots;return true;
}

inline bool PresentRoot(const enemy_animation::Map& map,const RootPose* visual,std::uint64_t now,const nr_enemy::pose::Frame* source=nullptr){
    return PresentRoot(map,visual,now,source,nullptr);
}
inline void OrdinaryMovementFrame(std::uint64_t now){
    if(!worldActive||enemy_animation::host||!enemy_animation::nativeCommands||native_join::practiceProfile||!native_join::shared.actorAllowed)return;
    std::array<r97_commands::Actor,enemy_animation::Slots> jobs{};
    if(host_root::Enabled())host_root::Frame(now);
    const auto count=r97_commands::OrdinaryFrameActors(scopeVersion.load(),jobs);
    for(const auto& job:std::span(jobs).first(count)){
        const enemy_animation::Map m{job.actor,job.id,job.look,job.key.spawner,job.key.scope,job.generation,job.key.occurrence,job.peerId,job.nativeHandle};
        if(!host_root::Enabled()||!infected_archetype::OrdinaryRoot(infected_archetype::registry.Find(m.spawner)))PresentRoot(m,nullptr,now,nullptr,&job);
    }
}

// Twelve Weeks issues the ordinary world locator in the game-frame receiver.
// The post-animation callback can then replay locals against that locator.
inline bool AfterOrdinaryRoot(const enemy_animation::Map& m,const RootPose* visual,std::uint64_t now,const nr_enemy::pose::Frame* source){
    if(dog::Recipe(m.spawner))return host_root::DogPresented(m);
    if(host_root::Enabled()&&infected_archetype::OrdinaryRoot(infected_archetype::registry.Find(m.spawner)))return PresentRoot(m,visual,now,source);
    if(visual||!enemy_animation::nativeCommands||native_join::practiceProfile)return PresentRoot(m,visual,now,source);
    Track track{};if(!LookupTrack(m,now,track))return false;
    if(!track.admission.gate)return PresentRoot(m,visual,now,source);
    const auto admission=track.admission.Read();
    if(ordinary_binding::Gate::State(admission)!=ordinary_binding::Mode::Ready||!enemy_animation::GuestControls(m,track.binding))return false;
    auto& h=rootHistory[track.rosterSlot];if(!TryAcquireSRWLockShared(&h.lock))return false;
    RootPose root{};const bool committed=h.PresentationFor(m,track.admission,admission);
    if(committed)root=h.lastCommitted;
    ReleaseSRWLockShared(&h.lock);
    RootPose actual{};
    return committed&&enemy_animation::ReadRoot(m.actor,actual)&&RootMatches(actual,root)&&track.admission.Read()==admission;
}

// r97 stops the local navigation goal only after the presentation callback has
// actually driven this specific guest body. The lease retains this decision
// across stream gaps, until native restoration or a new ownership cycle.
inline bool PlayerPosition(std::uintptr_t actor,std::array<float,3>& at);
namespace guest_position=runner_guest_position;
inline std::atomic<guest_position::ReadAction> readIndependentRunner{};

#include "infected_navigation_step.inl"
inline std::array<guest_position::Follow,encounter_join::MaxEnemies> guestRunnerFollow{}; // serialized script pass
struct RecentRunnerCheck {
    nr_enemy::Key key{};
    nr_enemy::Binding binding{};
    std::uint64_t scope{},peer{},hostBoot{},joinBoot{},at{};
    guest_position::Step step{};
};
inline infected_recovery::Sweep recoverySweep;
inline std::array<infected_recovery::BindingHistory,encounter_join::MaxEnemies> infectedRecoverySlots{};
struct RecoveryRecord {
    nr_enemy::Key key{};
    std::uint64_t scope{},hostBoot{},guestBoot{},hostId{},at{},sequence{},age{};
    std::uint32_t generation{};
    bool leased{};
    guest_position::Action stage{};
    std::array<float,3> before{},target{},after{};
};
inline std::mutex recoveryLock;
inline std::array<RecoveryRecord,32> recoveredInfected{};
inline std::uint64_t recoveryCount{};
inline std::atomic<std::uint64_t> recoveryProtected{};
inline std::string InfectedRecoveryJson(){
    const auto point=[](const std::array<float,3>& p){return "["+std::to_string(p[0])+","+std::to_string(p[1])+","+std::to_string(p[2])+"]";};
    std::array<RecoveryRecord,32> snapshot{};std::uint64_t count{};
    {std::lock_guard lock(recoveryLock);snapshot=recoveredInfected;count=recoveryCount;}
    std::string out="{\"total\":"+std::to_string(count)+",\"protected\":"+std::to_string(recoveryProtected.load())+
        ",\"localDeathPlacementRefusals\":"+std::to_string(deadPlacementRefusals.load())+
        ",\"unknownLifePlacementRefusals\":"+std::to_string(unknownLifePlacementRefusals.load())+",\"rows\":[";
    const auto start=count>snapshot.size()?count-snapshot.size():0;
    for(auto i=start;i<count;++i){
        const auto& r=snapshot[i%snapshot.size()];
        if(i!=start)out+=",";
        out+="{\"hostBoot\":"+std::to_string(r.hostBoot)+",\"guestBoot\":"+std::to_string(r.guestBoot)+",\"run\":"+std::to_string(r.key.run)+",\"encounter\":"+std::to_string(r.key.encounter)+
             ",\"scope\":"+std::to_string(r.scope)+",\"spawner\":"+std::to_string(r.key.spawner)+
             ",\"occurrence\":"+std::to_string(r.key.occurrence)+",\"guestId\":"+std::to_string(r.key.id)+
             ",\"hostId\":"+std::to_string(r.hostId)+",\"generation\":"+std::to_string(r.generation)+
             ",\"at\":"+std::to_string(r.at)+",\"sequence\":"+std::to_string(r.sequence)+",\"ageMs\":"+std::to_string(r.age)+
             ",\"leased\":"+(r.leased?"true":"false")+",\"action\":\""+(r.stage==guest_position::Action::Swing?"swing":"no melee")+
             "\",\"before\":"+point(r.before)+",\"host\":"+point(r.target)+",\"after\":"+point(r.after)+"}";
    }
    return out+"]}";
}
inline std::mutex guestRunnerLock;
inline std::array<RecentRunnerCheck,encounter_join::MaxEnemies> recentGuestRunner{};
inline std::atomic<std::uint64_t> guestRunnerWrites{},guestRunnerProtected{},guestRunnerUnreadable{};
inline std::optional<guest_position::AtSwing> MatchRunnerMotion(const nr_enemy::Link& link,const victim_roots::Pair& pair,
        std::uint64_t scope,std::uint64_t now,const nr_enemy::View& view,const nr_enemy::Sample& sample,const RecentRunnerCheck& last){
    if(!scope||view.key!=pair.enemy||!pair.peer||view.peerId!=pair.peer||!view.paired||view.friendly||
       !guest_position::Source(sample,link,pair.enemy,now))return {};
    const bool attacks=pair.attacker.id==pair.enemy.id;
    if(attacks==(pair.defender.id==pair.enemy.id))return {};
    const auto& actor=attacks?pair.attacker:pair.defender;
    const auto body=attacks?pair.attackerBody:pair.defenderBody;
    if(!actor.Matches(body))return {};
    guest_position::AtSwing result{sample.sequence,sample.age+now-sample.received,0,sample.pose.position};
    if(last.key==view.key&&last.peer==pair.peer&&last.scope==scope&&last.hostBoot==link.hostBoot&&
       last.joinBoot==link.joinBoot&&last.binding.id==actor.id&&last.binding.actor==body&&last.binding.generation==actor.handle.generation&&
       now>=last.at&&now-last.at<=150){
        result.checked=true;result.checkAge=now-last.at;result.last=last.step;
    }
    return result;
}
inline std::optional<guest_position::AtSwing> GuestRunnerAtMelee(const nr_enemy::Link& link,const victim_roots::Pair& pair,
                                                                std::uint64_t scope,std::uint64_t now){
    if(link.host||!infected_archetype::Runner(pair.enemy.spawner)||!scope||scope!=scopeVersion.load())return {};
    const auto view=book.TrialView(pair.enemy.spawner,pair.enemy.occurrence);
    if(view.slot>=recentGuestRunner.size())return {};
    const auto sample=channel.IncomingFor(pair.enemy.spawner,pair.enemy.occurrence);
    if(!sample)return {};
    RecentRunnerCheck last{};
    {std::lock_guard lock(guestRunnerLock);last=recentGuestRunner[view.slot];}
    auto result=MatchRunnerMotion(link,pair,scope,now,view,*sample,last);
    if(result){
        const bool attacks=pair.attacker.id==pair.enemy.id;
        const auto& actor=attacks?pair.attacker:pair.defender;
        nr_enemy::Binding binding{};
        binding.actor=attacks?pair.attackerBody:pair.defenderBody;
        binding.id=actor.id;
        binding.generation=actor.handle.generation;
        result->navigation=RecentRunnerNavigation(view,link,binding,scope,sample->sequence,now);
    }
    return result;
}
struct PoseAdapter : nr_enemy::Adapter {
    using nr_enemy::Adapter::Adapter;
    // The guest's AI lease can park, reacquire or move a body independently
    // of host-root playback. Apply the same enrollment check to those reads.
    bool CurrentBody(const nr_enemy::Binding& b)const{
        return !book.HasNamedBodies()||guest_combat::EnrolledBody(book.Local(b.id),b.actor,b.id,b.generation);
    }
    nr_enemy::Reading Read(std::uint64_t id,const nr_enemy::Binding& expected={}){
        auto r=nr_enemy::Adapter::Read(id,expected);
        if(r.valid&&!CurrentBody(r.binding))return {};
        return r;
    }
    nr_enemy::Binding IdentityBinding(std::uint64_t id){
        const auto b=nr_enemy::Adapter::IdentityBinding(id);
        return b&&!CurrentBody(b)?nr_enemy::Binding{}:b;
    }
    guest_combat::Actor physical{};
    std::uintptr_t physicalBody{};
    std::uint64_t fightingEnemy{};
    std::uint64_t scriptFrame{};
    bool recoveryDue{};
    guest_position::Action RunnerPlacementAction(const nr_enemy::Link& link,const nr_enemy::View& view,
            const nr_enemy::Binding& b,std::uint64_t scope,bool leased,guest_position::ReadAction reader,RootPose& actual){
        using Action=guest_position::Action;
        const auto route=channel.Raw();
        const auto current=book.TrialView(view.key.spawner,view.key.occurrence);
        const auto now=GetTickCount64();
        if(!worldActive||!native_join::shared.actorAllowed||native_join::practiceProfile||scope!=scopeVersion.load()||
           route.host||!route.Same(link)||!route.Fresh(now)||!(channel.PeerCapabilities()&nr_enemy::CapAuthority)||
           current.key!=view.key||current.slot!=view.slot||current.peerId!=view.peerId||!current.paired||
           !guest_combat::EnrolledBody(current,b.actor,b.id,b.generation)||
           !current.peerAlive||!current.alive||current.friendly||!physical.Matches(physicalBody)||
           native_join::native::Seat(0)!=physical.handle||Foreign(b)||
           !(leased?enemy_animation::GuestControls(enemy_animation::Mapping(b,view.key,scope,view.peerId),b):nr_enemy::Ordinary(Read(b.id,b)))||
           !enemy_animation::ReadRoot(b.actor,actual))return Action::Unreadable;
        if(r97_melee::OwnsGrabRoot(scope,b.id,b.actor,b.generation,now))return Action::Engaged;
        r97_melee::VisualPhase move{};
        if(r97_melee::visual.MayOwn(b.actor)&&r97_melee::visual.Read(false,scope,now,move)&&
           move.enemyActor==b.actor&&move.enemyGeneration==b.generation)return Action::Engaged;
        return reader(b.actor,b.id,b.generation);
    }
    void FollowGuestRunner(const nr_enemy::Link& link,const nr_enemy::View& view,std::uint64_t frameStart){
        if(!infected_archetype::Runner(view.key.spawner)||view.slot>=guestRunnerFollow.size()||!physical.id||
           !enemy_animation::nativeCommands||!writeNativeRoot||native_join::practiceProfile)return;
        const auto reader=readIndependentRunner.load(std::memory_order_acquire);
        if(!reader)return;
        const auto b=IdentityBinding(view.key.id);
        if(!b||b.actor==physicalBody||enemy_animation::Family(b.actor)!=1)return;
        // The ordinary frame and navigation writers share the selected body. A second
        // script correction here would race its first draw or a just-committed swing.
        if(readClickerPerformer.load())return;
        const auto scope=scopeVersion.load();
        const auto motion=guest_position::Follow::ReadForPlacement(channel,view.key,GetTickCount64);
        const auto runner=guest_combat::Identify(b.actor);
        if(runner.id!=b.id||runner.handle.generation!=b.generation)return;
        const auto check=[&](RootPose& actual){return RunnerPlacementAction(link,view,b,scope,false,reader,actual);};
        const auto write=[&](const RootPose& before,const RootPose& desired,guest_position::Action stage){
            RootPose actual{};
            return check(actual)==stage&&RootMatches(actual,before)&&motion.Current(link,view.key,GetTickCount64())&&
                   SetOrdinaryRoot(view.key.spawner,b,runner.handle.slot,desired)&&
                   enemy_animation::ReadRoot(b.actor,actual)&&RootMatches(actual,desired);
        };
        const auto step=guestRunnerFollow[view.slot].Apply(link,view,b,scope,scriptFrame,
                motion.at,motion.sample,check,write,frameStart,motion.bindingAt);
        PublishChase(view,b,physical,scope,scriptFrame,link,motion,step);
        if(step.outcome==guest_position::Outcome::Corrected)++guestRunnerWrites;
        if(step.outcome==guest_position::Outcome::Protected)++guestRunnerProtected;
        if(step.outcome==guest_position::Outcome::UnknownAction)++guestRunnerUnreadable;
        std::lock_guard lock(guestRunnerLock);
        recentGuestRunner[view.slot]={view.key,b,scope,view.peerId,link.hostBoot,link.joinBoot,motion.at,step};
    }
    void CheckInfectedRecovery(const nr_enemy::Link& link,const nr_enemy::View& view,const nr_enemy::Binding& leaseBinding){
        if(host_root::Enabled()&&infected_archetype::OrdinaryRoot(infected_archetype::registry.Find(view.key.spawner)))return;
        if(copyMotion.load(std::memory_order_relaxed)==ordinary_locator::CopyMotion::Puppet){
            const auto kind=infected_archetype::registry.Find(view.key.spawner);
            if(PuppetKind(kind)){
                enemy_motion::journal.infectedRoots[static_cast<unsigned>(kind)].copyMotion.Note(enemy_puppet::Site::Recovery,
                    enemy_puppet::Decision::Delegated,scopeVersion.load(),OrdinaryFrame());
                return;
            }
        }
        if(!physical.id||!enemy_animation::nativeCommands||!writeNativeRoot||native_join::practiceProfile||
           !infected_recovery::Supported(view.key.spawner)||view.slot>=infectedRecoverySlots.size()||
           !view.paired||!view.peerId||!view.alive||!view.peerAlive||view.friendly)return;
        const auto scope=scopeVersion.load();
        auto b=leaseBinding;
        if(!leaseBinding&&readClickerPerformer.load())return;
        if(!b){
            if(infected_archetype::Runner(view.key.spawner)){
                const auto& ordinary=guestRunnerFollow[view.slot];
                if(ordinary.key!=view.key||ordinary.scope!=scope||ordinary.peer!=view.peerId||ordinary.cycle!=scriptFrame)return;
                b=ordinary.body;
            }else b=IdentityBinding(view.key.id);
        }
        if(!b||b.id!=view.key.id||b.actor==physicalBody)return;
        auto& history=infectedRecoverySlots[view.slot];
        history.Observe(view,b,link,scope,scriptFrame,GetTickCount64(),bool(leaseBinding));
        if((!recoveryDue&&!history.closing)||enemy_animation::Family(b.actor)!=1)return;
        const auto reader=readIndependentRunner.load(std::memory_order_acquire);
        if(!reader)return;
        const auto map=enemy_animation::Mapping(b,view.key,scope,view.peerId);
        const auto motion=guest_position::Follow::ReadForPlacement(channel,view.key,GetTickCount64);
        if(!motion.sample)return;
        auto& h=rootHistory[view.slot];
        Track track{};
        std::optional<ReleaseRoot> lock;
        if(leaseBinding){
            if(!LookupTrack(map,motion.at,track)||track.rosterSlot!=view.slot||track.binding!=b||!track.ordinaryInfected||
               !TryAcquireSRWLockExclusive(&h.lock))return;
            lock.emplace(&h.lock);h.Select(track,map,motion.at);
            if(h.PresentationFor(map,track.admission,track.admission.Read())&&
               PreviousDisplayed(map,ordinary_transition::Frame())){
                // The last draw on this same lease is visible. Its own frame writer closes the gap.
                history.closing=false;return;
            }
        }
        const auto read=[&](RootPose& actual){
            const auto now=GetTickCount64();
            if(r97_melee::Owns(scope,b.id,now)||paired_melee::channel.Protect(map,now))return guest_position::Action::Engaged;
            const auto performer=readClickerPerformer.load();
            if(performer){
                const auto state=performer(map,view.slot);
                if(state==ClickerPerformer::Committed)return guest_position::Action::Engaged;
                if(state!=ClickerPerformer::Free)return guest_position::Action::Unreadable;
            }
            return RunnerPlacementAction(link,view,b,scope,bool(leaseBinding),reader,actual);
        };
        const auto current=[&](const nr_enemy::Sample& source){
            const auto newest=channel.IncomingFor(view.key.spawner,view.key.occurrence);
            return newest&&nr_enemy::Fits(*newest,link)&&newest->sequence==source.sequence&&newest->capturedUs==source.capturedUs&&
                   (!leaseBinding||h.follow.AcceptsSource(source.capturedUs,GetTickCount64(),true));
        };
        const auto write=[&](RootPose target,RootPose& actual){
            enemy_roots::OrdinaryDisplay display;
            if(leaseBinding){
                display=h.display;
                const auto frame=OrdinaryFrame();
                const char* origin{};Track live{};RootPose checked{};
                if(!OrdinaryPlacement(h,display,map,frame,GetTickCount64(),target,false,true,origin)||
                   !LookupTrack(map,GetTickCount64(),live)||live.key!=track.key||live.binding!=b||live.ownership!=track.ownership||
                   live.admission!=track.admission||!current(*motion.sample)||!PerformerAllows(live,map)||
                   read(checked)!=guest_position::Action::Chase||frame!=OrdinaryFrame())return false;
            }
            if(!SetOrdinaryRoot(view.key.spawner,b,map.handle,target)||!enemy_animation::ReadRoot(b.actor,actual)||!RootMatches(actual,target))return false;
            if(leaseBinding){
                h.display=display;
                const auto at=GetTickCount64();
                // The fallback can run between two ordinary frames on this
                // binding. Its partial placement must not rewind the owner stream.
                if(!h.FollowingGap(at)){
                    h.follow.Recovered(actual,at,motion.sample->capturedUs);
                    h.navigation.Recovered(actual,at,motion.sample->capturedUs);
                }
                h.lastPhysicalDraw=0;
            }
            return true;
        };
        const auto origin=leaseBinding?infected_recovery::Origin::EvaluatedRig:infected_recovery::Origin::Body;
        const auto r=infected_recovery::Check(history,motion,link,view.key,read,current,write,GetTickCount64,origin);
        if(r.decision==infected_recovery::Decision::Protected)++recoveryProtected;
        if(r.decision!=infected_recovery::Decision::Recovered)return;
        lock.reset();
        std::lock_guard guard(recoveryLock);
        const auto xyz=[](const RootPose& p){return std::array{p.position[0],p.position[1],p.position[2]};};
        recoveredInfected[recoveryCount++%recoveredInfected.size()]={view.key,scope,link.hostBoot,link.joinBoot,view.peerId,GetTickCount64(),
            motion.sample->sequence,r.age,b.generation,bool(leaseBinding),r.stage,xyz(r.before),xyz(r.host),xyz(r.after)};
    }
    static void VictimHandoff(){++victim_roots::guestYields;}
    bool GuestVictim(const nr_enemy::Link& link,const nr_enemy::View& view,std::uint64_t now){
        if(view.enrolledHandle&&boss_schedule::ScriptPlacement(view.key.id))return true;
        // An older peer, or a peer still waiting for stock release, has no
        // matching name. Do not park the guest's own AI in AwaitHost.
        if(view.enrolledHandle&&boss_infected::RattlerKey(view.key.spawner,view.key.id)&&
           (!view.paired||view.peerId!=view.key.id||!view.peerAlive))return true;
        if(!physical.id||view.slot>=victim_roots::Slots)return false;
        const auto version=scopeVersion.load();
        const auto& offer=victim_roots::offers[view.slot];
        const bool offered=offer.OpenFor(view,version,now);
        const auto& focus=victim_roots::targets[view.slot];
        const bool selected=focus.Recent(view,version,now,r15_awareness::channel.authority.Revision(view.slot))&&
            focus.guest==physical&&focus.partner.handle==native_join::native::Seat(1);
        const auto body=IdentityBinding(view.key.id);
        const bool infected=body&&InfectedClock(body.actor);
        if(infected&&fightingEnemy==view.key.id&&physical.Matches(physicalBody)&&native_join::native::Seat(0)==physical.handle)
            return victim_roots::CanYield(link,view,native_join::practiceProfile.load(),now,true,true);
        const bool interested=victim_roots::WantsLocal(view,fightingEnemy,infected_archetype::Runner(view.key.spawner),offered,selected);
        if((!infected&&!interested)||!physical.Matches(physicalBody)||native_join::native::Seat(0)!=physical.handle)return false;
        std::array<float,3> a{},b{};
        if(!offered&&selected&&(!body||!focus.npc.Matches(body.actor)))return false;
        // A known target can enter a three-metre running swing before P2 finishes hitting a different enemy.
        auto reachMove=selected?victim_roots::RunningSwingEntry:victim_roots::IdleTell;
        if(offered&&offer.move)reachMove=offer.move;
        if(!body||body.actor==physicalBody||!PlayerPosition(body.actor,a)||!PlayerPosition(physicalBody,b))return false;
        // Away from contact range, directed moves require P2's own AI to target the physical guest.
        if(infected){
            const auto read=readClickerPerformer.load();
            const auto performer=read?read(enemy_animation::Mapping(body,view.key,version,view.peerId),view.slot):ClickerPerformer::Unknown;
            const bool inReach=r97_melee::NpcInReach(reachMove,a,b);
            const bool allow=victim_roots::ClickerSelection(inReach,offered,selected,performer==ClickerPerformer::Committed);
            return victim_roots::CanYield(link,view,native_join::practiceProfile.load(),now,allow,interested||performer==ClickerPerformer::Committed);
        }
        const bool canSelect=r97_melee::NpcInReach(reachMove,a,b)||
            victim_roots::OfferedMoveTargetsGuest(offered,reachMove,physical.id,[&](auto& id){return Target(body,id);});
        return victim_roots::CanYield(link,view,native_join::practiceProfile.load(),now,canSelect,interested);
    }
    std::span<const std::uint64_t> rootCandidates{};
    bool HostRootFamily(const nr_enemy::Binding& binding)const{
        if(!writeNativeRoot||!enemy_animation::nativeCommands||
           std::find(rootCandidates.begin(),rootCandidates.end(),binding.id)==rootCandidates.end())return false;
        bool readable{};const auto family=enemy_animation::ReadFamily(binding.actor,readable);
        nr_enemy::View dogView{};
        if(dog::observed&&book.TryLocal(binding.id,dogView)&&dog::Recipe(dogView.key.spawner))
            return host_root::DogOwns(binding);
        if(readable)return family!=0;
        // The lease must not issue a stock walk between its family read and render admission.
        if(native_join::practiceProfile)return false;
        const auto scope=scopeVersion.load();
        for(const auto& lease:ordinaryLeases){
            const auto& m=lease.identity;
            if(m.actor==binding.actor&&m.scope==scope&&m.generation==binding.generation&&m.id==binding.id&&m.look==binding.look&&
               lease.gate.word.load()&&m.handle&&native_join::native::Resolve({m.handle,m.generation,0})==m.actor)return true;
        }
        return false;
    }
    bool BeforeFallback(const nr_enemy::Binding& b)const{return host_root::DogFallback(b);}
    bool PrepareRoot(const nr_enemy::Reading& reading,const nr_enemy::View& view,const nr_enemy::Sample& target,std::uint64_t now){
        const auto& binding=reading.binding;
        if(!nr_enemy::Controlled(reading)||Foreign(binding)||LocalVictim(binding,view,now))return false;
        if(dog::Recipe(view.key.spawner))return host_root::DogOwns(binding);
        if(nr_enemy::Distance2(reading.pose,target.pose)<1.f)return true;
        // An offscreen body can already have a completed rig. The first ordinary
        // frame uses that origin too. Signed birth has its own verified setter.
        if(InfectedClock(binding.actor)&&readClickerPerformer.load())return true;
        const auto visible=[&](std::array<float,3> p){
            if(OnScreen(p))return true;
            p[1]+=nr_enemy::HeadHeight;return OnScreen(p);
        };
        // Visible actors enter the bounded render path from their displayed position.
        if(visible(reading.pose.position)||visible(target.pose.position))return true;
        const auto link=channel.Raw();const auto current=book.TrialView(view.key.spawner,view.key.occurrence);
        if(link.host||!link.Fresh(now)||!nr_enemy::Fits(target,link)||!nr_enemy::Fresh(target,now)||
           current.key!=view.key||!current.alive||!current.peerAlive||!current.paired||current.peerId!=view.peerId||
           current.friendly||IdentityBinding(binding.id)!=binding||Foreign(binding)||LocalVictim(binding,current,now))return false;
        if(Teleport(binding,target.pose.position)){
            const auto after=Read(binding.id,binding);
            if(after.valid&&after.binding==binding&&nr_enemy::Distance2(after.pose,target.pose)<.0625f)++initialRoots;
        }
        return true;
    }
    bool ReplicatedPose(const nr_enemy::Binding& b,std::uint64_t now)const{
        return worldActive.load()&&enemy_animation::Driving(b,scopeVersion.load(),now);
    }
    bool LocalVictim(const nr_enemy::Binding& b,const nr_enemy::View& v,std::uint64_t now)const{
        return worldActive.load()&&(r97_melee::Owns(scopeVersion.load(),b.id,now)||paired_melee::channel.Protect(enemy_animation::Mapping(b,v.key,scopeVersion.load(),v.peerId),now));
    }
};
// The native AI can choose an attack during this short window. Its navigation and
// ordinary animation still consume the host samples until a local performer commits.
inline bool SelectionPresentation(const enemy_animation::Map& map,const nr_enemy::Binding& binding){
    if(!InfectedClock(map.actor))return false;
    const auto now=GetTickCount64();Track track{};
    if(!LookupTrack(map,now,track)||!track.selecting||track.binding!=binding||!track.admission.Read()||
       !native_join::shared.actorAllowed||
       r97_melee::Owns(map.scope,map.id,now)||paired_melee::channel.Protect(map,now))return false;
    const auto read=readClickerPerformer.load();
    return read&&read(map,track.rosterSlot)==ClickerPerformer::Free;
}
inline bool Game::HostWillDriveRoot(std::uint64_t id,std::uint64_t now){
    // A missing motion sample never authorizes legacy leash or walk placement.
    if(boss_schedule::ScriptPlacement(id))return true;
    if(boss_infected::Known(id)){
        const auto view=book.Local(id);
        if(view.enrolledHandle&&boss_infected::RattlerKey(view.key.spawner,id))return true;
    }
    const auto link=channel.Raw();
    if(link.host||!link.Fresh(now)||!(channel.PeerCapabilities()&nr_enemy::CapAuthority))return false;
    PoseAdapter adapter(base,context);
    adapter.rootCandidates=rootCandidates;
    const auto binding=adapter.IdentityBinding(id);
    const bool hostOwned=binding&&adapter.HostRootFamily(binding)&&!adapter.Foreign(binding);
    if(!hostOwned&&binding&&!host_root::DogFallback(binding))return true;
    return hostOwned;
}

using PoseActors=std::array<enemy_animation::Map,enemy_animation::Slots>;
#include "enemy_player_hits.inl"
template<class Adapter>
inline void CaptureHost(Adapter& native,const nr_enemy::Link& link,std::uint64_t now,PoseActors& actors,unsigned& mapped,PoseActors& commandOnly,unsigned& commandCount,Sources& observed,unsigned& observedCount,std::uint64_t scope){
    static std::array<nr_enemy::Sample,encounter_join::MaxEnemies> previous{};
    unsigned count{};guest_combat::HostReach::Source partner{};bool sampledPartner{};
    for(unsigned slot=0;slot<encounter_join::MaxEnemies;++slot){
        const auto view=book.TrialAt(slot);
        if(!view.key||view.friendly)continue;
        if(!view.alive){
            if(!view.enrolledHandle&&host_timing::humanAllStates.load()&&view.killed&&view.paired&&view.peerAlive&&view.observedHostGeneration&&
               channel.WantsHumanMotion(now)){
                const auto binding=native.RootIdentity(view.key.id);
                const auto map=enemy_animation::Mapping(binding,view.key,scope,view.peerId);
                RootPose pose{};
                if(map.handle&&map.id==view.key.id&&map.generation==view.observedHostGeneration&&
                   enemy_animation::Family(map.actor)==2&&enemy_death::retail::ReadBound(base,map.actor,map.id,map.generation)==enemy_death::Life::Dead&&
                   enemy_animation::ReadRoot(map.actor,pose)&&guest_combat::Identify(map.actor).Matches(map.actor)&&
                   native_join::native::Resolve({map.handle,map.generation,0})==map.actor)
                    CaptureHostMotion(map,pose,now,static_cast<std::uint32_t>(enemy_animation::Micros()),{},true);
            }
            continue;
        }
        if(view.paired&&!view.peerAlive){
            // The guest's dead roster row can precede its independent kill message.
            // Keep the exact host binding available to identify a duplicate physical hit.
            if(view.peerKilled||view.guestDeathReported){
                const auto binding=native.IdentityBinding(view.key.id);
                if(binding&&guest_combat::EnrolledBody(view,binding.actor,binding.id,binding.generation)){
                    if(binding.generation!=view.observedHostGeneration)book.ObserveHostGeneration(view,binding.generation,now);
                    observed[observedCount++]=SourceOf(view.key,binding);
                }
            }
            continue;
        }
        if(view.enrolledHandle&&boss_schedule::ScriptPlacement(view.key.id))continue;
        if(view.enrolledHandle&&boss_infected::RattlerKey(view.key.spawner,view.key.id)){
            const auto actor=native_join::native::Resolve({view.enrolledHandle,view.enrolledGeneration});
            if(!boss_infected::PublishRoot(scope,{view.key.id,view.enrolledHandle,view.enrolledGeneration},now,
               view.paired&&view.peerAlive&&view.peerId==view.key.id&&actor&&IndependentRootSpace(actor)))continue;
        }
        const auto reading=native.Read(view.key.id);
        if(!reading.valid){
            if(view.paired&&view.peerId&&channel.WantsBoundMotion(now)){
                const auto binding=native.RootIdentity(view.key.id);
                const auto map=enemy_animation::Mapping(binding,view.key,scope,view.peerId);
                RootPose pose{};
                if(binding.id==view.key.id&&map.handle&&view.AdmitsBody(map.id,map.handle,map.generation)&&
                   (infected_archetype::OrdinaryRoot(infected_archetype::registry.Find(view.key.spawner))||
                   (host_timing::humanAllStates.load()&&channel.WantsHumanMotion(now)&&enemy_animation::Family(map.actor)==2))&&enemy_animation::ReadRoot(map.actor,pose)&&
                   native_join::native::Resolve({map.handle,map.generation,0})==map.actor&&guest_combat::Identify(map.actor).id==map.id){
                    CaptureHostMotion(map,pose,now,static_cast<std::uint32_t>(enemy_animation::Micros()),{});
                    // A missing AI sample does not retire a verified living animation publisher.
                    if(commandCount<commandOnly.size()&&view.peerAlive&&map.generation==view.observedHostGeneration&&
                       infected_archetype::OrdinaryRoot(infected_archetype::registry.Find(view.key.spawner))&&
                       enemy_animation::Family(map.actor)==1&&
                       enemy_death::retail::ReadBound(base,map.actor,map.id,map.generation)==enemy_death::Life::Alive)
                        commandOnly[commandCount++]=map;
                }
            }
            continue;
        }
        const auto& bodyRead=reading.binding;
        if(!guest_combat::EnrolledBody(view,bodyRead.actor,bodyRead.id,bodyRead.generation))continue;
        if(view.observedHostGeneration!=reading.binding.generation)book.ObserveHostGeneration(view,reading.binding.generation,now);
        const auto waveScope=WaveScope(link);
        if(waveOrders.NeedsSignature(waveScope,view.key.id)){
            const auto body=WaveBody(reading.binding.actor);
            if(body.id==view.key.id){
                const auto signature=WaveSignature(body);
                if(signature)infected_archetype::registry.Observe(scope,view.key.spawner,signature.archetype);
                waveOrders.SupplySignature(waveScope,body.id,signature);
            }
        }
        if(view.paired){
            if(!sampledPartner){partner=guest_combat::HostReach::Player(link,now);sampledPartner=true;}
            guest_combat::hostReach.Record(link,view,reading,partner,now);
            observed[observedCount++]=SourceOf(view.key,reading.binding);++count;
        }
        if(mapped<actors.size()){
            if(dog::Recipe(view.key.spawner)){
                const auto m=enemy_animation::Mapping(reading.binding,view.key,scope,view.peerId);
                if(dog::Live(dog::Match(view,m),m.actor))actors[mapped++]=m;
            }else if(enemy_animation::Family(reading.binding.actor))
                actors[mapped++]=enemy_animation::Mapping(reading.binding,view.key,scope,view.peerId);
        }
        nr_enemy::Sample sample;
        sample.hostBoot=link.hostBoot;sample.joinBoot=link.joinBoot;sample.run=view.key.run;sample.encounter=view.key.encounter;
        sample.sequence=++hostRootSequence;sample.capturedUs=static_cast<std::uint32_t>(enemy_animation::Micros());sample.spawner=view.key.spawner;sample.occurrence=view.key.occurrence;sample.look=reading.binding.look;
        sample.pose=reading.pose;sample.poseReady=true;
        sample.sourceId=view.key.id;sample.targetId=view.peerId;sample.sourceGeneration=reading.binding.generation;
        if(channel.WantsBoundMotion(now))sample.sourceSkeleton=r97_commands::ReceiverSkeleton(reading.binding.actor);
        if(channel.WantsHumanMotion(now))
            sample.humanStance=HumanStanceAt(slot,reading.binding.actor,scope,view.key.id,reading.binding.generation,now);
        const auto& prev=previous[slot];
        if(nr_enemy::Fits(prev,link)&&prev.spawner==sample.spawner&&prev.occurrence==sample.occurrence&&prev.look==sample.look&&now>prev.received&&now-prev.received<=150){
            const auto dt=float(now-prev.received)*.001f;
            for(unsigned k=0;k<3;++k)sample.velocity[k]=(sample.pose.position[k]-prev.pose.position[k])/dt;
        }
        if(!nr_enemy::Valid(sample))sample.velocity={};
        if(!nr_enemy::Valid(sample)||!guest_combat::EnrolledBody(view,bodyRead.actor,bodyRead.id,bodyRead.generation))continue;
        channel.Capture(sample,now);sample.received=now;previous[slot]=sample;
    }
    activePairs=count;
    // Each captured root expires individually while a guest spawn is still pending.
}
inline void Script(void* context,std::uint64_t caller,std::uint64_t symbol,bool held,CanBackfill canBackfill,boss_infected::Encounter place={}){
    if(!installed||!context||caller!=encounter_join::VmCallSite)return;
    Game game{context,held};const auto now=game.Tick();
    static std::uint64_t last{},lastVersion{};static bool previousHold{};
    const auto version=scopeVersion.load();
    if(now>=last&&now-last<50&&lastVersion==version&&previousHold==held)return;
    last=now;lastVersion=version;previousHold=held;
    const auto raw=channel.Raw();
    const bool world=raw.enabled&&raw.connected&&symbol&&World(game);
    if(world)r97_look::Observe();
    if(world)book.EnterStandaloneEncounter();
    const bool paused=held||!world||game.Paused()||game.Faulted();
    worldActive.store(world&&!paused);if(!world||paused)enemy_animation::active=false;
    if(world&&!paused&&!raw.host&&!native_join::practiceProfile)cloud_native::Service(raw,now);
    if(raw.host)waveOrders.Gameplay(WaveScope(raw),world&&!paused?now:0);
    std::array<std::uint64_t,enemy_animation::Slots> candidateIds{};
    if(world&&!paused&&!raw.host)game.rootCandidates=std::span(candidateIds).first(book.RootCandidates(candidateIds));
    if(world)book.AfterStandaloneFrame(game,caller,symbol);
    const bool active=world&&!paused;
    const auto link=channel.Context(now);
    const bool authority=(channel.PeerCapabilities()&nr_enemy::CapAuthority)!=0;
    ServiceBossBodies(link,version,now,active&&authority,place,[&](auto room,auto& row){
        return InspectBossBody(context,link,room,row,now);
    });
    infected_motion_counts::counts.Time(active&&authority&&!link.host&&link.Fresh(now)&&!native_join::practiceProfile?version:0,now);
    PoseAdapter native(base,context);
    static std::uint64_t scriptFrame{};
    native.scriptFrame=++scriptFrame;
    dog_native::Refresh(native,link,version,active&&authority&&link.Fresh(now)&&!native_join::practiceProfile&&
        enemy_animation::nativeCommands&&requestHostMotion.load());
    if(requestHostMotion.load()&&!link.host)host_root::Roster(native,link,version,active&&authority&&!native_join::practiceProfile);
    if(active&&!link.host)r97_look::VerifyPairs(&native,+[](void* adapter,std::uint64_t hostBoot,std::uint64_t guestBoot,std::uint32_t run,
            std::uint32_t encounter,std::uint64_t spawner,unsigned occurrence)->r97_look::PairBody{
        const auto route=channel.Raw();
        if(route.host||route.hostBoot!=hostBoot||route.joinBoot!=guestBoot||route.run!=run||route.encounter!=encounter)return {};
        const auto v=book.TrialView(spawner,static_cast<std::uint16_t>(occurrence));
        if(!v.key||!v.paired||v.key.run!=run||v.key.encounter!=encounter)return {};
        const auto binding=static_cast<PoseAdapter*>(adapter)->RootIdentity(v.key.id);
        if(binding.id!=v.key.id||!guest_combat::EnrolledBody(v,binding.actor,binding.id,binding.generation))return {};
        return {v.peerId,v.key.id,binding.actor,binding.generation};
    });
    BeginChaseFrame(native.scriptFrame);
    native.recoveryDue=recoverySweep.Due(active&&authority&&!native_join::practiceProfile,link,version,now);
    native.rootCandidates=game.rootCandidates;
    if(active&&authority&&!link.host&&!native_join::practiceProfile&&link.Fresh(now)){
        native.physicalBody=native_join::native::Player(0);
        native.physical=guest_combat::Identify(native.physicalBody);
        if(native.physical.id){
            const auto combat=melee_query::Read(game,native.physical.id);
            if(combat.valid&&combat.move){
                if(combat.attacker==native.physical.id)native.fightingEnemy=combat.defender;
                else if(combat.defender==native.physical.id)native.fightingEnemy=combat.attacker;
            }
        }
    }
    PoseActors actors{},commandOnly{};Sources sourceList{};unsigned mapped{},sourceSize{},commandCount{};
    if(world&&active&&link.Fresh(now)&&authority){
        ProbeDirectorMember(WaveScope(link),now);
        if(!link.host)RepairMissing(game,now,canBackfill);
    }
    std::array<ordinary_animation::State,encounter_join::MaxEnemies> production{};
    std::array<SelectingBody,encounter_join::MaxEnemies> selecting{};unsigned selectionCount{};
    if(link.host){
        if(group.Enabled()||group.ownedCount)group.Tick(link,book,channel,now,false,true,true,false,native,true,false);
        if(active&&authority&&link.Fresh(now))CaptureHost(static_cast<nr_enemy::Adapter&>(native),link,now,actors,mapped,commandOnly,commandCount,sourceList,sourceSize,version);
        else{channel.ClearCapture();activePairs=0;}
    }else{
        // A momentarily stale offer holds existing native leases. A cleared
        // pairing or a world exit runs their generation-checked restoration.
        group.Tick(link,book,channel,now,false,true,paused,world,native,true,authority||group.Enabled(),true);
        activePairs=group.ownedCount;
        for(unsigned i=0;i<group.rowCount;++i){
            const auto& row=group.rows[i];const auto v=book.TrialView(row.key.spawner,row.key.occurrence);
            if(!v.key||v.key!=row.key)continue;
            if(row.guestHandoff&&!row.owns&&active&&authority&&link.Fresh(now)&&v.paired&&v.alive&&v.peerAlive&&!v.friendly&&
               row.state!=nr_enemy::State::Lost&&row.state!=nr_enemy::State::Faulted&&
               native.fightingEnemy!=v.key.id&&selectionCount<selecting.size()){
                const auto reading=native.Read(v.key.id);
                const auto read=readClickerPerformer.load();
                if(nr_enemy::Ordinary(reading)&&reading.binding.id==v.key.id&&InfectedClock(reading.binding.actor)&&!native.Foreign(reading.binding)&&read&&
                   read(enemy_animation::Mapping(reading.binding,v.key,version,v.peerId),v.slot)==ClickerPerformer::Free){
                    selecting[selectionCount++]={v.key,reading.binding,v.slot};continue;
                }
            }
            if(row.guestHandoff){
                production[v.slot]={ordinary_animation::Life::Local,"Group::Tick guest AI handoff"};
                if(!row.owns&&v.paired&&v.alive&&v.peerAlive&&!v.friendly&&
                   active&&authority&&link.Fresh(now)&&mapped<actors.size()){
                    const auto binding=native.IdentityBinding(v.key.id);
                    // The AI handoff gives back movement. A verified ordinary human root can
                    // still own its visual program while the guest AI chooses a cover posture.
                    if(binding&&host_timing::humanAllStates.load()&&native.fightingEnemy!=v.key.id&&
                       row.state!=nr_enemy::State::Lost&&row.state!=nr_enemy::State::Faulted&&
                       commandCount<commandOnly.size()&&enemy_animation::Family(binding.actor)==2&&
                       !native.Foreign(binding)&&!native.LocalVictim(binding,v,now)&&
                       !host_root::NativeHumanStage(binding.actor,v.key.id,binding.generation,true)){
                        commandOnly[commandCount++]=enemy_animation::Mapping(binding,v.key,version,v.peerId);
                        production[v.slot]={ordinary_animation::Life::Bound,"host human pose during guest AI handoff"};
                        continue;
                    }
                    const auto& original=ordinaryLeases[v.slot].original;
                    if(binding&&original.actor&&InfectedClock(binding.actor)&&enemy_animation::Mapping(binding,v.key,version,v.peerId)==original)
                        actors[mapped++]=original;
                }
            }
            else if(!row.owns)production[v.slot]={ordinary_animation::Life::Removed,row.reason?row.reason:"Group::Tick lease released"};
        }
        const auto enroll=[&](const nr_enemy::Key& key,const nr_enemy::Binding& b,std::uint64_t acquisition,bool selection){
            const auto v=book.TrialView(key.spawner,key.occurrence);
            if(!guest_combat::EnrolledBody(v,b.actor,b.id,b.generation))return;
            if(sourceSize<sourceList.size())sourceList[sourceSize++]=SourceOf(key,b);
            if(InfectedClock(b.actor))acquisition=b.generation;
            if(!active||!authority||!link.Fresh(now)||v.key!=key||!v.paired||!v.peerAlive||v.friendly||mapped>=actors.size())return;
            auto m=enemy_animation::Mapping(b,key,version,v.peerId);
            auto& disposition=production[v.slot];
            if(!enemy_animation::nativeCommands||native_join::practiceProfile){
                if(!enemy_animation::nativeCommands?enemy_animation::Family(b.actor):native.HostRootFamily(b))actors[mapped++]=m;
                return;
            }
            if(!writeNativeRoot||std::find(native.rootCandidates.begin(),native.rootCandidates.end(),b.id)==native.rootCandidates.end()){
                disposition={ordinary_animation::Life::Removed,"HostRootFamily outside root candidates"};return;
            }
            auto& lease=ordinaryLeases[v.slot];
            if(lease.occurrence.run!=key.run||lease.occurrence.encounter!=key.encounter||lease.occurrence.book!=key.book||
               lease.original.scope!=m.scope||lease.original.spawner!=m.spawner||lease.original.occurrence!=m.occurrence){
                lease.original={};lease.occurrence={};lease.originalRig=0;
            }
            if(lease.original.actor&&(lease.original.id!=m.id||lease.original.peerId!=m.peerId||lease.original.generation!=m.generation||
               lease.original.handle!=m.handle||lease.original.look!=m.look)){
                lease.Close();disposition={ordinary_animation::Life::Removed,"HostRootFamily native identity changed"};return;
            }
            auto moved=lease.identity;
            moved.actor=m.actor;
            const bool relocation=lease.identity.actor && lease.identity.actor!=m.actor && m.handle && lease.rig &&
                moved==m && lease.key==key && lease.acquisition==acquisition &&
                ordinary_binding::Gate::State(lease.Ticket().Read())==ordinary_binding::Mode::Ready;
            const bool same=(lease.identity==m || relocation) && lease.key==key && lease.acquisition==acquisition;
            if(!same)lease.Close();
            if(disposition.life==ordinary_animation::Life::Local||native.fightingEnemy==b.id||native.LocalVictim(b,v,now)){
                disposition={ordinary_animation::Life::Local,"Group::Tick guest AI or physical fight"};
                lease.Close();
                if(native.HostRootFamily(b))actors[mapped++]=m;
                return;
            }
            bool human=false;
            const bool canine=dog::Recipe(key.spawner);
            const auto verify=[&]{
                const auto live=book.TrialView(key.spawner,key.occurrence);
                nr_enemy::Binding current{};std::uint8_t script{},priority{},perception{};
                return live.key==key&&live.alive&&live.peerAlive&&!live.killed&&!live.peerKilled&&!live.guestDeathReported&&
                    live.paired&&!live.friendly&&live.peerId==m.peerId&&version==scopeVersion.load()&&m.handle&&
                    nr_enemy::RawBinding(m.actor,current)&&current==b&&native_join::native::Resolve({m.handle,m.generation,0})==m.actor&&
                    nr_enemy::Read(b.behavior+0x84,script)&&nr_enemy::Read(b.actor+0x4560,priority)&&nr_enemy::Read(b.perception+0x38,perception)&&
                    (selection?nr_enemy::Ordinary({b,{},0,script,priority,perception,true}):((script&7)==5&&(priority&12)==4&&(perception&1)))&&
                    !native.Foreign(b)&&!native.LocalVictim(b,live,now);
            };
            auto read=[&]()->ordinary_binding::Probe{
                bool readable{};const auto family=enemy_animation::ReadFamily(b.actor,readable);
                if(!readable)return {ordinary_binding::Read::MissingFamily};
                if(canine){
                    const auto t=dog::Match(v,m);
                    const auto rig=r97_commands::ReceiverSkeleton(b.actor);
                    if(!rig)return {ordinary_binding::Read::MissingRig};
                    if(family||!dog::Live(t,b.actor)||dog::Get(t).life.visible!=rig)return {ordinary_binding::Read::Other};
                    return {ordinary_binding::Read::Dog,rig};
                }
                human=family==2;
                if(family!=1)return {ordinary_binding::Read::Other};
                const auto rig=r97_commands::ReceiverSkeleton(b.actor);
                return {rig?ordinary_binding::Read::Infected:ordinary_binding::Read::MissingRig,rig};
            };
            if(!canine&&!same&&enemy_animation::Family(b.actor)==2){actors[mapped++]=m;return;}
            unsigned rig=lease.rig;
            auto decision=ordinary_binding::Admit(same?rig:0,verify,read,rig);
            if(lease.originalRig&&rig&&rig!=lease.originalRig)decision=ordinary_binding::Decision::RigChanged;
            ordinary_transition::journal.Admission(link,m,scriptFrame,acquisition,decision);
            const bool heldRead=ordinary_binding::Held(decision);
            if(relocation && heldRead){
                lease.Close();disposition={ordinary_animation::Life::Removed,ordinary_binding::Name(decision)};return;
            }
            if(!heldRead&&decision!=ordinary_binding::Decision::Ordinary&&decision!=ordinary_binding::Decision::First&&
               decision!=ordinary_binding::Decision::Rechecked){
                lease.Close();disposition={ordinary_animation::Life::Removed,ordinary_binding::Name(decision)};
                if(human)actors[mapped++]=m;
                return;
            }
            if(relocation){
                lease.identity=m;
                lease.original.actor=m.actor;
            }
            if(!lease.identity.actor){
                ++lease.serial;if(!lease.serial)++lease.serial;
                const bool reacquiring=lease.original.actor!=0;
                lease.originalRig=rig;lease.original=lease.identity=m;lease.occurrence=lease.key=key;lease.acquisition=acquisition;lease.gate.Open(lease.serial);
                if(reacquiring)lease.gate.Publish(true);
            }
            lease.rig=rig;lease.pass=scriptFrame;lease.gate.Publish(heldRead);
            disposition={ordinary_animation::Life::Bound,selection?"infected selecting on host motion clock":ordinary_binding::Name(decision)};
            actors[mapped++]=m;
        };
        group.ForOwnedBindings([&](const nr_enemy::Key& key,const nr_enemy::Binding& b,std::uint64_t acquisition){enroll(key,b,acquisition,false);});
        for(const auto& entry:std::span(selecting).first(selectionCount))enroll(entry.key,entry.binding,entry.binding.generation,true);
        if(active&&authority)LandPlayerHits(game,link,now);
    }
    for(auto& lease:ordinaryLeases)if(lease.identity.actor&&lease.pass!=scriptFrame)lease.Close();
    if(sourceSize&&enemy_wounds::Epoch())enemy_wounds::pins.Observe(sourceList,sourceSize,version);
    PublishSources(sourceList,sourceSize,link.host,version,now);
    PublishRoots(link,now,active&&!link.host&&link.Fresh(now)&&authority,std::span(selecting).first(selectionCount));
    enemy_animation::MapActors(actors,mapped,link.host);enemy_animation::activeScope=version;enemy_animation::active=mapped!=0&&version==scopeVersion.load();
    if(enemy_animation::nativeCommands){
        // Append root-only observations after MapActors. They authorize commands only.
        const unsigned firstCommandOnly=mapped;
        for(unsigned j=0;j<commandCount&&mapped<actors.size();++j)actors[mapped++]=commandOnly[j];
        std::array<r97_commands::Actor,enemy_animation::Slots> jobs{};
        for(unsigned i=0;i<mapped;++i){
            const auto& m=actors[i];auto& job=jobs[i];
            job={{version,m.spawner,m.occurrence},m.actor,m.id,m.look,m.generation,enemy_animation::Family(m.actor)==2,
                 !link.host&&(paired_melee::channel.Protect(m,now)||r97_melee::Owns(version,m.id,now)),m.peerId};
            if(!link.host){
                const auto v=book.TrialView(m.spawner,m.occurrence);
                if(v.key&&ordinaryLeases[v.slot].identity==m){
                    job.admission=ordinaryLeases[v.slot].Ticket();job.human=false;
                }
                if(v.key&&production[v.slot].life==ordinary_animation::Life::Local)job.ownedHere=true;
            }
            if(dog::Recipe(m.spawner)){
                const auto v=book.TrialView(m.spawner,m.occurrence);
                job.dog=dog::Match(v,m);
                if(!job.dog||(!link.host&&(!job.admission.Read()||job.ownedHere))){job={};continue;}
                job.human=false;
            }
            job.humanAiHandoff=!link.host&&i>=firstCommandOnly&&job.human;
            job.ordinaryTwin=active&&authority&&m.peerId&&!native_join::practiceProfile;
            if(link.host&&job.ordinaryTwin&&link.Fresh(now)){
                const auto view=book.TrialView(m.spawner,m.occurrence);
                if(view.key.id==m.id&&view.paired&&view.peerId==m.peerId)
                    job.room={link.hostBoot,link.joinBoot,link.run,link.encounter,view.key.book};
            }
        }
        static enemy_death::Roster<r97_commands::Actor,enemy_animation::Slots> deathRoster;
        if(active&&authority&&!link.host&&link.Fresh(now)&&!native_join::practiceProfile){
            for(unsigned i=0;i<mapped;++i){
                auto& j=jobs[i];const auto view=book.TrialView(j.key.spawner,j.key.occurrence);
                if(view.key&&view.key.id==j.id&&view.paired&&view.peerId==j.peerId&&view.peerAlive&&view.alive&&!view.friendly)
                    j.room={link.hostBoot,link.joinBoot,link.run,link.encounter,view.key.book};
            }
            deathRoster.Submit(jobs,mapped,version,link.hostBoot,link.joinBoot,link.run,link.encounter,
                [&](const auto& a){return book.TrialView(a.key.spawner,a.key.occurrence);},
                [&](const auto& a,const nr_enemy::View& v)->std::uint64_t{
                    if(a.dog)return 0;
                    const auto b=native.IdentityBinding(a.id);
                    if(!b||b.actor!=a.actor||b.generation!=a.generation||b.look!=a.look||!native.physical.id||
                       native.fightingEnemy==a.id||native.LocalVictim(b,v,now)||native.Foreign(b))return 0;
                    return r97_commands::DeathBinding(a,now);
                });
        }else deathRoster.Clear();
        if(active&&authority&&!native_join::practiceProfile){
            for(auto& job:std::span(jobs).first(mapped)){
                if(job.human&&!host_timing::humanAllStates.load())continue;
                const auto nativeId=guest_combat::Identify(job.actor);
                if(nativeId.id==job.id&&nativeId.handle.generation==job.generation)job.nativeHandle=nativeId.handle.slot;
                job.waitForPeer=!job.peerId||!job.room||!job.nativeHandle;
            }
        }
        r97_commands::Participant player{};
        if(mapped){
            const auto handle=native_join::native::Seat(link.host?1u:0u);
            const auto address=native_join::native::Resolve(handle);
            const auto who=guest_combat::Identify(address);
            if(who.id&&who.handle==handle)player={who.id,address,handle.generation};
        }
        std::array<ordinary_animation::Slot,encounter_join::MaxEnemies> roster{};
        unsigned rosterCount{};
        if(!link.host&&!native_join::practiceProfile){
            using enum ordinary_animation::Life;
            book.VisitAnimationRoster([&](const nr_enemy::View& v,bool gone){
                if(v.key.run==link.run&&v.key.encounter==link.encounter)
                    ordinary_transition::journal.Member(version,link,v.key.spawner,v.key.occurrence,v.peerId,v.key.id);
                ordinary_animation::State state{Bound,"live paired roster member"};
                if(v.killed||v.peerKilled||v.guestDeathReported)state={Terminal,v.killed?"local roster death":"peer roster death"};
                else if(gone)state={Removed,"native roster member gone"};
                else if(v.key.id==native.fightingEnemy)state={Local,"physical player in local combat"};
                else if(!v.paired||!v.peerAlive||!v.alive)state={Pending,"awaiting two live paired roster members"};
                else if(production[v.slot].life!=Pending)state=production[v.slot];
                const auto& lease=ordinaryLeases[v.slot];
                const bool eligible=active&&authority&&world&&link.Fresh(now)&&v.paired&&v.alive&&v.peerAlive&&!v.friendly&&!gone;
                const bool local=state.life==Local&&v.key.id!=native.fightingEnemy;
                const bool performer=state.life==Local&&InfectedClock(lease.original.actor);
                PublishReturn(v,link,lease.original,eligible&&state.life==Bound&&lease.identity.actor,
                    eligible&&(local||performer),scriptFrame,now,performer,
                    active&&authority&&world&&link.Fresh(now)&&state.life==Terminal&&v.paired&&!v.friendly&&!gone);
                roster[rosterCount++]={v.key.spawner,v.key.occurrence,state};
            });
        }
        const char* unavailable=!active?"world inactive or paused":!link.Fresh(now)?"peer link stale":!authority?"authority unavailable":nullptr;
        r97_commands::SetActors(std::span(jobs).first(mapped),link.host,version,now,player,std::span(roster).first(rosterCount),unavailable);
        if(auto* batch=limb_record::service.Get()){
            batch->Roster(version,std::span(jobs).first(mapped));
            batch->fireRoom={link.hostBoot,link.joinBoot,link.run,link.encounter,link.host};
        }
    }else enemy_segments::Scan(now);
    owned=group.ownedCount;
}
inline bool Matches(std::uintptr_t game,const encounter_start_pin::Target& target){
    return ::standalone::pin_match::Matches(game,{target.name,target.rva,target.length,target.fingerprint});
}
inline bool Install(std::uintptr_t game){
    constexpr std::array required={ep::SpawnNpc,ep::UserId,ep::NpcAlive,ep::NpcKilled,ep::NpcDie,
        ep::ObjectPosition,ep::ObjectHealth,ep::ObjectFaction,ep::TeleportTo,ep::SpawnerLocator,ep::ObjectLocator,
        ep::SetLocatorPosition,ep::IsOnScreen,ep::SetHealth,ep::NpcMoveTo,encounter_start_pin::InHub,encounter_start_pin::Paused,
        ep::PlayerHealthEntry,ep::TakeDamageEntry,ep::ContextEnter,ep::ContextLeave,melee_query::ActionName,melee_query::Attacker,
        melee_query::Defender,encounter_start_pin::Target{"start-melee-action",0xe79ec0,40,0x716ef03ff791eac9ULL}};
    for(const auto& t:required)if(!Matches(game,t))return false;
    dog::pins=enemy_ping_stock::retail::VerifyDog(game);
    dog::validate=&dog_native::Live;
    bystander::enemyLeaseEdge=&host_root::LeaseChanged;
    paired_melee::channel.jointOpened=&host_root::JointPair;
    paired_melee::channel.jointReleased=[](const paired_melee::Local& x){
        const auto& p=x.pair;
        enemy_motion::journal.PairEdge(x.host?p.hostId:p.guestId,0,x.generation,OrdinaryFrame(),enemy_animation::Micros(),
            "joint release",p.npcAttacker?"enemy joint":"player joint",x.episode,p.move,x.host?p.guestId:p.hostId,
            p.spawner,p.ordinal,x.actor);
    };
    bystander::observeEnemyReturn=[](const bystander::ReturnLocator& x){
        enemy_motion::journal.PairEdge(x.entity,x.handle.slot,x.handle.generation,OrdinaryFrame(),enemy_animation::Micros(),
            "hand-back",x.destination==bystander::Destination::RunnerStream?"signed stream":"native AI",
            x.action,x.provenance.move,0,x.provenance.target.spawner,x.provenance.target.occurrence,x.body);
    };
    r97_melee::visual.released=[](const auto& p){host_root::TraceWindowExit(p,"visual phase");};
    r97_melee::defense.released=[](const auto& p){host_root::TraceWindowExit(p,"defense phase");};
    r97_melee::visual.edge=[](const auto& p,bool opening){host_root::PhaseChanged(p,false,opening);};
    r97_melee::defense.edge=[](const auto& p,bool opening){host_root::PhaseChanged(p,true,opening);};
    dog::clock=&host_root::DogClock;
    dog::place=&host_root::PlaceDog;
    rosterPins=Matches(game,RosterSet)&&Matches(game,RosterLevel)&&Matches(game,RosterSpawner);
    for(const auto& t:nr_enemy::pin::All)if(!Matches(game,t))return false;
    constexpr encounter_start_pin::Target animPins[]={{"PerformAnimDataCallback",0x17b9980,0x60,0x0cca54df0f5ed9baULL},
        {"world-joint",0x1353b80,0x6a,0x9b10fc72963786fbULL}};
    for(const auto& t:animPins)if(!Matches(game,t))return false;
    Native spawn{};nr_enemy::Resolver resolver{};
    if(MH_CreateHook(reinterpret_cast<void*>(game+ep::SpawnNpc.rva),reinterpret_cast<void*>(&Spawn),reinterpret_cast<void**>(&spawn))!=MH_OK||
       MH_CreateHook(reinterpret_cast<void*>(game+0x402a60),reinterpret_cast<void*>(&nr_enemy::ResolverHook),reinterpret_cast<void**>(&resolver))!=MH_OK||
       !enemy_animation::Install(game)||!r97_commands::Install(game)||!r97_look::Install(game))return false;
    if(!native_join::practiceProfile.load()&&MH_CreateHook(reinterpret_cast<void*>(game+retail::infectedNavigationStep),
       reinterpret_cast<void*>(&InfectedNavigationStep),reinterpret_cast<void**>(&originalNavigationStep))!=MH_OK)return false;
    if(infected_matcher::enabled.load()&&!native_join::practiceProfile.load())matcher_native::Install(game);
    else if(limb_record::enabled.load()&&!native_join::practiceProfile.load())matcher_native::InstallObserver(game);
    r97_commands::EnableDeathPresentation(game,!native_join::practiceProfile.load());
    r97_roots::EnableFrameClock(!native_join::practiceProfile.load());enemy_animation::nativeCommands=true;
    base=game;nr_enemy::lookup.game=game;nr_enemy::lookup.original.store(resolver);originalSpawn.store(spawn);
    writeNativeRoot=reinterpret_cast<RootWriter>(game+retail::setRoot);enemy_animation::presentRoot=&AfterOrdinaryRoot;
    enemy_animation::localRootShown=&ObserveLocalRoot;
    enemy_animation::presentDefenseRoot=&PresentDefenseRoot;
    enemy_animation::localMeleeOwnsRoot=[](const enemy_animation::Map& m,std::uint64_t now){return r97_melee::Owns(m.scope,m.id,now);};
    enemy_animation::sampleCommandRoot=&CaptureCommandRoot;
    enemy_animation::sampleAttackRoot=&CaptureAttackRoot;
    installed=true;return true;
}
inline std::string Status(){
    const auto number=[](const auto& v){return std::to_string(v.load());};
    const auto order=waveOrders.ReportJson();
    std::string result="{\"installed\":"+std::string(installed?"true":"false")+",\"authorityPairs\":"+number(activePairs)+",\"owned\":"+number(owned)+
        ",\"humanRoot\":{\"offered\":"+number(human_root::offered)+",\"lateWorldWrites\":"+number(human_root::late)+
        ",\"consumed\":"+number(human_root::consumed)+",\"protectedYields\":"+number(human_root::yields)+
        ",\"signedYields\":"+number(human_root::signedYields)+",\"attachedYields\":"+number(human_root::attachedYields)+",\"stale\":"+number(human_root::stale)+"}"+
        ",\"shieldTrace\":"+shield_trace::Stats()+
        ",\"guestVictimRoots\":"+victim_roots::Stats()+",\"playerDodgeHistory\":"+player_dodge::journal.Json()+
        ",\"lethalStageTiming\":"+lethal_timing::history.Json()+
        (prototype_decisions::tracePuppet.load()?",\"runnerPuppetRefusals\":"+prototype_decisions::runners.Json():"")+
        ",\"stagePriority\":"+stage_priority::decisions.Json()+
        ",\"engagedNoInterrupt\":"+engaged::counts.Json()+
        (prototype_decisions::traceFlinch.load()?",\"flinchesByMode\":"+signed_stage::history.Flinches():"")+
        (search_capture::rescue?",\"rescueSearchTickets\":"+search_capture::Json():"");
    result+=
        ",\"pairedCorpseDepartures\":"+paired_corpse::journal.Json()+",\"finisherDraw\":"+finisher_draw::Json()+",\"signedStageDecisions\":"+signed_stage::history.Json()+
        ",\"wholePairedActions\":"+status_writer::History(status_writer::WholeActions,[]{return rendered_stage::journal.WholeJson();})+
        ",\"CopyPassReassert\":"+(tw_player_root_commit::copyPassReassert.load()?"true":"false")+
        ",\"copyEvaluationPasses\":"+tw_trace::copyPasses.Json()+",\"renderedStageReceipts\":"+status_writer::History(status_writer::StageReceipts,[]{return rendered_stage::journal.Json();})+",\"playerStageTransport\":"+r97_melee::playerDodges.StageReceiptsJson()+
            ",\"playerMeleeHistory\":"+player_dodge::playerMeleeJournal.Json()+
        ",\"stockMelee\":{\"sent\":"+number(r97_melee::messages.wireSent)+",\"accepted\":"+number(r97_melee::messages.wireAccepted)+
        ",\"acked\":"+number(r97_melee::messages.wireAcknowledged)+",\"observed\":"+number(r97_melee::observations)+",\"invoked\":"+number(r97_melee::starts)+
        ",\"confirmed\":"+number(r97_melee::confirmed)+",\"relativeStarts\":"+number(r97_melee::relativeStarts)+
        ",\"conflicts\":"+number(r97_melee::conflicts)+",\"unbound\":"+number(r97_melee::unbound)+
        ",\"hostAttackStages\":"+number(r97_melee::hostAttackStages)+",\"targetsP2\":"+number(r97_melee::targetsP2)+
        ",\"argumentRefusals\":"+number(r97_melee::argumentRefusals)+",\"processWaits\":"+number(r97_melee::processWaits)+
        ",\"stageRefusals\":"+number(r97_melee::stageRefusals)+",\"outOfReach\":"+number(r97_melee::outOfReach)+
        ",\"hostPlayerWindows\":"+number(r97_melee::hostPlayerWindows)+",\"guestPlayerWindows\":"+number(r97_melee::guestPlayerWindows)+",\"signedMoveConflicts\":"+number(r97_melee::signedConflicts)+",\"guestKillWindows\":"+number(r97_melee::guestKillWindows)+",\"visualBegins\":"+number(r97_melee::visualBegins)+",\"verifiedStarts\":"+number(r97_melee::verifiedStarts)+"}";
    result+=
        ",\"sharedAwareness\":"+r15_awareness::Status()+",\"remoteAudio\":"+r15_audio::Status()+
        ",\"spawnAppearance\":"+r97_look::Status()+",\"nativeEnemyCommands\":"+r97_commands::Status()+",\"commandPacketsSent\":"+number(command_wire::sent)+
        ",\"commandSocketRecoveries\":"+number(command_delivery::recovered)+",\"retiredPendingCommands\":"+number(command_delivery::retired)+
        ",\"commandPendingHighWater\":"+number(command_delivery::highWater)+
        ",\"commandPacketsAccepted\":"+number(command_wire::received)+",\"commandPacketsStored\":"+std::to_string(r97_commands::StoredLists())+",\"commandPacketsRefused\":"+number(command_wire::refused)+
        ",\"signedBirthReadbacks\":"+number(signedBirthReadbacks)+",\"signedBirthCorrections\":"+number(signedBirthCorrections)+
        ",\"ordinaryGapRecoveries\":"+number(ordinaryGapRecoveries)+",\"ordinaryRecoveries\":"+ordinary_transition::journal.RecoveriesJson()+",\"lateHumanPlacements\":"+number(lateHumanRoots)+",\"initialHostRootPlacements\":"+number(initialRoots)+",\"initialStockLocators\":"+number(hostLocators);
    result+=
        ",\"rootsAtNativeDrawTime\":"+number(drawTimedRoots)+",\"r97TimelineRootDraws\":"+number(commandRoots)+",\"hostRenderRootCaptures\":"+number(projectionReads)+",\"parkedPendingHost\":"+number(parked)+",\"hostSamples\":"+number(channel.captures)+",\"motionPacketsSent\":"+number(channel.sent)+
        ",\"motionPacketsReceived\":"+number(channel.received)+",\"rootApplications\":"+number(rootsApplied)+",\"rootRefusals\":"+number(rootRefused)+
        ",\"pairedRenderRoots\":"+number(enemy_animation::shownVictimRoots)+",\"pairedRenderRootsRestored\":"+number(enemy_animation::restoredVictimRoots)+
        MotionStatus()+",\"rootHandbacks\":"+host_root::ReturnStatus()+
        ",\"postBlendRoots\":"+number(rootBoundaries)+",\"poseRootsVerified\":"+number(visualRoots)+",\"motionFallbackRoots\":"+number(fallbackRoots)+",\"ordinaryJumpGlides\":"+number(ordinaryJumpGlides)+",\"experimentalInfectedRoot\":"+(experimentalInfectedRoot.load()?"true":"false")+",\"motionCorrections\":"+infected_motion_counts::counts.Json()+",\"timedTargetRefusals\":"+number(timedTargetRefusals)+",\"postBlendRootWrites\":"+number(rootWrites)+
        ",\"boundedRootCorrections\":"+number(boundedRoots)+",\"hostRelocations\":"+number(hostRelocations)+",\"localRootObservations\":"+number(nativeHandoffs)+",\"guestDefenseRenderRoots\":"+number(defenseRoots)+
        ",\"guestDefensePhysicalPreparations\":"+number(defensePrepared)+",\"guestDefenseReleaseRoots\":"+number(defenseHandoffs)+",\"guestDefenseAnimatedRoots\":"+number(defenseAnimated)+
        ",\"infectedNavigation\":"+NavigationJson()+",\"guestInfectedRecovery\":"+InfectedRecoveryJson()+",\"guestRunnerPositionWrites\":"+number(guestRunnerWrites)+",\"guestRunnerNativeActionYields\":"+number(guestRunnerProtected)+
        ",\"guestRunnerUnreadableActions\":"+number(guestRunnerUnreadable)+
        ",\"infectedPlacementCarries\":"+number(infectedPlacementCarries)+",\"shortRootHolds\":"+number(shortRootHolds)+",\"maxRemainingRootGapMm\":"+number(maxCorrectionMm)+
        ",\"scriptWorkAdmitted\":"+number(r15_context::gate.accepted)+",\"scriptWorkOverlapping\":"+number(r15_context::gate.overlap)+
        ",\"scriptWorkNested\":"+number(r15_context::gate.nested)+",\"scriptWorkWithoutContext\":"+number(r15_context::gate.unavailable)+
        ",\"bossInfected\":"+bossCensus.Status()+
        ",\"waveGate\":"+wave_trace::Status()+",\"spawnChoices\":"+spawn_choices::Status()+
        ",\"waveSpawnOrder\":"+order+",\"assaultWaveMembers\":"+waveMembers.Json()+",\"missingSpawnRepairs\":"+number(repaired)+",\"repairRefusals\":"+number(repairRefused)+",\"stockAdoptions\":"+number(adopted)+
        ",\"stockTerminalSkipped\":"+number(missingTerminal)+",\"poseCaptures\":"+number(enemy_animation::captures)+
        ",\"infectedEvaluatedCore\":{\"captured\":"+number(enemy_animation::coreCaptured)+",\"received\":"+number(enemy_animation::coreReceived)+
        ",\"applied\":"+number(enemy_animation::coreApplied)+",\"interpolated\":"+number(enemy_animation::coreBlended)+
        ",\"rigRefused\":"+number(enemy_animation::coreRigRefused)+",\"timeRefused\":"+number(enemy_animation::coreTimeRefused)+"}";
    result+=
        ",\"infectedPlaybackTrace\":"+infected_playback_trace::journal.Json()+
        ",\"poseApplications\":"+number(enemy_animation::plays)+",\"mappedPoseApplications\":"+number(enemy_animation::mappedPlays)+
        ",\"completeCorePlays\":"+number(enemy_animation::completeCorePlays)+",\"partialCorePlays\":"+number(enemy_animation::partialCorePlays)+
        ",\"rootOffsetsChanged\":"+number(enemy_animation::changedRootOffsets)+",\"limbOffsetsChanged\":"+number(enemy_animation::changedLimbOffsets);
    result+=
        ",\"renderSegments\":"+enemy_segments::Status()+",\"incompatibleRigs\":"+number(enemy_animation::rigMismatches)+
        ",\"meleeGetterRefusals\":"+number(melee_getter::refused)+",\"meleeGetterRefusedTableRva\":"+number(melee_getter::lastRefusedTable)+",\"lethalRescueByRole\":"+number(r28_grab::roleRescues)+",\"bystanderReceipts\":"+number(player_dodge::bystanderReceipts)+",\"bystanderOrderAdvances\":"+number(player_dodge::bystanderOrderAdvances)+
        ",\"bystanderSignedOrder\":"+(player_dodge::bystanderSignedOrder.load()?"true":"false")+",\"poseBytesSent\":"+number(enemy_animation::sentBytes)+
        ",\"cachedRigRanges\":"+number(enemy_animation::cachedLayouts)+",\"validatedRigRanges\":"+number(enemy_animation::rangeChecks)+
        ",\"jointWorldCalls\":"+number(enemy_animation::worldCalls)+",\"jointWorldCallsSaved\":"+number(enemy_animation::worldCallsSaved)+
        ",\"poseFramesReceived\":"+number(enemy_animation::receivedFrames)+",\"poseFramePeakUs\":"+number(enemy_animation::framePeakUs)+
        ",\"poseSendPeakUs\":"+number(enemy_animation::networkPeakUs)+",\"enemyHitsQueued\":"+number(channel.hitsQueued)+
        ",\"runnerPhysicalContacts\":"+number(runnerPhysicalContacts)+",\"runnerMirrorContacts\":"+number(runnerMirrorContacts)+
        ",\"runnerProposalsDiscarded\":"+number(runnerProposalsDiscarded)+
        ",\"enemyHitsApplied\":"+number(playerHitsApplied)+",\"enemyHitHealthDrops\":"+number(playerHitHealthDrops)+
        ",\"enemyHitsRefused\":"+number(playerHitsRefused)+",\"enemyHitsDodged\":"+number(playerHitsDodged)+
        ",\"enemyGrabHitsOwnedByGuest\":"+number(playerGrabHitsOwned)+",\"roster\":"+book.Json()+"}";
    return result;
}
}
