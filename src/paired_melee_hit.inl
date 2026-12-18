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
inline Owner Registered(Id body,bool host){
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
            return host==(i==0)?Owner::Host:Owner::Guest;
        }
    }
    return {};
}
struct Decision {
    Owner owner{},cause{};
    bool outside{};
    float Loss(float hp,float request)const{return outside?(std::min)(request,(std::max)(0.f,hp-1.f)):request;}
};
inline bool Enabled(){
    return engaged::enabled||finisher_presentation::ownsDeath||finisher_presentation::stageFirst;
}
inline Decision PairedFloor(Id body,Owner cause){
    const bool host=activeHost.load();
    if(!Enabled()||!body||!Paired(cause)||host==activeGuest.load()||native_join::practiceProfile)return {};
    const auto owner=Registered(body,host);
    const bool outside=host&&Paired(owner)&&owner!=cause;
    return {owner,cause,outside};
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
    if(!host&&activeGuest&&!native_join::practiceProfile){
        const auto actor=Identify(body);
        if(!actor.id||enemies::applyingHostHealth==actor.id)return false;
        const auto owner=enemies::book.HostPartner(actor.id,GetTickCount64());
        d={owner,cause,Paired(owner)&&owner!=cause&&d.owner!=cause};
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

// A measured lethal contact is only a candidate. A stock NPC death decision
// must actually have been deferred before the script can accept a living result.
struct MeleeDeath {
    encounter_join::EnemyBook::GuestLife life{};
    Actor actor{};
    Id component{};
    Owner owner{};
    Id released{},expiry{};
    bool deferred{},writing{},restored{};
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
        if(prior.restored&&prior.life==life&&prior.actor==actor)return;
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
// Only an active matching pair can start a hold. Once lost, neither a
// reconnect nor a second action can extend the original 1.5 second wait.
inline bool Waiting(MeleeDeath& d,encounter_join::EnemyBook::GuestLife life,Owner local,Owner owner,Id expiry,Id now){
    if(!d.released&&life==d.life&&local==d.owner&&owner==d.owner){
        d.expiry=expiry;
        return true;
    }
    if(!d.deferred)return false;
    if(!d.released){
        if(life==d.life&&expiry)d.expiry=expiry;
        d.released=d.expiry&&d.expiry<now?d.expiry:now;
    }
    return now>=d.released&&now-d.released<encounter_join::EnemyFreshMs;
}
inline bool SameLife(const MeleeDeath& d,const Actor& actor,encounter_join::EnemyBook::GuestLife life){
    return d.actor==actor&&d.life.book==life.book&&d.life.peer==life.peer&&d.life.binding==life.binding;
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
    if(d.restored||!SameLife(d,actor,life))return false;
    Id current{};float hp{};
    if(!ReadHealth(native::game,actor,body,d.component,current,hp)||hp>=1.f||
       !Waiting(d,life,Registered(body,false),book.HostPartner(actor.id,now),book.PartnerExpiry(life),now)||
       book.BoundGuest(actor.id)!=life){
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
    const auto life=book.BoundGuest(id);
    Id pool{};float hp{},capacity{};
    const auto valid=[&]{
        return life.peer&&life.slot==index&&SameLife(saved,Identify(body),life)&&book.BoundGuest(id)==life&&
            ReadHealth(native::game,saved.actor,body,saved.component,pool,hp,&capacity)&&hp<1.f;
    };
    const bool live=valid();
    {
        Guard guard(slot.lock);
        auto& d=slot.value;
        if(!d.deferred||d.writing||d.actor!=saved.actor||d.component!=saved.component||d.life!=saved.life)return false;
        if(!live||!Waiting(d,life,Registered(body,false),book.HostPartner(id,now),book.PartnerExpiry(life),now)){
            d={};return false;
        }
        saved=d;
    }
    reading.health=1.f;
    if(!saved.released)return true;
    const auto target=book.LivingVerdict(life,id,saved.owner,saved.released,now);
    if(!target||*target>capacity)return true;
    {
        Guard guard(slot.lock);
        auto& d=slot.value;
        if(!d.deferred||d.writing||d.life!=saved.life||d.actor!=saved.actor||d.component!=saved.component||
           d.released!=saved.released||!valid())return true;
        d.writing=true;
    }
    game.SetHealth(id,*target);
    float after{};
    const bool read=ReadHealth(native::game,saved.actor,body,saved.component,pool,after);
    if(read)reading.health=after;
    {
        Guard guard(slot.lock);
        if(slot.value.writing){slot.value.deferred=slot.value.writing=false;slot.value.restored=true;}
    }
    Trace(id,{saved.owner,Owner::Guest},"paired melee guest result",
        read&&after==*target?"host HP restored":"restore unconfirmed",0,hp,read?after:-1,false);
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
