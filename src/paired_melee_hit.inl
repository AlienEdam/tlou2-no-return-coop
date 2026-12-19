// Included in guest_combat. Read the enemy's current registered participants.
// A selected target or an engagement timeout alone is not a confirmed pair.
namespace paired_hit {
using Id=std::uint64_t;
namespace rows=tw_player_paired::detail;
inline rows::Observation Participants(Id body){
    Id table{},method{},agent{},data{},controller{};
    rows::Observation seed{};
    if(!body||!native::Read(body,table)||!native::Read(table+melee_getter::Slot,method)||
       method!=native::game+melee_getter::NpcGetter||!native::Read(body+0x1bc8,agent)||!agent||
       !native::Read(agent+8,data)||!data||!native::Read(data+0x28,controller)||!controller||
       !native::Read(controller,table)||!native::Read(table+0xe8,method)||method!=native::game+melee_getter::NpcControllerAction||
       !rows::Resolve(controller+0x18,seed.action))return {};
    if(!seed.action.live){seed.state=tw_player_paired::State::Ordinary;return seed;}
    seed.controller=controller;
    return rows::ObserveRows(native::game,body,seed,true);
}
inline bool Weapon(Id weapon){
    return !ImpactItem(weapon)&&!player_shots::IsThrownItem(weapon)&&weapon!=player_shots::TrapMineItem&&
           weapon!=player_shots::ArrowExplosion;
}
inline bool Melee(const hits::Event& e){
    using C=hits::Cause;
    return (hits::IsMelee(e.cause)||e.cause==C::HealthOnly||e.cause==C::MeasuredMelee||e.cause==C::SwitchbladeFinishHealth)&&
           Weapon(e.melee.weapon)&&Weapon(e.hostContact.weapon)&&Weapon(e.blow.weapon);
}
using Owner=encounter_join::PairOwner;
inline bool Paired(Owner o){return o==Owner::Host||o==Owner::Guest;}
// A null action is a release. A stale action, partial row set or ambiguous
// seat map is not. Sample the two seats on both sides of the row read.
inline Owner Registered(Id body,bool host,rows::Process* action=nullptr,bool* grabbed=nullptr){
    const auto seats=[](std::array<Actor,2>& players){
        for(unsigned i=0;i<2;++i){
            const auto seat=native::Seat(i);
            const auto player=native::Resolve(seat);
            Id table{};unsigned index{};
            players[i]=Identify(player);
            if(!players[i].id||players[i].handle!=seat||
               !native::Read(player,table)||table!=native::game+tw_player_locator::PlayerVtable||
               !native::Read(player+0x5528,index)||index!=i)return false;
        }
        return players[0].handle.slot!=players[1].handle.slot&&players[0].id!=players[1].id;
    };
    std::array<Actor,2> players{},again{};
    if(!seats(players))return {};
    const auto seen=Participants(body);
    const auto enemy=Identify(body);
    if(!enemy.id||seen.state==tw_player_paired::State::Unverified||
       seen!=Participants(body)||!seats(again)||players!=again||!enemy.Matches(body))return {};
    if(!seen.action.live)return !seen.action.slot&&!seen.action.generation?Owner::Free:Owner::Unknown;
    const auto& pair=seen.rows;
    Id slot{};
    if(seen.state!=tw_player_paired::State::Paired||pair[2].address||pair[3].address||
       !pair[0].address||!pair[1].address||pair[0].address==pair[1].address||
       pair[0].process.live==pair[1].process.live||pair[0].id==pair[1].id||
       !native::Read(seen.action.live+0x80,slot)||slot!=seen.action.slot)return {};
    const auto matches=[](const rows::Row& row,const Actor& actor){
        return row.id==actor.id&&row.process.slot==actor.handle.slot&&
            row.process.generation==actor.handle.generation&&row.process.live==native::Resolve(actor.handle);
    };
    const unsigned npc=pair[0].process.live==body?0:1;
    if(!matches(pair[npc],enemy))return {};
    for(unsigned i=0;i<2;++i)if(matches(pair[1-npc],players[i])){
        // Registration order does not tell us who is attacking. A grabbed
        // player does not own the infected's action, even with a stale pair page.
        std::array<native::Handle,2> roles{};
        if(!native::Read(seen.action.live+0x1108,roles))return {};
        for(auto& role:roles)role.reserved=0;
        if(roles[0]==enemy.handle&&roles[1]==players[i].handle){
            Id definition{},name{},type{};
            if(!native::Read(seen.action.live+0xe90,definition)||!definition||
               !native::Read(definition,name)||!native::Read(definition+0x10,type))return {};
            if(type==r28_grab::GrabType||r28_grab::Holds(r28_grab::Classify(name))){
                if(grabbed)*grabbed=true;
                return Owner::Unknown;
            }
        }
        if(action)*action=seen.action;
        return host==(i==0)?Owner::Host:Owner::Guest;
    }
    return {};
}
struct Decision {
    Owner owner{},cause{};
    bool outside{},grabbed{};
    float Loss(float hp,float request)const{return outside?(std::min)(request,(std::max)(0.f,hp-1.f)):request;}
};
inline bool Enabled(){
    return engaged::enabled||finisher_presentation::ownsDeath||finisher_presentation::stageFirst;
}
inline bool OrdinaryTarget(Id spawner,Id body=0){
    const auto kind=infected_archetype::registry.Find(spawner);
    // Special infected outside the ordinary roster (including the Rat King)
    // have no regular melee recipe. Do not infer one from their NPC table.
    if(body&&spawner&&InfectedHealthTarget(native::game,body))
        return kind>=infected_archetype::Kind::Runner&&kind<=infected_archetype::Kind::Shambler;
    return kind!=infected_archetype::Kind::Bloater&&kind!=infected_archetype::Kind::Ambiguous;
}
inline bool HostOwns(Id id,Id now){
    auto& book=enemies::book;
    const auto life=book.BoundGuest(id);
    if(!life.peer)return false;
    const auto row=book.SelectionFor(id);
    if(row.Closed()||row.slot!=life.slot||!OrdinaryTarget(row.spawner))return false;
    const auto owner=book.HostPartner(id,now);
    const auto scope=enemies::scopeVersion.load();
    const hits::Target target{row.spawner,static_cast<std::uint16_t>(row.occurrence),id,life.peer};
    const auto stage=engaged::state.HostContact(scope,target,now);
    const auto sample=book.PartnerSampleAt(life);
    const auto end=engaged::state.HostEnd(scope,target);
    return book.BoundGuest(id)==life&&((owner==Owner::Host&&(!end||end<sample))||
        (stage&&stage>sample));
}
inline Decision PairedFloor(Id body,Owner cause){
    const bool host=activeHost.load();
    if(!Enabled()||!body||!Paired(cause)||host==activeGuest.load()||native_join::practiceProfile)return {};
    bool grabbed{};
    const auto owner=Registered(body,host,nullptr,&grabbed);
    if(!host&&!grabbed&&cause==Owner::Guest){
        const auto actor=Identify(body);
        if(actor.id&&actor.id!=enemies::applyingHostHealth&&HostOwns(actor.id,GetTickCount64())&&
           OrdinaryTarget(enemies::book.SelectionFor(actor.id).spawner,body))
            return {Owner::Host,cause,true,false};
    }
    const bool outside=host&&Paired(owner)&&owner!=cause;
    return {owner,cause,outside,grabbed};
}
inline void Trace(Id id,Decision d,const char* path,const char* reason,Id serial=0,float before=-1,float after=-1,bool suppressed=true){
    if(engaged::traceGates)engaged::gateJournal.Note({enemies::scopeVersion.load(),id,GetTickCount64(),0,serial,
        path,reason,Paired(d.owner)?int(d.owner==Owner::Host):-1,int(d.cause==Owner::Host),0,int(suppressed),before,after,int(activeHost.load())});
}
inline bool OtherPlayer(Id body,native::Handle source,const char* path){
    if(!Enabled())return false;
    source.reserved=0;
    if(!source.slot||!native::Resolve(source)||(source!=native::Seat(0)&&source!=native::Seat(1)))return false;
    const bool host=activeHost.load();
    const auto cause=host==(source==native::Seat(0))?Owner::Host:Owner::Guest;
    auto d=PairedFloor(body,cause);
    if(d.grabbed)return false;
    if(!d.outside&&!host&&activeGuest&&!native_join::practiceProfile){
        const auto actor=Identify(body);
        if(!actor.id||enemies::applyingHostHealth==actor.id)return false;
        const auto owner=enemies::book.HostPartner(actor.id,GetTickCount64());
        d={owner,cause,owner==Owner::Guest&&owner!=cause&&d.owner!=cause};
    }
    if(d.outside)Trace(Identify(body).id,d,path,"outside reaction");
    return d.outside;
}
// Health callbacks may overlap the script poll. Never hold this lock across
// native calls, roster queries or diagnostics.
struct Guard {
    SRWLOCK& lock;
    explicit Guard(SRWLOCK& l)noexcept:lock(l){AcquireSRWLockExclusive(&lock);}
    ~Guard(){ReleaseSRWLockExclusive(&lock);}
};
struct Write {
    Id body{},component{};
    Owner cause{};
    const char* path{};
    Decision rule{};
    float before{-1};
    Actor victim{};
    float Limit(float amount){
        if(!body||!component||!std::isfinite(amount)||amount<=0)return amount;
        rule=PairedFloor(body,cause);
        if(!rule.outside)return amount;
        Id pool{};
        victim=Identify(body);
        if(!ReadHealth(native::game,victim,body,component,pool,before)){
            Trace(victim.id,rule,path,"unreadable health");return 0;
        }
        const auto loss=rule.Loss(before,amount);
        if(!loss)Trace(victim.id,rule,path,"no debit",0,before,before);
        return loss;
    }
    void Result(float loss){
        if(!rule.outside||before<=0)return;
        const auto saved=GetLastError();
        Id pool{};float hp{};
        const bool read=ReadHealth(native::game,victim,body,component,pool,hp);
        const bool ok=read&&hp==before-loss;
        if(loss>0)Trace(victim.id,rule,path,ok?"debit applied":"readback mismatch",0,before,read?hp:-1,false);
        SetLastError(saved);
    }
};
// Only the dedicated finishing callback establishes melee without an event.
// Search both participants directly, including before the first roster poll.
// The enemy's own current rows decide even when the player has switched actions.
inline Write HostFinish(Id component){
    const auto matches=[&](Id body){
        Id current{};
        return body&&native::Read(body+0x610,current)&&current==component&&Identify(body).id;
    };
    Id target{};
    for(unsigned i=0;i<2&&!target;++i){
        const auto player=native::Player(i);
        const auto action=rows::Observe(native::game,player,true);
        if(action.state!=tw_player_paired::State::Paired)continue;
        for(const auto& row:action.rows)
            if(row.process.live!=player&&matches(row.process.live)){target=row.process.live;break;}
    }
    if(!target)target=enemies::book.HostBody(matches);
    return {target,component,Owner::Host,"paired melee detached"};
}
inline Id GuestWeaponVictim(Id component);
inline Write Contact(Id component,const char* path){
    if(!component||issuingComponent==component||(!activeGuest&&!activeHost))return {};
    const auto* f=physicalBlow.Get();
    if(f&&f->incomingEvent&&f->incomingTarget){
        const auto event=f->incomingEvent;
        native::Handle source{};Id weapon{},pool{};
        if(NativeCause(native::game,event,true)!=hits::Cause::MeasuredMelee||!native::Read(event+0x20,weapon)||
           !Weapon(weapon)||!native::Read(event+8,source)||!native::Read(f->incomingTarget+0x610,pool)||pool!=component)return {};
        source.reserved=0;
        if(!source.slot||(source!=native::Seat(0)&&source!=native::Seat(1)))return {};
        return {f->incomingTarget,component,activeHost.load()==(source==native::Seat(0))?Owner::Host:Owner::Guest,path};
    }
    if(activeGuest)if(const auto victim=GuestWeaponVictim(component))return {victim,component,Owner::Guest,path};
    if(const auto* c=effectiveContact.Get();c&&c->component==component&&!c->projectile&&!c->bulletSerial&&
       (c->stockMelee||c->healthOnlyAmount||c->measuredCause==hits::Cause::MeasuredMelee)&&Weapon(c->weapon))
        return {c->victim,component,Owner::Guest,path};
    return {};
}

// A measured lethal contact is only a candidate. A stock NPC death decision
// must actually have been deferred before the script can accept a living result.
struct MeleeDeath {
    encounter_join::EnemyBook::GuestLife life{};
    Actor actor{};
    Id component{};
    Owner owner{};
    Id released{},expiry{},waitAt{};
    bool deferred{},writing{},restored{};
    unsigned attempted{};
    float requested{},original{};
    Id changedAt{};
    unsigned changedPage{},changes{};
    rows::Process action{};
    Id unreadableAt{};
    bool predicted{};
    // Neither stock check can restart an owner retry or shift receipt time.
    bool WithinHealthLimit(bool read,Id now){
        if(!read&&!unreadableAt)unreadableAt=now;
        return !unreadableAt||now<unreadableAt||now-unreadableAt<400;
    }
    void Changed(float hp){
        ++changes;original=hp;
        changedAt=GetTickCount64();
        changedPage=enemies::book.PageSerial(life);
    }
};
struct DeathSlot {
    SRWLOCK lock=SRWLOCK_INIT;
    MeleeDeath value{};
};
inline std::array<DeathSlot,encounter_join::MaxEnemies> deaths;
inline Owner Partner(Id body,Id id,Id now,rows::Process& action){
    const auto local=Registered(body,false,&action);
    return Paired(local)&&local==enemies::book.HostPartner(id,now)?local:Owner::Unknown;
}
inline bool SameLife(const MeleeDeath& d,const Actor& actor,encounter_join::EnemyBook::GuestLife life){
    return d.actor==actor&&d.life.book==life.book&&d.life.peer==life.peer&&d.life.binding==life.binding;
}
// The guest must never enter the corpse path to obtain a living correction.
// Remember the actual surviving HP and require a newer signed host sample.
inline void Predicted(const Write& write){
    if(!activeGuest||!write.rule.outside||!write.victim.id||write.before<=0)return;
    const auto actor=write.victim;
    const auto life=enemies::book.BoundGuest(actor.id);
    Id pool{};float hp{};
    if(!life.peer||!ReadHealth(native::game,actor,native::Resolve(actor.handle),write.component,pool,hp)||hp<1)return;
    auto& slot=deaths[life.slot];
    Guard guard(slot.lock);
    if(enemies::book.BoundGuest(actor.id)!=life)return;
    auto& d=slot.value;
    if(!d.predicted||!SameLife(d,actor,life)||d.component!=pool||d.restored){
        d={life,actor,pool,Owner::Host,0,enemies::book.PartnerExpiry(life)};
        d.predicted=d.deferred=true;
    }
    d.Changed(hp);
}
struct GuestStrike {
    Id pool{};
    Actor actor{};
    bool melee{};
    float before{};
    explicit GuestStrike(void* component,Actor finisher={}){
        if(!Enabled()||!activeGuest||activeHost||native_join::practiceProfile||!component)return;
        const auto saved=GetLastError();
        pool=reinterpret_cast<Id>(component);
        const auto contact=Contact(pool,nullptr);
        if(finisher.id)actor=finisher;
        else if(contact.body&&contact.cause==Owner::Guest)actor=Identify(contact.body);
        melee=actor.id!=0;
        if(!melee){
            // No correction may overwrite a hit newer than its page.
            const auto* f=physicalBlow.Get();
            if(f&&f->incomingTarget)actor=Identify(f->incomingTarget);
        }
        if(actor.id){
            Id current{};
            if(!ReadHealth(native::game,actor,native::Resolve(actor.handle),pool,current,before)||before<0.f)actor={};
        }
        SetLastError(saved);
    }
    void Observe()const noexcept{
        const auto body=native::Resolve(actor.handle);
        Id current{};float hp{};
        if(!ReadHealth(native::game,actor,body,pool,current,hp)||hp==before)return;
        const auto life=enemies::book.BoundGuest(actor.id);
        if(!life.peer)return;
        // The stock predicate uses the integer term. A fractional remainder
        // still belongs in the guest packet and is never changed here.
        rows::Process action{};
        const auto owner=melee&&hp<before&&hp<1.f?Partner(body,actor.id,GetTickCount64(),action):Owner::Unknown;
        auto& slot=deaths[life.slot];
        Guard guard(slot.lock);
        if(enemies::book.BoundGuest(actor.id)!=life)return;
        auto& prior=slot.value;
        // A page refresh or reconnect alone never starts another fight.
        // Require a distinct local action or partner and a fresh signed match.
        const bool tracked=(prior.deferred||prior.restored)&&prior.component==pool&&SameLife(prior,actor,life);
        const bool nextFight=tracked&&Paired(owner)&&
            (owner!=prior.owner||action.slot!=prior.action.slot||action.generation!=prior.action.generation);
        if(tracked&&prior.predicted){
            if(!melee||hp<1||!HostOwns(actor.id,GetTickCount64()))prior={};
            else prior.Changed(hp);
            return;
        }
        if(tracked&&!nextFight){
            prior.Changed(hp);
            return;
        }
        if(!Paired(owner)){
            if(prior.actor==actor)prior={};
            return;
        }
        if(!nextFight&&before<1.f&&prior.actor==actor&&prior.component==pool&&prior.life==life)return;
        prior={life,actor,pool,owner,0,enemies::book.PartnerExpiry(life)};
        prior.original=hp;prior.action=action;
    }
    ~GuestStrike()noexcept{
        if(!actor.id)return;
        const auto saved=GetLastError();
        Observe();
        SetLastError(saved);
    }
};
// Only an active matching pair can start a hold. Once lost, neither a
// reconnect nor a second action can extend the original 1.5 second wait.
inline bool Waiting(MeleeDeath& d,encounter_join::EnemyBook::GuestLife life,Id body,Owner owner,Id expiry,Id now){
    bool grabbed{};
    const auto local=Registered(body,false,nullptr,&grabbed);
    if(grabbed)return false;
    if(d.predicted){
        if(HostOwns(d.actor.id,now))return true;
        if(!d.waitAt)d.waitAt=now;
        if(owner==Owner::Free||owner==Owner::Guest)d.released=d.waitAt;
        return now<d.waitAt||now-d.waitAt<encounter_join::EnemyFreshMs;
    }
    if(!d.waitAt&&life==d.life&&local==d.owner){
        if(owner==d.owner){
            d.expiry=expiry;
            return true;
        }
        // A page may have been published after this caller sampled its clock.
        if(d.deferred&&expiry>now)return true;
    }
    if(!d.deferred)return false;
    // Stale or missing evidence can start the timeout, but only a local
    // observation that the original pair ended can authorize a raise.
    if(!d.waitAt){
        if(life==d.life&&expiry)d.expiry=expiry;
        d.waitAt=d.expiry&&d.expiry<now?d.expiry:now;
    }
    if(now<d.waitAt)return true;
    if(!d.released&&local!=Owner::Unknown&&local!=d.owner)d.released=now;
    if(now-d.waitAt<encounter_join::EnemyFreshMs||d.writing)return true;
    // A timely answer gets its first script pass even after the deadline.
    // A failed setter cannot extend the retry window.
    if(d.attempted||!d.released)return false;
    auto& book=enemies::book;
    if(now-d.waitAt<encounter_join::EnemyFreshMs+250&&book.PendingAt(d.waitAt))return true;
    return book.TimelyLiving(life,d.owner,d.released,d.waitAt,d.changedAt,d.changedPage);
}
inline bool DeferDeath(Id body,Id caller,Id now=GetTickCount64()){
    if(!retail::paired_death::Dispatch(caller)||!Enabled()||!activeGuest||activeHost||native_join::practiceProfile)return false;
    const auto actor=Identify(body);
    if(!actor.id||enemies::applyingHostHealth==actor.id)return false;
    auto& book=enemies::book;
    const auto life=book.BoundGuest(actor.id);
    if(!life.peer)return false;
    auto& slot=deaths[life.slot];
    Guard guard(slot.lock);
    auto& d=slot.value;
    if(d.predicted||d.restored||!SameLife(d,actor,life))return false;
    Id current{};float hp{};
    const bool read=ReadHealth(native::game,actor,body,d.component,current,hp);
    // A new signed partner does not prove that local playback has ended.
    if((!read&&(!d.deferred||!native::Read(body+0x610,current)||current!=d.component))||(read&&hp>=1.f)||
       !d.WithinHealthLimit(read,now)||!Waiting(d,life,body,book.HostPartner(actor.id,now),book.PartnerExpiry(life),now)||
       !SameLife(d,actor,book.BoundGuest(actor.id))){
        d={};return false;
    }
    d.deferred=true;
    return true;
}
// Run the stock float setter on the script thread, never in the predicate.
// Keep the roster alive without changing what subsequent guest hits measure.
template<class Game> bool Follow(Game& game,unsigned index,Id id,encounter_join::EnemyReading& reading,Id now){
    if(!Enabled()||!activeGuest||activeHost||native_join::practiceProfile||index>=deaths.size())return false;
    auto& slot=deaths[index];
    auto& book=enemies::book;
    MeleeDeath saved{};
    {
        Guard guard(slot.lock);
        if(!slot.value.deferred||slot.value.writing||slot.value.actor.id!=id)return false;
        saved=slot.value;
    }
    const auto body=native::Resolve(saved.actor.handle);
    Id pool{};float hp{},capacity{};
    const auto bound=[&](const auto& life){
        return life.peer&&life.slot==index&&SameLife(saved,Identify(body),life)&&
            native::Read(body+0x610,pool)&&pool==saved.component;
    };
    const auto matches=[&](const MeleeDeath& d){
        return d.deferred&&d.life==saved.life&&d.actor==saved.actor&&d.component==saved.component&&
            d.owner==saved.owner&&d.action==saved.action;
    };
    const bool read=ReadHealth(native::game,saved.actor,body,saved.component,pool,hp,&capacity);
    const auto life=book.BoundGuest(id);
    {
        Guard guard(slot.lock);
        auto& d=slot.value;
        if(!matches(d)||d.writing)return false;
        if(!bound(life)){d={};return false;}
        if(d.predicted&&read&&(hp<1||hp!=d.original)){d={};return false;}
        if(read&&hp>=1.f&&!d.predicted){
            // A setter may have succeeded despite a missed immediate read.
            if(d.attempted&&hp==d.requested){
                d.deferred=false;d.restored=true;reading.health=hp;
                return true;
            }
            d={};return false;
        }
        if(!Waiting(d,life,body,book.HostPartner(id,now),book.PartnerExpiry(life),now)||
           !d.WithinHealthLimit(read,now)){
            d={};return false;
        }
        saved=d;
    }
    if(!saved.predicted)reading.health=1.f;
    if(!read)return true;
    const auto target=saved.released&&now>=saved.released?
        book.LivingVerdict(life,id,saved.owner,saved.released,saved.waitAt):std::nullopt;
    if(!target){
        if(!saved.unreadableAt)return true;
        Guard guard(slot.lock);
        if(matches(slot.value)&&slot.value.unreadableAt==saved.unreadableAt)slot.value.unreadableAt=0;
        return true;
    }
    {
        Guard guard(slot.lock);
        auto& d=slot.value;
        if(!matches(d)||d.writing||d.released!=saved.released||!bound(life)||
           book.BoundGuest(id)!=life||!book.CurrentPage(life,target->serial))return true;
        if(!ReadHealth(native::game,saved.actor,body,saved.component,pool,hp,&capacity)){
            d.WithinHealthLimit(false,now);return true;
        }
        if(d.predicted){
            if(hp<1||hp!=d.original||HostOwns(id,now)){d={};return false;}
            if(hp==target->health&&target->serial!=d.changedPage&&target->received>d.changedAt&&
               target->received-d.changedAt>target->age){d={};return true;}
        }else if(hp>=1.f)return true;
        if(target->health>capacity){
            if(now-d.waitAt<encounter_join::EnemyFreshMs)return true;
            d={};reading.health=hp;return false;
        }
        // A new serial can repeat an old observation, or have arrived before
        // a later hit. Require a sample newer than the last observed change.
        if(hp!=d.original)d.Changed(hp);
        if(d.changedAt&&(target->serial==d.changedPage||target->received<=d.changedAt||
                         target->received-d.changedAt<=target->age))return true;
        saved=d;d.writing=true;
    }
    // Damage runs on its caller. Revalidate after dropping the reservation lock.
    if constexpr(requires{game.BeforeMeleeWrite();})game.BeforeMeleeWrite();
    {
        Guard guard(slot.lock);
        auto& d=slot.value;
        if(!matches(d)||!d.writing)return true;
        d.writing=false;
        float latest{};
        if(d.changes!=saved.changes||book.BoundGuest(id)!=life||!book.CurrentPage(life,target->serial))return true;
        if(!ReadHealth(native::game,saved.actor,body,saved.component,pool,latest,&capacity)){
            d.WithinHealthLimit(false,now);return true;
        }
        if(d.predicted&&(latest<1||latest!=hp||HostOwns(id,now))){d={};return false;}
        if(latest!=hp){d.Changed(latest);return true;}
        if(target->health>capacity)return true;
        d.attempted=target->serial;d.original=hp;d.requested=target->health;
        d.changedAt=0;d.writing=true;
    }
    game.SetHealth(id,target->health);
    float after{};
    const bool observed=ReadHealth(native::game,saved.actor,body,saved.component,pool,after);
    bool confirmed=false;
    if(observed&&after>=1.f)reading.health=after;
    {
        Guard guard(slot.lock);
        auto& d=slot.value;
        if(matches(d)&&d.writing){
            d.writing=false;
            if(observed)d.unreadableAt=0;
            else d.WithinHealthLimit(false,now);
            confirmed=observed&&after==target->health&&d.changes==saved.changes;
            if(confirmed){d.deferred=false;d.restored=true;}
            else if(observed&&after!=hp)d.Changed(after);
        }
    }
    Trace(id,{saved.owner,Owner::Guest},"paired melee guest result",
        confirmed?"host HP restored":"restore unconfirmed",0,hp,observed?after:-1,false);
    return true;
}
inline bool DeathResult(bool dead,Id body,Id caller){
    if(!dead||!retail::paired_death::Dispatch(caller))return dead;
    const auto saved=GetLastError();
    const bool wait=DeferDeath(body,caller);
    SetLastError(saved);
    return !wait;
}
inline bool (__fastcall* stockDeath)(Id){};
inline bool __fastcall DeathCheck(Id body){
    const auto caller=reinterpret_cast<Id>(_ReturnAddress())-native::game;
    return DeathResult(stockDeath(body),body,caller);
}
}
