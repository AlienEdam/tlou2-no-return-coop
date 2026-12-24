// On the serialized encounter callback, after native playback and resource helpers.
using StageBranch=signed_stage::Branch;
inline melee::Performer HumanPlayerTrack(const Pair& p,const Action& a){
    const auto def=tw_player_dodge_root::CurrentDefinition(a);
    Id clip{};
    std::uint32_t generation{};
    if(!def||!PairRoles(a,p)||!vr::HumanRoleClip(def,0,clip)||
       !mem::Read(a.instance+0x94,generation)||generation!=a.generation||
       tw_player_dodge_root::CurrentDefinition(a)!=def||!PairRoles(a,p))return {};
    return {a.name,clip,generation,0};
}
inline std::optional<Action> StagePerformer(const Replay& r,const guest_combat::Actor& actor,std::uintptr_t body){
    const auto a=StageController(actor,body);
    if(r.humanStart)r.humanStart->Observe(r.move,body==r.pair.attackerBody,a,
        [&](const Action& live){return HumanPlayerTrack(r.pair,live);});
    return a;
}
struct StageSample {
    infected_melee_frame::ReachSample reach{};
    melee_query::FightReadings reads{};
    signed_stage::Decision decision{};
    Action player{},enemy{},playing{},parent{};
    bool rootFromPredecessor{},rolesVerified{},soloReach{},reachPassed{};
    signed_stage::Trace::Sample diagnostic{};
    bool diagnosticRead{},confirmedContinuation{},earlierPartner{};
    Action physical{};
    const char* repeatFailure{};
    const char* readbackFailure{}; // saved with this sample, before another controller can publish
};
inline bool PlacementRepeat(const Mirror& play,const Replay& r){
    const auto& last=play.last;const auto& m=r.move;
    return r.link.host&&play.scope==r.scope&&!play.closed&&play.pair==r.pair&&
           play.confirmedPairSerial&&play.confirmedPairSerial==last.serial&&m.serial>last.serial&&
           m.partnerRelative&&m.partnerRelative==last.partnerRelative&&m.performers&&last.performers&&
           !last.ended&&!m.ended&&melee::SameVictimEpisode(last,m)&&melee::SameAction(last,m)&&melee::SamePerformerTracks(*last.performers,*m.performers)&&
           (m.phase==last.phase||(m.phase.index>last.phase.index&&m.phase.previous==last.name));
}
inline bool SameConfirmedAllocation(const Mirror& play,const Replay& r,const Action& player,const Action& enemy){
    return r.link.host&&!play.closed&&play.scope==r.scope&&play.pair==r.pair&&
        play.confirmedPairSerial&&play.confirmedPairSerial==play.last.serial&&r.move.serial>play.last.serial&&
        (r.move.phase==play.last.phase||(r.move.phase.index>play.last.phase.index&&r.move.phase.previous==play.last.name))&&
        (melee::SameBoundAction(play.last,r.move)||PlacementRepeat(play,r))&&player.instance&&enemy.instance&&
        play.accepted==player&&play.confirmedPairEnemy==enemy;
}
inline const char* StageAuthority(const Replay& r,Id now){
    if(!r.scope||!melee::SameRoute(r.link,r.scope,now))return "signed encounter scope changed";
    if(!melee::ValidPlayerAction(r.move)||r.move.ended||
       (r.move.performers&&!melee::playerDodges.SupportsNativePairs(r.scope)))return "signed stage capability or shape changed";
    if(r.move.partnerRelative&&(!r.link.host||!r.move.performers||!r.move.witnessedPair||
       !melee::playerDodges.SupportsBodyPlacement(r.scope)))return "paired body placement capability or authority changed";
    const auto& p=r.pair;
    const char* why=nullptr;
    if(!p.attacker.handle.generation||!p.defender.handle.generation||
       !PlayerBound(p,1,r.link,r.scope,now,&r.move,r.context,&why))return why?why:"signed actor binding changed";
    if(!r20_off_guard::Infected(p.defenderBody)&&
       !((r.link.host||r.humanTarget)&&SignedHumanTarget(p.defenderBody,r.scope)&&(!r.move.performers||melee::victimRoots.SupportsHumanPairs(r.scope))))
        return "signed target class changed";
    return nullptr;
}
#include "partner_action_wait.inl"
inline const char* PlayingPairResources(const Replay& r,const Action& player,const Action& enemy){
    const auto local=ObservePerformers(r.pair,player,1,&enemy,r.scope);
    if(!local||!SameLocalPerformers(*r.move.performers,*local))return "playing performers differ from signed pair";
    if(!pairHasClip)return "stock animation residency check unavailable";
    return CheckPairResources(*r.move.performers,r.pair,tw_player_dodge_root::CurrentDefinition(player),
        tw_player_dodge_root::CurrentDefinition(enemy),[](auto body,Id clip,auto def,bool attacker){
            return pairHasClip(reinterpret_cast<void*>(body),clip,reinterpret_cast<const void*>(def),attacker?1:0)!=0;
        });
}
inline void ObserveWaitRoles(StageSample& s,const Replay& r){
    host_frame::Timer cost(host_frame::Part::Journal192);
    const auto& p=r.pair;
    const auto body=mem::Player(0);
    const auto physical=guest_combat::Identify(body);
    const auto read=[&](const guest_combat::Actor& actor,std::uintptr_t at,melee_query::Reading& out){
        const auto current=[&]{return at==body?StageController(actor,at):StagePerformer(r,actor,at);};
        const auto action=current();
        melee_query::Reading reading{};
        if(!action||!NativeReading(*action,p,physical,reading)||current()!=action)return Id{};
        out=reading;return Id(action->generation);
    };
    auto& d=s.diagnostic;
    d.playerGeneration=read(p.attacker,p.attackerBody,d.roles.copy);
    d.enemyGeneration=read(p.defender,p.defenderBody,d.roles.enemy);
    read(physical,body,d.roles.local);
    d.verified=d.roles.copy.valid&&d.roles.enemy.valid&&d.roles.local.valid;
    s.diagnosticRead=true;
}
inline void RebasePlacementInputs(Move& m,const paired_body::Pose& host){
    const auto& source=*m.inputBasis;
    // A stock ice-pick execution supplies the common world frame of the two
    // performers. The bystander's stalker may already face the opposite way.
    if(m.startFrame&&!melee::StalkerIcePick(m)&&!paired_body::RebaseInput(source,host,*m.startFrame))m.startFrame.reset();
    if(m.windupFrames&&(!paired_body::RebaseInput(source,host,m.windupFrames->first)||
                        !paired_body::RebaseInput(source,host,m.windupFrames->second)))m.windupFrames.reset();
    if(m.contactFrames&&(!paired_body::RebaseInput(source,host,m.contactFrames->primary)||
                         !paired_body::RebaseInput(source,host,m.contactFrames->secondary)))m.contactFrames.reset();
}
template<class Test> inline bool WithStageReach(Test&& test){
    freeze::Span bracket(freeze::Op::Reach);
    host_hang::Step watching(host_hang::Scope::Reach);
    return test();
}
// Both native tracks identify a player-led pair. Its original constructor inputs are in world space.
inline bool SharedOwnerContact(const Replay& r){
    const auto& m=r.move;
    return r.link.host&&m.partnerRelative&&m.inputBasis&&m.performers&&!r.rebasedInputs&&
        !m.startFrame&&!m.windupFrames&&m.witnessedPair&&melee::ValidContactFrames(m)&&
        melee::ValidPerformers(*m.performers,m.name)&&m.performers->player.role==0&&
        m.performers->infected.move==m.name&&SignedPerformerTarget(r.pair.defenderBody,r.scope);
}
// The ordinary evasion signs a selected enemy, but moves only the player.
// Counterattacks and authored contacts still require ordinary melee reach.
inline bool PlainSignedEvasion(const Move& m){
    return m.episode&&m.serial&&m.spawner&&m.hostId&&m.guestId&&
        !m.ended&&m.phase.index<=1&&melee::ValidPlayerDodge(m)&&!m.performers&&!m.partnerRelative&&
        !m.startFrame&&!m.windupFrames&&!m.contactFrames&&!m.inputBasis&&!m.runnerReaction&&!m.knifeEdge&&
        !m.solo&&!m.swingOrigin&&!m.humanAttackerClip&&!m.humanVictimClip;
}
inline bool SoloDodgeReach(const Move& m,const infected_melee_frame::ReachSample& reach){
    namespace bounds=nr_enemy::interaction::align;
    return reach.horizontal>bounds::MaxReach&&reach.horizontal<=bounds::ConformFar&&
        reach.rise>=0&&reach.rise<=bounds::MaxRise&&PlainSignedEvasion(m);
}
// A range exception cannot displace anyone or adopt an unrelated running
// action. A direction may follow the exact accepted opening of this episode.
inline void GuardSoloDodge(StageSample& s,const Replay& r,const Mirror& play,const Action& returned){
    const auto& q=s.reads;
    if(!signed_stage::Start(s.decision.branch))return;
    if(!s.rolesVerified||!signed_stage::Complete(q.copy)||!signed_stage::Complete(q.enemy)||
       !signed_stage::Complete(q.local)||!q.partner||!q.infected||!q.physical||
       q.partner==q.infected||q.partner==q.physical||q.infected==q.physical||
       signed_stage::Names(q.local,q.partner)||signed_stage::Names(q.local,q.infected)){
        s.decision={StageBranch::Wait,"waiting for independent dodge participants"};return;
    }
    if(s.enemy.instance||q.enemy.move){
        s.decision={StageBranch::Wait,"dodge target still active",q.infected,q.enemy};return;
    }
    if(!s.player.instance&&!q.copy.move&&s.decision.branch==StageBranch::C)return;
    const bool expected=returned.instance&&s.player==returned&&s.playing==returned&&returned.name==r.move.name;
    const bool prior=r.move.phase.index==1&&play.scope==r.scope&&play.episode==r.move.episode&&
        !play.closed&&!play.terminal.ended&&play.pair==r.pair&&play.accepted.instance&&
        !play.last.phase.index&&PlainSignedEvasion(play.last)&&melee::SameVictimEpisode(play.last,r.move)&&
        play.lastSignedPlayback==play.last.serial&&play.last.serial<r.move.serial&&
        play.last.name==r.move.phase.previous&&play.accepted.name==play.last.name&&
        ((s.parent==play.accepted&&s.player==play.accepted)||
         (s.playing==s.player&&s.player.name==r.move.name&&vr::Follows(s.player.lineage,play.accepted.lineage)));
    if(q.copy.attacker!=q.partner||(q.copy.defender&&q.copy.defender!=q.infected)||
       q.copy.move!=s.player.name||(!expected&&!prior))
        s.decision={StageBranch::Wait,"partner not in signed dodge",q.partner,q.copy};
}
inline bool MeasureStageReach(Replay& r,StageSample& s,const paired_body::Pose* proposed){
    const auto& p=r.pair;const auto& m=r.move;
    if(m.partnerRelative&&m.inputBasis&&!r.placementPlan.ownerFrame&&!SharedOwnerContact(r)){
        paired_body::Pose host{};
        if(!ReadPlacementBody(p.defenderBody,host)){
            s.decision={StageBranch::Wait,"waiting for the signed infected body for stock inputs"};return false;
        }
        if(r.rebasedInputs&&!pair_alignment::SamePlayerPose(*r.rebasedInputs,host)){
            s.decision={StageBranch::Wait,"infected input basis changed during submission"};return false;
        }
        if(!r.rebasedInputs){RebasePlacementInputs(r.move,host);r.rebasedInputs=host;}
    }
    const auto* frames=melee::ValidContactFrames(m)&&m.contactFrames?&*m.contactFrames:nullptr;
    auto& reach=s.reach;
    const auto parented=[](std::uintptr_t body)->std::optional<nr_enemy::Pose>{
        paired_body::Pose world{};
        if(!ReadPlacementBody(body,world))return {};
        return nr_enemy::Pose{{world.position[0],world.position[1],world.position[2]},world.rotation};
    };
    nr_enemy::Pose projected{};
    if(proposed)projected={{proposed->position[0],proposed->position[1],proposed->position[2]},proposed->rotation};
    if(!infected_melee_frame::PrepareContactReach(p.attackerBody,p.defenderBody,mem::Player(0),frames,r.preparedContact,&reach,
                                                  m.partnerRelative?+parented:nullptr,proposed?&projected:nullptr)){
        if(!proposed&&!r.humanTarget&&SoloDodgeReach(m,reach)){
            s.soloReach=true;
            return true;
        }
        if(r.link.host)lethal_timing::history.Add({lethal_timing::Event::ReachWait,guest_combat::Scope(r.link),
            {m.spawner,m.ordinal,m.guestId,m.hostId},GetTickCount64(),m.serial,m.name,m.episode,m.phase.index,
            p.defender.handle.generation,reach});
        s.decision={StageBranch::Wait,"waiting for bound contact reach"};
        return false;
    }
    if(SharedOwnerContact(r)&&!r.preparedContact){
        s.decision={StageBranch::Wait,"signed pair contact frames outside reach"};
        return false;
    }
    return true;
}
inline bool StageReach(Replay& r,StageSample& s,const paired_body::Pose* proposed=nullptr){
    return WithStageReach([&]{return MeasureStageReach(r,s,proposed);});
}
// Bind the comparison to the live enemy action, independently of the player's
// per-phase animation allocations. Only an exact repeat can reuse a phase.
inline stage_priority::Edge ContestEdge(const Move& move,const Pair& p,const guest_combat::Actor& physical,
                                         const Action& enemy,bool human){
    stage_priority::Edge edge{{p.enemy.book,p.attacker.handle.slot,p.attacker.handle.generation,
        p.defender.handle.slot,p.defender.handle.generation,enemy.instance,enemy.generation},
        melee::RootName(move),move.phase.previous};
    if(human){
        auto& id=edge.identity;
        id.copyId=p.attacker.id;id.targetBody=p.defenderBody;
        id.physicalSlot=physical.handle.slot;id.physicalGeneration=physical.handle.generation;id.physicalId=physical.id;
        if(!id.copyId||!id.targetBody||!id.physicalSlot||!id.physicalGeneration||!id.physicalId||
           !melee::ValidPlayerMelee(move)||InfectedFirst(move))return {};
        if(const auto& t=move.performers)
            edge.tracks={t->player.clip,t->infected.move,t->infected.clip,t->player.generation,t->infected.generation};
    }
    return edge;
}
// Join the exact stock allocation attacking the host to its accepted victim-root start.
inline stage_priority::Verdict CompetingStart(const nr_enemy::Link& link,Id scope,const Move& move,
        const Pair& p,const guest_combat::Actor& physical,const Action& enemy,Id now){
    if(!link.host||!move.witnessedPair||move.ended||move.npcAttacks||InfectedFirst(move)||
       !melee::playerDodges.SupportsStagePriority(scope))return {};
    const hits::Target target{move.spawner,move.ordinal,move.guestId,move.hostId};
    const bool infected=r20_off_guard::Infected(p.defenderBody);
    if(guest_combat::paired_hit::ProtectedPartner(p.defenderBody,true)==guest_combat::paired_hit::Owner::Host){
        stage_priority::decisions.Released(scope,target);
        return {};
    }
    Id episode{},start{};
    {
        std::lock_guard guard(vr::sourcesLock);
        for(const auto& source:vr::sources){
            if(source.scope!=scope||!source.link.host||source.move.ended||source.move.partnerTarget||
               source.pair.enemy!=p.enemy||source.pair.peer!=p.peer||source.pair.attacker!=p.defender||
               source.pair.defender!=physical||source.pair.attackerBody!=p.defenderBody||
               source.action!=enemy||!enemy.instance||!enemy.generation)continue;
            episode=source.move.episode;start=source.actionStart?source.actionStart:source.started;break;
        }
    }
    const Id birth=stage_priority::births.At(scope,enemy.instance,enemy.generation);
    if(birth)start=birth;
    stage_priority::Edge edge{};
    if(episode&&(infected||SignedHumanTarget(p.defenderBody,scope))){
        edge=ContestEdge(move,p,physical,enemy,!infected);
        if(!infected&&!edge.identity)return {};
    }
    return stage_priority::decisions.Decide(scope,target,
        move.serial,move.episode,move.phase.index,move.name,episode,enemy.name,start,now,
        move.performers?move.performers->player.generation:0,edge);
}
inline StageSample StageActors(Replay& r,const Action& returned){
    freeze::Span bracket(freeze::context.open==freeze::Op::Post?freeze::Op::Post:freeze::Op::Controller);
    StageSample s{};
    const auto& p=r.pair;const auto& m=r.move;
    s.reads=ReadFight(r.context,p);
    auto& q=s.reads;
    signed_stage::Proof proof{};
    s.decision=signed_stage::Decide(q,proof);
    const auto scriptFight=s.decision;
    if(scriptFight.branch==StageBranch::Preserve){
        if(!scriptFight.physicalRole)return s;
        s.decision={StageBranch::Wait,"verifying the physical performer",scriptFight.actor,scriptFight.action};
    }
    const auto body=mem::Player(0);const auto physical=guest_combat::Identify(body);
    const auto local=StageController(physical,body),player=StagePerformer(r,p.attacker,p.attackerBody),
               enemy=StagePerformer(r,p.defender,p.defenderBody);
    if(!local||!player||!enemy||!physical.id||physical.id!=q.physical)return s;
    s.player=*player;s.enemy=*enemy;s.physical=*local;
    melee_query::FightReadings native{q.physical,q.partner,q.infected};
    if(!NativeReading(*local,p,physical,native.local)||!NativeReading(*player,p,physical,native.copy)||
       !NativeReading(*enemy,p,physical,native.enemy))return s;
    const auto unchanged=[&](const Action& action,const melee_query::Reading& before){
        melee_query::Reading after{};
        return NativeReading(action,p,physical,after)&&signed_stage::SameMoveAndRoles(after,before);
    };
    const auto stable=[&]{
        return mem::Player(0)==body&&mem::Player(1)==p.attackerBody&&StageController(physical,body)==local&&
            StagePerformer(r,p.attacker,p.attackerBody)==player&&StagePerformer(r,p.defender,p.defenderBody)==enemy&&
            unchanged(*player,native.copy)&&unchanged(*enemy,native.enemy)&&unchanged(*local,native.local);
    };
    if(!stable())return s;
    const auto script=q;
    q=native;
    s.rolesVerified=true;
    if(native.enemy.move&&native.enemy.attacker==q.infected&&native.enemy.defender==q.physical){
        const auto priority=CompetingStart(r.link,r.scope,m,p,physical,*enemy,GetTickCount64());
        if(priority.winner()==stage_priority::Winner::Partner&&signed_stage::Complete(native.copy)&&
           (!player->instance||(native.copy.attacker==q.partner&&native.copy.defender==q.infected))){
            s.earlierPartner=true;
            s.decision={StageBranch::C,"signed partner action started first"};
            return s;
        }
        s.decision={StageBranch::Preserve,priority.winner()==stage_priority::Winner::Enemy?
            "enemy attack on physical player started first":"enemy action targets the physical player",q.infected,native.enemy,"target"};
        return s;
    }
    const auto live=signed_stage::Decide(native,proof);
    const auto sameTrack=[&](const Action& a){
        return a.instance&&(a==*local||(a.lineage.Valid()&&local->lineage.Valid()&&a.lineage==local->lineage));
    };
    const bool linked=local->instance&&(signed_stage::Names(native.local,q.partner)||signed_stage::Names(native.local,q.infected)||
        sameTrack(*player)||sameTrack(*enemy));
    if(live.physicalRole){
        // A solo attack can retain P1 as its selected target. Preserve a current
        // native performer proved by P1's controller or by the authored role track.
        const auto& participant=live.actor==q.partner?*player:*enemy;
        const unsigned role=live.action.attacker==q.physical?0u:1u;
        Id clip{};
        const bool authored=participant.instance&&participant.name==live.action.move&&
            RoleClip(tw_player_dodge_root::CurrentDefinition(participant),role,clip);
        s.decision=signed_stage::PhysicalProof(scriptFight,live,linked,authored);
        if(s.decision.physicalRole){s.reads=native;s.rolesVerified=true;}
        return s;
    }
    if(scriptFight.physicalRole)return s;
    if(linked){
        s.decision={StageBranch::Wait,"physical controller shares an unconfirmed action",q.physical,native.local};
        return s;
    }
    // The script can clear before the performer leaves its controller (the
    // retained native impact and finisher paths). A stable live controller still
    // owns the actor, including when neither actor is eligible for this stage.
    const auto compatible=[](const melee_query::Reading& observed,const melee_query::Reading& current){
        return (observed.valid&&!observed.move&&current.move&&signed_stage::Complete(current))||
               CompatibleReading(observed,current);
    };
    if(!compatible(script.copy,native.copy)||!compatible(script.enemy,native.enemy)||
       !compatible(script.local,native.local)){
        s.decision={StageBranch::Wait,"native and script actions have not converged"};
        return s;
    }
    const auto eligible=[&](const Action& action){
        if(!action.instance)return true;
        std::array<mem::Handle,2> performers{};
        if(!mem::Read(action.instance+0x1108,performers))return false;
        for(const auto handle:performers){
            if(vr::NoActor(handle)||vr::SameHandle(handle,p.attacker.handle)||vr::SameHandle(handle,p.defender.handle))continue;
            const auto other=mem::Resolve(handle);
            if(!other||other==body||!vr::SameHandle(guest_combat::Identify(other).handle,handle)||
               !r20_off_guard::Infected(other))return false;
        }
        return true;
    };
    const bool playerEligible=eligible(*player),enemyEligible=eligible(*enemy);
    if(!playerEligible||!enemyEligible){
        s.decision={StageBranch::Wait,"unverified performer outside partner fight",
                    !playerEligible?q.partner:q.infected,!playerEligible?native.copy:native.enemy};
        return s;
    }
    proof.partnerFight=player->instance||enemy->instance;
    const auto& played=NativePredecessor(mirror,r);
    const bool owned=EpisodePartner(played,p,q.copy,*player);
    const bool victim=m.witnessedPair&&!m.performers&&melee::RecordedInfectedReaction(m.name);
    const bool flinch=StageReaction(p,q.enemy,*enemy);
    const bool pairedControllers=player->instance&&enemy->instance&&
        (*player==*enemy||(player->lineage.Valid()&&player->lineage==enemy->lineage))&&
        (InfectedFirst(m)?native.copy.defender==q.partner&&native.enemy.attacker==q.infected:
         native.copy.attacker==q.partner&&native.enemy.defender==q.infected);
    const bool differentPlayer=r.humanStart&&(r.humanStart->Earlier(*player)||
        (r.humanStart->local.instance&&r.humanStart->local!=*player));
    const auto twoTrack=m.performers&&player->name==m.name&&pairedControllers&&!differentPlayer;
    if(returned.instance){
        if(!player->instance)s.readbackFailure="player controller empty";
        else if(player->name!=m.name)s.readbackFailure="live player move differs";
        else if(m.performers&&!enemy->instance)s.readbackFailure="victim controller empty";
        else if(m.performers&&*player!=*enemy&&(!player->lineage.Valid()||player->lineage!=enemy->lineage))
            s.readbackFailure="action chains differ";
        else if(m.performers&&!pairedControllers)s.readbackFailure="ordered participants differ";
        else if(player->instance!=returned.instance)s.readbackFailure="returned allocation differs";
        else if(player->generation!=returned.generation)s.readbackFailure="returned generation differs";
        else if(player->lineage!=returned.lineage)s.readbackFailure="returned chain differs";
        else s.readbackFailure="live action not accepted as signed stage";
    }
    if(m.partnerRelative&&PlacementRepeat(played,r)){
        if(!player->instance||!enemy->instance)s.repeatFailure="repeat performer controller empty";
        else if(player->name!=m.name||enemy->name!=m.name)s.repeatFailure="repeat live move differs";
        else if(!pairedControllers)s.repeatFailure="repeat live controllers or roles differ";
        else if(player->instance!=played.accepted.instance||enemy->instance!=played.confirmedPairEnemy.instance)
            s.repeatFailure="repeat live allocation differs";
        else if(player->generation!=played.accepted.generation||enemy->generation!=played.confirmedPairEnemy.generation)
            s.repeatFailure="repeat live generation differs";
        else if(player->lineage!=played.accepted.lineage||enemy->lineage!=played.confirmedPairEnemy.lineage)
            s.repeatFailure="repeat live lineage differs";
    }
    if(twoTrack){
        if(const auto* failure=PlayingPairResources(r,*player,*enemy)){
            s.decision={returned.instance?StageBranch::Wait:StageBranch::Preserve,failure};return s;
        }
        if(SameConfirmedAllocation(played,r,*player,*enemy)&&stable()){
            proof.stable=proof.playing=true;
            s.decision=signed_stage::Decide(q,proof);
            if(s.decision.branch==StageBranch::A){
                if(const auto* why=StageAuthority(r,GetTickCount64()))s.decision={StageBranch::Preserve,why};
                else{s.playing=*player;s.confirmedContinuation=true;}
            }
            return s;
        }
    }
    const bool onPair=player->instance&&StagePair(played,p,*player,&m,q.physical,q.copy,q.enemy,
        [&]{return StagePerformer(r,p.attacker,p.attackerBody);},[&]{return *enemy;},nullptr,
        &r.confirmFlinchImpact,&r.confirmedNativeImpact,&r.confirmedNativeFinisher);
    const auto previousFlinch=player->instance&&SignedFlinch(played,m,p,r.scope)?
        FlinchStageFromReadings(played,m,p,r.scope,*player,q,[&]{return player;},[&]{return *enemy;}):FlinchStage::Unconfirmed;
    const bool priorFree=r.preceding.instance&&*player==r.preceding&&AttachedFreeSwing(p,*player);
    if(victim){
        if(enemy->name==m.name&&*enemy!=played.lastVictimReaction&&flinch&&
           (pairedControllers||*enemy==returned||InChain(played.root,*enemy)||InChain(played.accepted,*enemy)))
            s.playing=*enemy;
    }else if(!differentPlayer&&player->name==m.name&&(twoTrack||native.copy.attacker==q.partner)&&(!m.performers||twoTrack)&&
             (twoTrack||onPair||previousFlinch==FlinchStage::Playing||
              (melee::EnemyDirectedDodge(m.name)&&(SoleSelectedEvasion(p,*player)||
               (*player==returned&&!ReturnedDodgeTarget(p,*player).refusal)))||
              (*player==returned&&native.copy.attacker==q.partner&&FlinchRoles(*player,p,false)))){
        s.playing=*player;
    }
    // Never credit an earlier instance of a repeated stage as a new native start.
    const bool firstBodyProof=m.partnerRelative&&!played.last.partnerRelative&&twoTrack&&
        m.partnerRelative->firstPhase==m.phase.index;
    if(!firstBodyProof&&m.phase.index&&m.name==played.last.name&&s.playing.instance&&s.playing==played.accepted)s.playing={};
    proof.playing=s.playing.instance!=0;
    s.rootFromPredecessor=previousFlinch==FlinchStage::StartRoot;
    const bool previous=m.phase.index&&player->instance&&player->name==m.phase.previous&&owned;
    proof.predecessor=priorFree||s.rootFromPredecessor||previous;
    if(previous&&!s.rootFromPredecessor)s.parent=*player;
    proof.partnerCompatible=!player->instance||s.playing==*player||proof.predecessor||
        (owned&&native.copy.attacker==q.partner&&(!native.copy.defender||native.copy.defender==q.infected));
    proof.infectedCompatible=!enemy->instance||s.playing==*enemy||
        (flinch&&(!q.enemy.attacker||*enemy==played.lastVictimReaction||owned||onPair))||
        (pairedControllers&&(proof.playing||proof.predecessor||owned));
    if(CompetingFinisher(*player,m))proof.partnerCompatible=false;
    proof.stable=stable();
    s.decision=signed_stage::Decide(q,proof);
    if(signed_stage::Start(s.decision.branch))
        if(const auto* why=StageAuthority(r,GetTickCount64()))s.decision={StageBranch::Preserve,why};
    return s;
}
// The owner-matched attacker is already in the right place. Give stock the signed
// human pair in that frame only when it can start without displacing another action.
inline bool HumanVictimFrame(const Move& move,const StageSample& s,const paired_body::Correction& c){
    if(move.startFrame||move.windupFrames||!move.performers||!move.witnessedPair||!melee::ValidPerformers(*move.performers,move.name)||
       move.performers->player.role!=0||move.performers->infected.move!=move.name||
       !s.rolesVerified||s.physical.instance||!s.reads.local.valid||s.reads.local.move||
       std::string_view(c.outcome)!="infected-side mismatch"||!c.ownerSourceUs||!(c.comparisonTickMs>0)||
       !(c.ownerMetres>=0&&c.ownerMetres<=paired_body::PositionTolerance&&
         c.ownerDegrees>=0&&c.ownerDegrees<=paired_body::AngleTolerance))return false;
    if(s.decision.branch==StageBranch::A)
        return s.playing.instance&&s.player==s.playing&&s.enemy.instance; // StageActors verified both tracks.
    return s.decision.branch==StageBranch::C&&!s.player.instance&&!s.enemy.instance&&
        s.reads.copy.valid&&!s.reads.copy.move&&s.reads.enemy.valid&&!s.reads.enemy.move;
}
template<class Preview,class Reach>
inline StageSample PreviewStage(Replay& r,const Mirror& played,StageSample s,Id now,Preview preview,Reach reach){
    r.placementPlan={};
    if(!signed_stage::InWindow(r.receivedAt,now)||!r.placement||!r.link.host||!r.move.partnerRelative){
        s.decision={StageBranch::Preserve,"paired body placement outside signed window"};return s;
    }
    if(!s.rolesVerified||!signed_stage::Start(s.decision.branch))return s;
    if(PlacementRepeat(played,r)){
        if(!s.confirmedContinuation){
            s.decision={StageBranch::Wait,s.repeatFailure?s.repeatFailure:"waiting for the confirmed native pair on repeat"};return s;
        }
        // Both exact local allocations still play the signed roles and clips.
        // A repeat observes that attachment without reseating it.
        r.placement->outcome="retained-native-attachment";
    }else if(!r.opensPlacement){
        r.placement->outcome="awaiting-native-attachment";
        s.decision={StageBranch::Wait,"repeat awaits the first verified paired stage"};return s;
    }else{
        r.placementPlan=preview();
        if(r.confirmInPlace&&r.placementPlan.kind==paired_body::Placement::Proposed){
            r.placementPlan.kind=paired_body::Placement::InPlace;
            r.placement->outcome="native start submitted on earlier service";
        }
        if(!r.confirmInPlace&&r.placementPlan.kind==paired_body::Placement::InPlace&&
           !paired_body::ContactMatches(r.placementPlan.before,r.placementPlan.infected,r.placementPlan.target,r.placement)){
            if(r.rebasedInputs||(!HumanVictimFrame(r.move,s,*r.placement)&&!(s.earlierPartner&&SharedOwnerContact(r)))||
               (!SharedOwnerContact(r)&&(!SignedHumanTarget(r.pair.defenderBody,r.scope)||!melee::victimRoots.SupportsHumanPairs(r.scope)))){
                s.decision={StageBranch::Wait,"infected contact side or signed role alignment differs"};return s;
            }
            // Leave both roots alone. The stock constructor receives the owner's world
            // inputs and the exact ordered roles. StageReach still checks the live bodies.
            r.placementPlan.ownerFrame=true;
        }
        if(r.placementPlan.kind==paired_body::Placement::Wait){
            s.decision={StageBranch::Wait,"awaiting verified partner body placement"};return s;
        }
    }
    // A verified player-led stage plays in the owner's world frame. Check reach on
    // the live bodies and leave the player's position to that shared constructor.
    if(r.placementPlan.kind==paired_body::Placement::Proposed&&SharedOwnerContact(r)){
        r.placementPlan.kind=paired_body::Placement::InPlace;
        r.placementPlan.ownerFrame=true;
    }
    const auto* projected=r.placementPlan.kind==paired_body::Placement::Proposed?&r.placementPlan.target:nullptr;
    s.reachPassed=reach(r,s,projected);
    if(!s.reachPassed){
        if(std::string_view(r.placement->outcome)=="infected-side mismatch"&&!r.placementPlan.ownerFrame)
            s.decision={StageBranch::Wait,"infected-side mismatch"};
    }else if(r.placementPlan.ownerFrame){
        if(r.move.contactFrames&&!r.preparedContact)s.decision={StageBranch::Wait,"signed pair contact frames outside reach"};
        else r.placement->outcome="signed victim follows attacker frame";
    }
    return s;
}
inline paired_body::Plan PlanStageCopy(Replay& r){
    using paired_body::Placement;
    paired_body::Plan plan;
    auto& c=*r.placement;
    c.ownerMetres=c.ownerDegrees=c.targetOwnerMetres=c.targetOwnerDegrees=-1;
    c.ownerSourceUs=0;c.comparisonTickMs=0;
    if(!ReadPlacementBody(r.pair.attackerBody,plan.before)||!ReadPlacementBody(r.pair.defenderBody,plan.infected)||
       !pair_alignment::Compose(plan.infected,r.move.partnerRelative->relative,plan.target))return plan;
    paired_body::Difference(plan.before,plan.target,c.relativeMetres,c.relativeDegrees);
    plan.kind=Placement::InPlace;
    if(c.relativeMetres<=.0001f&&c.relativeDegrees<=.01f){c.outcome="already-aligned";return plan;}
    const auto session=tw_player_native::publicSession.load();
    const auto movementLease=animation::publishedBinding.load();
    if(!session||!movementLease||!session->isHost||session->host!=r.link.hostBoot||session->guest!=r.link.joinBoot||
       session->ticket!=movementLease->ticket||!vr::SameHandle(movementLease->partner,r.pair.attacker.handle)||
       mem::Seat(0)!=movementLease->local||mem::Seat(1)!=movementLease->partner||
       mem::Resolve(movementLease->partner)!=r.pair.attackerBody){
        c.outcome="owner pose unavailable at matching tick";return plan;
    }
    const auto& v=plan.before.position;
    const auto pair=tw_state::frames.PlacementCopy(movementLease->ticket,movementLease->place,movementLease->look,movementLease->traceId,
        tw_movement::NowMs(),{{v[0],v[1],v[2]},plan.before.rotation},true);
    if(!pair||session!=tw_player_native::publicSession.load()||movementLease!=animation::publishedBinding.load()){
        c.outcome="owner pose unavailable at matching tick";return plan;
    }
    const auto pose=[](const tw_movement::Locator& l)->paired_body::Pose{
        return {{l.position[0],l.position[1],l.position[2],1},l.rotation};
    };
    const auto copy=pose(pair->copy),ownerPose=pose(pair->owner);
    if(!r97_commands::ValidRoot(copy)||!r97_commands::ValidRoot(ownerPose)){
        c.outcome="owner pose unavailable at matching tick";return plan;
    }
    c.ownerSourceUs=pair->sourceUs;c.comparisonTickMs=pair->localMs;plan.movementLease=movementLease->traceId;
    plan.kind=paired_body::Attribute(c,copy,ownerPose,plan.before,plan.target);
    return plan;
}
inline void PlaceSignedFollower(Replay& r,const StageSample& s){
    const auto& p=r.pair;
    const auto& m=r.move;
    if(!r.placement||r.placement->issued||!SharedOwnerContact(r))return;
    auto& c=*r.placement;
    if(!r.usedContactFrames){c.outcome="signed follower missing signed constructor frames";return;}
    if(!s.rolesVerified||s.physical.instance||!s.player.instance||!s.enemy.instance){
        c.outcome="signed follower roles unavailable or physical player occupied";return;
    }
    if(!r.context||!r15_context::OwnsIdleFrame()){c.outcome="signed follower requires idle script frame";return;}
    const auto current=[&]{
        const auto now=GetTickCount64();
        const auto local=mem::Player(0);
        if(!local||p.defenderBody==local||p.attackerBody!=mem::Player(1)||
           !signed_stage::InWindow(r.receivedAt,now)||StageAuthority(r,now))return false;
        const auto physical=guest_combat::Identify(local);
        return physical.id==s.reads.physical&&physical.Matches(local)&&
            StageController(physical,local)==s.physical&&StageController(p.attacker,p.attackerBody)==s.player&&
            StageController(p.defender,p.defenderBody)==s.enemy;
    };
    const auto pose=[](const nr_enemy::Pose& frame)->paired_body::Pose{
        return {{frame.position[0],frame.position[1],frame.position[2],1.f},frame.rotation};
    };
    const auto reference=pose(m.contactFrames->primary);
    if(!pair_alignment::SamePlayerPose(reference,pose(m.contactFrames->secondary))){
        c.outcome="signed follower contact frames differ";return;
    }
    if(!current()){c.outcome="signed follower binding or authority changed";return;}
    // Ask each bound clip for its authored channel. A descriptor origin by itself
    // is not a victim placement. The owner's measured pose corroborates the channel.
    const bystander::clips::Script script{mem::game,r.context};
    const auto playerClip=m.performers->player.clip,victimClip=m.performers->infected.clip;
    const auto playerPhase=script.CurrentPhase(p.attacker.id,playerClip);
    const auto victimPhase=script.CurrentPhase(p.defender.id,victimClip);
    if(!playerPhase||!victimPhase){c.outcome="signed follower clip phase unavailable";return;}
    if(std::abs(*playerPhase-*victimPhase)>.02f){c.outcome="signed follower clip phases differ";return;}
    paired_body::Pose first{},leader{},follower{},liveLeader{},liveFollower{};
    if(!script.Aligned(p.defender.id,victimClip,reference,0,first)||
       !script.Aligned(p.attacker.id,playerClip,reference,*playerPhase,leader)||
       !script.Aligned(p.defender.id,victimClip,reference,*victimPhase,follower)||
       !ReadPlacementBody(p.attackerBody,liveLeader)||!ReadPlacementBody(p.defenderBody,liveFollower)){
        c.outcome="signed follower alignment or live pose unavailable";return;
    }
    const auto target=paired_body::FollowerTarget(first,*m.inputBasis,leader,liveLeader,follower,liveFollower);
    if(!target){c.outcome="signed follower alignment uncorroborated or already matched";return;}
    if(!current()){c.outcome="signed follower binding or authority changed";return;}
    c.before=liveFollower;c.target=*target;c.issued=true;
    c.completed=script.Place(p.defender.id,*target);
    paired_body::Pose actual{};
    c.verified=c.completed&&current()&&ReadPlacementBody(p.defenderBody,actual)&&pair_alignment::SamePlayerPose(actual,*target);
    if(c.verified)paired_body::Difference(c.before,actual,c.metres,c.degrees);
    c.outcome=c.verified?"signed follower aligned":"signed follower readback unconfirmed";
}
inline void CommitStageCopy(Replay& r,const StageSample& s){
    if(SharedOwnerContact(r)){
        PlaceSignedFollower(r,s);
        return;
    }
    const auto& plan=r.placementPlan;
    if(plan.kind!=paired_body::Placement::Proposed||!r.placement||r.placement->issued)return;
    host_hang::Step watching(host_hang::Scope::Placement);
    const auto& p=r.pair;
    const auto physicalBody=mem::Player(0);
    const auto physical=guest_combat::Identify(physicalBody);
    const auto admitted=[&]{
        const auto now=GetTickCount64();
        if(!signed_stage::InWindow(r.receivedAt,now)||StageAuthority(r,now)||
           mem::Player(0)!=physicalBody||mem::Player(1)!=p.attackerBody||
           !physical.id||physical.id!=s.reads.physical||!physical.Matches(physicalBody)||
           StageController(physical,physicalBody)!=s.physical||StageController(p.attacker,p.attackerBody)!=s.player||
           StageController(p.defender,p.defenderBody)!=s.enemy)return false;
        const auto same=[&](const Action& a,const melee_query::Reading& before){
            melee_query::Reading after{};
            return NativeReading(a,p,physical,after)&&signed_stage::SameMoveAndRoles(after,before);
        };
        return same(s.physical,s.reads.local)&&same(s.player,s.reads.copy)&&same(s.enemy,s.reads.enemy)&&
               signed_stage::InWindow(r.receivedAt,GetTickCount64());
    };
    const auto setCopy=[&](const paired_body::Pose& pose,const auto& current,bool& issued){
        if(!pair_alignment::SamePlayerPose(plan.target,pose))return false;
        native_join::Body body{};
        std::copy(pose.position.begin(),pose.position.end(),body.v.begin());
        std::copy(pose.rotation.begin(),pose.rotation.end(),body.v.begin()+4);
        tw_player_root_commit::NetworkSetScope ownPlacement;
        return tw_player_locator::Apply(mem::game,p.attackerBody,body,current,&issued,motion_guard::Forget);
    };
    const auto current=[&]{
        paired_body::Pose copy{},infected{};
        const auto binding=animation::publishedBinding.load();
        if(!r.placement->issued&&(!binding||binding->traceId!=plan.movementLease||
           tw_movement::NowMs()-r.placement->comparisonTickMs>50.||
           !tw_state::frames.PlacementSampleCurrent(binding->ticket,binding->place,binding->look,
                                                    binding->traceId,r.placement->ownerSourceUs)))return false;
        return admitted()&&ReadPlacementBody(p.defenderBody,infected)&&pair_alignment::SamePlayerPose(plan.infected,infected)&&
               (r.placement->issued||(ReadPlacementBody(p.attackerBody,copy)&&pair_alignment::SamePlayerPose(plan.before,copy)));
    };
    if(!paired_body::Align(*r.placement,r.move.partnerRelative->relative,physicalBody,p.attackerBody,p.defenderBody,
                           ReadPlacementBody,setCopy,current)&&!r.placement->issued)
        r.placement->outcome="placement changed before confirmed start";
}
inline StageSample InspectStage(Replay& r,const Action& returned={}){
    StageSample s{};
    if(const auto* why=StageAuthority(r,GetTickCount64())){s.decision={StageBranch::Preserve,why};return s;}
    if(!r.move.partnerRelative){
        if(!StageReach(r,s))return s;
        auto actors=StageActors(r,returned);actors.reach=s.reach;actors.reachPassed=true;
        actors.soloReach=s.soloReach;
        if(actors.soloReach)GuardSoloDodge(actors,r,mirror,returned);
        return actors;
    }
    s=StageActors(r,returned);
    return PreviewStage(r,NativePredecessor(mirror,r),s,GetTickCount64(),[&]{return PlanStageCopy(r);},StageReach);
}
inline bool SignedSubmissionAllowed(Replay& r){
    const bool ownerFrame=r.placementPlan.ownerFrame;
    const auto s=InspectStage(r);
    if(r.humanStart&&r.humanStart->Blocked()&&s.decision.branch!=StageBranch::Preserve){
        r.changedAtSubmit=signed_stage::Decision{StageBranch::Wait,"human strike already observed"};
        return false;
    }
    if(s.decision.branch!=StageBranch::Preserve&&r.soloReach!=s.soloReach){
        r.changedAtSubmit=signed_stage::Decision{StageBranch::Wait,"dodge reach changed before submission"};
        return false;
    }
    if(ownerFrame!=r.placementPlan.ownerFrame){
        r.changedAtSubmit=signed_stage::Decision{StageBranch::Wait,"signed placement frame changed before submission"};
        return false;
    }
    if(!signed_stage::InWindow(r.receivedAt,GetTickCount64()))return false;
    if(s.decision.branch==r.submitBranch&&s.player==r.submitPlayer&&s.enemy==r.submitEnemy)return true;
    r.changedAtSubmit=s.decision;
    return false;
}
