// Included inside standalone::enemies, with the same actor resolver as wave births.
inline auto& bossCensus=boss_infected::census;

inline bool IndependentRootSpace(std::uintptr_t actor);
inline bool FreeOpening(const wave_spawns::LocalBody& body,boss_infected::Row& row,std::uint64_t now);

inline unsigned BossFamily(std::uintptr_t actor){
    bool readable{};std::uintptr_t table{};
    const auto family=enemy_animation::ReadFamily(actor,readable);
    if(family||!readable)return family;
    return native_join::native::Read(actor,table)&&table==base+boss_infected::DogClass?boss_infected::DogFamily:0;
}
// The pinned type predicate runs on the script pass only.
inline bool BossDog(std::uintptr_t actor){
    std::uintptr_t type{};
    return dog::pins&&BossFamily(actor)==boss_infected::DogFamily&&native_join::native::Read(actor+0x40,type)&&type&&
        enemy_ping_stock::retail::IsDog(base,type);
}
// A shared body can still hang on its chain. Watch for its release on this PC.
inline void WatchChain(boss_infected::Room room,boss_infected::Row& row,std::uint64_t now){
    if((row.released&&row.unchainedAt)||room.sub!=boss_infected::Rattler)return;
    const native_join::native::Handle handle{row.body.handle,row.body.generation};
    const auto actor=native_join::native::Resolve(handle);
    std::uintptr_t script{},state{};
    if(!row.unchainedAt&&actor&&guest_combat::Identify(actor).id==row.body.id&&
       native_join::native::Read(actor+0x220,script)&&script&&native_join::native::Read(script+0x38,state)){
        row.chain=state;
        if(chains::Held(state)&&!row.chainedAt)row.chainedAt=now;
        if(state==chains::Unchained){row.unchainedAt=now;chains::seen.Note(row.body.id,now);}
    }
    if(row.released)return;
    if(actor&&guest_combat::Identify(actor).id==row.body.id&&FreeOpening({row.body.id,actor,row.body.generation,row.body.handle},row,now))
        boss_infected::Free(room.scope,row.body,now);
}
inline const char* InspectBossBody(void* context,const nr_enemy::Link& link,boss_infected::Room room,
                                  boss_infected::Row& row,std::uint64_t now){
    const auto& candidate=row.body;
    const auto local=book.Local(candidate.id);
    const bool assault=room.sub==boss_infected::Rattler;
    if(assault){
        row.registration=boss_infected::reservations.Get(room.scope,candidate.id);
        if(!local.key&&row.registration!=boss_infected::Registration::Absent)return "constructor reserved";
        if(!local.key&&row.ambiguous)return "competing draw";
    }
    if(row.registered){
        if(!local.key||local.key.spawner!=row.spawner||local.key.occurrence!=row.occurrence)return "original life left";
        const auto life=book.ScriptBody(local.key,candidate.generation,candidate.handle);
        row.hostLive=life.hostLive;row.hostDeath=life.hostDeath;
        row.peer=local.peerId;row.peerAlive=local.peerAlive;row.peerDead=local.peerKilled;
        if(local.killed){row.dead=now;return "local roster dead";}
        if(!life.valid)return "different or retired life";
        WatchChain(room,row,now);
        row.paired=life.pairedAt;
        // Leave all ongoing live replication and already bound deaths to the roster.
        if(row.paired)return row.recovered?"late death bound":"bound";
        if(link.host||!local.paired||local.peerAlive||!local.alive)return "waiting for live pair";
    }
    namespace mem=native_join::native;
    const mem::Handle handle{candidate.handle,candidate.generation};
    const auto actor=mem::Resolve(handle);
    const bool canine=actor&&boss_infected::HasDogs(room.sub)&&BossDog(actor);
    if(!actor||actor==mem::Player(0)||actor==mem::Player(1)||
       (!canine&&enemy_animation::Family(actor)!=boss_infected::Family(room.sub)))
        return "retired handle or wrong family";
    const wave_spawns::LocalBody body{candidate.id,actor,candidate.generation,candidate.handle};
    wave_spawns::Signature signature{};
    if(canine){
        if(SameWaveBody(body)){signature.npcClass=boss_infected::DogClass;signature.archetype=boss_infected::DogType;}
    }else WaveSignature(body,&signature);
    if(!signature.npcClass||!signature.archetype)return "signature unavailable";
    if((row.registered||row.verified)&&row.signature!=signature)return "signature changed";
    row.signature=signature;
    const bool human=boss_rooms::HasNames(room.sub,boss_rooms::Identity::HumanName);
    const bool scripted=boss_infected::ScriptRoom(room.sub);
    if(scripted){
        const auto rig=r97_commands::ReceiverSkeleton(actor);
        if(!rig||(row.skeleton&&row.skeleton!=rig)||!bossCensus.UniqueName(room,candidate)||
           !boss_infected::NamedKey(room.sub,candidate.id,signature.archetype,signature.npcClass,rig))
            return "unknown or changed scripted body";
        row.skeleton=rig;
    }else if(human){
        if(row.constructor||(local.key&&!local.enrolledHandle))return "existing constructor";
        const auto skeleton=r97_commands::ReceiverSkeleton(actor);
        if(!skeleton||(row.skeleton&&row.skeleton!=skeleton))return "unknown or changed human rig";
        row.skeleton=skeleton;
        if(!bossCensus.UniqueName(room,candidate))return "ambiguous human name";
    }else if(room.sub==boss_rooms::Arcade){
        if(!local.key)return "no verified return";
    }else if(assault?!boss_infected::NamedKey(room.sub,candidate.id,signature.archetype):
       !boss_infected::SupportedBody(candidate.id,signature.archetype))
        return "unsupported archetype";
    if(canine){
        const auto identity=guest_combat::Identify(actor);std::uintptr_t component{};float hp{};
        if(identity.id!=candidate.id||identity.handle!=handle||
           !guest_combat::ReadHealth(base,identity,actor,0,component,hp)||hp<=0)return "unconfirmed dog life";
    }else if(enemy_death::retail::ReadBound(base,actor,candidate.id,candidate.generation)!=enemy_death::Life::Alive)
        return "unconfirmed life";
    const auto resolved=nr_enemy::Adapter(base,context).RootIdentity(candidate.id);
    if(resolved.actor!=actor||resolved.id!=candidate.id||resolved.generation!=candidate.generation)
        return "id lookup differs";
    Game query{context};
    const auto faction=query.Faction(candidate.id);
    if(query.Faulted())return "no living hostile";
    row.faction=faction;row.playerFaction=query.Faction(encounter_join::PlayerSymbol);
    if(query.Faulted()||faction==row.playerFaction||((assault||human)&&(!faction||!row.playerFaction))||
       !query.ReadEnemyLife(candidate.id).alive||query.Faulted())return "no living hostile";
    if(assault&&!local.key){
        nr_enemy::pose::NativePose pose{};
        if(!row.initialAt&&enemy_animation::ReadRoot(actor,pose)){
            row.initial={pose.position[0],pose.position[1],pose.position[2]};
            if(wave_spawns::ValidPoint(row.initial))row.initialAt=now;
            else row.initial={};
        }
        WatchChain(room,row,now);
    }
    const auto latest=channel.Raw();
    if(!latest.Same(link)||latest.host!=link.host||!latest.Fresh(query.Tick())||room.scope!=scopeVersion.load()||
       !worldActive||!native_join::shared.actorAllowed||!SameWaveBody(body)||mem::Resolve(handle)!=actor)
        return "scope or handle changed";
    if(scripted&&(!bossCensus.Unique(room,row)||boss_infected::current.load()!=
       boss_infected::Encounter{room.node,room.sub,room.attempt,room.run}||
       !(channel.PeerCapabilities()&nr_enemy::CapAuthority)))return "room or body changed";
    if(!assault)return boss_infected::Admit(book,room,row,now);
    const boss_infected::Encounter expected{room.node,room.sub,room.attempt,room.run};
    if(!bossCensus.Unique(room,row)||boss_infected::current.load()!=expected||
       !(channel.PeerCapabilities()&nr_enemy::CapAuthority)||native_join::practiceProfile)return "room or identity changed";
    if(local.key)return boss_infected::Admit(book,room,row,now);
    return waveOrders.WithoutWave(WaveScope(link),candidate.id,[&]{
        if(boss_infected::current.load()!=expected||room.scope!=scopeVersion.load()||
           !bossCensus.Unique(room,row)||!SameWaveBody(body))return "room or identity changed";
        return boss_infected::Admit(book,room,row,now);
    });
}

