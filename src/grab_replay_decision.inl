// SPDX-License-Identifier: GPL-3.0-only
// Read only, at injury and during bounded VM checks of a held struggle. The two registered roles and the
// resident attack category are available independently of a layer sampler.
inline bool Capture(Id scope,bool host,Id entry,Id playerId,unsigned generation,Cast& result){
    namespace diag=::standalone::injuries;
    auto* trace=diag::pending;
    const auto fail=[](const char* why){return ::standalone::injuries::Check(false,why);};
    const auto seat=hp::ReadSeat(0);
    if(scope!=enemies::scopeVersion.load()||!enemies::worldActive||!seat.body||seat.body!=hp::ownerBody.load()||
       seat.actor.id!=playerId||seat.actor.handle.slot!=entry||seat.actor.handle.generation!=generation)return fail("physical seat changed");
    const auto victim=tracks::Current(seat.actor,seat.body,true);
    if(trace&&victim)trace->victimMove=victim->name;
    if(!victim||!victim->instance)return fail("no victim selection");
    std::array<mem::Handle,4> ordered{};
    if(!victim||!victim->instance||!mem::Read(victim->instance+0x1108,ordered)||
       !vr::SameHandle(ordered[1],seat.actor.handle)||!ordered[0].slot||!vr::NoActor(ordered[2])||!vr::NoActor(ordered[3]))return fail("missing or unordered victim roles");
    const auto body=mem::Resolve(ordered[0]);
    if(!body||body==seat.body||body==mem::Player(1)||!r20_off_guard::Infected(body))return fail("attacker is not an infected body");
    const auto enemy=guest_combat::Identify(body);
    if(!enemy.id||enemy.id==seat.actor.id||!vr::SameHandle(enemy.handle,ordered[0]))return fail("attacker identity");
    if(trace){trace->enemy=enemy.id;trace->enemySlot=enemy.handle.slot;trace->enemyGeneration=enemy.handle.generation;}
    const auto attacker=tracks::Current(enemy,body,false);
    if(trace&&attacker)trace->attackMove=attacker->name;
    Id category{};std::array<mem::Handle,4> reciprocal{};
    if(!attacker||!paired_down::Linked(*victim,*attacker))return fail("roles not linked");
    if(!mem::Read(attacker->definition+0x10,category))return fail("category unreadable");
    if(trace)trace->category=category;
    const bool struggle=category==partner_grab_prompt::GrabType&&nr_enemy::interaction::GrabConnect(attacker->name);
    if(!struggle&&category!=nr_runner::Sid("melee-npc-synced-finisher"))return fail("not a synced finisher");
    if(!mem::Read(attacker->instance+0x1108,reciprocal)||!vr::SameHandle(reciprocal[0],enemy.handle)||
       !vr::SameHandle(reciprocal[1],seat.actor.handle)||!vr::NoActor(reciprocal[2])||!vr::NoActor(reciprocal[3]))return fail("reciprocal roles");
    nr_enemy::View row{};
    if(!enemies::book.TryLocal(enemy.id,row)){
        // Contention proves no roster facts. Never admit this partial sample.
        result={{attacker->name,0,enemy.id},entry,enemy.handle.slot,generation,enemy.handle.generation,
                victim->lineage==attacker->lineage?victim->lineage:victim_roots::Lineage{},false,true};
        return fail("roster busy");
    }
    if(!row.key||row.key.id!=enemy.id||!row.paired||!row.peerId||
       row.friendly||row.killed||row.peerKilled||!row.alive)return fail("roster not paired or dead");
    Move move{attacker->name,row.key.spawner,enemy.id,row.peerId,{},row.key.occurrence};
    const auto lineage=victim->lineage==attacker->lineage?victim->lineage:victim_roots::Lineage{};
    if(struggle){
        if(victim->name!=attacker->name||!lineage.Valid()||tracks::Current(enemy,body,false)!=attacker||
           tracks::Current(seat.actor,seat.body,true)!=victim||scope!=enemies::scopeVersion.load())
            return fail("unstable struggle");
        result={move,entry,enemy.handle.slot,generation,enemy.handle.generation,lineage,true};
        return fail("struggle at injury");
    }
    if(!vr::RoleClip(victim->definition,1,move.clips[0])||!vr::RoleClip(attacker->definition,0,move.clips[1])||
       tracks::Current(enemy,body,false)!=attacker||tracks::Current(seat.actor,seat.body,true)!=victim||
       scope!=enemies::scopeVersion.load()||!move.Valid())return fail("role clips or live move changed");
    if(trace){trace->victimClip=move.clips[0];trace->enemyClip=move.clips[1];}
    (void)host; // IDs are in patient-PC order in either direction.
    result={move,entry,enemy.handle.slot,generation,enemy.handle.generation,lineage};
    result.victimAction=victim->name;
    return true;
}
