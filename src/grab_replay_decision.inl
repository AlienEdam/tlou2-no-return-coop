// SPDX-License-Identifier: GPL-3.0-only
// Read only, at injury and during bounded VM checks of a held struggle. The two registered roles and the
// resident attack category are available independently of a layer sampler.
inline bool CaptureSelection(Id scope,bool host,Id entry,Id playerId,unsigned generation,Cast& result,const char** exit){
    namespace diag=::standalone::injuries;
    auto* trace=diag::pending;
    const auto fail=[&](const char* why){if(exit)*exit=why;return ::standalone::injuries::Check(false,why);};
    const auto seat=hp::ReadSeat(0);
    if(trace)trace->victimGeneration=seat.actor.handle.generation;
    if(scope!=enemies::scopeVersion.load())return fail("scope changed");
    if(!enemies::worldActive)return fail("world inactive");
    if(!seat.body)return fail("physical body missing");
    if(seat.body!=hp::ownerBody.load())return fail("owner body changed");
    if(seat.actor.id!=playerId)return fail("victim identity changed");
    if(seat.actor.handle.slot!=entry)return fail("victim slot changed");
    if(seat.actor.handle.generation!=generation)return fail("victim generation changed");
    const auto* prior=TraceSelection::expected;
    bool seen{};
    const auto victim=tracks::Current(seat.actor,seat.body,true,&seen);
    // A gap may hide one controller. Check the other independently, including
    // the live role array. An unstable second read is never an absent sample.
    const auto missing=[&](bool patient){
        if(!prior||seen||seat.body!=prior->patientBody)return false;
        const mem::Handle h{prior->enemySlot,prior->enemyGeneration};
        if(mem::Resolve(h)!=prior->holderBody)return false;
        const auto actor=guest_combat::Identify(prior->holderBody);
        if(actor.id!=prior->move.ownerEnemy||!vr::SameHandle(actor.handle,h))return false;
        const auto counterpart=patient?tracks::Current(actor,prior->holderBody,false,&seen):victim;
        if(!counterpart)return !seen;
        std::array<mem::Handle,4> participants{};
        return counterpart->instance==(patient?prior->holderAction:prior->patientAction)&&
            counterpart->generation==(patient?prior->holderGeneration:prior->patientGeneration)&&
            counterpart->name==prior->move.action&&counterpart->lineage==prior->lineage&&
            mem::Read(counterpart->instance+0x1108,participants)&&vr::SameHandle(participants[0],h)&&
            vr::SameHandle(participants[1],seat.actor.handle)&&vr::NoActor(participants[2])&&vr::NoActor(participants[3])&&
            (patient?tracks::Current(actor,prior->holderBody,false):tracks::Current(seat.actor,seat.body,true))==counterpart;
    };
    if(!victim)return fail(missing(true)?"missing controller":"victim action unreadable");
    if(trace){trace->victimMove=victim->name;trace->victimActionGeneration=victim->generation;trace->victimStep=victim->lineage.step;}
    if(!victim->instance)return fail("no victim selection");
    std::array<mem::Handle,4> ordered{};
    if(!mem::Read(victim->instance+0x1108,ordered))return fail("victim roles unreadable");
    if(exit||victim->name==standingMove)::standalone::history_log::Keep(::standalone::history_log::Bite,"victim selection",
        "scope player generation actionTag allocation move step holderSlotTag holderGeneration victimSlotTag victimGeneration expectedSlotTag retry",
        {scope,playerId,generation,::standalone::obs::Tag(victim->instance),victim->generation,victim->name,victim->lineage.step,
         ::standalone::obs::Tag(ordered[0].slot),ordered[0].generation,::standalone::obs::Tag(ordered[1].slot),ordered[1].generation,::standalone::obs::Tag(entry),exit!=nullptr});
    if(!vr::SameHandle(ordered[1],seat.actor.handle))return fail("victim role changed");
    if(!ordered[0].slot)return fail("holder missing");
    if(!vr::NoActor(ordered[2])||!vr::NoActor(ordered[3]))return fail("extra victim roles");
    const auto body=mem::Resolve(ordered[0]);
    if(!body)return fail("holder body missing");
    if(body==seat.body||body==mem::Player(1))return fail("holder is a player");
    if(!r20_off_guard::Infected(body))return fail("holder is not infected");
    const auto enemy=guest_combat::Identify(body);
    if(!enemy.id||enemy.id==seat.actor.id||!vr::SameHandle(enemy.handle,ordered[0]))return fail("attacker identity");
    if(trace){trace->enemy=enemy.id;trace->enemySlot=enemy.handle.slot;trace->enemyGeneration=enemy.handle.generation;}
    if(prior&&(body!=prior->holderBody||seat.body!=prior->patientBody||enemy.id!=prior->move.ownerEnemy||
       ordered[0].slot!=prior->enemySlot||ordered[0].generation!=prior->enemyGeneration))return fail("holder or body changed");
    seen=false;
    const auto attacker=tracks::Current(enemy,body,false,&seen);
    if(!attacker)return fail(missing(false)?"missing controller":"attacker action unreadable");
    if(trace){trace->attackMove=attacker->name;trace->enemyActionGeneration=attacker->generation;trace->enemyStep=attacker->lineage.step;}
    Id category{};std::array<mem::Handle,4> reciprocal{};
    if(!attacker->instance)return fail("no attacker selection");
    if(!paired_down::Linked(*victim,*attacker))return fail(!victim->generation?"victim action generation missing":
        !attacker->generation?"attacker action generation missing":victim->instance==attacker->instance?
        "shared action generation mismatch":"role lineages differ");
    if(!mem::Read(attacker->definition+0x10,category))return fail("category unreadable");
    if(trace)trace->category=category;
    const bool struggle=category==partner_grab_prompt::GrabType&&nr_enemy::interaction::GrabConnect(attacker->name);
    if(!struggle&&category!=nr_runner::Sid("melee-npc-synced-finisher"))return fail("not a synced finisher");
    if(!mem::Read(attacker->instance+0x1108,reciprocal))return fail("attacker roles unreadable");
    if(!vr::SameHandle(reciprocal[0],enemy.handle))return fail("attacker role changed");
    if(!vr::SameHandle(reciprocal[1],seat.actor.handle))return fail("attacker has another victim");
    if(!vr::NoActor(reciprocal[2])||!vr::NoActor(reciprocal[3]))return fail("extra attacker roles");
    if(prior&&struggle&&(victim->instance!=prior->patientAction||attacker->instance!=prior->holderAction||
       victim->generation!=prior->patientGeneration||attacker->generation!=prior->holderGeneration||
       victim->name!=prior->move.action||attacker->name!=prior->move.action||
       victim->lineage!=prior->lineage||attacker->lineage!=prior->lineage))return fail("struggle changed");
    nr_enemy::View row{};
    if(!enemies::book.TryLocal(enemy.id,row)){
        // Contention proves no roster facts. Never admit this partial sample.
        result={{attacker->name,0,enemy.id},entry,enemy.handle.slot,generation,enemy.handle.generation,
                victim->lineage==attacker->lineage?victim->lineage:victim_roots::Lineage{},false,true};
        return fail("roster busy");
    }
    if(!row.key||row.key.id!=enemy.id||!row.AdmitsBody(enemy.id,enemy.handle.slot,enemy.handle.generation))
        return fail("roster identity changed");
    if(!row.paired||!row.peerId)return fail("roster pair lost");
    if(row.friendly)return fail("friendly attacker");
    if(row.killed||row.peerKilled||!row.alive)return fail("attacker dead");
    Move move{attacker->name,row.key.spawner,enemy.id,row.peerId,{},row.key.occurrence};
    const auto lineage=victim->lineage==attacker->lineage?victim->lineage:victim_roots::Lineage{};
    if(struggle){
        if(victim->name!=attacker->name)return fail("struggle moves differ");
        if(!lineage.Valid())return fail("struggle lineage missing");
    }else{
        if(!vr::RoleClip(victim->definition,1,move.clips[0]))return fail("victim clip missing");
        if(trace)trace->victimClip=move.clips[0];
        if(!vr::RoleClip(attacker->definition,0,move.clips[1]))return fail("attacker clip missing");
        if(trace)trace->enemyClip=move.clips[1];
    }
    if(tracks::Current(enemy,body,false)!=attacker)return fail("attacker action changed during read");
    if(tracks::Current(seat.actor,seat.body,true)!=victim)return fail("victim action changed during read");
    if(scope!=enemies::scopeVersion.load())return fail("scope changed during read");
    if(struggle){
        result={move,entry,enemy.handle.slot,generation,enemy.handle.generation,lineage,true};
        result.patientAction=victim->instance;result.holderAction=attacker->instance;
        result.patientGeneration=victim->generation;result.holderGeneration=attacker->generation;
        result.patientBody=seat.body;result.holderBody=body;
        return fail("struggle at injury");
    }
    if(!move.Valid())return fail("invalid finisher or duplicate clips");
    (void)host; // IDs are in patient-PC order in either direction.
    result={move,entry,enemy.handle.slot,generation,enemy.handle.generation,lineage};
    result.victimAction=victim->name;
    if(bite_down::enabled){
        result.patientAction=victim->instance;result.holderAction=attacker->instance;
        result.patientGeneration=victim->generation;result.holderGeneration=attacker->generation;
        result.patientBody=seat.body;result.holderBody=body;
    }
    return true;
}

inline bool Capture(Id scope,bool host,Id entry,Id playerId,unsigned generation,Cast& result){
    return CaptureSelection(scope,host,entry,playerId,generation,result,nullptr);
}
