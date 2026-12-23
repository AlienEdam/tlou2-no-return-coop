// Included inside enemies. Keep all native reads outside the channel lock.
inline boss_infected::Room ArcadeRoom(const nr_enemy::Link& link,std::uint64_t now){
    const auto place=boss_infected::current.load();
    const auto scope=scopeVersion.load();
    if(!scope||!link.Fresh(now)||native_join::practiceProfile||!worldActive||!native_join::shared.actorAllowed||
       !(channel.PeerCapabilities()&nr_enemy::CapAuthority)||!arcade::installed||
       place.node!=boss_rooms::Boss||place.sub!=boss_rooms::Arcade||!place.Matches(link.run)||!place.attempt||
       !bossCensus.Active(scope,place.sub)||!encounter_scaling::CanApplyRules())return {};
    const auto a=boss_setup::departure.Read(link.run,place.attempt,place.sub);
    if(!a.Matches(a.key,now)||a.key.host!=link.hostBoot||a.key.guest!=link.joinBoot||
       !encounter_outcome::journal.OpenForBirths(link.run,place.sub,place.attempt))return {};
    return {scope,link.hostBoot,link.joinBoot,place.sub,link.run,link.encounter,link.host,place.node,place.attempt};
}
inline const char* ArcadeBody(void* context,const boss_infected::Room& room,boss_infected::Row& row){
    namespace mem=native_join::native;
    const auto id=row.body.id;
    const auto bound=nr_enemy::Adapter(base,context).RootIdentity(id);
    if(!bound.actor||bound.id!=id||!bound.generation||bound.actor==mem::Player(0)||bound.actor==mem::Player(1)||
       enemy_animation::Family(bound.actor)!=1)return "return lookup";
    const auto body=WaveBody(bound.actor);
    if(body.id!=id||!body.handle||body.generation!=bound.generation)return "missing handle";
    row.body={id,body.handle,body.generation};
    row.signature=WaveSignature(body);
    if(!row.signature||enemy_death::retail::ReadBound(base,body.actor,id,body.generation)!=enemy_death::Life::Alive)
        return "unconfirmed life";
    Game game{context};
    row.faction=game.Faction(id);row.playerFaction=game.Faction(encounter_join::PlayerSymbol);
    if(game.Faulted()||!game.ReadEnemyLife(id).alive||game.Faulted())return "life or faction read";
    const auto again=nr_enemy::Adapter(base,context).RootIdentity(id);
    if(again.actor!=body.actor||again.id!=id||again.generation!=body.generation||!SameWaveBody(body)||
       !bossCensus.UniqueName(room,row.body))return "changed or ambiguous return";
    return nullptr;
}
inline std::uint64_t ArcadeEvent(std::span<const std::uint64_t> a,std::uint64_t now,void* context){
    using namespace arcade;
    const auto cmd=a[0];
    const bool firstList=cmd==Select&&a.size()==4&&a[3]==0;
    const bool selecting=cmd==Select&&(a.size()==3||firstList)&&a[1]==4&&a[2]<=1;
    const bool gate=cmd==Gate&&a.size()==3;
    const auto link=channel.Raw();
    if(selecting){
        // Only the encounter identity is needed here. Do not consult the
        // connection number, census or lease until the list has been read.
        if(native_join::practiceProfile||!arcade::installed)return 0;
        std::uint64_t attempt{};
        {std::lock_guard guard(native_join::shared.mutex);attempt=native_join::shared.flow.Attempt();}
        const auto place=boss_infected::current.load();
        if(place.start&&place!=boss_infected::Encounter{boss_rooms::Boss,boss_rooms::Arcade,attempt,link.run})return 0;
        const boss_infected::Room origin{0,link.hostBoot,link.joinBoot,boss_rooms::Arcade,link.run,link.encounter,
                                         link.host,boss_rooms::Boss,attempt};
        const auto list=arrivals.With([&](State& s){return s.ListForAttempt(origin,a[2]!=0,now,firstList);});
        if(list==PendingList)return list;
        const auto proof=ArcadeRoom(link,now);
        return arrivals.With([&](State& s){
            const bool current=proof.attempt==attempt&&proof.scope==scopeVersion.load();
            return s.ListReply(list,proof,current,a[2]!=0,now);
        });
    }
    const auto room=ArcadeRoom(link,now);
    if(gate||(cmd==Begin&&a.size()==4)){
        auto origin=room;
        if(!room.scope){
            // Identity alone can keep the current schedule, never authorize a birth.
            const auto scope=scopeVersion.load();
            std::lock_guard guard(native_join::shared.mutex);
            origin={scope,link.hostBoot,link.joinBoot,boss_rooms::Arcade,link.run,link.encounter,link.host,
                    boss_rooms::Boss,native_join::shared.flow.Attempt()};
            if(gate||!link.host){
                const auto place=boss_infected::current.load();
                if(native_join::practiceProfile||!arcade::installed||
                   (place.start&&place!=boss_infected::Encounter{origin.node,origin.sub,origin.attempt,origin.run}))
                    return gate&&a[2];
            }
        }
        if(gate)return arrivals.With([&](State& s){
            if(a[1]>2||!s.SameAttempt(origin))return a[2]!=0;
            return s.GateWave(unsigned(a[1]),a[2]!=0,s.Matches(room)&&room.scope==scopeVersion.load(),now);
        });
        return arrivals.With([&](State& s){return s.BeginWave(origin,room.scope&&room.scope==scopeVersion.load(),a[1],a[2],a[3],now);});
    }
    const bool current=arrivals.With([&](const State& s){return s.Matches(room);});
    if(!current){
        if((cmd==Before||cmd==Append)&&a.size()>1&&a[1])arrivals.With([&](State& s){
            if(s.scope==a[1]){s.Refuse(a.size()>4?a[4]:s.armed.source,"room closed");s.Stop("room closed");}
        });
        return 0;
    }
    if(a.size()==3){
        return arrivals.With([&](State& s)->std::uint64_t{
            if(s.Matches(room))s.Stop("invalid mode or branch");
            return 0;
        });
    }
    if((cmd!=Before&&cmd!=Append)||a.size()!=(cmd==Before?5u:7u)||a[1]!=room.scope)return 0;
    if(a[2]>2||a[3]>1){
        arrivals.With([&](State& s){if(s.Matches(room)){s.Refuse(a[4],"bad index");s.Stop("bad index");}});
        return 0;
    }
    const auto source=a[4];
    const auto wave=unsigned(a[2]),index=unsigned(a[3]);
    if(cmd==Before){
        const auto key=book.PeekNaturalSpawn(source);
        const unsigned ordinal=key.run==room.run&&key.encounter==room.encounter?key.occurrence:Max;
        Member m{source,wave,index,ordinal,boss_infected::ScriptId(source,key.occurrence)};
        const auto witness=room.hosting?Witness::Missing:HostLife(book,{room.host,room.guest,room.run,room.encounter},m,now);
        return arrivals.With([&](State& s){
            if(!s.Matches(room)||room.scope!=scopeVersion.load())return Stock;
            return s.Prepare(a[1],wave,index,source,ordinal,witness,now);
        });
    }
    std::lock_guard guard(spawnCalls);
    const auto m=arrivals.With([&](State& s){
        if(!s.Matches(room))return Member{};
        if(s.armed.source!=source||s.armed.wave!=wave||s.armed.index!=index){
            s.Refuse(source,"different return");s.Stop("different return");return Member{};
        }
        return s.armed;
    });
    if(!m.source)return 0;
    boss_infected::Row row{};row.body.id=a[5];
    const auto* failure=m.id==a[5]&&a[6]==1?ArcadeBody(context,room,row):nullptr;
    const auto tick=GetTickCount64();
    const bool live=ArcadeRoom(channel.Raw(),tick)==room;
    const bool accepted=arrivals.With([&](State& s){
        if(!s.Matches(room))return false;
        return s.Finish(a[1],m,a[5],a[6]==1,tick,[&](Member result)->const char*{
            if(!live||room.scope!=scopeVersion.load())return "room changed";
            if(failure)return failure;
            return arcade::Register(book,room,s.local.branch,result,row,tick);
        });
    });
    if(accepted)bossCensus.Offer(room.scope,row.body,true,tick);
    return accepted;
}
