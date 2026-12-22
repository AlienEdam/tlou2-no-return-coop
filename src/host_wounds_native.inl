// Included in standalone::guest_combat, on the native script thread.
inline bool InvokeWoundDebit(HealthDamage debit,void* component,float amount){
    __try{debit(component,amount,0,0,1,0);return true;}
    __except(NR_FREEZE_FILTER(74, r15_context::NativeException(GetExceptionCode()))){++nativeFaults;return false;}
}
struct GuestWoundWorld {
    void* context{};
    static bool CurrentAt(const hits::Event& e,const nr_enemy::Link& l,hits::Time now){
        return !l.host&&l.Fresh(now)&&Scope(l)==e.scope;
    }
    bool Current(const hits::Event& e)const{
        const auto l=enemies::CurrentLink();
        return context&&CurrentAt(e,l,GetTickCount64())&&enemies::worldActive&&native_join::shared.actorAllowed;
    }
    nr_enemy::View Row(const hits::Target& t)const{return enemies::book.TrialView(t.spawner,t.occurrence);}
    nr_enemy::Binding Find(std::uint64_t id)const{return nr_enemy::Adapter(enemies::base,context).IdentityBinding(id);}
};
template<class World> struct GuestWoundTarget {
    World& world;
    std::uintptr_t image;
    HealthDamage debit;
    rescue_damage::DebitBatch* observations{};
    host_wounds::Reading Read(const hits::Event& e,const hits::Stamp& prior,bool rosterOnly=false,bool attribution=false)const{
        using S=host_wounds::State;
        if(!world.Current(e))return {};
        const auto row=world.Row(e.target);
        if(!row.key||!row.sampled||!row.paired)return {};
        if(row.key.run!=e.scope.run||row.key.encounter!=e.scope.encounter||row.key.spawner!=e.target.spawner||
           row.key.occurrence!=e.target.occurrence||row.key.id!=e.target.guestId||
           row.peerId!=e.target.hostId||row.friendly||(prior&&row.key.book!=prior.book))return {S::Stale};
        const bool terminalReceipt=prior&&e.health.after==0;
        const auto retired=[&](const char* reason){
            return terminalReceipt?host_wounds::Reading{S::Retired,prior,0,row.peerKilled,row.killed,reason}:
                                   host_wounds::Reading{S::Stale};
        };
        if(rosterOnly)return retired("prior terminal binding retired");
        if(prior&&NativeHost::Recycled(prior,e.target.guestId))
            return retired("original entry now identifies another actor");
        if(attribution){if(!row.killed||!row.peerKilled||prior||e.health.after!=0)return {};}
        else if(row.killed)return {S::Dead,prior,0,row.peerKilled,true};
        else if(!row.alive||(!row.peerAlive&&!row.peerKilled))return {};
        const auto bound=world.Find(row.key.id);
        if(!bound)return {};
        const auto actor=Identify(bound.actor);
        if(actor.handle==native::Seat(0)||actor.handle==native::Seat(1))return {S::Stale};
        if(bound.id!=row.key.id||actor.id!=row.key.id||actor.handle.generation!=bound.generation||
           !row.AdmitsBody(actor.id,actor.handle.slot,actor.handle.generation))
            return retired(!actor.id?"registry actor failed identity readback":"registry actor identity or generation differs");
        std::uintptr_t component{};float hp{};
        if(!ReadHealth(image,actor,bound.actor,0,component,hp))return {};
        const hits::Stamp stamp{row.key.book,actor.handle.generation,actor.handle.slot,component};
        if(practice::Exact(actor.id,component))return {S::Stale};
        if(prior&&stamp!=prior)return retired(stamp.entry!=prior.entry?"registry handle changed":
            stamp.generation!=prior.generation?"registry generation changed":"same handle and generation changed health component");
        if(attribution)return {S::Dead,stamp,0,true,true};
        RetainMeasuredGunBody(e,row,bound.actor);
        return {S::Alive,stamp,hp,row.peerKilled,false,nullptr,bound.actor};
    }
    hits::Result Settle(const hits::Event& e,hits::Progress& progress)const{
        host_wounds::Debit debitResult{};
        const auto result=host_wounds::Settle(e,progress,*this,&debitResult);
        const auto& r=debitResult.confirmed;
        if(r.body&&interactions::enabled)
            rescue_damage::SignedDebit(enemies::scopeVersion.load(),GetTickCount64(),e,r.victim,
                {r.body,r.victim.component,r.hp},debitResult.before,reinterpret_cast<std::uintptr_t>(&InvokeWoundDebit),observations);
        // A retry may confirm the original debit. Only the HP readings span
        // that write. Body evidence starts at the confirmed, still-bound life.
        if(result!=hits::Result::Applied||progress.wound.state!=hits::WoundState::Changed||
           !clicker_reaction::Bullet(e.cause)||!limb_record::enabled.load())return result;
        const auto& stamp=progress.victim;
        limb_record::Pending hit{};
        hit.shot=limb_record::Contact(e.scope,e.target,false,true,
            {stamp.entry,e.target.guestId,stamp.generation},0,e.serial,
            e.hostContact.weapon?e.hostContact.weapon:e.bullet.weapon,e.blow.joint,0);
        // Resolve this exact life and component once, after the entire drain.
        hit.component=stamp.component;
        hit.family=&enemy_animation::Family;
        hit.Add({0,0,0,limb_record::Kind::Signed,e.serial,e.blow.joint,0,0,progress.wound.before,progress.wound.after});
        hit.Commit();
        return result;
    }
    bool Lower(const hits::Event& e,const host_wounds::Reading& measured)const{
        const auto fresh=Read(e,measured.victim);
        if(fresh.state!=host_wounds::State::Alive||fresh.victim!=measured.victim||fresh.hp!=measured.hp||
           e.health.after<=0||fresh.hp<=e.health.after)return false;
        if(!debit)return false;
        const enemies::HealthScope owner(e.target.guestId);
        const ScopedDebit signedHit(fresh.victim.component);
        // The retail component accepts fractional damage. The requested difference
        // is strictly nonlethal and uses the same component checked above.
        const guest_combat::Actor victim{{fresh.victim.entry,fresh.victim.generation,0},e.target.guestId};
        const auto body=melee_trace::memory.load()?native::Resolve(victim.handle):0;
        clicker_reaction::Sample sample{};
        const bool observe=body&&victim.Matches(body)&&enemy_animation::Family(body)==1;
        auto* previous=clicker_reaction::observing.Get();
        if(observe){
            sample.body=body;sample.fiber=reinterpret_cast<std::uintptr_t>(GetCurrentFiber());
            clicker_reaction::observing.Set(&sample);
        }
        InvokeWoundDebit(debit,reinterpret_cast<void*>(fresh.victim.component),fresh.hp-e.health.after);
        if(observe){
            clicker_reaction::observing.Set(previous);
            if(victim.Matches(body))wound_observation::journal.Record({e.scope,e.target,e.serial,true},
                body,victim.handle.slot,victim.handle.generation,sample,GetTickCount64());
        }
        // A guarded native can fault after entering. Only readback can settle this call.
        return true;
    }
};
