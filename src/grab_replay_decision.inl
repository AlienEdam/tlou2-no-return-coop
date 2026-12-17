// SPDX-License-Identifier: GPL-3.0-only
// Read only, once per actual physical down. The two registered roles and the
// resident attack category are available independently of a layer sampler.
inline bool Capture(Id scope,bool host,Id entry,Id playerId,unsigned generation,Cast& result){
    const auto seat=hp::ReadSeat(0);
    if(scope!=enemies::scopeVersion.load()||!enemies::worldActive||!seat.body||seat.body!=hp::ownerBody.load()||
       seat.actor.id!=playerId||seat.actor.handle.slot!=entry||seat.actor.handle.generation!=generation)return false;
    const auto victim=tracks::Current(seat.actor,seat.body,true);
    std::array<mem::Handle,4> ordered{};
    if(!victim||!victim->instance||!mem::Read(victim->instance+0x1108,ordered)||
       !vr::SameHandle(ordered[1],seat.actor.handle)||!ordered[0].slot||!vr::NoActor(ordered[2])||!vr::NoActor(ordered[3]))return false;
    const auto body=mem::Resolve(ordered[0]);
    if(!body||body==seat.body||body==mem::Player(1)||!r20_off_guard::Infected(body))return false;
    const auto enemy=guest_combat::Identify(body);
    if(!enemy.id||enemy.id==seat.actor.id||!vr::SameHandle(enemy.handle,ordered[0]))return false;
    const auto attacker=tracks::Current(enemy,body,false);
    Id category{};std::array<mem::Handle,4> reciprocal{};
    if(!attacker||!paired_down::Linked(*victim,*attacker)||
       !mem::Read(attacker->definition+0x10,category)||category!=nr_runner::Sid("melee-npc-synced-finisher")||
       !mem::Read(attacker->instance+0x1108,reciprocal)||!vr::SameHandle(reciprocal[0],enemy.handle)||
       !vr::SameHandle(reciprocal[1],seat.actor.handle)||!vr::NoActor(reciprocal[2])||!vr::NoActor(reciprocal[3]))return false;
    nr_enemy::View row{};
    if(!enemies::book.TryLocal(enemy.id,row)||!row.key||row.key.id!=enemy.id||!row.paired||!row.peerId||
       row.friendly||row.killed||row.peerKilled||!row.alive)return false;
    Move move{attacker->name,row.key.spawner,enemy.id,row.peerId,{},row.key.occurrence};
    if(!vr::RoleClip(victim->definition,1,move.clips[0])||!vr::RoleClip(attacker->definition,0,move.clips[1])||
       tracks::Current(enemy,body,false)!=attacker||tracks::Current(seat.actor,seat.body,true)!=victim||
       scope!=enemies::scopeVersion.load()||!move.Valid())return false;
    (void)host; // IDs are in patient-PC order in either direction.
    result={move,entry,enemy.handle.slot,generation,enemy.handle.generation};return true;
}
