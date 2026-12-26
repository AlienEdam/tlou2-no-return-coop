// Included in standalone::guest_combat. All world calls run on the script thread.
inline hits::HostResolver hostResolver;
inline hits::RelocatedShots relocatedShots;
inline void RetainMeasuredGunBody(const hits::Event& event,const nr_enemy::View& row,std::uintptr_t address){
    if((event.cause!=hits::Cause::MeasuredBullet&&!hits::HasMeasuredImpact(event))||!enemy_wounds::Epoch())return;
    const auto epoch=enemies::scopeVersion.load();
    const auto link=enemies::CurrentLink();
    if(link.Fresh(GetTickCount64())&&enemies::book.TrialView(event.target.spawner,event.target.occurrence).key==row.key)
        enemy_wounds::BindMeasuredObserver(enemy_wounds::pins,event,row,link,address,epoch);
}
inline bool LookupHitBody(void* context,const nr_enemy::View& row,std::uint64_t id,Actor& actor,std::uintptr_t& address){
    const auto fresh=nr_enemy::Adapter(enemies::base,context).IdentityBinding(id);
    address=fresh.actor;actor=Identify(address);
    return fresh&&actor.id==id&&actor.handle.generation==fresh.generation&&row.AdmitsBody(id,actor.handle.slot,fresh.generation)&&actor.Matches(address);
}
inline bool PriorHandleCurrentOrVacant(const hits::Stamp& prior,const Actor& current){
    if(prior.entry==current.handle.slot)return prior.generation==current.handle.generation;
    std::uintptr_t occupant{};
    return native::Read(prior.entry+8,occupant)&&!occupant;
}
inline void ServiceRelocatedShot(void* context,hits::Scope scope,std::uint64_t now){
    const auto pending=relocatedShots.Next(scope);if(!pending)return;
    const auto& shot=*pending;
    const auto row=enemies::book.TrialView(shot.target.spawner,shot.target.occurrence);
    if((row.key&&(row.key.book!=shot.original.book||row.key.id!=shot.target.hostId||row.killed||
        (row.paired&&row.peerId!=shot.target.guestId)||
        (row.observedHostGeneration&&row.observedHostGeneration!=shot.original.generation)))||
       (row.reportedShot&&row.reportedShot!=shot.serial)){
        relocatedShots.Finish(shot);return;
    }
    if(!shot.SameLife(row)||row.reportedShot!=shot.serial)return;
    Actor victim{};std::uintptr_t body{},component{};float hp{};
    if(!LookupHitBody(context,row,row.key.id,victim,body)||!PriorHandleCurrentOrVacant(shot.original,victim)||
       !enemy_animation::Family(body)||!ReadHealth(native::game,victim,body,0,component,hp)||
       practice::Exact(victim.id,component))return;
    const hits::Stamp fresh{row.key.book,victim.handle.generation,victim.handle.slot,component};
    enemies::Game game{context};
    const bool human=enemy_animation::Family(body)==2;
    const auto maySettle=[&]{
        if(native_join::practiceProfile.load())return false;
        if(game.PeerDeathState(victim.id)==encounter_join::PeerDeath::Ready)return true;
        return human&&terminal_finisher::probePhysical&&
            terminal_finisher::probePhysical(body,victim.id,nullptr)==terminal_finisher::Physical::Target;
    };
    const bool ready=maySettle();
    if(!ready&&human)terminal_finisher::journal.Record(terminal_finisher::Identity(scope,shot.target,row),
        terminal_finisher::Note::RoleHold,now,&shot.contact,true);
    if(!shot.CanSettle(row,fresh,hp,ready))return;
    // Query native life separately. A local lethal hit or a new paired action owns its normal path.
    const auto life=game.ReadEnemyLife(victim.id);
    const auto link=enemies::CurrentLink();
    if(game.Faulted()||!life.alive||life.killed||!link.host||!link.Fresh(now)||Scope(link)!=scope||
       !enemies::worldActive||!native_join::shared.actorAllowed||
       !ReadHealth(native::game,victim,body,component,component,hp))return;
    if(human){
        const auto live=enemies::book.TrialView(shot.target.spawner,shot.target.occurrence);
        const auto settled=terminal_finisher::ReserveRelocatedHuman(enemies::book,shot,live,{fresh,body},hp,
            maySettle()&&victim.Matches(body)&&enemy_animation::Family(body)==2,
            PriorHandleCurrentOrVacant(shot.original,victim),now);
        if(settled!=hits::Result::Retry)relocatedShots.Finish(shot);
        return;
    }
    if(shot.Credit(enemies::book,row,fresh,hp,true,now))
        relocatedShots.Finish(shot);
}
inline bool MakeBulletLocator(void* frame,float* position){
    using Init=void*(__fastcall*)(void*);
    using Set=void*(__fastcall*)(void*,void*);
    __try{
        reinterpret_cast<Init>(native::game+nr_feedback::pins::LocatorInit.rva)(frame);
        reinterpret_cast<Set>(native::game+nr_feedback::pins::LocatorSet.rva)(frame,position);
        return true;
    }__except(NR_FREEZE_FILTER(73, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline std::atomic<unsigned long long> finishCalls{},hostDeaths{},finishReachWaits{},healthOnlyWrites{},healthOnlyReceipts{},healthOnlySettledReceipts{};

// Older signed player hits have no guest HP pair. Their own native host debit must be observed.
inline bool ConfirmAppliedPlayerDebit(const hits::Event& e,const nr_enemy::View& row,std::uint32_t generation,
                                     std::uint64_t received,std::uint64_t now,float before,float after){
    const float amount=hits::DebitAmount(e);
    if((e.cause!=hits::Cause::HealthOnly&&e.cause!=hits::Cause::Bullet)||!std::isfinite(before)||before<=0.f||
       after!=0.f||!std::isfinite(amount)||amount<before||row.key.id!=e.target.hostId||row.key.run!=e.scope.run||
       row.key.encounter!=e.scope.encounter||row.key.spawner!=e.target.spawner||row.key.occurrence!=e.target.occurrence)return false;
    return enemies::book.NotePlayerLethal(row,e.scope.hostBoot,e.scope.guestBoot,e.target.guestId,
        {e.serial,received,generation,e.cause==hits::Cause::Bullet,false},now);
}

struct NativeHost;
using TerminalGuestDispatch=hits::ShotOutcome(*)(NativeHost&,const hits::Event&,const hits::Observation&,hits::ShotPrecondition&);
inline TerminalGuestDispatch terminalGuestDispatch{};
struct NativeHost {
    void* context{};
    nr_enemy::View row{};
    Actor victim{};
    std::uintptr_t address{};
    encounter_join::EnemyReading reading{};
    hits::Observation lastObservation{};
    hits::BulletApplication bulletApplication{};
    hits::MeleeApplication meleeApplication{};
    hits::Source issuedSource{};
    const char* bulletWaitReason{};
    bool heldByPairedAction{}; // This killing shot passed every other check.
    std::uint64_t receivedAt{};
    bool BindMelee(const hits::Event& e,Actor& actor,std::uintptr_t& body)const{
        return originalHealth&&LookupHitBody(context,row,e.target.hostId,actor,body)&&!practice::Exact(actor.id);
    }
    bool Stable(const hits::Event& e,const hits::Observation& o,unsigned entered)const{
        const auto live=enemies::book.TrialView(e.target.spawner,e.target.occurrence);
        if(!Current(e)||live.key!=row.key||!live.paired||!live.alive||live.friendly||live.peerId!=e.target.guestId||
           live.slot!=o.slot||o.slot>=hostWrites.size()||!victim.Matches(address)||
           !live.AdmitsBody(victim.id,victim.handle.slot,victim.handle.generation)||
           (live.observedHostGeneration&&live.observedHostGeneration!=victim.handle.generation))return false;
        const auto& writes=hostWrites[o.slot];
        return writes.component.load()==o.victim.component&&writes.other.load()==o.otherDebits&&writes.ours.load()==o.ownDebits+entered;
    }
    bool Outside(const hits::Event& e)const{
        return paired_hit::Melee(e)&&paired_hit::PairedFloor(address,paired_hit::Owner::Guest,paired_hit::Finishing(e)).outside;
    }
    bool ProtectMelee(const hits::Event& e)const{
        if(!row.observedHostGeneration)enemies::book.ObserveHostGeneration(row,victim.handle.generation,GetTickCount64());
        return enemies::book.ProtectGuestMelee(row,e.scope.hostBoot,e.scope.guestBoot,e.target.guestId,
                                               victim.handle.generation,e.serial,GetTickCount64());
    }
    bool MeleeDebit(std::uintptr_t pool,float loss)const{
        ObserveHostDebit(pool);
        return InvokeWoundDebit(originalHealth,reinterpret_cast<void*>(pool),loss);
    }
    void NoteLethal(const hits::Event& e,bool bullet=false,bool finisher=false)const{
        enemies::book.NotePlayerLethal(row,e.scope.hostBoot,e.scope.guestBoot,e.target.guestId,
            {e.serial,receivedAt,victim.handle.generation,bullet,finisher},GetTickCount64());
    }
    struct HealthWorld {
        using Game=enemies::Game;
        static auto Row(const hits::Target& t){return enemies::book.TrialView(t.spawner,t.occurrence);}
        static auto Link(){return enemies::CurrentLink();}
        static auto Now(){return GetTickCount64();}
    };
    template<class World=HealthWorld>
    void ReadAppliedDebit(const hits::Event& e,std::uintptr_t component,float before)const{
        if(before<=0.f||CurrentFailure<World>(e)!=hits::ShotPrecondition::None)return;
        std::uintptr_t observed{};float after{};
        if(!ReadHealth(native::game,victim,address,component,observed,after)||observed!=component)return;
        const auto& writes=hostWrites[row.slot];
        if(!row.friendly&&after==0.f&&lastObservation.victim.component==component&&writes.component.load()==component&&
           writes.ours.load()>lastObservation.ownDebits&&writes.other.load()==lastObservation.otherDebits)
            scoreboard::ledger.Enemy({e.scope.hostBoot,e.scope.guestBoot,e.scope.run,e.scope.encounter},
                {e.target.spawner,e.target.hostId,e.target.occurrence},scoreboard::Seat::Guest,false);
        if(after>0.f&&after<before&&!native_join::practiceProfile.load()&&
           lastObservation.victim.component==component&&writes.component.load()==component&&
           writes.ours.load()>lastObservation.ownDebits&&writes.other.load()==lastObservation.otherDebits)
            enemies::book.NoteGuestDamage(row,e.scope.hostBoot,e.scope.guestBoot,e.target.guestId,victim.handle.generation,
                                          before,after,GetTickCount64(),e.serial);
        else
            ConfirmAppliedPlayerDebit(e,row,victim.handle.generation,receivedAt,GetTickCount64(),before,after);
    }
    template<class World=HealthWorld>
    hits::ShotPrecondition CurrentFailure(const hits::Event& hit)const{
        using P=hits::ShotPrecondition;
        const auto l=World::Link();
        if(!context)return P::Context;
        if(!l.host)return P::HostSeat;
        if(!l.Fresh(World::Now()))return P::LinkFresh;
        if(Scope(l)!=hit.scope)return P::Scope;
        if(!enemies::worldActive.load())return P::World;
        if(!native_join::shared.actorAllowed)return P::ActorAllowed;
        return P::None;
    }
    bool Current(const hits::Event& hit)const{return CurrentFailure(hit)==hits::ShotPrecondition::None;}
    static bool Recycled(const hits::Stamp& prior,std::uint64_t expected){
        std::uintptr_t current{};unsigned generation{};std::uint64_t id{};
        return native::Read(prior.entry+8,current)&&current&&native::Read(current+0x94,generation)&&
               native::Read(current+0xc0,id)&&(generation!=prior.generation||id!=expected);
    }
    static hits::Health PriorState(const hits::Progress& p,std::uint64_t id,bool confirmedDead){
        if(!p.victim)return hits::Health::Wait;
        if(Recycled(p.victim,id))return hits::Health::Refused;
        return p.issued&&confirmedDead?hits::Health::Killed:hits::Health::Wait;
    }
    hits::Observation Inspect(const hits::Event& e,hits::Progress& p){
        receivedAt=p.service.received;
        lastObservation=Read(e,p);
        if(e.cause==hits::Cause::Bullet){
            using H=hits::Health;
            const auto state=lastObservation.state;
            const bool observingIssued=p.issued&&(state==H::Alive||state==H::Killed||
                (p.returnedLethalLinked&&state==H::MirroredGuestKill));
            const bool observingGuestDeath=hits::HasMeasuredImpact(e)&&(state==H::GuestReportedZero||state==H::MirroredGuestKill);
            const bool liveTerminal=!p.issued&&state==H::Alive&&hits::TerminalImpact(e);
            if(observingIssued||observingGuestDeath||liveTerminal)
                lastObservation.mirroredGuestShot=enemies::book.MirroredGuestShot(row,e.target.guestId);
        }else if((e.cause==hits::Cause::SwitchbladeFinishHealth||p.bullet.terminalDispatched)&&lastObservation.state==hits::Health::MirroredGuestKill){
            lastObservation.mirroredGuestShot=enemies::book.MirroredGuestShot(row,e.target.guestId);
        }
        return lastObservation;
    }
    std::optional<hits::Result> AdmitFinisher(const hits::Event& e,hits::Progress& p){
        if(!Current(e))return hits::Result::Retry;
        if(native_join::practiceProfile.load())return {};
        row=enemies::book.TrialView(e.target.spawner,e.target.occurrence);
        const bool found=!row.killed&&LookupHitBody(context,row,e.target.hostId,victim,address);
        if(!row.killed&&!found){
            if(e.finisher)return hits::Result::Retry;
            return {};
        }
        if((paired_hit::Enabled()&&p.knifeReadbackOnly)||(found&&Outside(e)))return hits::Result::Retry;
        if(found&&!terminal_finisher::SupportedVictim(enemy_animation::Family(address),practice::Exact(victim.id),row.friendly))return {};
        const auto observe=[&](terminal_finisher::Binding& b,float& hp){
            std::uintptr_t component{};
            if(found&&!Outside(e)&&ReadHealth(native::game,victim,address,0,component,hp)&&!practice::Exact(victim.id,component))
                b={{row.key.book,victim.handle.generation,victim.handle.slot,component},address};
        };
        const auto now=GetTickCount64();
        auto result=e.finisher?terminal_finisher::Admit(enemies::book,e,p,row,now,observe):
            terminal_finisher::AdmitPair(enemies::book,e,p,row,now,observe,[&](const auto& b){
                return terminal_finisher::probePhysical?terminal_finisher::probePhysical(b.body,e.target.hostId,nullptr):
                    terminal_finisher::Physical::Unavailable;
            });
        if(result==hits::Result::Applied&&!row.killed){
            enemies::Game world{context};
            enemies::book.AfterStandaloneFrame(world,encounter_join::VmCallSite,1);
        }
        return result;
    }
    hits::Observation Read(const hits::Event& e,hits::Progress& p){
        using H=hits::Health;
        const auto wait=[&](const char* gate){p.receipt.attempt.fault=gate;return hits::Observation{};};
        p.receipt.attempt.fault=nullptr;
        if(const auto why=CurrentFailure(e);why!=hits::ShotPrecondition::None)
            return wait(hits::ShotPreconditionNames[static_cast<unsigned>(why)]);
        row=enemies::book.TrialView(e.target.spawner,e.target.occurrence);
        if(!row.key)return wait("no roster row");
        if(!row.sampled)return wait("roster unsampled");
        if(!row.paired&&!p.issued)return wait("target unpaired");
        const auto wrongRoster=[&](const char* reason){return hits::Observation{H::Refused,{},0,0,0,0,{},
            hits::Measured(e.cause)?reason:"different enemy or roster generation"};};
        if(row.key.id!=e.target.hostId)return wrongRoster("host entity differs from signed target");
        if(row.key.run!=e.scope.run)return wrongRoster("roster run differs from signed hit");
        if(row.key.encounter!=e.scope.encounter)return wrongRoster("roster encounter differs from signed hit");
        if(row.paired&&row.peerId!=e.target.guestId)return wrongRoster("guest entity differs from signed target");
        if(row.friendly)return wrongRoster("target is friendly");
        if(row.slot>=hostWrites.size())return wrongRoster("target is outside the host health ledger");
        if(p.victim&&p.victim.book!=row.key.book)return wrongRoster("victim roster generation changed");
        p.receipt.guestDeathReported|=row.guestDeathReported;
        const bool issuedKillReceipt=p.returnedLethalLinked&&row.reportedShot==e.serial;
        const bool acceptsReportedHealth=hits::HealthWrite(e.cause)||issuedKillReceipt||(!p.issued&&hits::HasMeasuredImpact(e));
        const bool pendingImpact=!p.issued&&hits::TerminalImpact(e);
        if((e.cause==hits::Cause::Finisher||acceptsReportedHealth)&&row.killed&&enemies::book.MirroredGuestKill(row,e.target.guestId)){
            // A retired body can supply only its original roster's numbered death receipt.
            // Other hit types still need the live actor-generation check.
            if(!pendingImpact&&p.victim&&Recycled(p.victim,e.target.hostId))return {H::Refused,{},0,0,0,0,{},"retired roster actor was recycled"};
            return {H::MirroredGuestKill};
        }
        if(pendingImpact&&row.killed)return {H::Refused,{},0,0,0,0,{},"host confirmed another death"};
        if(pendingImpact&&p.bullet.confirmationOnly)return wait("waiting for numbered confirmation");
        auto& watch=hostWrites[row.slot];
        const auto prior=PriorState(p,e.target.hostId,row.killed);
        if(prior!=H::Wait){
            if(pendingImpact&&prior==H::Refused)
                return {H::TerminalUnconfirmed,{},0,0,0,0,{},"original actor binding retired"};
            return {prior,p.victim,row.slot,0.f,watch.other.load(),watch.ours.load(),{},prior==H::Refused?"original actor stamp recycled":nullptr};
        }
        enemies::Game game{context};
        const auto currentBody=[&]{
            if(!row.enrolledHandle)return true;
            const auto live=game.MeleeBinding(row.key.id,0);
            return row.AdmitsBody(row.key.id,live.slot,live.generation);
        };
        if(!currentBody())return {};
        // A dying process can lose its locator or AI components before it
        // leaves the alive list. Its native kill flag is a separate query.
        if(p.issued){
            const bool killed=game.Call(encounter_join_pin::NpcKilled,1,&row.key.id)!=0;
            if(game.Faulted())return wait("kill query fault");
            if(killed&&!currentBody())return wait("killed body changed");
            if(killed)return {H::Killed,p.victim,row.slot,0.f,watch.other.load(),watch.ours.load()};
        }
        reading=game.ReadEnemy(row.key.id);
        if(game.Faulted())return wait("enemy query fault");
        if(!currentBody())return wait("enemy body changed");
        if(reading.killed){
            if(pendingImpact)return {H::TerminalUnconfirmed,{},0,0,0,0,{},"native death preceded numbered confirmation"};
            if(!p.issued&&acceptsReportedHealth&&row.guestDeathReported&&!row.killed)return wait("death report pending");
            if(!p.issued)return {H::Refused,{},0,0,0,0,{},"native enemy reported killed before issue"};
            return {H::Killed,p.victim,row.slot,0.f,watch.other.load(),watch.ours.load()};
        }
        if(!reading.alive)return wait("native actor not alive");
        if(!p.issued&&!row.alive)return wait("roster not alive");
        if(p.victim&&!pendingImpact){address=native::Resolve({p.victim.entry,p.victim.generation});victim=Identify(address);}
        else if(!LookupHitBody(context,row,row.key.id,victim,address))return wait("body lookup failed");
        std::uintptr_t component{};float hp{};
        if(victim.id!=row.key.id)return wait("victim identity unavailable");
        if(!row.AdmitsBody(victim.id,victim.handle.slot,victim.handle.generation))return wait("victim body not admitted");
        if(!ReadHealth(native::game,victim,address,0,component,hp))return wait("health unreadable");
        if(e.cause==hits::Cause::SwitchbladeFinishHealth&&!InfectedHealthTarget(native::game,address))return {H::Refused,{},0,0,0,0,{},"switchblade target is not a live infected"};
        if((e.cause==hits::Cause::Finisher||hits::HealthWrite(e.cause))&&practice::Exact(victim.id,component))return {H::Refused,{},0,0,0,0,{},"practice owns the health component"};
        const hits::Stamp stamp{row.key.book,victim.handle.generation,victim.handle.slot,component};
        // A numbered death can arrive while the already-returned shot still has
        // its original binding. The two independent witnesses may join immediately.
        const bool changed=p.victim&&p.victim!=stamp;
        if(playback_options::grabKillRelay.load()&&p.issued&&hits::TerminalImpact(e)&&
           (changed||row.reportedShot==e.serial)&&!native_join::practiceProfile.load()&&
           InfectedHealthTarget(native::game,address)&&!practice::Exact(victim.id,component)){
            const auto now=GetTickCount64();
            if(changed&&!p.returnedLethalLinked)
                terminal_finisher::journal.StampChange(terminal_finisher::Identity(e.scope,e.target,row),e,p.victim,stamp,now,true);
            const auto other=watch.other.load(),own=watch.ours.load();
            if(p.bullet.terminalDispatched&&p.bullet.terminalReturned&&!p.bullet.withheld&&p.bullet.readHealth&&
               p.bullet.after==p.before&&hp==p.before&&other==p.otherBefore&&own==p.oursBefore&&
               lethal_contacts::RetainReturnedContact(row.slot,{e.scope,e.target,p.victim},stamp,e.serial,hp,other,own)&&
               hits::LinkReturnedLethal(enemies::book,e,p,row,stamp,hp,other,own,now)){
                watch.component.store(component,std::memory_order_release);
                p.returnedLethalLinked=true;
                return wait("linked lethal readback");
            }
        }
        if(changed){
            const bool human=enemy_animation::Family(address)==2;
            if(human&&pendingImpact)terminal_finisher::journal.StampChange(terminal_finisher::Identity(e.scope,e.target,row),
                e,p.victim,stamp,GetTickCount64());
            if(pendingImpact&&hp>0&&PriorHandleCurrentOrVacant(p.victim,victim)&&
               terminal_finisher::SupportedVictim(enemy_animation::Family(address),practice::Exact(victim.id,component),row.friendly))
                relocatedShots.Remember(e,p,row,stamp);
            return {pendingImpact?H::TerminalUnconfirmed:H::Refused,{},0,0,0,0,{},"original actor or health binding changed"};
        }
        if(finisher_presentation::stageFirst&&!p.issued&&!e.finisher&&e.cause==hits::Cause::MeasuredMelee&&
           e.health.Valid()&&e.health.after==0.f&&hp>0.f&&e.amount>=hp&&enemy_animation::Family(address)==2){
            const auto now=GetTickCount64();
            const auto stage=r97_melee::playerDodges.PendingPlayerStage(enemies::scopeVersion.load(),now);
            if(stage&&stage->performers&&!stage->performers->player.role&&
               finisher_presentation::ledger.BeforeMeasuredDebit({e.scope,e.target,stamp.book,stamp.generation},
                   stage->serial,p.service.received,now))
                return wait("melee stage pending");
        }
        RetainMeasuredGunBody(e,row,address);
        watch.component.store(component,std::memory_order_release);
        if(hp==0){
            if((e.cause==hits::Cause::Bullet||e.cause==hits::Cause::WeaponMelee)&&p.issued)
                return {H::Alive,stamp,row.slot,0.f,watch.other.load(),watch.ours.load()};
            if(!acceptsReportedHealth||(!p.issued&&!row.guestDeathReported))return wait("unconfirmed zero health");
            return {row.guestDeathReported?H::GuestReportedZero:H::Alive,stamp,row.slot,0.f,watch.other.load(),watch.ours.load()};
        }
        return {H::Alive,stamp,row.slot,hp,watch.other.load(),watch.ours.load()};
    }
    template<class World=HealthWorld>
    bool Issue(const hits::Event& e,const hits::Observation& obs,unsigned amount,hits::ShotRoute route,hits::ShotPrecondition& why){
        limb_record::ScopedCapture watch{};
        if(limb_record::enabled.load()&&clicker_reaction::Bullet(e.cause)){
            const auto& v=obs.victim;
            watch.Bind(limb_record::Contact(e.scope,e.target,true,false,{v.entry,e.target.hostId,v.generation},0,e.serial,
                e.bullet.weapon?e.bullet.weapon:e.hostContact.weapon,e.bullet.contact.joint?e.bullet.contact.joint:e.blow.joint,0),
                address,0,v.component,{},&enemy_animation::Family);
        }
        bulletWaitReason=nullptr;heldByPairedAction=false;
        const bool entered=IssueBound<World>(e,obs,amount,route,why);
        // Only the dog's own hold delays this killing shot. End that hold.
        if(!entered&&heldByPairedAction&&dog::Recipe(e.target.spawner)&&!Outside(e))
            NoteDogShot(e,victim.id,obs.victim);
        watch.End(entered);
        return entered;
    }
    template<class World>
    bool IssueBound(const hits::Event& e,const hits::Observation& obs,unsigned amount,hits::ShotRoute route,hits::ShotPrecondition& why){
        struct WoundScope {
            clicker_reaction::Sample sample{};clicker_reaction::Sample* prior{clicker_reaction::observing.Get()};
            const hits::Event& event;Actor actor{};
            WoundScope(const hits::Event& e,Actor a,std::uintptr_t body):event(e),actor(a){
                if(e.health.Valid()&&(clicker_reaction::Eligible(e.target.spawner,e.health.after>0.f&&clicker_reaction::Bullet(e.cause))||(melee_trace::memory.load()&&enemy_animation::Family(body)==1))&&a.Matches(body)){
                    sample.body=body;sample.fiber=reinterpret_cast<std::uintptr_t>(GetCurrentFiber());
                }
                clicker_reaction::observing.Set(sample.body?&sample:nullptr);
            }
            ~WoundScope(){
                clicker_reaction::observing.Set(prior);
                if(sample.body&&melee_trace::memory.load())wound_observation::journal.Record({event.scope,event.target,event.serial},
                    sample.body,actor.handle.slot,actor.handle.generation,sample,GetTickCount64());
                const bool survivingBullet=event.health.Valid()&&event.health.after>0.f&&clicker_reaction::Bullet(event.cause);
                if(sample.body&&clicker_reaction::Eligible(event.target.spawner,survivingBullet))clicker_reaction::ledger.Wound({event.scope,event.target,event.serial},true,actor.handle.slot,
                    actor.handle.generation,sample.body,sample,event.bullet.world?event.bullet.world->zone:UINT32_MAX,GetTickCount64(),survivingBullet,
                    !infected_archetype::Clicker(event.target.spawner),false,wd::BulletInput(event.bullet,event.amount));
            }
        } witness(e,victim,address);
        const auto issueLethal=[&]{
            if(!terminalGuestDispatch){why=hits::ShotPrecondition::Dispatcher;return false;}
            return hits::IssuedShot(terminalGuestDispatch(*this,e,obs,why),bulletApplication);
        };
        const auto countFallback=[&]{
            if(route!=hits::ShotRoute::Ordinary&&route!=hits::ShotRoute::Lethal)
                ++lethal_contacts::shotFallback[static_cast<unsigned>(route)];
        };
        if(hits::HealthWrite(e.cause)){
            // This event has no reaction descriptor. Set only this object's HP.
            // The independent death message still waits for the receiver's paired move.
            const auto target=World::Row(e.target);
            std::uintptr_t component{};float currentHp{};
            if(CurrentFailure<World>(e)!=hits::ShotPrecondition::None||target.key!=row.key||!target.paired||target.peerId!=e.target.guestId||!target.alive||target.friendly||
               !target.AdmitsBody(victim.id,victim.handle.slot,victim.handle.generation)||
               !ReadHealth(native::game,victim,address,obs.victim.component,component,currentHp)||currentHp!=obs.health||
               practice::Exact(victim.id,component))return false;
            typename World::Game health{context};
            if(e.cause==hits::Cause::SwitchbladeFinishHealth&&!InfectedHealthTarget(native::game,address))return false;
            if(Outside(e))return false;
            const auto scope=enemies::scopeVersion.load(),now=GetTickCount64();
            if(route!=hits::ShotRoute::Lethal&&hits::Measured(e.cause)&&e.health.Valid()&&e.health.after==0.f&&e.amount>=currentHp&&currentHp>0.f)
                NoteLethal(e,e.cause==hits::Cause::MeasuredBullet);
            if(e.health.after==0.f&&r97_melee::playerDodges.SupportsDebitFinishers(scope)&&InfectedHealthTarget(native::game,address))
                infected_finisher_order::observer.ReserveDebit(scope,now,row,victim,e,currentHp);
            if(!infected_finisher_order::observer.AllowsHealthWrite(scope,now,row,victim,e,currentHp,
                [&]{const auto state=health.PeerDeathState(victim.id);
                    heldByPairedAction=state==encounter_join::PeerDeath::Paired&&clicker_reaction::Bullet(e.cause);
                    return state==encounter_join::PeerDeath::Ready;}))return false;
            if(route==hits::ShotRoute::Lethal)return issueLethal();
            countFallback();
            const int traceSubject=melee_trace::Subject(address);if(traceSubject>=0)melee_trace::bodies[traceSubject].component=component;
            const ScopedDebit replay(component);
            if(Outside(e))return false;
            health.SetHealth(victim.id,(std::max)(0.f,currentHp-e.amount));
            if(!health.Faulted()){
                ReadAppliedDebit<World>(e,component,currentHp);
                if(e.cause==hits::Cause::MeasuredMelee||e.cause==hits::Cause::SwitchbladeFinishHealth)
                    rendered_stage::journal.Debit(e.scope,e.target,e.serial,0,0,0,GetTickCount64(),true);
                lethal_timing::history.DebitEvent(lethal_timing::Event::HealthWrite,e,GetTickCount64(),victim.handle.generation);
                ++hostWrites[row.slot].ours;
                if(e.cause==hits::Cause::MeasuredBullet&&e.health.after==0.f)
                    NoteBullet(row.key,e.target.guestId,e.serial,GetTickCount64(),encounter_join::BulletPhase::HostApplied);
            }
            ++healthOnlyWrites;
            // A native may have entered before a fault. Its measured readback determines the receipt.
            return true;
        }
        const bool worldShot=e.cause==hits::Cause::Bullet&&e.bullet.world.has_value();
        const bool needsSource=!worldShot||e.bullet.world->kind!=0;
        const auto seat=native::Seat(1);const auto sourcePtr=native::Resolve(seat);const auto source=Identify(sourcePtr);
        bulletWaitReason="partner or victim unavailable";
        if((needsSource&&(!source.id||source.id==victim.id))||
           (!reading.located&&e.cause!=hits::Cause::Bullet&&e.cause!=hits::Cause::WeaponMelee))return false;
        alignas(16) const std::array<float,4> point{reading.x,reading.y,reading.z,1.f};
        if(!worldShot&&e.cause!=hits::Cause::WeaponMelee)
            for(const auto x:point)if(!std::isfinite(x)||std::abs(x)>100000.f)return false;
        const auto current=[&]{
            const auto target=enemies::book.TrialView(e.target.spawner,e.target.occurrence);
            std::uintptr_t component{};
            return Current(e)&&!Outside(e)&&target.key==row.key&&target.paired&&target.peerId==e.target.guestId&&target.alive&&!target.friendly&&
                (!needsSource||(animation::OwnedEncounterPartner(seat,sourcePtr,e.scope.run)&&source.Matches(sourcePtr)))&&victim.Matches(address)&&
                native::Read(address+0x610,component)&&component==obs.victim.component;
        };
        if(!current())return false;
        // A lethal health report and a separately confirmed guest death may arrive
        // in either order. Both defer to this PC's current paired action.
        const float requested=e.cause==hits::Cause::WeaponMelee||worldShot?hits::DebitAmount(e):static_cast<float>(amount);
        const bool terminal=e.cause==hits::Cause::Finisher||
            (requested>=obs.health&&!practice::Exact(victim.id,obs.victim.component));
        enemies::Game game{context};
        if(terminal){
            const auto state=game.PeerDeathState(victim.id);
            if(state!=encounter_join::PeerDeath::Ready){
                if(state==encounter_join::PeerDeath::Paired&&hits::TerminalImpact(e)&&
                   !native_join::practiceProfile.load()&&terminal_finisher::SupportedVictim(enemy_animation::Family(address),practice::Exact(victim.id,obs.victim.component),row.friendly)){
                    std::uintptr_t component{};float hp{};
                    if(ReadHealth(native::game,victim,address,obs.victim.component,component,hp)&&current())
                        hits::RecordPairedLethalShot(enemies::book,e,row,obs.victim,hp,receivedAt,GetTickCount64());
                }
                heldByPairedAction=state==encounter_join::PeerDeath::Paired&&clicker_reaction::Bullet(e.cause);
                bulletWaitReason="waiting for local paired action";return false;
            }
        }
        issuedSource={source.handle.slot,source.handle.generation,source.id};
        // Leave the receipt pending until the immortal runner has refilled enough to measure this hit.
        if(practice::Exact(victim.id,obs.victim.component)&&obs.health<2.f)return false;
        std::uint64_t out[2]{};
        if(e.cause==hits::Cause::Finisher){
            if(practice::Exact(victim.id,obs.victim.component))return false;
            native_join::Body body{};
            if(!animation::ReadWorldBody(sourcePtr,body)||!native_join::ValidBody(body))return false;
            if(!HostReach::Within(body,{point[0],point[1],point[2]})&&!hostReach.Verified(e,obs,seat,GetTickCount64())){
                ++finishReachWaits;return false;
            }
            if(!current()||!enemies::book.ReserveHostHitDeath(row,e.target.guestId,GetTickCount64()))return false;
            NoteLethal(e,false,true);
            const std::uint64_t args[]{victim.id,0,0,0,1};
            const ScopedDebit replay(obs.victim.component);
            if(Invoke(reinterpret_cast<Native>(native::game+encounter_join_pin::NpcDie.rva),context,out,5,args))++hostWrites[row.slot].ours;
            ++dispatches;++finishCalls;return true;
        }
        if(e.cause==hits::Cause::Opening){
            native_join::Body body{};
            if(!animation::ReadWorldBody(sourcePtr,body)||!native_join::ValidBody(body)||
               !HostReach::Within(body,{point[0],point[1],point[2]})||!current())return false;
        }
        if(e.cause==hits::Cause::WeaponMelee||worldShot){
            const bool reactionOnly=worldShot&&hits::TerminalImpact(e)&&obs.mirroredGuestShot==e.serial;
            const auto hp=obs.victim.component;
            if(practice::Exact(victim.id,hp))return false;
            if(route==hits::ShotRoute::Lethal&&!reactionOnly)return issueLethal();
            bulletWaitReason="weapon response or exact damage reservation unavailable";
            const auto methods=WeaponMethods(native::game,address);
            const auto bound=[&]{return current()&&WeaponMethods(native::game,address)==methods&&
                (!reactionOnly||enemies::book.MirroredGuestShot(row,e.target.guestId)==e.serial);};
            const auto reserve=[&]{
                std::uintptr_t component{};float health{};
                if(!ReadHealth(native::game,victim,address,hp,component,health)||health!=obs.health)return false;
                if(Outside(e))return false;
                if(reactionOnly||!terminal)return true;
                if(!enemies::book.ReserveHostHitDeath(row,e.target.guestId,GetTickCount64(),worldShot?e.serial:0))return false;
                if(worldShot&&hits::TerminalImpact(e)&&hits::DebitAmount(e)>=health)NoteLethal(e,true);
                return true;
            };
            const ScopedDebit replay(hp);
            auto& applied=worldShot?bulletApplication.nativeAttack:meleeApplication;
            // The incoming bullet has already been validated against both roster bodies.
            // A matching local stock spray can satisfy this replay; it must not be re-signed.
            const enemy_wound_surface::OwnerScope observedShot(worldShot?sourcePtr:0,address,worldShot?e.bullet.weapon:0,true);
            const bool issued=ApplyWeaponAttack(native::game,e,seat,reinterpret_cast<void*>(address),methods,bound,reserve,applied,
                                               worldShot?&bulletApplication:nullptr,reactionOnly);
            if(issued&&worldShot){
                if(!reactionOnly)countFallback();
                ++hostBulletDispatches;
                if(applied.debitReturned&&(terminal||row.guestDeathReported))
                    NoteBullet(row.key,e.target.guestId,e.serial,GetTickCount64(),encounter_join::BulletPhase::HostApplied);
            }
            if(issued){
                if(!reactionOnly&&(applied.debitReturned||worldShot))ReadAppliedDebit(e,hp,obs.health);
                ++dispatches;
            }
            return issued;
        }
        if(e.cause==hits::Cause::Bullet){
            nr_impact::Root root;
            if(!BulletRoot(address,root))return false;
            return hits::ApplyBullet(e.bullet,root,MakeBulletLocator,[&](std::uintptr_t frame,const float* impact){
                if(!ValidLocator(frame,sourcePtr,source.id)||!current())return false;
                if(terminal&&!enemies::book.ReserveHostHitDeath(row,e.target.guestId,GetTickCount64(),e.serial))return false;
                const std::uint64_t args[]{victim.id,frame,amount,0,0,reinterpret_cast<std::uintptr_t>(impact)};
                const ScopedDebit replay(obs.victim.component);
                bulletApplication.Geometry(frame,impact);
                const HostBulletResponse response(bulletApplication,e,row.key,source,victim,address,obs.victim.component);
                ++hostBulletDispatches;
                bulletApplication.returned=Invoke(reinterpret_cast<Native>(native::game+retail::npcTakeDamage),context,out,6,args);
                if(!bulletApplication.withheld&&bulletApplication.returned){
                    ReadAppliedDebit(e,obs.victim.component,obs.health);
                    if(terminal||row.guestDeathReported)NoteBullet(row.key,e.target.guestId,e.serial,GetTickCount64(),encounter_join::BulletPhase::HostApplied);
                }
                ++dispatches;return true;
            });
        }
        const auto locator=reinterpret_cast<Native>(native::game+retail::objectLocator);
        if(!Invoke(locator,context,out,1,&source.id)||!ValidLocator(out[0],sourcePtr,source.id)||!current())return false;
        if(terminal&&!enemies::book.ReserveHostHitDeath(row,e.target.guestId,GetTickCount64()))return false;
        // This scratch locator lives only until the next script native. All
        // identity checks above use direct reads after the locator is returned.
        const std::uint64_t args[]{victim.id,out[0],amount,0,0,reinterpret_cast<std::uintptr_t>(point.data())};
        const ScopedDebit replay(obs.victim.component);
        if(Invoke(reinterpret_cast<Native>(native::game+retail::npcTakeDamage),context,out,6,args))
            ReadAppliedDebit(e,obs.victim.component,obs.health);
        ++dispatches;return true;
    }
    bool Confirm(const hits::Event& e,const hits::Observation& obs)const{
        if(!Current(e)||row.key.book!=obs.victim.book||row.key.id!=e.target.hostId||!enemies::book.ConfirmHostDeath(row.key,GetTickCount64()))return false;
        lethal_timing::history.DebitEvent(lethal_timing::Event::DeathCredit,e,GetTickCount64(),obs.victim.generation);
        ++hostDeaths;return true;
    }
};
