// Included in standalone::enemies. Only this observation owns the physical-player fence.
inline terminal_finisher::Physical FinisherPhysical(const peer_death_damage::Target& target,terminal_finisher::PhysicalWitness* witness=nullptr){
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
    auto decision=terminal_finisher::ClassifyPhysical(a);
    const auto enemy=a[0].actor.handle,player=a[1].actor.handle;
    const auto offensive=[&](const Reading& r){return r.action.instance&&r.roles[0]==player&&r.roles[1]==enemy;};
    if(decision!=Role::Target&&a[1].action.instance&&!offensive(a[0])&&!offensive(a[1])&&
       r28_grab::EnemyHoldsPlayer(mem::game,target.body,enemy.generation,mem::Resolve(player),player.generation,0))decision=Role::Target;
    if(witness&&decision==Role::Target){
        const auto& local=a[1];const auto& h=local.actor.handle;
        *witness={local.actor.id,h.slot,local.action.instance,h.generation,local.action.generation,a[0].action.instance};
    }
    return decision;
}
inline void ObserveReturnedPhysicalInput(std::uintptr_t body){
    namespace tf=terminal_finisher;namespace mem=native_join::native;
    if(!tf::releases.Pending()||!body||body!=mem::Player(0))return;
    const auto link=CurrentLink();const auto player=guest_combat::Identify(body);
    victim_roots::Action action{},again{};
    if(!link.host||!link.Fresh(GetTickCount64())||!player.id||player.handle!=mem::Seat(0)||
       !victim_roots::ReadCurrent(player,body,action)||!victim_roots::ReadCurrent(player,body,again)||
       action!=again||!player.Matches(body)||body!=mem::Player(0))return;
    tf::releases.OrdinaryInput(guest_combat::Scope(link),{player.id,player.handle.slot,action.instance,player.handle.generation,action.generation},
        [](unsigned i){return book.TrialAt(i);},[&](const tf::ReleaseWatch& w){
            const auto actor=peer_death_damage::Resolve(base,w.life.target.hostId);
            if(!actor)return true; // The roster already observed native death of this original generation.
            const auto target=peer_death_damage::Identify(actor,w.life.target.hostId);
            if(!target.actor.id||target.actor.handle.generation!=w.life.generation)return false;
            return FinisherPhysical(target)==tf::Physical::Released;
        },GetTickCount64());
}
// Called before either stock entry point, including the generic peer-death cancellation.
inline bool PlayingVictimOwnsDeath(void* context,const peer_death_damage::Target& target,
        const finisher_presentation::Entry& e,std::uint64_t hit,float hp,bool bound,std::uint64_t now){
    namespace fp=finisher_presentation;namespace mem=native_join::native;
    if(!fp::ownsDeath||!e.wire||!e.clip.action)return false;
    const char* why=nullptr;
    victim_roots::Action action{};std::array<mem::Handle,4> roles{};std::uint64_t clip{};
    const auto& actor=target.actor;
    if(!bound||!target.Same()||actor.handle.slot!=e.clip.slot||actor.handle.generation!=e.key.generation)
        why="binding or connection changed";
    else if(hp==0)return fp::ledger.Hold(e,hit,now,true,nullptr);
    else if(!(hp>0))why="health unavailable";
    else if(FinisherPhysical(target)!=terminal_finisher::Physical::Released)why="physical role or unavailable";
    else if(!victim_roots::ReadCurrent(actor,target.body,action)||action.instance!=e.clip.action||
       action.name!=e.clip.move||action.generation!=e.clip.generation||!mem::Read(action.instance+0x1108,roles)||
       roles[1]!=actor.handle||roles[0]!=mem::Seat(1)||!victim_roots::NoActor(roles[2])||!victim_roots::NoActor(roles[3])||
       !victim_roots::RoleClip(tw_player_dodge_root::CurrentDefinition(action),1,clip)||clip!=e.clip.clip)why="victim action interrupted";
    else{
        const auto phase=bystander::clips::Script{base,context}.CurrentPhase(actor.id,clip);
        if(!phase||!std::isfinite(*phase)||*phase<0)why="victim phase unavailable";
        else if(*phase>=1.f)why="victim clip ended";
        else{
            victim_roots::Action again{};
            if(!target.Same()||!victim_roots::ReadCurrent(actor,target.body,again)||again!=action)
                why="victim action changed during phase readback";
        }
    }
    return fp::ledger.Hold(e,hit,now,false,why);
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
            (!c.relocatedHuman||(enemy_animation::Family(target.body)==2&&row.reportedShot==c.event.serial&&
                guest_combat::PriorHandleCurrentOrVacant(c.original.stamp,a)))&&!practice::Exact(a.id,target.component);
    };
    if(currentBody()&&!guest_combat::ReadHealth(base,a,target.body,target.component,component,hp))hp=-1;
    const auto continuity=[&](const hits::Stamp& prior){
        return prior.book==live.stamp.book&&prior.generation==a.handle.generation&&
            guest_combat::PriorHandleCurrentOrVacant(prior,a)&&currentBody();
    };
    tf::PhysicalWitness captured{};auto role=tf::Physical::Unavailable;
    const auto roles=[&]{
        captured={};role=tf::Physical::Unavailable;
        if(!currentBody())return role;
        role=FinisherPhysical(target,&captured);
        if(c.relocatedHuman){
            if(hp>c.event.health.before)return tf::Physical::Unavailable;
            if(role!=tf::Physical::Target&&role!=tf::Physical::Role){
                role=game.PeerDeathState(a.id)==encounter_join::PeerDeath::Ready?
                    tf::Physical::Released:tf::Physical::Unavailable;
            }
        }
        return role;
    };
    namespace fp=finisher_presentation;
    const fp::Key key{life.scope,life.target,life.book,life.generation};
    const auto wire=c.event.finisher.wire;
    if(fp::stageFirst||fp::ownsDeath)fp::ledger.Track(key,c.event.serial,wire,c.event.blow.cause,now);
    if(fp::stageFirst&&hp>0&&currentBody()&&FinisherPhysical(target)==tf::Physical::Released&&
       fp::ledger.Pending(key,wire,now,true)){result.held=true;return result;}
    if(fp::stageFirst)fp::ledger.SettledStage(key,wire,now,c.event.serial);
    if(fp::ownsDeath&&PlayingVictimOwnsDeath(game.context,target,fp::ledger.ForDeath(key,wire,c.event.blow.cause),c.event.serial,hp,currentBody(),now)){
        result.held=true;return result;
    }
    result.issued=tf::Service(row.slot,c,live,hp,continuity,roles,[&](const lethal_contacts::Key& key,auto safe,P& why,bool& zero){
        const bool prepareRagdoll=role==tf::Physical::Released;
        const auto fresh=[&]{
            float latest{};std::uintptr_t hpComponent{};
            if(!currentBody()){why=P::TargetBinding;return false;}
            if(!guest_combat::ReadHealth(base,a,target.body,target.component,hpComponent,latest)||latest!=hp){why=P::HpChanged;return false;}
            if(!safe()||(prepareRagdoll&&role==tf::Physical::Target)){why=P::PeerDeath;return false;}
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
            []{return true;},[]{},claim,key,&returned,&why,&writerZero,prepareRagdoll);
        zero=entered&&returned&&writerZero&&result.damage.after&&*result.damage.after==0;
        if(zero&&role==tf::Physical::Target)tf::releases.Arm(row.slot,life,c.event.serial,captured);
        return entered;
    },now);
    if(result.issued&&fp::ownsDeath)fp::ledger.Issued(key,wire);
    if(result.issued&&(fp::stageFirst||fp::ownsDeath))fp::ledger.Track(key,c.event.serial,wire,c.event.blow.cause,now,true);
    result.held=!result.issued;
    return result;
}
