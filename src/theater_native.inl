// The worker samples the roster. Only the constructor needs a second live check.
inline bool TheaterCurrent(const nr_enemy::Link& link,std::uint64_t scope,std::uint64_t now,bool& busy){
    if(!scope||!link.Fresh(now)||!theater::installed||!worldActive||native_join::practiceProfile||
       !native_join::shared.actorAllowed||!bossCensus.Active(scope,boss_infected::Theater)||scope!=scopeVersion.load()||
       !encounter_scaling::CanApplyRules())return false;
    const boss_setup::Key key{link.hostBoot,link.joinBoot,link.run,native_join::shared.actorAttempt.load(),
                              boss_infected::Theater};
    boss_setup::Start start{};
    if(!boss_setup::entry.Read(start)){busy=true;return false;}
    return key&&start.key==key&&start.choice.agreed&&start.choice.count>1;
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
    p.current=TheaterCurrent(link,scope,now,p.busy);
    return p;
}
inline std::uint64_t TheaterEvent(std::span<const std::uint64_t> a,std::uint64_t now,native_join::Place place){
    const auto scope=scopeVersion.load();
    const auto& seat=native_join::shared;
    const bool paired=seat.actorAllowed&&!native_join::practiceProfile&&theater::installed;
    const auto attempt=seat.actorAttempt.load();
    const bool active=paired&&worldActive&&bossCensus.Active(scope,boss_infected::Theater)&&
        encounter_scaling::CanApplyRules();
    if(a[0]==theater::Open){
        if(!paired||a.size()!=2||a[1]<1||a[1]>2)return 0;
        return theater::arrivals.ScriptOpen(paired,boss_setup::entry,attempt,scope,a[1],now,active,[&](const auto& key){
            return place.node==boss_rooms::Boss&&place.sub==key.sub&&place.start==key.start;
        });
    }
    const bool before=a[0]==theater::Before;
    if(a.size()!=(before?6u:7u)||a[2]>2||a[3]>=3||a[5]>theater::MaxRows)
        return before&&a.size()>=6&&!a[5]?1:0;
    const theater::Request r{a[4],unsigned(a[2]),unsigned(a[3]),unsigned(a[5])};
    return theater::arrivals.Member(a[1],r,now,before,before?0:a[6],[&](const auto& s){
        return active&&scope==s.scope&&attempt==s.attempt&&encounter_outcome::journal.BirthsCurrent(s.birthToken);
    },[](const auto& s,const theater::Row& row){
        return book.SpendNaturalSpawn(s.room.run,s.room.encounter,row.request.source,static_cast<std::uint16_t>(row.ordinal));
    });
}
// The script call may yield before c-spawn-npc. The source reservation and
// live witness must still agree at the actual constructor, even on disconnect.
inline theater::Ticket TheaterTicket(std::uint64_t source){
    const auto index=theater::Source(source);
    if(index==3)return {};
    return theater::arrivals.TicketFor(index);
}
inline bool TheaterAllowed(theater::Ticket ticket,const nr_enemy::Link& link){
    const auto now=GetTickCount64();
    const auto proof=TheaterProof(link,ticket.scope,ticket.row.request.source,now);
    const theater::Room room{link.hostBoot,link.joinBoot,link.run,link.encounter};
    std::uint64_t token{};
    auto verdict=theater::arrivals.Validate(ticket,proof,now,room,link.host,native_join::shared.actorAttempt.load(),token);
    if(verdict==theater::Construct&&!encounter_outcome::journal.BirthsCurrent(token))verdict=theater::Skip;
    return theater::arrivals.Constructor(ticket,verdict);
}
inline void TheaterReceipt(theater::Ticket ticket,std::uint64_t count,std::uint64_t marker,
                           std::uint64_t process,std::uint64_t id,unsigned generation,bool registered){
    const auto position=SpawnPosition(process);
    const auto body=WaveBody(process);
    wave_spawns::Signature signature{};
    if(body.id==id&&body.generation==generation)WaveSignature(body,&signature);
    theater::Receipt r{ticket,count,marker,id,signature.archetype,generation,position.x,position.y,position.z,registered};
    theater::arrivals.Constructed(r);
}
