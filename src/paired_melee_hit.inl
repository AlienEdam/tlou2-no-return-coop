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
inline Owner Registered(Id body,bool host,native::Handle* partner=nullptr){
    const auto seen=Participants(body);
    if(seen.state==tw_player_paired::State::Unverified||seen!=Participants(body))return {};
    if(seen.state!=tw_player_paired::State::Paired||seen.rows[2].address||seen.rows[3].address)return Owner::Free;
    const auto enemy=Identify(body);
    const auto matches=[](const rows::Row& row,Id actor,native::Handle h){
        return actor&&row.process.live==actor&&row.process.slot==h.slot&&row.process.generation==h.generation;
    };
    const unsigned npc=seen.rows[0].process.live==body?0:1;
    if(!enemy.id||!matches(seen.rows[npc],body,enemy.handle))return {};
    for(unsigned i=0;i<2;++i){
        const auto seat=native::Seat(i);
        if(matches(seen.rows[1-npc],native::Resolve(seat),seat)&&seat==native::Seat(i)){
            if(partner)*partner=seat;
            return host==(i==0)?Owner::Host:Owner::Guest;
        }
    }
    return {};
}
struct Decision {
    Owner owner{},cause{};
    bool outside{},floor{};
    native::Handle partner{};
    float Loss(float hp,float request)const{return floor?(std::min)(request,(std::max)(0.f,hp-1.f)):request;}
};
inline bool Enabled(){
    return engaged::enabled||finisher_presentation::ownsDeath||finisher_presentation::stageFirst;
}
inline Decision PairedFloor(Id body,Owner cause){
    const bool host=activeHost.load();
    if(!Enabled()||!body||!Paired(cause)||host==activeGuest.load()||native_join::practiceProfile)return {};
    native::Handle partner{};
    const auto owner=Registered(body,host,&partner);
    const bool outside=host&&Paired(owner)&&owner!=cause;
    return {owner,cause,outside,outside,partner};
}
inline void Trace(Id id,Decision d,const char* path,const char* reason,Id serial=0,float before=-1,float after=-1,bool suppressed=true){
    if(engaged::traceGates)engaged::gateJournal.Note({enemies::scopeVersion.load(),id,GetTickCount64(),0,serial,
        path,reason,Paired(d.owner)?int(d.owner==Owner::Host):-1,int(d.cause==Owner::Host),0,int(suppressed),before,after,int(activeHost.load())});
}
inline bool ClosePrior(Id body);
inline bool OtherPlayer(Id body,native::Handle source,const char* path){
    if(!Enabled())return false;
    source.reserved=0;
    if(!source.slot||!native::Resolve(source)||(source!=native::Seat(0)&&source!=native::Seat(1)))return false;
    const bool host=activeHost.load();
    const auto cause=host==(source==native::Seat(0))?Owner::Host:Owner::Guest;
    if(host&&ClosePrior(body))return true;
    auto d=PairedFloor(body,cause);
    if(!host&&activeGuest&&!native_join::practiceProfile){
        const auto actor=Identify(body);
        if(!actor.id||enemies::applyingHostHealth==actor.id)return false;
        const auto owner=enemies::book.HostPartner(actor.id,GetTickCount64());
        d={owner,cause,Paired(owner)&&owner!=cause&&d.owner!=cause,false};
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
struct Withheld {
    Actor actor{};
    Id component{};
    Decision hit{};
    float hp{},amount{};
    Id serial{};
};
struct DamageSlot {
    Withheld saved{};
    Id writing{};
};
inline SRWLOCK damageLock=SRWLOCK_INIT;
inline std::array<DamageSlot,encounter_join::MaxEnemies> damage{};
inline std::atomic<unsigned> pendingDamage{};
inline Id nextWrite{};
inline void Drop(DamageSlot& slot){
    if(slot.saved.actor.id){slot={};--pendingDamage;}
}
// A connection timeout does not create a new encounter. Retire abandoned
// slots only on a real change of players, run or encounter.
inline void Room(hits::Scope room){
    static hits::Scope prior{};
    Guard guard(damageLock);
    if(prior!=room){
        for(auto& slot:damage)Drop(slot);
        prior=room;
    }
}
inline void Replaced(Id component){
    if(!component||!pendingDamage.load())return;
    Guard guard(damageLock);
    for(auto& slot:damage)if(slot.saved.component==component)Drop(slot);
}
inline bool Read(const Withheld& saved,Id body,float& hp){
    Id pool{};
    return saved.actor==Identify(body)&&ReadHealth(native::game,saved.actor,body,saved.component,pool,hp);
}
inline bool Released(const Withheld& saved,Id body){
    native::Handle partner{};
    const auto owner=Registered(body,true,&partner);
    if(owner!=Owner::Unknown)return owner!=saved.hit.owner||partner!=saved.hit.partner;
    return !native::Resolve(saved.hit.partner)||native::Seat(unsigned(saved.hit.owner==Owner::Guest))!=saved.hit.partner;
}
inline void Credit(const Withheld& saved,bool lethal){
    if(!lethal)return;
    const auto row=enemies::book.Local(saved.actor.id);
    const auto link=enemies::CurrentLink();
    if(!row.key||row.key.run!=link.run||row.key.encounter!=link.encounter||row.friendly||
       (row.observedHostGeneration&&row.observedHostGeneration!=saved.actor.handle.generation)||
       !link.host||!link.hostBoot||!link.joinBoot)return;
    const bool guest=saved.hit.cause==Owner::Guest;
    const auto now=GetTickCount64();
    if(guest&&saved.serial)enemies::book.NotePlayerLethal(row,link.hostBoot,link.joinBoot,row.peerId,
        {saved.serial,now,saved.actor.handle.generation,false,false},now);
    scoreboard::ledger.Enemy(scoreboard::From(link),{row.key.spawner,saved.actor.id,row.key.occurrence},
        guest?scoreboard::Seat::Guest:scoreboard::Seat::Host,false);
}
// Keep a unique claim while stock runs without the lock. A nested setter,
// competing hit or new life cancels that claim, even for an identical HP value.
struct CurrentLife { bool operator()()const{return true;} };
template<class Award,class Check=CurrentLife>
inline bool Settle(Id id,Id body,bool alive,float& health,Award award,Check checkLife={}){
    if(!id)return false;
    if(!pendingDamage.load())return false;
    Withheld saved{};
    DamageSlot* claimed{};
    Id ticket{};
    {
        Guard guard(damageLock);
        for(auto& slot:damage){
            if(slot.saved.actor.id!=id||slot.writing)continue;
            float hp{};
            if(!alive||!Enabled()||native_join::practiceProfile){Drop(slot);return false;}
            if(!body||!activeHost||activeGuest)return false;
            if(!Read(slot.saved,body,hp)||hp!=slot.saved.hp||hp<=0){Drop(slot);return false;}
            if(!Released(slot.saved,body)||!originalHealth)return false;
            if(!Read(slot.saved,body,hp)||hp!=slot.saved.hp){Drop(slot);return false;}
            saved=slot.saved;claimed=&slot;ticket=slot.writing=++nextWrite;break;
        }
    }
    if(!claimed)return false;
    // The script's life query can itself run callbacks. Recheck the claim
    // and the live pair after it, immediately before issuing stock damage.
    const bool living=checkLife();
    const ScopedDebit replay(saved.component);
    {
        Guard guard(damageLock);
        if(claimed->writing!=ticket)return false;
        float hp{};
        if(!living||!Enabled()||!activeHost||activeGuest||!Released(saved,body)||
           !Read(saved,body,hp)||hp!=saved.hp){Drop(*claimed);return false;}
        ObserveHostDebit(saved.component);
    }
    const bool returned=InvokeWoundDebit(originalHealth,reinterpret_cast<void*>(saved.component),saved.amount);
    float after{};
    bool spent{};
    {
        Guard guard(damageLock);
        if(claimed->writing!=ticket)return false;
        Drop(*claimed);
        if(!Read(saved,body,after))return false;
        health=after;
        float check{};
        spent=returned&&activeHost&&!activeGuest&&Enabled()&&Released(saved,body)&&
              after<saved.hp&&after==(std::max)(0.f,saved.hp-saved.amount)&&Read(saved,body,check)&&check==after;
    }
    if(spent)award(saved,after<1.f);
    Trace(id,saved.hit,"paired melee release",spent?"debit applied":"debit refused",saved.serial,saved.hp,after,!spent);
    return spent;
}
inline bool ClosePrior(Id body){
    if(!pendingDamage.load()||!activeHost||activeGuest||!body)return false;
    const auto actor=Identify(body);
    float hp{};
    return actor.id&&Settle(actor.id,body,true,hp,Credit)&&hp<1.f;
}
// A nine-point cap and a nine-point clamp look identical on readback.
// Ask stock about the original request before limiting the live debit.
inline bool WouldKill(Id component,float request,std::uint8_t a,std::uint8_t b,std::uint8_t d){
    return originalPredict&&originalPredict(reinterpret_cast<void*>(component),request,a,b,d)!=0;
}
struct FloorWrite {
    Id ticket{};
    DamageSlot* slot{};
    bool Begin(Actor actor,Id body,Id component,Decision hit,float before,float withheld,Id serial=0){
        Guard guard(damageLock);
        Withheld saved{actor,component,hit,before,withheld,serial};
        float hp{};
        native::Handle partner{};
        if(Registered(body,true,&partner)!=hit.owner||partner!=hit.partner||
           !Read(saved,body,hp)||hp!=before)return false;
        if(before<=1.f&&!(withheld>0))return true;
        DamageSlot* vacant{};
        for(auto& item:damage){
            auto& old=item.saved;
            if(!old.actor.id){vacant=&item;continue;}
            if(old.actor.id!=actor.id&&old.component!=component)continue;
            if(!item.writing&&old.actor==actor&&old.component==component&&old.hit.owner==hit.owner&&
               old.hit.partner==hit.partner&&old.hp==before&&withheld>0&&before<=1.f){
                withheld=float((std::min)(double(old.amount)+withheld,double((std::numeric_limits<float>::max)())));
                if(!serial)serial=old.serial;
            }
            Drop(item);vacant=&item;
        }
        if(!(withheld>0))return true;
        saved.amount=withheld;saved.serial=serial;
        if(!vacant||!std::isfinite(withheld))return false;
        slot=vacant;ticket=++nextWrite;
        *slot={saved,ticket};++pendingDamage;
        return true;
    }
    bool Finish(Id body,float expected,bool ok){
        if(!slot)return ok;
        Guard guard(damageLock);
        if(slot->writing!=ticket)return false;
        float hp{};
        if(!ok||!Read(slot->saved,body,hp)||hp!=expected||hp<=0){Drop(*slot);return false;}
        slot->saved.hp=hp;slot->writing=0;
        return true;
    }
};
struct Write {
    Id body{},component{};
    Owner cause{};
    const char* path{};
    Decision rule{};
    float before{-1},withheld{};
    Actor victim{};
    FloorWrite pending{};
    float Limit(float amount){
        if(!body||!component||!std::isfinite(amount)||amount<=0)return amount;
        rule=PairedFloor(body,cause);
        if(!rule.floor)return amount;
        Id pool{};
        victim=Identify(body);
        if(!ReadHealth(native::game,victim,body,component,pool,before)){
            Trace(victim.id,rule,path,"unreadable health");return 0;
        }
        const auto loss=rule.Loss(before,amount);
        withheld=amount-loss;
        if(!loss)Trace(victim.id,rule,path,"no debit",0,before,before);
        return loss;
    }
    bool Begin(Id pool,float amount,std::uint8_t a=0,std::uint8_t b=0,std::uint8_t d=0,bool setter=false){
        if(!rule.floor||before<=0){Replaced(pool);return true;}
        if(setter)withheld=(std::min)(before,1.f);
        else if(withheld>0&&!WouldKill(pool,amount,a,b,d))withheld=0;
        return pending.Begin(victim,body,pool,rule,before,withheld);
    }
    void Result(float loss){
        if(!rule.floor||before<=0)return;
        const auto saved=GetLastError();
        Id pool{};float hp{};
        const bool read=ReadHealth(native::game,victim,body,component,pool,hp);
        const bool ok=pending.Finish(body,before-loss,read&&hp==before-loss);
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
    if(const auto* c=effectiveContact.Get();c&&c->component==component&&!c->projectile&&!c->bulletSerial&&
       (c->stockMelee||c->measuredCause==hits::Cause::MeasuredMelee)&&Weapon(c->weapon))
        return {c->victim,component,Owner::Guest,path};
    return {};
}

// Remember only the cause of a native death decision. Never store a replacement
// HP value or replay a kill. A different life or health component cannot inherit it.
struct MeleeDeath {
    encounter_join::EnemyBook::GuestLife life{};
    Actor actor{};
    Id component{};
    Owner owner{};
    Id released{},expiry{};
};
struct DeathSlot {
    SRWLOCK lock=SRWLOCK_INIT;
    MeleeDeath value{};
};
inline std::array<DeathSlot,encounter_join::MaxEnemies> deaths;
inline Owner Partner(Id body,Id id,Id now){
    const auto local=Registered(body,false);
    return Paired(local)&&local==enemies::book.HostPartner(id,now)?local:Owner::Unknown;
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
            // A later non-melee write to this victim must not inherit a hold.
            const auto* f=physicalBlow.Get();
            if(f&&f->incomingTarget)actor=Identify(f->incomingTarget);
        }
        if(actor.id){
            Id current{};
            if(!ReadHealth(native::game,actor,native::Resolve(actor.handle),pool,current,before)||before<=0.f)actor={};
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
        const auto owner=melee&&hp<before&&hp<1.f?Partner(body,actor.id,GetTickCount64()):Owner::Unknown;
        auto& slot=deaths[life.slot];
        Guard guard(slot.lock);
        if(enemies::book.BoundGuest(actor.id)!=life)return;
        auto& prior=slot.value;
        if(!Paired(owner)){
            if(prior.actor==actor)prior={};
            return;
        }
        if(before<1.f&&prior.actor==actor&&prior.component==pool&&prior.life==life)return;
        prior={life,actor,pool,owner,0,enemies::book.PartnerExpiry(life)};
    }
    ~GuestStrike()noexcept{
        if(!actor.id)return;
        const auto saved=GetLastError();
        Observe();
        SetLastError(saved);
    }
};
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
    if(d.actor!=actor||d.life.book!=life.book||d.life.peer!=life.peer||d.life.binding!=life.binding)return false;
    Id current{};float hp{};
    const auto owner=book.HostPartner(actor.id,now);
    const auto expiry=book.PartnerExpiry(life);
    const auto local=Registered(body,false);
    if(!ReadHealth(native::game,actor,body,d.component,current,hp)||hp>=1.f||book.BoundGuest(actor.id)!=life){
        d={};return false;
    }
    // Death withdraws the binding. A fresh living release or a different
    // signed fight is also a verdict. A still-paired page is not one.
    if(owner==Owner::Free||(Paired(owner)&&owner!=d.owner)){d={};return false;}
    if(!d.released&&life==d.life&&local==d.owner&&owner==d.owner){
        d.expiry=expiry;
        return true;
    }
    if(!d.released){
        if(life==d.life&&expiry)d.expiry=expiry;
        d.released=d.expiry&&d.expiry<now?d.expiry:now;
    }
    if(now>=d.released&&now-d.released>=1500){d={};return false;}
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
