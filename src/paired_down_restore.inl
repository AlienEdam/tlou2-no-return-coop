// SPDX-License-Identifier: GPL-3.0-only
// VM only. No new takeover can overwrite the ordinary flags during repair.
struct Repair {
    Pair actors{};
    Id scope{},wire{},since{};
    Stage stage{};
    BodyFlags before{};
};
inline std::array<Repair,2> repairs{};
inline bool Repairing(){return repairs[0].wire||repairs[1].wire;}
inline void RetryControls(Id now){
    for(unsigned i=0;i<2;++i){
        auto& row=repairs[i];
        if(!row.wire)continue;
        const auto& p=row.actors;
        const auto& actor=i?p.defender:p.attacker;
        const auto body=mem::Resolve(actor.handle);
        const auto v=enemies::book.TrialView(p.enemy.spawner,p.enemy.occurrence);
        const bool dead=i&&v.key==p.enemy&&v.peerId==p.peer&&(v.killed||v.peerKilled||v.guestDeathReported);
        if(now<row.since)continue; // Scope cleanup can sample a later tick.
        const bool expired=now-row.since>=500;
        combat::Result result{};
        // Apply rechecks binding, living generation and down state before writing.
        ++paired_down::retried;
        const bool ok=!expired&&!dead&&body&&body==(i?p.defenderBody:p.attackerBody)&&actor.Matches(body)&&
            combat::Apply(actor,body,!i,row.before,true,&result);
        if(expired||dead)result.outcome=dead?"restore retired (dead roster)":"restore expired";
        evidence::journal.Control({row.scope,now,row.wire,row.stage,Traced(p)[i],i,
            row.before,row.before,result.applied,"restore retry",result.outcome});
        if(ok||expired||dead){
            if(ok)++paired_down::restored;else ++paired_down::abandoned;
            row={};
        }
    }
}
