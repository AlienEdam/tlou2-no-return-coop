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
// A guest may request its own finisher, but only the host's death order may
// finish the copy. Unknown ownership never makes a local pairing authoritative.
inline Decision PairedFloor(Id body,Owner cause){
    const bool host=activeHost.load();
    if(!body||!Paired(cause)||host==activeGuest.load()||native_join::practiceProfile)return {};
    const auto local=Registered(body,host);
    auto owner=local;
    if(!host){
        const auto actor=Identify(body);
        if(!actor.id||enemies::applyingHostHealth==actor.id)return {};
        bool waitForDeath{};
        owner=enemies::book.HostPartner(actor.id,GetTickCount64(),Paired(local),&waitForDeath);
        if(!Paired(owner)&&Paired(local))return {Owner::Unknown,cause,true,true};
        // Free permits the full request. It cannot prove a new pair hasn't
        // started between host polls. Only defer the guest copy's last HP.
        if(waitForDeath&&!Paired(owner)&&cause==Owner::Guest)return {owner,cause,false,true};
    }
    const bool outside=Paired(owner)&&owner!=cause;
    return {owner,cause,outside,outside||(!host&&Paired(owner))};
}
inline void Trace(Id id,Decision d,const char* path,const char* reason,Id serial=0,float before=-1,float after=-1,bool suppressed=true){
    if(engaged::traceGates)engaged::gateJournal.Note({enemies::scopeVersion.load(),id,GetTickCount64(),0,serial,
        path,reason,Paired(d.owner)?int(d.owner==Owner::Host):-1,int(d.cause==Owner::Host),0,int(suppressed),before,after,int(activeHost.load())});
}
inline bool OutsideGuest(const Actor& a){
    const auto body=native::Resolve(a.handle);
    return activeGuest&&a.Matches(body)&&PairedFloor(body,Owner::Guest).outside;
}
inline bool OtherPlayer(Id body,native::Handle source,const char* path){
    source.reserved=0;
    if(!source.slot||!native::Resolve(source)||(source!=native::Seat(0)&&source!=native::Seat(1)))return false;
    const auto d=PairedFloor(body,activeHost.load()==(source==native::Seat(0))?Owner::Host:Owner::Guest);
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
    // Preserve the owner's actual lethal request while its copy waits for host death.
    // Do not manufacture a measured zero or infer damage from a dry weapon event.
    void OwnerRequest(float requested)const{
        if(!rule.floor||rule.outside||before<=0||requested<before)return;
        auto* c=effectiveContact.Get();
        if(!c||c->component!=component||c->victim!=body||!c->reportable||c->described||
           c->terminalReported||c->nativeWeaponMelee||c->bulletSerial||c->projectile)return;
        // Preserve a verified stock finishing request only if the final read
        // matches our limit. Armor, dry contacts and partial losses still use stock readback.
        if(c->healthOnlyWrite&&c->healthOnlyAmount&&before==c->initialHealth&&rule.cause==Owner::Guest)
            c->limitedHealthOnly=(std::min)(before,1.f);
        if(c->Measuring()&&c->measuredCause==hits::Cause::MeasuredMelee&&
           c->copies->QueueContact(c->scope,c->copy,before,GetTickCount64(),*c->channel,c->move,c->local,true))
            c->described=true;
    }
    void Result(float loss)const{
        if(!rule.floor)return;
        const auto saved=GetLastError();
        Id pool{};float hp{};const auto actor=Identify(body);
        const bool read=ReadHealth(native::game,actor,body,component,pool,hp);
        Trace(actor.id,rule,path,read&&hp>=1&&std::fabs(before-loss-hp)<.001f?"debit applied":"readback mismatch",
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
inline Write Local(Id component,const char* path){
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
}