template<class Inspect>
inline void ServiceBossBodies(const nr_enemy::Link& link,std::uint64_t version,std::uint64_t now,bool eligible,
                              boss_infected::Encounter place,Inspect inspect){
    if(!eligible||!version||!link.Fresh(now)||native_join::practiceProfile||!native_join::shared.actorAllowed||
       !place.Matches(link.run)||place!=boss_infected::current.load()||
       !(boss_infected::SupportedRoom(place.node,place.sub)||(boss_infected::OrdinaryRoom(place.node,place.sub)&&place.attempt))||
       link.hostBoot==link.joinBoot||version!=scopeVersion.load()){
        if(bossCensus.Enabled())bossCensus.Activate({});
        return;
    }
    const boss_infected::Room room{version,link.hostBoot,link.joinBoot,place.sub,link.run,link.encounter,link.host,place.node,place.attempt};
    bossCensus.Activate(room);
    std::unique_lock guard(spawnCalls,std::try_to_lock);
    if(!guard)return;
    for(unsigned i=0;i<4;++i){
        boss_infected::Row row{};
        if(!bossCensus.Take(room,now,row))break;
        if(place!=boss_infected::current.load()||version!=scopeVersion.load())break;
        row.gate=inspect(room,row);
        if(!row.registered&&row.verified!=now)row.verified=0;
        if(place!=boss_infected::current.load()||version!=scopeVersion.load())break;
        bossCensus.Store(room,row);
    }
}
