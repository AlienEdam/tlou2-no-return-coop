// The player update already serviced the signed channel. Never pump it from
// the selector or use the displayed replica as the physical owner's position.
bool SpawnPartnerCurrent(const spawn_partner::Sample& sample,const nr_enemy::Link& link){
    namespace mem=nj::native;
    const auto session=tw_player_native::publicSession.load();
    const auto lease=animation::publishedBinding.load();
    if(!session||!lease||!nj::shared.actorAllowed||!encounter_spawn::available||
       !enemies::worldActive||nj::practiceProfile||practice::ActiveRoom())return false;
    const auto room=enemies::WaveScope(link);
    if(!room||!link.host||!enemies::waveOrders.TryActiveHost(room))return false;
    const auto local=mem::Resolve(lease->local),partner=mem::Resolve(lease->partner);
    if(!local||!partner||local==partner||!animation::ReplicaReady(partner,lease->ActorLook()))return false;
    const auto mine=mem::Seat(0),other=mem::Seat(1);
    const auto now=GetTickCount64();
    return spawn_partner::Matches(sample,link,enemies::scopeVersion.load(),now,*session,*lease,mine,other)&&
        tw_state::frames.SpawnCurrent(sample.epoch)&&!spawn_partner::CheckSample(sample,now)&&
        session==tw_player_native::publicSession.load()&&lease==animation::publishedBinding.load()&&
        nj::shared.actorAllowed&&enemies::worldActive&&sample.pair.scope==enemies::hostCensusScope&&
        sample.pair.scope==enemies::scopeVersion.load();
}
bool ObserveSpawnChoice(std::uint64_t* out,std::span<const std::uint64_t> a,void* context){
    namespace sc=spawn_choices;
    if(a.empty()||std::find(sc::Commands.begin(),sc::Commands.end(),a[0])==sc::Commands.end())return false;
    *out=0;
    if(a[0]==sc::RootFrame)spawn_partner::pending={};
    const auto version=enemies::scopeVersion.load();
    if(!version||nj::practiceProfile||!enemies::worldActive)return true;
    const auto link=enemies::channel.Raw();
    const auto room=enemies::WaveScope(link);
    const auto current=[&](const spawn_partner::Sample& sample){return SpawnPartnerCurrent(sample,link);};
    sc::Row r{};
    if(!room||(link.host&&version!=enemies::hostCensusScope))return true;
    if(a[0]==sc::RootFrame){
        if(!link.host||a.size()!=4||a[1]>1||!encounter_spawn::available)return true;
        const auto frame=[&](evidence::Point p){return encounter_spawn::Game(context).ObservationFrame({p.x,p.y,p.z});};
        if(a[1]){
            *out=spawn_partner::pending.Begin(context,a[2],a[3],GetTickCount64(),current,frame);
            return true;
        }
        const auto actor=nj::native::Player(0);
        const auto p=enemies::SpawnPosition(actor);
        if(p.known&&actor==nj::native::Player(0)&&version==enemies::scopeVersion.load())*out=frame(p);
        return true;
    }
    if(a[0]==sc::ClearBegin||a[0]==sc::ClearPoint||a[0]==sc::ClearPick){
        auto& choice=spawn_distance::pending;
        if(!link.host)return true;
        if(a[0]==sc::ClearBegin){
            choice.Cancel();
            if(a.size()!=1)return true;
            // The same physical-owner proof as the region test. No sample, no change.
            spawn_partner::Sample sample{};
            const auto stamp=spawn_partner::latest.Read(sample);
            if(!stamp||spawn_partner::CheckSample(sample,GetTickCount64())||!current(sample)||
               stamp!=spawn_partner::latest.stamp.load())return true;
            *out=choice.Begin(context,version,enemies::SpawnPosition(nj::native::Player(0)),sample.point);
        }else if(a[0]==sc::ClearPoint){
            if(a.size()!=5)return true;
            std::array<float,3> p{};
            for(unsigned i=0;i<3;++i)p[i]=encounter_scaling::Float(a[i+2]);
            choice.Add(context,a[1],evidence::Point::From(p));
        }else if(a.size()==2)*out=choice.Pick(context,a[1],GetTickCount64());
        return true;
    }
    if(a[0]==sc::AvoidPartner){
        if(!link.host)return true;
        *out=sc::Decision(a,context,GetTickCount64(),current,r);
        if(!r.decision)return true;
    }else if(!sc::Decode(a,r))return true;
    if(!trace_options::wave)return true;
    r.host=link.host;
    r.scope=version;r.tick=GetTickCount64();r.frame=enemies::WaveFrame();r.room=wave_trace::Of(room);
    if(!sc::journal.Full()){
        r.p1=enemies::SpawnPosition(nj::native::Player(0));r.p2=enemies::SpawnPosition(nj::native::Player(1));
        // Only resolved marker IDs reach the locator accessor. An empty
        // stock group instead supplies the fallback schema in the same register.
        if(encounter_spawn::available&&r.marker&&(a[0]==sc::Sight||
           (a[0]==sc::Pick&&(r.choices||r.marker!=r.initial)))){
            encounter_spawn::Point p{};
            if(encounter_spawn::Game(context).MarkerPoint(r.marker,p))r.position={p.x,p.y,p.z,true};
        }
    }
    if(version==enemies::scopeVersion.load())sc::journal.Note(r);
    return true;
}
// Use the existing script-ID lookup, including attached actors with no free
// AI controller. A mode is a component readback, never the requested value.
boss_phase::Life PhaseBody(std::uint64_t id,int& mode){
    namespace mem=nj::native;
    const auto body=peer_death_damage::Resolve(gameBase,id);
    const auto who=peer_death_damage::Identify(body,id);
    if(!who.body)return {};
    const auto health=paired_kill::Primary(body,gameBase+guest_combat::HealthVtable,
        [](std::uint64_t at,auto& value){return mem::Read(at,value);});
    if(!who.Same()||peer_death_damage::Resolve(gameBase,id)!=body)return {};
    if(health&&health->pool==who.component)mode=health->mode;
    return {who.actor.handle.slot,who.actor.handle.generation};
}
// Only the last joined attempt in this same room may finish by itself.
std::uint64_t PhaseDeparture(std::uint64_t room){
    const auto place=actors::CurrentPlace(nj::Scene::Encounter);
    const auto& key=encounter_scaling::phases.Current().key;
    return !nj::practiceProfile&&place.node==boss_rooms::Boss&&place.sub==room&&
        (!place.start||place.start==key.start)?nj::shared.flow.SurvivingAttempt():0;
}
std::uint64_t PhaseEvent(std::span<const std::uint64_t> a,std::uint64_t now){
    namespace es=encounter_scaling;
    using Step=boss_phase::Step;
    if(a.size()<3||a[2]>static_cast<unsigned>(Step::LiveHealth))return 0;
    const auto step=static_cast<Step>(a[2]);
    const auto& def=a[1]==boss_phase::Split.room?boss_phase::Split:boss_phase::Garage;
    if(a[1]!=def.room)return 0;
    const bool setup=step==Step::Total||step==Step::Main||step==Step::Carried;
    if(setup&&a.size()>=6&&a[3]==4)es::ObserveMode(enemies::scopeVersion.load(),4);
    es::BossEdit writing;
    if(!writing.entered)return theater::Pending;
    const auto decision=BossEntry(def.room,setup&&a.size()>=6?a[3]:4,now);
    if(decision.pending)return theater::Pending;
    const auto& signedKey=decision.rules.key;
    const boss_phase::Attempt key{signedKey.host,signedKey.guest,signedKey.start,decision.matched?signedKey.attempt:0,def.room};
    const auto setting=decision.matched?decision.rules.health:1u;
    boss_phase::Bodies bodies{};
    if(!nj::practiceProfile){
        bodies.main=PhaseBody(def.main,bodies.mode);
        if(def.carried)bodies.carried=PhaseBody(def.carried,bodies.otherMode);
    }
    const auto departed=PhaseDeparture(def.room);
    const bool court=def.room==boss_rooms::Court;
    if(court&&step==Step::Claim){
        if(a.size()!=5)return 0;
        auto claim=[&]{return es::phases.Event(key,bodies,setting,step,a.subspan(3),now,departed);};
        if(!key)return a[4]&&claim();
        return boss_schedule::channel.With([&](boss_schedule::State& s){
            if(s.sub!=key.room||s.attempt!=key.ticket||s.room.run!=key.start||
               s.room.host!=key.host||s.room.guest!=key.guest||s.closed)return false;
            return s.ClaimCourt(a[3],a[4],now,claim);
        });
    }
    unsigned result{};
    if(court&&step==Step::Main){
        if(a.size()!=7||!a[6])return 0;
        // Validate the total and replacement on a tentative gate. A duplicate
        // history decision must not spend this life. Preserve invalidations.
        auto next=es::phases;
        result=next.Event(key,bodies,setting,step,a.subspan(3,3),now,departed);
        const auto& opening=next.Current();
        if(result&&opening.key&&(key||departed==opening.key.ticket)){
            const auto& k=opening.key;
            const boss_setup::Key bound{k.host,k.guest,k.start,k.ticket,k.room};
            boss_setup::Sample sample{bound,now,def.room,a[3],def.main,a[4],a[5]};
            sample.alive=true;sample.slot=opening.main.life.slot;sample.generation=opening.main.life.generation;
            if(!es::history.Setup(sample,{},true,opening.factor))return 0;
        }
        es::phases=next;
    }else result=es::phases.Event(key,bodies,setting,step,a.subspan(3),now,departed);
    const auto& phase=es::phases.Current();
    es::phaseReport.Store(es::phases.Latest());
    // The gate owns opening health, its readback and the release. Later
    // health and damage edits get only this attempt and these exact lives.
    if(phase.key&&(key==phase.key||departed==phase.key.ticket)){
        const auto& id=phase.key;
        const boss_setup::Key owner{id.host,id.guest,id.start,id.ticket,id.room};
        auto& fight=es::fight;
        if(fight.owner!=owner||phase.needsSetup)fight={};
        // A replaced body has stock health until its own setup runs.
        if(phase.needsSetup)fight.retired=owner;
        if(phase.factor){
            fight.owner=owner;fight.factor=phase.factor;
            fight.bound.main={phase.main.life.slot,phase.main.life.generation};
            fight.bound.carried={phase.carried.life.slot,phase.carried.life.generation};
            fight.mainVerified=phase.main.verified;fight.carriedVerified=phase.carried.verified;
            if(setup)es::history.BossFactor(phase.factor,now);
        }
    }
    return result;
}
// A Ready callback may precede the first worker pass in this room. Seed the
// local identity there as well, without granting a network lease or a peer.
inline std::uint64_t ScriptBossDecision(std::span<const std::uint64_t> a,std::uint64_t now,void* context){
    namespace bs=boss_schedule;
    if(a.size()<5||a[2]>bs::Consume)return 0;
    const auto sub=a[1],index=a[3],stock=a[4];
    const auto op=bs::Operation(a[2]);
    const auto link=enemies::channel.Raw();
    if(!boss_infected::ScriptRoom(sub)||nj::practiceProfile||actors::departing)return stock;
    auto place=boss_infected::current.load();
    if(!place.start){
        const auto early=actors::CurrentPlace(nj::Scene::Encounter);
        std::lock_guard guard(nj::shared.mutex);
        if(!nj::shared.flow.Paired()||nj::shared.leavePending||nj::shared.resetPending)return stock;
        place={early.node,early.sub,nj::shared.flow.Attempt(),early.start};
    }
    const boss_infected::Room here{enemies::scopeVersion.load(),link.hostBoot,link.joinBoot,sub,
        link.run,link.encounter,link.host,place.node,place.attempt};
    if(place.node!=boss_rooms::Boss||place.sub!=sub||!here.attempt)return stock;
    if(!place.Matches(link.run)||!here.scope||!here.host||!here.guest||here.host==here.guest||!here.encounter){
        // A lost link can clear its boot IDs before the script falls back.
        // Only finish local work in the exact room and attempt we already saw.
        if(op!=bs::Request&&op!=bs::Wave&&op!=bs::Consume&&op!=bs::Combat)return stock;
        return bs::channel.With([&](bs::State& s){
            if(s.closed||s.sub!=sub||s.attempt!=here.attempt||!place.start||place.start!=s.room.run)return stock;
            const auto decision=s.Decide(op,index,stock,now);
            if(op==bs::Combat&&decision)bs::combatPlace.store(place);
            return decision;
        });
    }
    // Resolve outside the schedule and book locks. A missing, stale or
    // replaced actor leaves the original health action intact.
    nr_enemy::Key key{};encounter_join::MeleeBody body{};
    const bool health=sub==boss_rooms::Rat&&((op>=bs::PublishHealth&&op<=bs::TakeHealth)||op==bs::Share);
    if(health&&op==bs::OfferHealth&&a.size()==7&&a[5]!=bs::LocalEffect){
        if(!bs::channel.With([&](const auto& s){
            if(!s.healthPairs||!s.Ready(now)||!s.local.phase)return false;
            if(!link.host)return true;
            const auto last=index==boss_rooms::Main?s.main.sampleAt:s.detached.sampleAt;
            return a[5]==bs::FightUpdate&&(!last||now-last>=100);
        }))return 0;
    }
    if(health&&context&&link.Fresh(now)&&enemies::worldActive&&nj::shared.actorAllowed&&
       (enemies::channel.PeerCapabilities()&nr_enemy::CapAuthority)){
        if((index==boss_rooms::Main||index==boss_rooms::Detached)&&
           (link.host?op!=bs::Share:op!=bs::PublishHealth)){
            key=enemies::book.Local(index).key;
            if(key)body=enemies::Game{context}.MeleeBinding(index,0);
        }
    }
    return bs::channel.With([&](bs::State& s)->std::uint64_t{
        if(here.scope!=enemies::scopeVersion.load())return stock;
        if(!s.Same(here))s.Link(here,0,false);
        if(!s.Same(here)||s.closed)return stock;
        if(health&&s.scope==here.scope&&(op!=bs::Share||!s.host))
            return boss_infected::ScriptHealth(s,enemies::book,key,body,a,now);
        if(op==bs::Result){
            if(a.size()!=6&&a.size()!=7)return 0;
            const bool group=a.size()==7;
            if((group&&(sub!=boss_rooms::Court||index>=5||a[6]>=bs::waves[index+1]-bs::waves[index]))||
               (!group&&index>=bs::Slots)){s.Stop("bad script index");return 0;}
            const auto slot=group?bs::waves[index]+unsigned(a[6]):unsigned(index);
            if(!s.local.Record(sub,slot,stock,a[5]))s.Stop("unexpected or repeated script call");
            return 0;
        }
        const auto decision=s.Decide(op,index,stock,now,op!=bs::Phase);
        if(op==bs::Combat&&decision)bs::combatPlace.store(place);
        return decision;
    });
}
// A guest that started with the host can reach the hideout before the host's run
// arrives. The flow's own time limit, a cancel or a lost host ends the wait.
nj::Shared::RunStep HostRunStep(bool entering){
    std::lock_guard lock(nj::shared.mutex);
    const auto rules=activeRules.load();
    const bool ready=rules&&nj::network.PendingBoard()&&nj::shared.rulesMatch&&nj::shared.other.rules==RulesId(*rules);
    return nj::shared.NextRunStep(ready,entering);
}
// The command and its arguments come from a fingerprinted Standalone script action.
bool ScalingEvent(std::uint64_t* out,std::span<const std::uint64_t> a,void* context){
    namespace es=encounter_scaling;
    const auto cmd=a[0];
    if(std::find(es::Commands.begin(),es::Commands.end(),cmd)==es::Commands.end())return false;
    *out=0;
    const auto now=GetTickCount64();
    if(cmd==es::Progress){
        namespace rp=run_progress;
        rp::Row row{};
        if(!rp::Parse(a,row)){rp::journal.Refuse();return true;}
        const auto run=NowContext();
        row.tick=now;row.look=run.look;row.seed=run.seed;row.mode=run.mode;row.character=run.character;
        {std::lock_guard lock(nj::shared.mutex);
         row.role=unsigned(joinRole.load());row.scene=unsigned(nj::shared.local.scene);
         row.attempt=nj::shared.flow.Attempt();row.paired=nj::shared.flow.Paired();}
        // Rejoin has to compare what a player had with what a resumed run gives back.
        if(trace_options::wave&&run_gear::ready)row.gear=run_gear::Read();
        rp::journal.Add(row);return true;
    }
    if(cmd==es::AwaitRun){
        if(a.size()!=2||a[1]>1)return true;
        const auto step=HostRunStep(a[1]==1);
        *out=step==nj::Shared::RunStep::Wait?theater::Pending:step==nj::Shared::RunStep::Create?1:0;
        return true;
    }
    if(cmd==boss_phase::Command){*out=PhaseEvent(a,now);return true;}
    if(cmd==boss_schedule::Command){*out=ScriptBossDecision(a,now,context);return true;}
    if(cmd==arcade::Select||cmd==arcade::Gate||cmd==arcade::Begin||cmd==arcade::Before||cmd==arcade::Append){
        *out=enemies::ArcadeEvent(a,now,context);return true;
    }
    if(cmd==theater::Open||cmd==theater::Before||cmd==theater::Append){
        if(cmd==theater::Open&&(!nj::shared.actorAllowed||nj::practiceProfile||!theater::installed))return true;
        auto place=cmd==theater::Open?actors::CurrentPlace(nj::Scene::Encounter):nj::Place{};
        if(cmd==theater::Open&&readySequence.load()!=place.start)place={};
        *out=enemies::TheaterEvent(a,now,place);return true;
    }
    if(cmd==boss_setup::Setup||cmd==boss_setup::Readback||cmd==es::Boss||cmd==es::Secondary||cmd==es::ResetBoss){
        es::BossEdit writing;
        if(!writing.entered){*out=theater::Pending;return true;}
        if(cmd==es::ResetBoss){
            if(a.size()==1){es::fight={};es::phases.Reset();es::phaseReport.Store(es::phases.Latest());es::history.ResetSetup();es::resetClock=true;}
            return true;
        }
        if(cmd==boss_setup::Setup||cmd==boss_setup::Readback){
            if(a.size()!=7){*out=cmd==boss_setup::Setup;return true;}
            if(cmd==boss_setup::Readback&&a[1]==boss_setup::Rat){
                if(es::fight.owner.sub==boss_setup::Rat)es::fight.Verify(a[2],RatLife(a[2]),a[3],a[4],es::Float(a[5]),es::Float(a[6]));
                return true;
            }
            if(cmd==boss_setup::Setup&&a[2]==4)es::ObserveMode(enemies::scopeVersion.load(),4);
            const auto decision=BossEntry(a[1],cmd==boss_setup::Setup?a[2]:4,now);
            if(decision.pending){*out=theater::Pending;return true;}
            const auto& agreement=decision.rules;
            if(cmd==boss_setup::Setup){
                boss_setup::Sample sample{agreement.key,now,a[1],a[2],a[3],a[4],a[5]};
                sample.alive=a[6]!=0;
                *out=es::history.Setup(sample,agreement,decision.matched);
            }else{
                auto key=agreement.key;
                if(a[1]==boss_rooms::Court){
                    // The garage record keeps its own attempt through a verified departure.
                    const auto& k=es::phases.Current().key;
                    if(!k||k.room!=a[1]||!((decision.matched&&key.start==k.start&&key.attempt==k.ticket)||
                       PhaseDeparture(k.room)==k.ticket))return true;
                    key={k.host,k.guest,k.start,k.ticket,k.room};
                }
                es::history.Readback(key,a[1],a[2],a[3],a[4],es::Float(a[5]),es::Float(a[6]),now);
            }
            return true;
        }
        const bool secondary=cmd==es::Secondary;
        if(secondary?(a.size()!=5||a[1]>1):(a.size()!=2&&a.size()!=3))return true;
        const auto mode=secondary?4:a[1];
        if(mode==4)es::ObserveMode(enemies::scopeVersion.load(),4);
        const bool rat=secondary||a.size()==3;
        const auto decision=BossEntry(rat?boss_setup::Rat:0,mode,now);
        if(decision.pending){*out=theater::Pending;return true;}
        unsigned factor=1;
        if(!rat)factor=es::fight.ForRoom(decision);
        else if(mode==4&&!nj::practiceProfile){
            using Step=es::RatStep;
            const auto departed=nj::shared.flow.SurvivingAttempt();
            const auto place=actors::CurrentPlace(nj::Scene::Encounter);
            const auto& owner=es::fight.owner;
            const bool local=departed&&owner.attempt==departed&&place.node==boss_rooms::Boss&&
                place.sub==boss_setup::Rat&&(!place.start||place.start==owner.start);
            if(decision.matched||local){
                const auto step=secondary?(a[1]?Step::Detached:Step::Carried):static_cast<Step>(a[2]);
                const es::Bodies bodies{RatLife(es::RatMain),RatLife(es::RatCarried),RatLife(es::RatDetached)};
                factor=es::fight.RatFactor(decision,local?departed:0,bodies,step);
            }else if(owner.sub==boss_setup::Rat&&
                     ((departed&&departed!=owner.attempt)||nj::shared.actorAttempt.load()!=owner.attempt||
                      (place.sub&&place.sub!=boss_setup::Rat)||(place.start&&place.start!=owner.start)))es::fight={};
        }
        if(secondary){
            if(factor>1&&factor==a[4])
                *out=es::fight.Secondary(static_cast<unsigned>(a[1]),es::Float(a[2]),es::Float(a[3]));
        }else{
            *out=factor;
            if(mode==4)es::history.BossFactor(factor,now);
        }
        return true;
    }
    // The host returns its current factor at request time. Keep this second
    // read-only observation out of the settings and network locks.
    if(cmd==es::Admit&&a.size()==4){
        es::hunted.Peak(a[2]);
        const auto scope=enemies::scopeVersion.load();
        if(a[1]<=INT_MAX&&a[3]>=1&&a[3]<=8&&enemies::worldActive&&scope==enemies::hostCensusScope)
            es::Census({scope,now,a[1],a[2],(std::min)(std::uint64_t{INT_MAX},a[1]*a[3]),a[3],true},true);
        return true;
    }
    if(cmd==es::HoldoutTarget||cmd==es::HoldoutGroup){
        if(cmd==es::HoldoutTarget&&a.size()==2&&a[1]<=INT_MAX){
            const auto version=enemies::scopeVersion.load();
            if(enemies::worldActive)es::ObserveMode(version,2);
            *out=es::effective.HoldoutGoal(a[1],now);
            // Setup runs once. A link still settling here can be fresh by the end of preparation.
            if(!nj::practiceProfile&&assault_director::script::spawn_action::defenseStartInstalled&&
               (enemies::worldActive||r97_melee::playerDodges.HoldoutSession(version)))
                r97_melee::playerDodges.PrepareHoldout(version,*out?*out:a[1]);
            es::history.Holdout(a[1],{},now,*out?*out:a[1]);
        }
        if(cmd==es::HoldoutGroup&&a.size()==4&&a[1]<=INT_MAX&&a[2]<=8&&a[3]<=INT_MAX)
            es::history.Holdout(0,{now,a[1],a[2]?a[2]:1,a[3]},now);
        return true;
    }
    if(enemies::worldActive){
        const auto scope=enemies::scopeVersion.load();
        if(cmd==es::Cap||cmd==es::Rate||cmd==es::Tick)es::ObserveMode(scope,1);
        else if(cmd==es::Width&&a.size()==2&&a[1]<=4)es::ObserveMode(scope,static_cast<unsigned>(a[1]));
    }
    auto s=es::effective.At(now);
    if(cmd==es::Rate||cmd==es::Cap||cmd==es::CapFactor||cmd==es::Tick||cmd==es::RecheckCap||cmd==es::Admit)
        s=es::hunted.Read(s,!nj::practiceProfile&&es::CanApplyRules(),now);
    if(cmd==es::Near&&a.size()==7){*out=es::SameDoor({es::Float(a[1]),es::Float(a[2]),es::Float(a[3])},
                                                      {es::Float(a[4]),es::Float(a[5]),es::Float(a[6])});return true;}
    if(cmd==es::Rate&&a.size()==1){
        hunted_prep::channel.ActiveWave();
        if(s.rate==1){std::lock_guard g(es::clockLock);es::ApplyClockReset();es::clock={};}
        es::history.Consume(es::Consumer::Rate,s.rate,1,s.rate,now);
        *out=std::bit_cast<std::uint32_t>(s.rate);return true;
    }
    if(cmd==es::RecheckCap&&a.size()==2){
        std::lock_guard g(es::clockLock);es::ApplyClockReset();
        const bool scaled=s.cap!=1||s.rate!=1;
        *out=a[1]&&(scaled||es::huntedWasScaled);
        if(scaled||a[1])es::huntedWasScaled=scaled;
        return true;
    }
    if(cmd==es::CapFactor&&a.size()==1){*out=s.cap;return true;}
    if(cmd==es::Admit&&a.size()==5){
        const bool host=enemies::CurrentLink().host;
        es::RecordAdmission({enemies::scopeVersion.load(),now,a[1],a[2],a[3],a[4],host});
        *out=host&&es::traceHunted&&enemies::worldActive?s.cap:0;return true;
    }
    if(cmd==es::Cap&&(a.size()==2||((a.size()==3||a.size()==4)&&a[2]>=1&&a[2]<=8))){
        const auto factor=a.size()>=3?a[2]:s.cap;
        *out=a[1]>INT_MAX?a[1]:(std::min)(std::uint64_t{INT_MAX},a[1]*factor);
        if(a.size()==4)es::hunted.Peak(a[3]);
        if(a.size()==4&&es::traceHunted&&enemies::worldActive){
            const auto scope=enemies::scopeVersion.load();
            if(scope==enemies::hostCensusScope)es::Census({scope,now,a[1],a[3],*out,factor,true},false);
        }
        es::history.Consume(es::Consumer::Cap,double(factor),double(a[1]),double(*out),now);return true;
    }
    if(cmd==es::Tick&&a.size()==4){
        hunted_prep::channel.ActiveWave();
        std::lock_guard g(es::clockLock);es::ApplyClockReset();*out=es::clock.Tick(es::Float(a[1]),s.rate,
            a[2]<=INT_MAX?static_cast<int>(a[2]):0,a[3]==1);
        es::history.Consume(es::Consumer::Clock,s.rate,double(a[2]),double(*out),now);return true;
    }
    const auto link=enemies::channel.Raw();
    const auto scope=enemies::WaveScope(link);
    const auto version=enemies::scopeVersion.load();
    const bool active=!nj::practiceProfile&&link.Fresh(now)&&enemies::waveOrders.Active(scope,link.host);
    const auto width=[&](std::uint64_t mode){
        return es::RowWidth(s,mode,active);
    };
    if(cmd==es::Width&&a.size()==2){
        *out=width(a[1]);
        if(a[1]==3&&trace_options::wave&&!nj::practiceProfile&&enemies::worldActive&&
           !capture_events::journal.Active(version)){
            const auto place=actors::CurrentPlace(nj::Scene::Encounter);
            if(version==enemies::scopeVersion.load())
                capture_events::journal.Mark(version,{enemies::DirectorScope(link),place.start==link.run?place.sub:0,link.host},now);
        }
        if(a[1]==0||a[1]==2||a[1]==3)es::history.Consume(
            a[1]==0?es::Consumer::Assault:a[1]==2?es::Consumer::Holdout:es::Consumer::Capture,
            *out?double(*out):1,1,*out?double(*out):1,now);
    }
    // Both PCs run this script, so both get the same limit while they are paired.
    if(cmd==es::HoldoutCap&&a.size()==2&&a[1]&&a[1]<=INT_MAX){
        *out=es::HoldoutAlive(a[1],width(2));
        es::history.Consume(es::Consumer::HoldoutAlive,*out?double(width(2)):1,double(a[1]),double(*out?*out:a[1]),now);
    }
    if(cmd==es::Token&&a.size()==1)*out=active?version:0;
    if(cmd==es::BeginGroup&&a.size()==2&&a[1]==0&&width(0)>1)*out=assault_director::director.BeginScaled(scope);
    if(cmd==es::EndGroup&&a.size()==3&&a[1]==version&&a[2]<=assault_director::Limit)
        assault_director::director.EndScaled(scope,static_cast<unsigned>(a[2]),now);
    if(cmd==es::Continue&&a.size()==4)*out=version&&a[1]==version&&width(a[2])&&wave_spawns::WaveTemplate(a[3]);
    // This token belongs to the prepared script, independent of the worker's
    // 500 ms sample. Other roster commands still require a fresh link.
    auto& defense=r97_melee::playerDodges;
    if(cmd==es::HoldoutScope&&a.size()==1)*out=defense.HoldoutScope(version);
    if(cmd==es::HoldoutScope&&a.size()==2&&a[1]==1&&!link.host&&!nj::practiceProfile)
        *out=defense.HoldoutScope(version);
    if(cmd==es::HoldoutWait&&a.size()==2&&a[1]&&a[1]==defense.HoldoutScope(version))
        *out=defense.WaitHoldout(version,link.host,now,link.enabled?encounter_join::EntryWaitMs:0,active);
    if(cmd==es::HoldoutGoal&&a.size()==2&&a[1]&&a[1]==defense.HoldoutScope(version)&&!link.host&&!nj::practiceProfile)
        *out=defense.HoldoutGuestGoal(version);
    // This verified local action runs once. Its room owns the result even
    // when presence is down. Only a fresh link can publish it.
    if(cmd==es::HoldoutSuccess&&a.size()==1&&!nj::practiceProfile)
        defense.FinishHoldout(version,now);
    // 0 resumes stock, 1 completes, 2 yields one frame. Return tickets
    // start at two, so offset them by one to keep those outcomes distinct.
    if(cmd==es::HoldoutProgress&&a.size()==2)
        *out=a[1]>2&&a[1]-1==nj::shared.entryReturnAttempt.load();
    if(cmd==es::HoldoutProgress&&a.size()==3&&a[1]&&a[1]==defense.HoldoutScope(version)&&
       !nj::practiceProfile&&!link.host){
        using Result=r97_melee::Messages::DefenseResult;
        const auto births=enemies::waveOrders.Contiguous(scope);
        const auto result=defense.HoldoutProgress(version,now,births,a[2]!=0,encounter_join::MaxHoldMs,active&&enemies::worldActive);
        if(result==Result::Wait)*out=2;
        if(result==Result::Complete)*out=1;
        if(result==Result::Stalled){
            // Use the normal signed leave and frame-serviced menu return.
            // Never grant completion, synthesize a death or admit a local NPC.
            auto& join=nj::shared;
            std::lock_guard guard(join.mutex);
            if(join.flow.State()==nj::Stage::Joined&&join.flow.Client()&&join.local.scene==nj::Scene::Encounter&&
               join.local.place.start==link.run&&version==enemies::scopeVersion.load()&&
               enemies::waveOrders.Contiguous(scope)==births&&
               defense.HoldoutProgress(version,now,births,false,encounter_join::MaxHoldMs)==Result::Stalled){
                join.Fail(nj::Failure::HoldoutWait);
                if(join.EntryReturnCurrent())*out=join.entryReturnAttempt.load()+1;
            }
        }
    }
    if(cmd==es::Marker&&a.size()==3&&active&&link.host&&a[1]==version)es::doorways.Mark(version,a[2]);
    if(cmd==es::Limit&&a.size()==3&&a[1]<=INT_MAX&&a[2]>=1&&a[2]<=8){
        const unsigned count=static_cast<unsigned>(a[1]),factor=static_cast<unsigned>(a[2]);
        // Pending guest claims use space. A signed birth received ahead of its
        // local constructor still needs a slot returned to the VM.
        const auto size=es::Size(count,factor,enemies::waveOrders.SlotsUsed(scope));
        *out=active?size.total:count;
        if(active&&link.host&&size.capped)es::RecordCap(a[1]*factor,size.total);
    }
    return true;
}
