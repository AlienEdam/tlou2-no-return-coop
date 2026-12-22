// Included in standalone::enemies. The signed hit names the attacker on
// P1. Every source and target passed to a game native belongs to this process.
struct Source {
    nr_enemy::Key key{};std::uintptr_t actor{};std::uint32_t generation{};
};
using Sources=std::array<Source,encounter_join::MaxEnemies>;
inline SRWLOCK sourcesLock=SRWLOCK_INIT;
inline Sources sources{};inline unsigned sourceCount{};inline bool sourcesHost{};
inline std::uint64_t sourcesVersion{},sourcesAt{};
struct PlayerReplay {
    std::uintptr_t attacker{},victim{};std::uint64_t id{};std::uint32_t generation{};
    native_join::native::Handle seat{};
};
inline thread_local PlayerReplay applyingPlayerHit{};
inline bool IsReplayingPlayerHit(std::uintptr_t attacker,std::uint64_t id,std::uint32_t generation,std::uintptr_t localVictim){
    const auto& replay=applyingPlayerHit;
    return replay.attacker&&replay.attacker==attacker&&replay.id==id&&replay.generation==generation&&
        replay.victim==localVictim&&replay.seat==native_join::native::Seat(0)&&native_join::native::Resolve(replay.seat)==localVictim;
}
inline std::atomic<std::uint64_t> playerHitsApplied{},playerHitHealthDrops{},playerHitsRefused{};
inline std::atomic<std::uint64_t> playerHitsDodged{},playerGrabHitsOwned{};
inline std::atomic<std::uint64_t> runnerPhysicalContacts{},runnerMirrorContacts{},runnerProposalsDiscarded{};
inline bool LocalRunnerPair(const nr_enemy::Link& link,const nr_enemy::View& view,std::uint64_t version,std::uint64_t now){
    return !native_join::practiceProfile&&view.key&&infected_archetype::Runner(view.key.spawner)&&
           view.key.run==link.run&&view.key.encounter==link.encounter&&view.paired&&view.peerId&&
           view.alive&&view.peerAlive&&!view.friendly&&link.Fresh(now)&&
           version==scopeVersion.load()&&r97_melee::victimRoots.SupportsLocalRunnerHits(version);
}
enum class RunnerContactRoute {Legacy,Physical,Partner,Copied};
template<class BoundDirectContact,class Copied>
RunnerContactRoute RunnerPlayerContact(const nr_enemy::Link& link,const nr_enemy::View& view,std::uint64_t version,
                                      std::uint64_t now,bool direct,BoundDirectContact boundDirect,Copied copied){
    if(!direct||!LocalRunnerPair(link,view,version,now)||!boundDirect()||version!=scopeVersion.load())
        return RunnerContactRoute::Legacy;
    if(!link.host)return RunnerContactRoute::Physical;
    const bool alreadyPresented=copied();
    if(version!=scopeVersion.load())return RunnerContactRoute::Legacy;
    return alreadyPresented?RunnerContactRoute::Copied:RunnerContactRoute::Partner;
}
inline bool LocalRunnerProposal(const nr_enemy::Hit& hit,const nr_enemy::Link& link,const nr_enemy::View& view,std::uint64_t now){
    const auto version=scopeVersion.load();
    return !link.host&&nr_enemy::Valid(hit)&&hit.received&&now>=hit.received&&now-hit.received<=nr_enemy::HitLifeMs-hit.age&&
           !hit.ranged&&!hit.grab&&hit.attack.cause!=nr_enemy::HitCause::Grab&&
           hit.spawner==view.key.spawner&&hit.occurrence==view.key.occurrence&&
           hit.attack.hostId&&hit.attack.hostId==view.peerId&&hit.attack.guestId==view.key.id&&
           LocalRunnerPair(link,view,version,now)&&version==scopeVersion.load();
}
inline Source SourceOf(const nr_enemy::Key& key,const nr_enemy::Binding& b){return {key,b.actor,b.generation};}
inline void PublishSources(const Sources& next,unsigned n,bool host,std::uint64_t version,std::uint64_t at){
    AcquireSRWLockExclusive(&sourcesLock);
    std::copy_n(next.begin(),n,sources.begin());sourceCount=n;sourcesHost=host;sourcesVersion=version;sourcesAt=at;
    ReleaseSRWLockExclusive(&sourcesLock);
}
inline nr_enemy::Key SourceKey(bool host,std::uintptr_t actor,std::uint64_t id,std::uint32_t generation,std::uint64_t now,bool requireFresh=true){
    nr_enemy::Key key;if(!actor||!id||!generation)return key;
    AcquireSRWLockShared(&sourcesLock);
    if(host==sourcesHost&&sourcesVersion==scopeVersion.load()&&now>=sourcesAt&&(!requireFresh||now-sourcesAt<=nr_enemy::SampleFreshMs))
        for(unsigned i=0;i<sourceCount;++i){const auto& s=sources[i];
            if(s.actor==actor&&s.key.id==id&&s.generation==generation){key=s.key;break;}}
    ReleaseSRWLockShared(&sourcesLock);
    if(key&&book.HasNamedBodies()){
        bool busy{};
        const auto v=book.TryTrialView(key.spawner,key.occurrence,&busy);
        if(busy||v.key!=key||!guest_combat::EnrolledBody(v,actor,id,generation))return {};
    }
    return key;
}
inline bool ControlledSource(std::uintptr_t actor,std::uint64_t id,std::uint32_t generation){
    // Suppress a controlled copy until its actual lease is released. A brief sample lapse
    // cannot give that same NPC permission to dispatch a second hit on the local player.
    const auto key=SourceKey(false,actor,id,generation,GetTickCount64(),false);
    if(!key)return false;
    const auto row=book.TrialView(key.spawner,key.occurrence);
    return row.key==key&&row.paired&&row.alive&&!row.friendly&&worldActive.load();
}
inline nr_enemy::HitAttack HostContactAttack(const nr_enemy::View& view,std::uintptr_t attacker,std::uint32_t generation,
        const r28_victim::Owner& owner,std::uint64_t now,bool ranged,bool stockMelee,r28_grab::Phase nativeGrab){
    using Cause=nr_enemy::HitCause;
    nr_enemy::HitAttack attack{view.key.id,view.peerId,0,0,static_cast<std::uint32_t>(enemy_animation::Micros()),Cause::Other};
    if(ranged)return attack;
    const auto stage=r28_victim::hostStages.At(view.slot,owner,{attack.hostId,attack.guestId},attacker,generation,now);
    // The proxy's actual native held pair also covers bite/drain contacts between VM observations.
    if(nativeGrab!=r28_grab::Phase::None)attack.cause=Cause::Grab;
    else if(stage.cause!=Cause::Other)attack.cause=stage.cause;
    else if(stockMelee)attack.cause=Cause::Ordinary;
    if(stage.cause==attack.cause&&stage.cause!=Cause::Other){
        attack.episode=stage.phase.episode;attack.move=stage.phase.name;
    }
    return attack;
}
inline bool HostHit(const nr_enemy::Key& attacker,std::uintptr_t actor,std::uint32_t generation,float damage,
        const nr_enemy::HitAttack& attack,std::uint64_t now,bool ranged){
    const bool grab=attack.cause==nr_enemy::HitCause::Grab;
    const auto link=channel.Context(now);
    if(!worldActive||!link.host||!link.Fresh(now)||(channel.PeerCapabilities()&nr_enemy::CapKnown)!=nr_enemy::CapKnown||
       !attacker||attacker.run!=link.run||attacker.encounter!=link.encounter||
       !std::isfinite(damage)||damage<=0||damage>nr_enemy::MaxHitAmount||(grab&&ranged)||
       SourceKey(true,actor,attacker.id,generation,now)!=attacker)return false;
    const auto view=book.TrialView(attacker.spawner,attacker.occurrence);
    if(view.key!=attacker||!view.paired||!view.alive||view.friendly||!view.peerAlive||
       attack.hostId!=attacker.id||!attack.guestId||attack.guestId!=view.peerId)return false;
    // Some attacks dispatch fractional damage in several contact events.
    struct Accumulator {nr_enemy::Key key{};std::uint64_t version{},at{};float owed{};nr_enemy::HitAttack attack{};bool ranged{};};
    static std::mutex lock;static std::array<Accumulator,encounter_join::MaxEnemies> amounts{};
    std::lock_guard guard(lock);auto& a=amounts[view.slot];const auto version=scopeVersion.load();
    auto cause=attack;cause.capturedUs=0;
    if(a.key!=attacker||a.version!=version||a.attack!=cause||a.ranged!=ranged||now<a.at||now-a.at>2000)
        a={attacker,version,now,0,cause,ranged};
    a.at=now;a.owed+=damage;
    const float whole=(std::min)(nr_enemy::MaxHitAmount,std::floor(a.owed));
    if(whole<1)return true;
    std::uint64_t hitSerial{};
    if(!channel.QueueHit(attacker.spawner,attacker.occurrence,whole,now,grab,&link,ranged,&hitSerial,attack)){a.owed=0;return false;}
    runner_trace::PlayerContact(1,attacker.id,attacker.spawner,hitSerial,whole,attacker.occurrence,grab,ranged,-1,-1);
    a.owed-=whole;return true;
}
inline bool PlayerHitEligible(const nr_enemy::Hit& hit,const nr_enemy::Link& link,const nr_enemy::View& source,const nr_enemy::Key& ownedKey,std::uint64_t now,float distance){
    return !link.host&&link.Fresh(now)&&nr_enemy::Valid(hit)&&now>=hit.received&&now-hit.received<=nr_enemy::HitLifeMs-hit.age&&
        source.key&&source.key==ownedKey&&source.key.run==link.run&&source.key.encounter==link.encounter&&
        source.key.spawner==hit.spawner&&source.key.occurrence==hit.occurrence&&source.paired&&source.alive&&!source.friendly&&
        source.peerAlive&&(!hit.attack.hostId||(source.key.id==hit.attack.guestId&&source.peerId==hit.attack.hostId))&&
        std::isfinite(distance)&&distance>=0&&(hit.ranged||distance<=2.5f);
}
inline bool PlayerPosition(std::uintptr_t actor,std::array<float,3>& at){
    RootPose root{};if(!enemy_animation::ReadRoot(actor,root))return false;
    std::copy_n(root.position.begin(),at.size(),at.begin());return true;
}
inline r28_victim::Threat NativeDodgeThreat(Game& game,const r28_victim::Owner& owner){
    namespace mem=native_join::native;
    const auto route=channel.Context(game.Tick());
    if(!owner||!worldActive||route.host||!route.Fresh(game.Tick())||owner.scope!=scopeVersion.load())return {};
    std::array<float,3> player{};
    if(!PlayerPosition(owner.body,player))return {};
    Game query{game.context};nr_enemy::Adapter native(base,game.context);
    r28_victim::NativeThreats threats;unsigned nearby{};
    group.ForOwnedBindings([&](const nr_enemy::Key& key,const nr_enemy::Binding& body){
        if(threats.uncertain)return;
        const auto view=book.TrialView(key.spawner,key.occurrence);
        if(view.key!=key||!view.paired||!view.alive||!view.peerAlive||view.friendly)return;
        std::array<float,3> at{};
        if(!PlayerPosition(body.actor,at)){threats.uncertain=true;return;}
        if(std::abs(at[1]-player[1])>2.5f||std::hypot(at[0]-player[0],at[2]-player[2])>3.5f)return;
        const auto identity=guest_combat::Identify(body.actor);
        if(++nearby>8||!view.AdmitsBody(identity.id,identity.handle.slot,identity.handle.generation)||identity.id!=key.id||identity.handle.generation!=body.generation||!identity.Matches(body.actor)){
            threats.uncertain=true;return;
        }
        const auto action=melee_query::Read(query,key.id);
        std::uint64_t target{};
        const bool needsTarget=action.valid&&action.attacker==key.id&&!action.defender&&r97_melee::OrdinaryNpcAttack(action.move);
        const bool targetKnown=!needsTarget||native.Target(body,target);
        threats.Observe({{view.peerId,key.id},body.actor,body.generation,key.spawner,key.occurrence},action,owner.id,target,targetKnown);
    });
    const auto result=threats.Unique();
    if(!result||query.Faulted()||scopeVersion.load()!=owner.scope||!worldActive||!route.Same(channel.Context(game.Tick())))return {};
    const auto playerIdentity=guest_combat::Identify(owner.body),enemy=guest_combat::Identify(result.body);
    nr_enemy::Key held{};
    return playerIdentity.id==owner.id&&playerIdentity.handle==mem::Seat(0)&&playerIdentity.handle.generation==owner.generation&&
        enemy.id==result.source.guest&&enemy.handle.generation==result.generation&&group.Holds(result.spawner,result.ordinal,held)&&
        held.id==enemy.id&&book.TrialView(result.spawner,result.ordinal).peerId==result.source.host?result:r28_victim::Threat{};
}
inline void ObserveVictimDodge(Game& game,const r28_victim::Owner& owner,const melee_query::Reading& player,std::uint64_t now){
    r28_victim::localDodges.ObserveWithNative(owner,player,now,r28_victim::guestStages,[&]{return NativeDodgeThreat(game,owner);});
}
inline bool ChangePlayerContext(void* state,std::uintptr_t actor,bool enter){
    using Enter=void*(__fastcall*)(void*,void*);using Leave=void(__fastcall*)(void*);
    __try{if(enter)reinterpret_cast<Enter>(base+ep::ContextEnter.rva)(state,reinterpret_cast<void*>(actor));
        else reinterpret_cast<Leave>(base+ep::ContextLeave.rva)(state);return true;}
    __except(NR_FREEZE_FILTER(59, r15_context::NativeException(GetExceptionCode()))){return false;}
}
struct PlayerContext {
    alignas(16) std::array<std::uint64_t,8> state{};bool entered{};
    explicit PlayerContext(std::uintptr_t actor):entered(ChangePlayerContext(state.data(),actor,true)){}
    ~PlayerContext(){if(entered)ChangePlayerContext(state.data(),0,false);}
};
template<class Natives> std::int32_t PlayerHealth(Natives& game){
    return static_cast<std::int32_t>(game.Call(ep::PlayerHealthEntry,0,nullptr));
}
template<class Natives> void DamagePlayerFrom(Natives& game,std::uint64_t frame,std::uint64_t amount){
    const std::uint64_t args[2]={frame,amount};
    game.Call(ep::TakeDamageEntry,2,args);
}
// ObjectLocator is a script scratch frame. Only direct identity/lease checks may run
// between obtaining it and the stock player-take-damage call that consumes it.
struct PlayerHealthChange {std::int32_t before{-1},after{-1};};
template<class Natives,class Current,class Damage>
bool ConfirmPlayerDamage(Natives& game,std::uint64_t source,Current current,Damage damage,PlayerHealthChange* measured=nullptr){
    if(game.Faulted()||!current())return false;
    const auto before=PlayerHealth(game);
    if(before<=0||game.Faulted()||!current())return false;
    const auto frame=game.Call(ep::ObjectLocator,1,&source);
    if(!frame||game.Faulted()||!current())return false;
    damage(frame);
    if(game.Faulted()||!current())return false;
    const auto after=PlayerHealth(game);
    if(game.Faulted()||after<0||after>=before||!current())return false;
    if(measured)*measured={before,after};
    return true;
}
template<class Apply> bool SettlePlayerHit(const r28_victim::Verdict& verdict,Apply apply){
    return verdict.decision==r28_victim::Decision::Dodge||verdict.decision==r28_victim::Decision::NativeGrab||apply();
}
inline void TraceVictimDecision(const nr_enemy::Hit& hit,const nr_enemy::View& view,const r28_victim::Verdict& verdict,std::uint64_t now){
    if(!runner_trace::Runner(view.key.id))return;
    const auto age=now>=hit.contactAt?now-hit.contactAt:0;
    runner_trace::Push(runner_trace::Kind::VictimDecision,1u|(verdict.dodge.timed?2u:0u),view.peerId,hit.serial,hit.attack.episode,
        {hit.amount,static_cast<float>(verdict.decision),static_cast<float>(age),static_cast<float>(verdict.dodge.relative),
         static_cast<float>(verdict.cause),static_cast<float>(view.key.occurrence)});
}
inline bool (*refuseSignedPatientContact)(std::uintptr_t,std::uint64_t){};
inline bool ApplyPlayerHit(Game& game,const nr_enemy::Hit& hit,const nr_enemy::Link& link,std::uint64_t now){
    namespace mem=native_join::native;
    const auto view=book.TrialView(hit.spawner,hit.occurrence);
    // P1 can still have a proposal in flight when it receives P2's readiness.
    // Only P2's own collision can injure it once the local rule is active.
    if(LocalRunnerProposal(hit,link,view,now)){++runnerProposalsDiscarded;return true;}
    nr_enemy::Key key;if(!group.Holds(hit.spawner,hit.occurrence,key))return false;
    const auto binding=Resolve(game.context,key);
    const auto self=mem::Seat(0);const auto actor=mem::Resolve(self);std::array<float,3> player{},enemy{};
    if(!binding||!actor||!PlayerPosition(actor,player)||!PlayerPosition(binding.actor,enemy))return false;
    const auto d=std::hypot(enemy[0]-player[0],enemy[2]-player[2]);
    if(!PlayerHitEligible(hit,link,view,key,now,d))return false;
    const auto source=guest_combat::Identify(binding.actor),playerIdentity=guest_combat::Identify(actor);
    const auto version=scopeVersion.load();
    const auto current=[&]{
        const auto tick=game.Tick();const auto route=channel.Context(tick);
        nr_enemy::Key held{};
        return version==scopeVersion.load()&&worldActive.load()&&route.Same(link)&&route.Fresh(tick)&&
            self==mem::Seat(0)&&playerIdentity.handle==self&&playerIdentity.Matches(actor)&&source.id==key.id&&
            source.handle.generation==binding.generation&&source.Matches(binding.actor)&&
            group.Holds(hit.spawner,hit.occurrence,held)&&held==key&&
            PlayerHitEligible(hit,route,book.TrialView(hit.spawner,hit.occurrence),key,tick,d);
    };
    if(!current())return false;
    if(refuseSignedPatientContact&&refuseSignedPatientContact(actor,now))return true;
    const r28_victim::Owner owner{version,playerIdentity.id,actor,self.generation};
    if(hit.attack.cause==nr_enemy::HitCause::Ordinary){
        const auto state=melee_query::Read(game,owner.id);
        if(game.Faulted()||!current())return false;
        ObserveVictimDodge(game,owner,state,now);
    }
    const bool localGrab=!hit.ranged&&hit.attack.cause==nr_enemy::HitCause::Other&&
        r28_grab::OwnsNativeDamage(base,binding.actor,binding.generation,actor,self.generation);
    const auto verdict=r28_victim::Decide(hit,view.slot,owner,{view.peerId,key.id},binding.actor,binding.generation,
        localGrab,r28_victim::guestStages,r28_victim::localDodges);
    const auto damage=[&](std::uint64_t frame){
        struct Restore {PlayerReplay previous{applyingPlayerHit};~Restore(){applyingPlayerHit=previous;}} restore;
        applyingPlayerHit={binding.actor,actor,binding.id,binding.generation,self};
        DamagePlayerFrom(game,frame,static_cast<std::uint64_t>((std::max)(1L,std::lround(hit.amount))));
    };
    PlayerHealthChange health;
    if(!SettlePlayerHit(verdict,[&]{
        PlayerContext scope(actor);
        if(!scope.entered||!ConfirmPlayerDamage(game,key.id,current,damage,&health))return false;
        runner_trace::PlayerContact(2,key.id,key.spawner,hit.serial,hit.amount,key.occurrence,hit.grab,hit.ranged,health.before,health.after);
        if(hit.ranged&&enemy_animation::Family(binding.actor)==2)
            enemy_shots::journal.Add({link,{key.spawner,view.peerId,key.id,key.occurrence},hit.serial,0,0,
                enemy_shots::Player::Guest,"ranged-notice-hp-applied"});
        ++playerHitHealthDrops;++playerHitsApplied;return true;
    }))return false;
    TraceVictimDecision(hit,view,verdict,now);
    if(hit.attack.cause==nr_enemy::HitCause::Ordinary){
        history_log::Keep(history_log::Action,"victim dodge decision",
            "scope now serial episode spawner ordinal host guest player playerGeneration enemyGeneration contactAt timed contactBeforeObservation deltaMs verdict",
            {version,now,hit.serial,hit.attack.episode,key.spawner,key.occurrence,view.peerId,key.id,owner.id,owner.generation,
             binding.generation,hit.contactAt,verdict.dodge.timed,verdict.dodge.relative<0,std::abs(verdict.dodge.relative),verdict.decision});
    }
    if(verdict.decision==r28_victim::Decision::Dodge)++playerHitsDodged;
    if(verdict.decision==r28_victim::Decision::NativeGrab)++playerGrabHitsOwned;
    return true;
}
inline void LandPlayerHits(Game& game,const nr_enemy::Link& link,std::uint64_t now){
    if(link.host||!link.Fresh(now)||(channel.PeerCapabilities()&nr_enemy::CapKnown)!=nr_enemy::CapKnown)return;
    std::array<nr_enemy::Hit,32> hits{};
    const auto version=scopeVersion.load(),nowUs=enemy_animation::Micros();
    const auto n=channel.DrainReadyHits(hits,4,[&](nr_enemy::Hit& hit){return r28_victim::Ready(hit,version,now,nowUs);});
    for(unsigned i=0;i<n;++i)if(!ApplyPlayerHit(game,hits[i],link,now))++playerHitsRefused;
}
