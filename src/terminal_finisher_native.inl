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
// Evaluate in retail read order. A readable empty controller is distinct from an unreadable actor.
inline const char* VictimClipCheck(const guest_combat::Actor& actor,std::uintptr_t body,
        const finisher_presentation::Clip& expected,victim_roots::Action& action){
    namespace mem=native_join::native;
    if(!victim_roots::ReadCurrent(actor,body,action))return "victim current action unreadable";
    if(!action.instance)return "victim current action empty";
    const bool replaced=action.instance!=expected.action;
    if(replaced&&!expected.SameStage(action))return "victim action instance changed";
    if(action.name!=expected.move)return "victim action name changed";
    if(!replaced&&action.generation!=expected.generation)return "victim action generation changed";
    std::array<mem::Handle,4> roles{};
    if(!mem::Read(action.instance+0x1108,roles))return "victim role handles unreadable";
    if(!victim_roots::SameHandle(roles[1],actor.handle))return "victim role handle changed";
    if(!victim_roots::SameHandle(roles[0],mem::Seat(1)))return "partner role handle changed";
    if(!victim_roots::NoActor(roles[2]))return "third role occupied";
    if(!victim_roots::NoActor(roles[3]))return "fourth role occupied";
    const auto definition=tw_player_dodge_root::CurrentDefinition(action);
    if(!definition)return "victim definition unavailable";
    std::uint64_t clip{};
    if(!victim_roots::RoleClip(definition,1,clip))return "victim role clip unreadable";
    if(clip!=expected.clip)return "victim role clip changed";
    if(replaced){
        // Stock can change allocations. Require the same authored step and both original roles and clips.
        const auto partner=mem::Seat(1);
        std::uint64_t partnerClip{};
        if(!expected.definition||definition!=expected.definition||!expected.partnerClip||
           partner.slot!=expected.partnerSlot||partner.generation!=expected.partnerGeneration||
           !victim_roots::SameHandle(roles[0],partner)||!victim_roots::RoleClip(definition,0,partnerClip)||
           partnerClip!=expected.partnerClip)return "replacement does not match signed performers";
        victim_roots::Action again{};
        if(!victim_roots::ReadCurrent(actor,body,again)||again!=action||mem::Seat(1)!=partner)
            return "replacement changed during readback";
    }
    return nullptr;
}
inline void ObserveReplicaLethalStep(const guest_combat::Actor& actor,std::uintptr_t component,bool nestedDebit){
    namespace fp=finisher_presentation;
    const auto now=GetTickCount64();const auto link=CurrentLink();
    if(!link.Fresh(now))return;
    const auto e=fp::ledger.ForComponent(component,guest_combat::Scope(link),now);
    if(!e.wire||actor.id!=(link.host?e.key.target.hostId:e.key.target.guestId)||
       actor.handle.slot!=e.clip.slot||actor.handle.generation!=e.key.generation)return;
    victim_roots::Action action{};
    if(!VictimClipCheck(actor,native_join::native::Resolve(actor.handle),e.clip,action))
        fp::ledger.LethalStep(e,now,nestedDebit);
}
struct VictimDeathPlan {bool waiting{},debit{};float phase{-1};};
template<class Released,class Check,class Phase,class Stable>
inline VictimDeathPlan PlanVictimDeath(const peer_death_damage::Target& target,
        const finisher_presentation::Entry& e,std::uint64_t hit,float hp,bool bound,std::uint64_t now,
        Released released,Check check,Phase readPhase,Stable stable,std::uint64_t signedWire=0,bool hostMeleeDeath=false){
    namespace fp=finisher_presentation;
    if(!fp::ownsDeath||!e.wire||(signedWire&&signedWire!=e.wire)||e.fallback||e.issued||!hit||(e.hit&&hit!=e.hit))return {};
    if(!e.clip.action){
        if(bound&&target.Same()&&hp>0&&e.bindingStarted&&released())
            return {fp::ledger.AwaitingPublication(e,hit,now)};
        return {};
    }
    const auto& actor=target.actor;
    const char* why=nullptr;float phase=-1;bool capExpired=false;
    if(!bound)why="connection or roster changed";
    else if(!target.Same())why="target binding changed";
    else if(actor.handle.slot!=e.clip.slot)why="victim slot changed";
    else if(actor.handle.generation!=e.key.generation)why="victim generation changed";
    else if(target.component!=e.clip.component)why="health component changed";
    else if(hp==0)return {e.debitZero||fp::ledger.Hold(e,hit,now,true,nullptr)};
    else if(!(hp>0))why="health unavailable";
    else if(e.debitTick)why="previous health debit";
    else if(!released())why="physical role or unavailable";
    else{
        victim_roots::Action action{};
        why=check(action);
        const bool empty=why&&std::string_view(why)=="victim current action empty";
        const bool retired=empty&&e.lethalMarker&&fp::ledger.RetiredMarkerCurrent(e,signedWire,hit);
        // This hit already waited on this exact victim role at a measured phase. Once
        // stock releases the role, settle the host kill without starting a new attack.
        const bool heldHostKill=why&&hostMeleeDeath&&e.hold&&e.hit==hit&&now>=e.hold&&
            now>=e.clip.started&&now-e.clip.started<e.clip.length+250&&
            e.bindingRoute!=fp::BindingRoute::None&&guest_combat::originalHealth&&fp::ledger.HeldDeathCurrent(e,hit);
        if(heldHostKill&&empty&&stable(action)&&target.Same())return {false,true};
        if(heldHostKill&&why&&std::string_view(why)=="fourth role occupied"&&
           e.clip.SameStage(action)&&stable(action))return {true};
        if(!why||empty){
            if(now<e.clip.started)why="clip clock precedes start";
            else if(retired&&(e.lethalMarker<e.clip.started||now<e.lethalMarker))why="invalid lethal marker time";
            else if(retired&&now-e.lethalMarker>fp::RetiredMarkerCapMs){
                capExpired=true;why="retired lethal marker safety cap";
            }
            else if(!e.lethalMarker&&now-e.clip.started>=e.clip.length+250)why="clip deadline";
            else if(empty&&!retired)why=e.lethalMarker?"retired lethal marker lacks signed hit":"victim current action empty";
            else if(!guest_combat::originalHealth)why="stock health method unavailable";
            else if(retired)return {false,true};
            else{
                const auto measured=readPhase();
                if(!measured)why="victim phase unavailable";
                else if(!target.Same()||!stable(action))
                    why="victim action changed during phase readback";
                else{
                    phase=*measured;
                    if(e.lethalMarker||phase>=1.f)return {false,true,phase};
                    return {fp::ledger.Hold(e,hit,now,false,nullptr)};
                }
            }
        }
    }
    fp::ledger.Checked(e,why,now);
    fp::ledger.Hold(e,hit,now,false,why,capExpired);
    return {};
}
inline VictimDeathPlan PlayingVictimOwnsDeath(void* context,const peer_death_damage::Target& target,
        const finisher_presentation::Entry& e,std::uint64_t hit,float hp,bool bound,std::uint64_t now,std::uint64_t signedWire=0,bool hostMeleeDeath=false){
    return PlanVictimDeath(target,e,hit,hp,bound,now,
        [&]{return FinisherPhysical(target)==terminal_finisher::Physical::Released;},
        [&](auto& action){
            const auto why=VictimClipCheck(target.actor,target.body,e.clip,action);
            if(why&&action.instance&&action.instance!=e.clip.action)finisher_presentation::ledger.Displaced(e,action);
            return why;
        },
        [&]{return bystander::clips::Script{base,context}.CurrentPhase(target.actor.id,e.clip.clip);},
        [&](const auto& action){victim_roots::Action again{};return victim_roots::ReadCurrent(target.actor,target.body,again)&&again==action;},signedWire,hostMeleeDeath);
}
// The signed kill and the local lethal marker or completed role agree. Reproduce just the stock health
// call with the victim role still attached. Both callers hold the same one-shot claim as stock.
inline bool DebitFinisher(const peer_death_damage::Target& target,const finisher_presentation::Entry& e,
        std::uint64_t hit,float hp,float phase,encounter_join::PeerDeathDamage& receipt){
    namespace gc=guest_combat;
    const HealthScope mirror(target.actor.id);const gc::ScopedDebit signedHit(target.component);
    gc::originalHealth(reinterpret_cast<void*>(target.component),hp,0,0,1,0);
    float after{};std::uintptr_t component{};
    const bool read=target.Same()&&gc::ReadHealth(base,target.actor,target.body,target.component,component,after);
    receipt={hp,static_cast<int>(std::ceil(hp)),read?std::optional<int>{static_cast<int>(std::ceil(after))}:std::nullopt};
    const bool zero=read&&after==0;
    finisher_presentation::ledger.Debit(e,hit,GetTickCount64(),phase,zero);
    return zero;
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
    if(!row.AdmitsBody(a.id,a.handle.slot,a.handle.generation))return result;
    tf::Binding live{{row.key.book,a.handle.generation,a.handle.slot,target.component},target.body};
    const auto outside=[&]{return guest_combat::paired_hit::Melee(c.event)&&
        guest_combat::paired_hit::PairedFloor(target.body,guest_combat::paired_hit::Owner::Guest,guest_combat::paired_hit::Finishing(c.event)).outside;};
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
        if(!currentBody()||outside())return role;
        role=FinisherPhysical(target,&captured);
        if(!c.relocatedHuman&&role==tf::Physical::Role&&hostage_release::Gun(c.event)&&
           hostage_release::Holding({life.scope,life.target,live.stamp},true))
            return role=tf::Physical::Captive;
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
    const auto entry=fp::ownsDeath?fp::ledger.ForDeath(key,wire,c.event.blow.cause):fp::Entry{};
    const auto plan=entry.wire?PlayingVictimOwnsDeath(game.context,target,entry,c.event.serial,hp,currentBody(),now,wire):VictimDeathPlan{};
    if(plan.waiting){result.held=true;return result;}
    bool usedDebit=false;
    result.issued=tf::Service(row.slot,c,live,hp,continuity,roles,[&](const lethal_contacts::Key& key,auto safe,P& why,bool& zero){
        const bool prepareRagdoll=role==tf::Physical::Released;
        const auto fresh=[&]{
            float latest{};std::uintptr_t hpComponent{};
            if(!currentBody()){why=P::TargetBinding;return false;}
            if(!guest_combat::ReadHealth(base,a,target.body,target.component,hpComponent,latest)||latest!=hp){why=P::HpChanged;return false;}
            if(outside()||!safe()||(prepareRagdoll&&role==tf::Physical::Target)){why=P::PeerDeath;return false;}
            return true;
        };
        // ClaimShot rolls back its provisional slot on any failed validation. The common
        // roster's one-shot debit latch is the last fallible operation before native entry.
        const auto claim=[&]{
            why=lethal_contacts::ClaimShot(row.slot,key,c.event.serial,[&]{fresh();return why;},[&]{
                return !outside()&&current(false,life.generation,true);
            });
            return why==P::None;
        };
        if(plan.debit&&role==tf::Physical::Released&&fresh()){
            const auto verify=PlayingVictimOwnsDeath(game.context,target,entry,c.event.serial,hp,currentBody(),GetTickCount64(),wire);
            if(verify.debit&&claim()){
                zero=DebitFinisher(target,entry,c.event.serial,hp,verify.phase,result.damage);
                if(!zero&&
                   lethal_contacts::ReleaseUnconfirmedDebit(row.slot,key,c.event.serial)){
                    current(false,life.generation,false,true);
                    return false;
                }
                usedDebit=true;
                return true;
            }
            if(why!=P::None)return false;
        }
        bool returned=false,writerZero=false;
        const bool entered=lethal_blow::Apply(base,game,target,link,c.event.blow,fresh,result.damage,
            []{return true;},[]{},claim,key,&returned,&why,&writerZero,prepareRagdoll);
        zero=entered&&returned&&writerZero&&result.damage.after&&*result.damage.after==0;
        if(zero&&role==tf::Physical::Target)tf::releases.Arm(row.slot,life,c.event.serial,captured);
        if(zero)hostage_release::watch.Applied(c.event,live.stamp,true);
        return entered;
    },now);
    if(result.issued&&!usedDebit&&fp::ownsDeath)fp::ledger.Issued(key,wire);
    if(result.issued&&(fp::stageFirst||fp::ownsDeath))fp::ledger.Track(key,c.event.serial,wire,c.event.blow.cause,now,!usedDebit);
    result.held=!result.issued;
    return result;
}
