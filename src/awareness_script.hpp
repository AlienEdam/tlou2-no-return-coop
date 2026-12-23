#pragma once
#include "awareness.hpp"
#include "human_state_queries.hpp"
#include "audio.hpp"
#include "enemy_awareness_native.hpp"
#include "guest_combat.hpp"
#include "perception_script.hpp"
#include "off_guard.hpp"
#include "enemy_evaluation.hpp"
#include "enemy_weapons_native.hpp"
#include "coop_revive_pursuit.hpp"

namespace standalone::r15_awareness {
struct Eyes {
    std::array<guest_combat::Actor,2> owners{};
    std::array<std::uintptr_t,2> bodies{};
    static Eyes Read(){
        Eyes result;
        for(unsigned seat=0;seat<2;++seat){
            const auto handle=native_join::native::Seat(seat);
            result.bodies[seat]=native_join::native::Resolve(handle);
            result.owners[seat]=guest_combat::Identify(result.bodies[seat]);
            if(!SeatOwns(result.bodies[seat],native_join::native::Resolve(handle),result.owners[seat]))return {};
        }
        return result;
    }
    bool Live()const{
        if(!owners[0].id||!owners[1].id||owners[0].id==owners[1].id||bodies[0]==bodies[1])return false;
        for(unsigned seat=0;seat<2;++seat){
            const auto current=native_join::native::Resolve(native_join::native::Seat(seat));
            if(!SeatOwns(bodies[seat],current,owners[seat]))return false;
        }
        return true;
    }
};
struct Slot {
    nr_enemy::Key key{};
    Id peer{};
    guest_combat::Actor actor{};
    Episode episode{};
    unsigned sharedAware{},assistedAware{};
    Id sensed{};
    enemy_awareness::Reconcile mirror{};SightNote sightNote{};
    enemy_weapons::Draw weaponDraw{};Id hostWeapon{};
    r20_awareness::Stun lastStun{r20_awareness::Stun::Unknown};
    coop_revive_target::Pursuit pursuit{};
};
static_assert(encounter_join::MaxEnemies==r20_awareness::Capacity);
static_assert(encounter_join::MaxEnemies==exposure_cue::Capacity);
template<class Current>
void LocalSpot(enemies::Game& game,const nr_enemy::Link& link,const Eyes& eyes,unsigned index,Id now,
               Id expiry,Id revision,bool engaged,const enemy_awareness::Sight& sight,unsigned down,Current current){
    if(down&1u)return;
    const auto localSight=exposure_cue::LocalSight(link.host,revision,engaged,sight);
    if(localSight==exposure_cue::Sight::Unknown)return;
    const auto body=[](const auto& a)->exposure_cue::Body{return {a.id,a.handle.slot,a.handle.generation};};
    const exposure_cue::Room room{link.hostBoot,link.joinBoot,link.run,link.encounter,link.host,
        body(eyes.owners[0]),body(eyes.owners[1])};
    const auto ticket=exposure_cue::tracker.Observe(room,index,now,expiry,localSight);
    exposure_cue::Dispatch(exposure_cue::tracker,ticket,game,[&]{
        const auto tick=game.Tick();return tick<expiry&&current()&&
            !(coop_revive_target::Mask(coop_revive_target::CurrentFrame(tick),eyes.owners)&1u)&&r15_audio::SpotAudioReady(room,tick);
    });
}
template<class Game,class Sight,class Bound>
void ClearPatientThreat(Game& game,const Sight& nativeSight,const guest_combat::Actor& npc,
                        const Eyes& eyes,unsigned down,Bound stillBound){
    // Drop retained per-target awareness, leaving the other player and other NPC states intact.
    coop_revive_target::ClearDownedAwareness(nativeSight,down,stillBound);
    if(r17_perception::CanUseProcessManager(enemies::base)&&stillBound()){
        r17_perception::NativePreference api{game};
        if(coop_revive_target::ClearPatientPreference(api,npc,eyes.owners[0],eyes.owners[1],down))
            ++coop_revive_target::preferencesCleared;
    }
}
template<class Game,class Sight>
bool SensesStanding(Game& game,const Sight& sight,const guest_combat::Actor& npc,const Eyes& eyes,unsigned seat){
    if(coop_revive_target::KnownOpponent(sight.Read(seat).level))return true;
    Id visible{};
    return r17_perception::CanUseProcessManager(enemies::base)&&
        r17_perception::Query(game,r17_perception::CanSee,{npc.id,eyes.owners[seat].id},visible)&&visible;
}
inline void Script(void* context,Id now,bool held){
    static std::atomic_flag polling=ATOMIC_FLAG_INIT;
    if(polling.test_and_set(std::memory_order_acquire))return;
    struct Release {std::atomic_flag& flag;~Release(){flag.clear(std::memory_order_release);}} release{polling};
    static Id scope{},last{};
    static unsigned cursor{},book{};
    static bool pursuing{};
    static std::array<Slot,encounter_join::MaxEnemies> slots{};
    static std::array<human_state::SlotGate,encounter_join::MaxEnemies> humanPolls{};
    static_assert(humanPolls.size()<=enemy_motion::humanSamples.size());
    static std::array<guest_combat::Actor,2> previousEyes{};
    const auto link=enemies::CurrentLink();
    const auto version=enemies::scopeVersion.load();
    if(scope!=version){
        exposure_cue::tracker.Reset();
        for(auto& old:slots)coop_revive_target::ReleasePursuit(old.pursuit);
        scope=version;last=0;cursor=book=0;pursuing=false;slots={};previousEyes={};
    }
    const bool active=!held&&context&&enemies::worldActive.load()&&native_join::shared.actorAllowed&&link.Fresh(now);
    enemies::Game frameGame{context};
    const bool actualPartner=active&&link.host&&animation::OwnedEncounterPartner(native_join::native::Seat(1),native_join::native::Player(1),link.run);
    r17_perception::host.Frame(frameGame,actualPartner,version,now);
    const bool guest=active&&!link.host,authorityActive=guest||actualPartner;
    const bool ordinary=!native_join::practiceProfile.load();
    const bool canCheckStun=ordinary&&context&&!held&&(authorityActive||enemy_stun::guestFacts.Pending())&&
        r17_perception::CanUseProcessManager(enemies::base);
    auto noteStun=[](const auto& subject,const char* event){enemy_stun::journal.Put(subject,event);};
    if(canCheckStun){
        enemy_stun::Facts facts{frameGame};
        enemy_stun::guestFacts.Sweep(version,now,guest,facts,noteStun);
    }
    channel.authority.Begin(link,version,now,authorityActive);
    r20_off_guard::Begin(guest,version);
    r21_enemy_evaluation::Begin(actualPartner,version,link);
    if(!active||!authorityActive||!ordinary)exposure_cue::tracker.Suspend();
    if(!active){
        if(pursuing&&context){
            for(auto& old:slots)coop_revive_target::ReleasePursuit(old.pursuit);
            pursuing=false;
        }
        return;
    }
    const auto resetActors=[&]{
        exposure_cue::tracker.Reset();
        channel.authority.Begin(link,version,now,false);
        channel.authority.Begin(link,version,now,authorityActive);
        r20_off_guard::Begin(false,version);r20_off_guard::Begin(guest,version);
        r21_enemy_evaluation::Begin(false,version,link);r21_enemy_evaluation::Begin(actualPartner,version,link);
    };
    if(last&&now>=last&&now-last<25)return;
    last=now;
    Eyes eyes;bool readEyes{};
    unsigned sampled{};
    for(unsigned scanned=0;scanned<16&&sampled<4;++scanned){
        const unsigned index=cursor++%encounter_join::MaxEnemies;
        const auto v=enemies::book.TrialAt(index);
        if(v.key&&v.key.book!=book){
            if(book){
                for(auto& old:slots)coop_revive_target::ReleasePursuit(old.pursuit);
                resetActors();slots={};
            }
            book=v.key.book;
        }
        const auto target=Paired(v,link);
        const auto forget=[&]{
            r17_perception::host.Forget(index);
            exposure_cue::tracker.Forget(index,now);
            coop_revive_target::ReleasePursuit(slots[index].pursuit);
            coop_revive_target::Remember(index,{});
            slots[index].weaponDraw={};slots[index].hostWeapon=0;slots[index].mirror={};slots[index].sightNote={};victim_roots::targets[index]={};
            enemy_stun::guestFacts.Retire(index);slots[index].lastStun=r20_awareness::Stun::Unknown;
            channel.authority.Forget(link,version,index,now);
            if(guest)r20_off_guard::Forget(index);
            if(actualPartner)r21_enemy_evaluation::Forget(index);
        };
        if(!target){
            auto& previous=slots[index];
            if(previous.key&&previous.actor.id){
                forget();
                // Keep the provenance of sight bits if the same pair returns.
                previous.actor={};
            }
            if(v.killed||!v.key){
                if(previous.pursuit.tracking)coop_revive_target::PublishRedirect(index,{});
                coop_revive_target::ReleasePursuit(previous.pursuit);
                previous={};
            }
            if(!coop_revive_target::active.load(std::memory_order_acquire)||
               !coop_revive_target::LocalThreat(v,link)){
                if(previous.pursuit.tracking)coop_revive_target::PublishRedirect(index,{});
                coop_revive_target::ReleasePursuit(previous.pursuit);
                continue;
            }
        }
        if(!readEyes){
            eyes=Eyes::Read();
            if(!eyes.Live()){
                r17_perception::host.Interrupt();
                exposure_cue::tracker.Suspend();
                channel.authority.Begin(link,version,now,false);r20_off_guard::Begin(false,version);
                r21_enemy_evaluation::Begin(false,version,link);return;
            }
            if(eyes.owners!=previousEyes){
                if(previousEyes[0].id||previousEyes[1].id){
                    for(auto& old:slots)coop_revive_target::ReleasePursuit(old.pursuit);
                    pursuing=false;
                    resetActors();
                }
                // Keep the provenance of already-set awareness bits until stock drops
                // them. A participant swap must not turn our earlier writes into an
                // independent host sighting on the surviving NPC.
                for(auto& previous:slots){previous.episode={};previous.sensed=0;previous.mirror={};previous.sightNote={};previous.weaponDraw={};previous.hostWeapon=0;}
                previousEyes=eyes.owners;
            }
            readEyes=true;
        }
        ++sampled;
        const auto binding=target?enemies::Resolve(context,v.key):
            nr_enemy::Adapter(enemies::base,context).IdentityBinding(v.key.id);
        const auto npc=guest_combat::Identify(binding.actor);
        if(!npc.id||npc.id!=v.key.id||!v.AdmitsBody(npc.id,npc.handle.slot,npc.handle.generation)||npc.handle.generation!=binding.generation||npc.id==eyes.owners[0].id||npc.id==eyes.owners[1].id){forget();++refused;continue;}
        if(!target){
            const auto down=coop_revive_target::Mask(coop_revive_target::CurrentFrame(now),eyes.owners);
            if(!down){
                coop_revive_target::ReleasePursuit(slots[index].pursuit);
                coop_revive_target::PublishRedirect(index,{});
                continue;
            }
            pursuing=true;
            enemies::Game localGame{context};
            const auto current=[&]{
                const auto local=enemies::book.TrialAt(index);
                const auto room=enemies::CurrentLink();
                return room.Same(link)&&room.host==link.host&&room.Fresh(localGame.Tick())&&
                    enemies::worldActive&&native_join::shared.actorAllowed&&version==enemies::scopeVersion.load()&&
                    local.key==v.key&&coop_revive_target::LocalThreat(local,room)&&eyes.Live()&&
                    npc.Matches(binding.actor)&&
                    coop_revive_target::Mask(coop_revive_target::CurrentFrame(localGame.Tick()),eyes.owners)==down;
            };
            if(!current())continue;
            const coop_revive_target::SeenHostile enemy{npc,binding.actor,version,now,link.run,link.encounter};
            coop_revive_target::Remember(index,enemy);
            const enemy_awareness::NativeSight sight{localGame,binding,npc,eyes.owners,
                reinterpret_cast<enemy_awareness::Lookup>(enemies::base+enemy_awareness::FindRecord.rva)};
            ClearPatientThreat(localGame,sight,npc,eyes,down,current);
            coop_revive_target::FollowPursuit(index,slots[index].pursuit,localGame,enemy,eyes,down,current,
                [&](unsigned seat){return SensesStanding(localGame,sight,npc,eyes,seat);});
            continue;
        }
        auto& slot=slots[index];
        if(slot.key!=v.key||slot.peer!=v.peerId||slot.actor!=npc){
            exposure_cue::tracker.Forget(index,now);
            coop_revive_target::ReleasePursuit(slot.pursuit);
            const bool sameSubject=slot.key==v.key&&slot.peer==v.peerId;
            slot={v.key,v.peerId,npc,{},sameSubject?slot.sharedAware:0u,sameSubject?slot.assistedAware:0u};
        }
        const std::array<Id,2> players{eyes.owners[0].id,eyes.owners[1].id};
        enemies::Game game{context};
        auto observation=ReadAwareness(game,npc.id,players);
        if(!observation.valid){forget();++faults;continue;}
        const auto stillBound=[&]{
            const auto current=enemies::book.TrialAt(index);const auto fresh=enemies::CurrentLink();
            return enemies::scopeVersion.load()==version&&enemies::worldActive.load()&&native_join::shared.actorAllowed&&
                fresh.Same(link)&&fresh.host==link.host&&fresh.Fresh(game.Tick())&&current.key==v.key&&Paired(current,fresh)==target&&
                eyes.Live()&&npc.Matches(binding.actor);
        };
        if(!stillBound()){forget();++refused;continue;}
        humanPolls[index].Poll(human_state::enabled.load(std::memory_order_relaxed),GetTickCount64(),
            [&]{return enemy_animation::Family(binding.actor)==2;},[&](Id sampledAt){
                static const bool verified=human_state::Verified(enemies::base);
                if(!verified)return;
                human_state::Subject probe{enemies::base,binding.actor};
                auto sample=human_state::Read(probe,version,npc.id,npc.handle.generation,sampledAt,observation);
                if(sample.flags&enemy_motion::Cover)sample.coverAnchorReason=probe.anchor.reason;
                sample.coverHandle=probe.anchor.handle;sample.anchor=probe.anchor.entity;
                sample.anchorLocated=probe.anchor.located;
                if(sample.anchorLocated){
                    std::copy_n(probe.anchor.pose.begin(),3,sample.anchorPosition.begin());
                    std::copy_n(probe.anchor.pose.begin()+4,4,sample.anchorFacing.begin());
                }
                sample.navKnown=native_join::native::Read(binding.actor+0x1d60,sample.navChoice)&&
                    std::all_of(sample.navChoice.begin(),sample.navChoice.end(),[](float x){return std::isfinite(x);});
                if(link.host&&enemies::channel.WantsHumanMotion(sampledAt)){
                    enemies::RootPose pose{};
                    const auto prior=enemy_motion::humanSamples[index].load();
                    sample.rootKnown=enemy_animation::ReadRoot(binding.actor,pose);
                    if(sample.rootKnown){
                        std::copy_n(pose.position.begin(),3,sample.observedRoot.begin());
                        sample.travelling=prior.rootKnown&&prior.scope==version&&prior.id==npc.id&&prior.generation==sample.generation&&
                            sampledAt>prior.tick&&human_motion::GroundTravel(prior.observedRoot,sample.observedRoot,sampledAt-prior.tick);
                    }
                }
                if(stillBound())enemy_motion::humanSamples[index].store(sample);
            });
        const auto down=coop_revive_target::Mask(coop_revive_target::CurrentFrame(now),eyes.owners);
        if(down)pursuing=true;
        if(down&1u)exposure_cue::tracker.Suspend();
        // The NPC is already generation-, faction-, life- and scope-checked above.
        coop_revive_target::Remember(index,{npc,binding.actor,version,now,link.run,link.encounter});
        observation.mask&=~down;
        slot.sharedAware&=observation.mask;
        slot.assistedAware&=observation.mask;
        const r20_awareness::Binding proof{target,v.key.book,r20_awareness::Identity(npc),
            r20_awareness::Identity(eyes.owners[0]),r20_awareness::Identity(eyes.owners[1])};
        const enemy_awareness::NativeSight nativeSight{game,binding,npc,eyes.owners,
            reinterpret_cast<enemy_awareness::Lookup>(enemies::base+enemy_awareness::FindRecord.rva)};
        const auto patientCurrent=[&]{
            return stillBound()&&coop_revive_target::Mask(coop_revive_target::CurrentFrame(game.Tick()),eyes.owners)==down;
        };
        if(down&&patientCurrent())ClearPatientThreat(game,nativeSight,npc,eyes,down,patientCurrent);
        const auto sensesStanding=[&](unsigned seat){return SensesStanding(game,nativeSight,npc,eyes,seat);};
        if(actualPartner){
            coop_revive_target::FollowPursuit(index,slot.pursuit,game,{npc,binding.actor,version,now,link.run,link.encounter},
                eyes,down,patientCurrent,sensesStanding);
            enemies::Game stunGame{context};
            const auto stun=canCheckStun?enemy_stun::ReadHost(stunGame,npc.id):r20_awareness::Stun::Unknown;
            if(!stillBound()){forget();continue;}
            if(stun!=r20_awareness::Stun::Unknown&&stun!=slot.lastStun){
                if(stun==r20_awareness::Stun::Active||slot.lastStun==r20_awareness::Stun::Active)
                    noteStun(enemy_stun::SubjectOf(target,link,npc.handle.generation),stun==r20_awareness::Stun::Active?"host-stunned":"host-cleared");
                slot.lastStun=stun;
            }
            if(ordinary)channel.authority.UpdateHostStun(link,version,index,proof,now,stun);
            r21_enemy_evaluation::Publish(index,version,link,v,binding,npc,eyes,now);
            const auto before=observation.mask;
            r17_perception::host.Sample(index,game,v,link,binding,npc,eyes,observation.mask,slot.sharedAware,now,ordinary,down,patientCurrent,sensesStanding);
            if(game.Faulted()||!stillBound()){forget();++refused;continue;}
            slot.assistedAware|=observation.mask&~before;
            if(!ordinary&&!observation.mask)channel.authority.ObserveHost(link,version,index,proof,now,false);
            else if(!slot.sensed||LocalObservationAge(now,slot.sensed)>=140){
                slot.sensed=now;
                Id selected{};unsigned directSight{};
                bool known=nr_enemy::Adapter(enemies::base,context).Target(binding,selected);
                if(r20_awareness::PlayerBit(selected,players)&down)selected=0;
                const unsigned selectedBit=r20_awareness::PlayerBit(selected,players);
                if(known&&(observation.mask&selectedBit)&&!(observation.mask&~(slot.sharedAware|slot.assistedAware))){
                    // A relayed alert can precede a genuine sighting. Only recheck the
                    // selected physical player, using direct stock sight as new evidence.
                    enemies::Game sight{context};
                    Id visible{};
                    known=r17_perception::Query(sight,r17_perception::CanSee,{npc.id,selected},visible);
                    if(known&&visible)directSight=selectedBit;
                }
                enemy_awareness::Sight sight;
                if(ordinary){
                    std::array<enemy_awareness::Entry,2> entries{};
                    sight=enemy_awareness::ReadPlayers(nativeSight,true,enemy_awareness::TargetPlayer(true,selected,eyes.owners),entries);
                    coop_revive_target::MaskSight(sight,true,down);
                }
                if(!stillBound()){forget();++refused;continue;}
                const bool engaged=known&&r20_awareness::Engaged(observation.mask,slot.sharedAware,slot.assistedAware,directSight,selected,players);
                const auto weapon=ordinary?enemy_weapons::Hands(npc,binding.actor).value_or(0):0;
                if(!stillBound()){forget();continue;}
                const auto revision=channel.authority.ObserveHost(link,version,index,proof,now,engaged,sight,weapon,stun);
                if(weapon!=slot.hostWeapon){
                    enemy_weapons::journal.Put(link,target,weapon,weapon,now,0,"host-hands");slot.hostWeapon=weapon;
                }
                if(ordinary){
                    NoteSight(slot.sightNote,link,target,revision,sight,sight,sight,0,0,down);
                    LocalSpot(game,link,eyes,index,now,now+r20_awareness::LifetimeMs,revision,engaged,sight,down,stillBound);
                }
            }
        }else if(guest){
            const auto state=channel.authority.Guest(link,version,index,proof,now);
            coop_revive_target::FollowPursuit(index,slot.pursuit,game,{npc,binding.actor,version,now,link.run,link.encounter},
                eyes,down,patientCurrent,[&](unsigned standing){
                    return state&&state->sightRevision&&state->expiresAt>game.Tick()&&
                        coop_revive_target::SignedStanding(state->sight,standing)&&channel.authority.Revision(index)==state->revision;
                });
            enemies::Game selectorGame{context};
            r20_off_guard::Publish(index,selectorGame,link,version,v,binding,npc,eyes,state,now);
            if(ordinary){
                if(canCheckStun){
                    enemies::Game stunGame{context};
                    enemy_stun::Facts facts{stunGame};
                    const auto current=[&]{return state&&state->expiresAt>stunGame.Tick()&&
                        channel.authority.Revision(index)==state->revision&&stillBound();};
                    enemy_stun::guestFacts.Follow(index,version,enemy_stun::SubjectOf(target,link,npc.handle.generation),npc,
                        state?&*state:nullptr,now,facts,current,[&](const auto& subject,const char* event){
                            enemy_stun::journal.Put(subject,event,0,0,0,0,0,npc);
                        });
                }
                Id selected{};
                const bool haveTarget=nr_enemy::Adapter(enemies::base,context).Target(binding,selected);
                const auto targetPlayer=enemy_awareness::TargetPlayer(false,haveTarget?selected:0,eyes.owners);
                const bool ownerSelected=!(down&1)&&state&&state->sightRevision&&state->sight.target==1;
                if(!stillBound()){forget();continue;}
                victim_roots::targets[index].Observe(v,version,now,npc,eyes.owners,!(down&1)&&targetPlayer==1,
                    ownerSelected?state->expiresAt:0,ownerSelected?state->revision:0);
                if(state&&state->weapon&&enemy_weapons::Eligible(npc,binding.actor,v,version,now)){
                    const auto current=[&]{const auto tick=game.Tick();return state->expiresAt>tick&&
                        channel.authority.Revision(index)==state->revision&&stillBound()&&enemy_weapons::Eligible(npc,binding.actor,v,version,tick);};
                    enemy_weapons::Follow(slot.weaponDraw,*state,link,target,npc,binding.actor,now,current);
                }else slot.weaponDraw={};
                if(state&&state->sightRevision){
                    const auto current=[&]{return state->expiresAt>game.Tick()&&
                        channel.authority.Revision(index)==state->revision&&stillBound();};
                    auto sight=state->sight;coop_revive_target::MaskSight(sight,false,down);
                    const auto update=enemy_awareness::Mirror(nativeSight,slot.mirror,state->origin,state->expiresAt,now,sight,targetPlayer,current);
                    if(current()){
                        NoteSight(slot.sightNote,link,target,state->sightRevision,sight,update.before,update.after,update.sent.raises,update.sent.calms,down);
                        LocalSpot(game,link,eyes,index,now,state->expiresAt,state->sightRevision,state->engaged,sight,down,current);
                    }
                }else{slot.mirror={};slot.sightNote={};}
            }
        }
        ++samples;
        if(ordinary)continue;
        const bool received=channel.Take(version,now,target);
        if(received)++accepted;
        auto& episode=slot.episode;
        const auto decision=episode.Observe(now,observation.mask,observation.combat,received);
        if(decision.publish&&channel.Publish(version,now,target)){episode.Published();++published;}
        if(decision.confirmed)++confirmed;
        for(unsigned seat=0;seat<2;++seat){
            if((down&(1u<<seat))||!(decision.alert&(1u<<seat)))continue;
            if(!stillBound()){++refused;break;}
            episode.Attempt(seat,now);
            if(!MakeAware(game,npc.id,players[seat])){++faults;break;}
            slot.sharedAware|=1u<<seat;
            ++writes;
        }
    }
}
}
