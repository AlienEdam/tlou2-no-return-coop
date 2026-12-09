// Included in standalone::enemies. Only this observation owns the physical-player fence.
inline terminal_finisher::Physical FinisherPhysical(const peer_death_damage::Target& target){
    namespace mem=native_join::native;
    using Role=terminal_finisher::Physical;
    struct Reading {
        guest_combat::Actor actor{};victim_roots::Action action{};std::array<mem::Handle,4> roles{};
        bool operator==(const Reading&)const=default;
    };
    const auto sample=[&](std::array<Reading,3>& all){
        const std::array<mem::Handle,3> handles{target.actor.handle,mem::Seat(0),mem::Seat(1)};
        if(!handles[1].slot||!handles[2].slot||handles[1]==handles[2]||!target.Same())return false;
        for(unsigned i=0;i<all.size();++i){
            auto& r=all[i];const auto body=mem::Resolve(handles[i]);r.actor=guest_combat::Identify(body);
            if(!r.actor.id||r.actor.handle!=handles[i]||!victim_roots::ReadCurrent(r.actor,body,r.action))return false;
            std::uintptr_t instance{};
            if(!victim_roots::ReadCurrentInstance(r.actor,body,instance)||instance!=r.action.instance)return false;
            if(instance&&(!r.action.generation||!mem::Read(instance+0x1108,r.roles)))return false;
            for(auto& role:r.roles)role.reserved=0;
        }
        return all[0].actor==target.actor&&handles[1]==mem::Seat(0)&&handles[2]==mem::Seat(1);
    };
    std::array<Reading,3> a{},b{};
    if(!sample(a)||!sample(b)||a!=b)return Role::Unavailable;
    return terminal_finisher::ClassifyPhysical(a);
}
template<class Current>
encounter_join::DeathAttempt ServiceTerminalFinisher(Game& game,const nr_enemy::View& row,const nr_enemy::Link& link,Current current){
    namespace tf=terminal_finisher;namespace mem=native_join::native;using P=hits::ShotPrecondition;
    encounter_join::DeathAttempt result{};result.recheckBeforeDamage=true;
    const auto now=GetTickCount64();
    const auto life=tf::Identity(guest_combat::Scope(link),{row.key.spawner,row.key.occurrence,row.peerId,row.key.id},row);
    const auto c=tf::journal.Get(row.slot,life,row.terminalFinisher);
    if(!c.event.serial||c.retired)return result;
    const auto target=peer_death_damage::Identify(peer_death_damage::Resolve(base,row.key.id),row.key.id);
    const auto& a=target.actor;std::uintptr_t component{};float hp=-1;
    tf::Binding live{{row.key.book,a.handle.generation,a.handle.slot,target.component},target.body};
    const auto currentBody=[&]{
        const auto connection=CurrentLink();
        return connection.host&&connection.Same(link)&&connection.Fresh(GetTickCount64())&&worldActive&&native_join::shared.actorAllowed&&
            !native_join::practiceProfile.load()&&current(false,life.generation)&&target.Same()&&
            peer_death_damage::Resolve(base,row.key.id)==target.body&&peer_death_damage::Supported(base,target)&&
            guest_combat::InfectedHealthTarget(base,target.body)&&!practice::Exact(a.id,target.component);
    };
    if(currentBody())guest_combat::ReadHealth(base,a,target.body,target.component,component,hp);
    const auto continuity=[&](const hits::Stamp& prior){
        return prior.book==live.stamp.book&&prior.generation==a.handle.generation&&
            guest_combat::PriorHandleCurrentOrVacant(prior,a)&&currentBody();
    };
    const auto roles=[&]{return currentBody()?FinisherPhysical(target):tf::Physical::Unavailable;};
    result.issued=tf::Service(row.slot,c,live,hp,continuity,roles,[&](const lethal_contacts::Key& key,auto safe,P& why,bool& zero){
        const auto fresh=[&]{
            float latest{};std::uintptr_t hpComponent{};
            if(!currentBody()){why=P::TargetBinding;return false;}
            if(!guest_combat::ReadHealth(base,a,target.body,target.component,hpComponent,latest)||latest!=hp){why=P::HpChanged;return false;}
            if(!safe()){why=P::PeerDeath;return false;}
            return true;
        };
        // ClaimShot rolls back its provisional slot on any failed validation. The common
        // roster's one-shot debit latch is the last fallible operation before native entry.
        const auto claim=[&]{
            why=lethal_contacts::ClaimShot(row.slot,key,c.event.serial,[&]{fresh();return why;},[&]{
                return current(false,life.generation,true);
            });
            return why==P::None;
        };
        bool returned=false,writerZero=false;
        const bool entered=lethal_blow::Apply(base,game,target,link,c.event.blow,fresh,result.damage,
            []{return true;},[]{},claim,key,&returned,&why,&writerZero);
        zero=entered&&returned&&writerZero&&result.damage.after&&*result.damage.after==0;
        return entered;
    },now);
    result.held=!result.issued;
    return result;
}
