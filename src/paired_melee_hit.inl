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
        if(matches(seen.rows[1-npc],native::Resolve(seat),seat)&&seat==native::Seat(i))
            return host==(i==0)?Owner::Host:Owner::Guest;
    }
    return {};
}
struct Decision {
    Owner owner{},cause{};
    bool outside{},floor{};
    float Loss(float hp,float request)const{return floor?(std::min)(request,(std::max)(0.f,hp-1.f)):request;}
};
inline bool Enabled(){
    return engaged::enabled||finisher_presentation::ownsDeath||finisher_presentation::stageFirst;
}
inline Decision PairedFloor(Id body,Owner cause){
    const bool host=activeHost.load();
    if(!Enabled()||!body||!Paired(cause)||host==activeGuest.load()||native_join::practiceProfile)return {};
    const auto owner=Registered(body,host);
    const bool outside=host&&Paired(owner)&&owner!=cause;
    return {owner,cause,outside,outside};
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
        d={owner,cause,Paired(owner)&&owner!=cause&&d.owner!=cause,false};
    }
    if(d.outside)Trace(Identify(body).id,d,path,"outside reaction");
    return d.outside;
}
struct Write {
    Id body{},component{};
    Owner cause{};
    const char* path{};
    Decision rule{};
    float before{-1};
    float Limit(float amount){
        if(!body||!component||!std::isfinite(amount)||amount<=0)return amount;
        rule=PairedFloor(body,cause);
        if(!rule.floor)return amount;
        Id pool{};
        if(!ReadHealth(native::game,Identify(body),body,component,pool,before)){
            Trace(Identify(body).id,rule,path,"unreadable health");return 0;
        }
        const auto loss=rule.Loss(before,amount);
        if(!loss)Trace(Identify(body).id,rule,path,"no debit",0,before,before);
        return loss;
    }
    void Result(float loss)const{
        if(!rule.floor||before<=0)return;
        const auto saved=GetLastError();
        Id pool{};float hp{};const auto actor=Identify(body);
        const bool read=ReadHealth(native::game,actor,body,component,pool,hp);
        if(loss>0)Trace(actor.id,rule,path,read&&hp>=1&&std::fabs(before-loss-hp)<.001f?"debit applied":"readback mismatch",
            0,before,read?hp:-1,false);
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
    std::atomic<Id> first{};
};
// A callback can keep reading its own snapshot while another callback checks
// or replaces the record. A stale reader may retire only its own observation.
inline std::array<std::atomic<std::shared_ptr<MeleeDeath>>,encounter_join::MaxEnemies> deaths;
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
    void Observe()const{
        const auto body=native::Resolve(actor.handle);
        Id current{};float hp{};
        if(!ReadHealth(native::game,actor,body,pool,current,hp)||hp==before)return;
        const auto life=enemies::book.BoundGuest(actor.id);
        if(!life.peer)return;
        // The stock predicate uses the integer term. A fractional remainder
        // still belongs in the guest packet and is never changed here.
        const auto owner=melee&&hp<before&&hp<1.f?Partner(body,actor.id,GetTickCount64()):Owner::Unknown;
        auto& slot=deaths[life.slot];
        auto prior=slot.load();
        if(!Paired(owner)){
            if(prior&&prior->life==life&&prior->actor==actor)slot.compare_exchange_strong(prior,{});
            return;
        }
        // A second write below the integer threshold cannot extend a wait.
        if(before<1.f&&prior&&prior->life==life&&prior->actor==actor&&prior->component==pool&&prior->owner==owner)return;
        auto next=std::make_shared<MeleeDeath>();
        next->life=life;next->actor=actor;next->component=pool;next->owner=owner;
        if(enemies::book.BoundGuest(actor.id)==life)slot.compare_exchange_strong(prior,next);
    }
    ~GuestStrike(){
        if(!actor.id)return;
        const auto saved=GetLastError();Observe();SetLastError(saved);
    }
};
inline bool DeferDeath(Id body,Id caller,Id now=GetTickCount64()){
    if(!retail::paired_death::Dispatch(caller)||!Enabled()||!activeGuest||activeHost||native_join::practiceProfile)return false;
    const auto actor=Identify(body);
    if(!actor.id||enemies::applyingHostHealth==actor.id)return false;
    const auto life=enemies::book.BoundGuest(actor.id);
    if(!life.peer)return false;
    auto& slot=deaths[life.slot];
    auto d=slot.load();
    if(!d||d->life!=life||d->actor!=actor)return false;
    Id current{};float hp{};
    if(Partner(body,actor.id,now)!=d->owner||enemies::book.BoundGuest(actor.id)!=life||
       !ReadHealth(native::game,actor,body,d->component,current,hp)||hp>=1.f){
        slot.compare_exchange_strong(d,{});
        return false;
    }
    Id first{};
    if(d->first.compare_exchange_strong(first,now)){
        Trace(actor.id,{d->owner,Owner::Guest},"paired melee death","deferred");
    }else if(now>=first&&now-first>=3000){
        slot.compare_exchange_strong(d,{});
        return false;
    }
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
