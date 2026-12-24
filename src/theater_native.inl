// Included inside enemies. No script or network work under the plan lock.
inline bool TheaterCurrent(const nr_enemy::Link& link,std::uint64_t scope,std::uint64_t now){
    if(!scope||!link.Fresh(now)||!theater::installed||!worldActive||native_join::practiceProfile||
       !native_join::shared.actorAllowed||!bossCensus.Active(scope,boss_infected::Theater)||scope!=scopeVersion.load()||
       !encounter_scaling::CanApplyRules())return false;
    std::uint64_t attempt{};
    {
        std::lock_guard guard(native_join::shared.mutex);
        const auto& seat=native_join::shared;
        if(!seat.flow.Paired()||seat.resetPending||seat.leavePending||seat.local.scene!=native_join::Scene::Encounter||
           seat.local.place.start!=link.run||seat.local.place.sub!=boss_infected::Theater||
           !boss_infected::SupportedRoom(seat.local.place.node,seat.local.place.sub))return false;
        attempt=seat.flow.Attempt();
    }
    const auto a=boss_setup::departure.Read(link.run,attempt,boss_infected::Theater);
    const auto choice=boss_setup::entry.Current(a.key);
    return a.Matches(a.key,now)&&choice.agreed&&choice.count==a.count&&choice.health==a.health&&
           a.count>1&&a.key.host==link.hostBoot&&a.key.guest==link.joinBoot&&
           encounter_outcome::journal.OpenForBirths(link.run,boss_infected::Theater,attempt);
}
inline unsigned TheaterFree(std::uint64_t scope){
    bool opening{};const auto free=bossCensus.TheaterFree(scope,opening);
    return opening?(std::min)(free,book.ScriptFree()):0;
}
inline theater::Proof TheaterProof(const nr_enemy::Link& link,std::uint64_t scope,std::uint64_t source,std::uint64_t now){
    theater::Proof p{};
    const auto key=book.PeekNaturalSpawn(source);
    if(!key.run||key.run!=link.run||key.encounter!=link.encounter)return p;
    const auto id=boss_infected::ScriptId(source,key.occurrence);
    p.ordinal=key.occurrence;p.existing=bool(book.Local(id).key);p.free=TheaterFree(scope);
    if(!link.host){
        using enum encounter_join::EnemyBook::ScriptWitness;
        const auto witness=book.ScriptHost(key,id,link.hostBoot,link.joinBoot,now);
        p.peer=witness==Living?theater::Witness::Live:witness==Closed?theater::Witness::Terminal:theater::Witness::Missing;
    }
    p.current=TheaterCurrent(link,scope,now);
    return p;
}
inline std::uint64_t TheaterEvent(std::span<const std::uint64_t> a,std::uint64_t now,native_join::Place place){
    const auto scope=scopeVersion.load();const auto link=channel.Raw();
    if(a[0]==theater::Open){
        if(a.size()!=2||a[1]<1||a[1]>2)return 0;
        std::uint64_t attempt{};
        bool active{};
        {
            std::lock_guard guard(native_join::shared.mutex);
            const auto& seat=native_join::shared;
            attempt=seat.flow.Attempt();
            active=seat.flow.Paired()&&seat.actorAllowed&&!seat.resetPending&&!seat.leavePending&&
                   seat.local.readyStart==place.start;
        }
        const boss_setup::Key key{link.hostBoot,link.joinBoot,place.start,attempt,place.sub};
        const auto choice=place.node==boss_rooms::Boss?boss_setup::entry.Current(key):boss_setup::Choice{};
        const bool closed=!active||native_join::practiceProfile||!theater::installed||
            encounter_outcome::journal.Births(key.start,key.sub,attempt)==encounter_outcome::Journal::BirthWindow::Closed;
        return theater::arrivals.Open(key,{link.hostBoot,link.joinBoot,link.run,link.encounter},
            scope,link.host,a[1],now,choice,!closed&&TheaterCurrent(link,scope,now),closed);
    }
    if(a.size()!=(a[0]==theater::Before?6u:7u)||a[2]>2||a[3]>=3||a[5]>theater::MaxRows)
        return a[0]==theater::Before&&a.size()>=6&&!a[5]?1:0;
    const theater::Request r{a[4],unsigned(a[2]),unsigned(a[3]),unsigned(a[5])};
    if(a[0]==theater::Before){
        const auto p=TheaterProof(link,scope,r.source,now);
        return theater::arrivals.With([&](auto& s){return s.Prepare(a[1],r,p,now);});
    }
    const auto free=TheaterFree(scope);
    const bool appended=a[6]&&TheaterCurrent(link,scope,now);
    return theater::arrivals.With([&](auto& s){return s.Finish(a[1],r,a[6],appended,free,now);});
}
// The script call may yield before c-spawn-npc. The source reservation and
// live witness must still agree at the actual constructor, even on disconnect.
inline theater::Ticket TheaterTicket(std::uint64_t source){
    const auto index=theater::Source(source);
    if(index==3)return {};
    return theater::arrivals.With([&](const auto& s){return s.armed[index];});
}
inline bool TheaterAllowed(theater::Ticket ticket){
    const auto link=channel.Raw();const auto now=GetTickCount64();
    const auto proof=TheaterProof(link,ticket.scope,ticket.row.request.source,now);
    return theater::arrivals.With([&](const auto& s){
        return s.room==theater::Room{link.hostBoot,link.joinBoot,link.run,link.encounter}&&
               s.host==link.host&&s.Allowed(ticket,proof,now);
    });
}
inline void TheaterReceipt(theater::Ticket ticket,std::uint64_t count,std::uint64_t marker,
                           std::uint64_t process,std::uint64_t id,unsigned generation,bool registered){
    const auto position=SpawnPosition(process);
    const auto body=WaveBody(process);
    wave_spawns::Signature signature{};
    if(body.id==id&&body.generation==generation)WaveSignature(body,&signature);
    theater::Receipt r{ticket,count,marker,id,signature.archetype,generation,position.x,position.y,position.z,registered};
    theater::arrivals.With([&](auto& s){s.Constructed(r);});
}
