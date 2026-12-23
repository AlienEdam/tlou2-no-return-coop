// Included inside standalone::enemies, with the same actor resolver as wave births.
inline auto& bossCensus=boss_infected::census;

inline const char* InspectBossBody(void* context,const nr_enemy::Link& link,boss_infected::Room room,
                                  boss_infected::Row& row,std::uint64_t now){
    const auto& candidate=row.body;
    const auto local=book.Local(candidate.id);
    if(row.registered){
        if(!local.key||local.key.spawner!=row.spawner||local.key.occurrence!=row.occurrence)return "original life left";
        const auto life=book.ScriptBody(local.key,candidate.generation,candidate.handle);
        row.hostLive=life.hostLive;row.hostDeath=life.hostDeath;
        row.peer=local.peerId;row.peerAlive=local.peerAlive;row.peerDead=local.peerKilled;
        if(local.killed){row.dead=now;return "local roster dead";}
        if(!life.valid)return "different or retired life";
        row.paired=life.pairedAt;
        // Leave all ongoing live replication and already bound deaths to the roster.
        if(row.paired)return row.recovered?"late death bound":"bound";
        if(link.host||!local.paired||local.peerAlive||!local.alive)return "waiting for live pair";
    }
    namespace mem=native_join::native;
    const mem::Handle handle{candidate.handle,candidate.generation};
    const auto actor=mem::Resolve(handle);
    if(!actor||actor==mem::Player(0)||actor==mem::Player(1)||enemy_animation::Family(actor)!=boss_infected::Family(room.sub))
        return "retired handle or wrong family";
    const wave_spawns::LocalBody body{candidate.id,actor,candidate.generation,candidate.handle};
    wave_spawns::Signature signature{};
    WaveSignature(body,&signature);
    if(!signature.npcClass||!signature.archetype)return "signature unavailable";
    if(row.registered&&row.signature!=signature)return "signature changed";
    row.signature=signature;
    const bool human=room.sub==boss_infected::Resort;
    if(human){
        if(row.constructor||(local.key&&!local.enrolledHandle))return "existing constructor";
        const auto skeleton=r97_commands::ReceiverSkeleton(actor);
        if(!skeleton||(row.skeleton&&row.skeleton!=skeleton))return "unknown or changed human rig";
        row.skeleton=skeleton;
        if(!bossCensus.Unique(room,candidate))return "ambiguous human name";
    }else if(!boss_infected::SupportedBody(candidate.id,signature.archetype))
        return "unsupported archetype";
    if(enemy_death::retail::ReadBound(base,actor,candidate.id,candidate.generation)!=enemy_death::Life::Alive)
        return "unconfirmed life";
    const auto resolved=nr_enemy::Adapter(base,context).RootIdentity(candidate.id);
    if(resolved.actor!=actor||resolved.id!=candidate.id||resolved.generation!=candidate.generation)
        return "id lookup differs";
    Game query{context};
    const auto faction=query.Faction(candidate.id);
    const auto playerFaction=query.Faction(encounter_join::PlayerSymbol);
    if(query.Faulted()||faction==playerFaction||(human&&(!faction||!playerFaction))||
       !query.ReadEnemyLife(candidate.id).alive||query.Faulted())return "no living hostile";
    const auto latest=channel.Raw();
    if(!latest.Same(link)||latest.host!=link.host||!latest.Fresh(query.Tick())||room.scope!=scopeVersion.load()||
       !worldActive||!native_join::shared.actorAllowed||!SameWaveBody(body)||mem::Resolve(handle)!=actor)
        return "scope or handle changed";
    return boss_infected::Admit(book,room,row,now);
}

inline void ServiceBossBodies(void* context,const nr_enemy::Link& link,std::uint64_t version,std::uint64_t now,std::uint64_t sub){
    if(!sub||!version||!link.Fresh(now)||native_join::practiceProfile||!native_join::shared.actorAllowed||
       link.hostBoot==link.joinBoot||version!=scopeVersion.load()){
        if(bossCensus.Enabled())bossCensus.Activate({});
        return;
    }
    const boss_infected::Room room{version,link.hostBoot,link.joinBoot,sub,link.run,link.encounter,link.host};
    bossCensus.Activate(room);
    std::unique_lock guard(spawnCalls,std::try_to_lock);
    if(!guard)return;
    for(unsigned i=0;i<4;++i){
        boss_infected::Row row{};
        if(!bossCensus.Take(room,now,row))break;
        row.gate=InspectBossBody(context,link,room,row,now);
        bossCensus.Store(room,row);
    }
}
