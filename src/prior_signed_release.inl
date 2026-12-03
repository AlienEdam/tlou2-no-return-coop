// An authenticated newer signed opening can supersede the partner's accepted move.
// Its local allocation and actor handles are meaningful only in the recorded scope.
struct PriorSignedPair {
    Id scope{},successor{};
    Move last{};
    Pair pair{};
    Action action{};
    bool attempted{},failureRecorded{};
};
inline PriorSignedPair priorSignedPair;
inline const char* PriorOpeningFailure(const Mirror& old,Id scope,const Move& next,const Pair& p){
    if(!scope||old.scope!=scope)return "prior encounter scope differs";
    if(!old.episode||!old.last.episode||old.last.episode!=old.episode)return "no accepted prior signed stage";
    if(old.closed&&!old.terminal.ended)return "prior mirror closed without signed END";
    if(next.ended||next.phase.index||!melee::ValidPlayerMelee(next))return "successor is not a signed paired opening";
    if(!old.last.witnessedPair||old.last.ended)return "previous stage lacks a signed pair";
    if(old.episode>=next.episode||old.last.serial>=next.serial)return "successor order unproved";
    if(!old.accepted.instance||!old.accepted.generation)return "prior native allocation or generation missing";
    if(old.accepted.name!=old.last.name)return "prior native move differs from signed move";
    if(melee::RecordedInfectedReaction(old.accepted.name))return "prior move is an infected reaction";
    if(old.pair.attacker!=p.attacker)return "prior partner identity differs";
    if(old.pair.defender==p.defender||old.pair.enemy==p.enemy)return "prior target is the current target";
    return nullptr;
}
inline PriorSignedPair PriorForOpening(const Mirror& old,Id scope,const Move& next,const Pair& p){
    if(PriorOpeningFailure(old,scope,next,p))return {};
    return {scope,next.episode,old.last,old.pair,old.accepted};
}
inline bool EndPartnerAction(const Pair& p,const Action& action){
    return vr::AbortExact(p.attacker,p.attackerBody,action);
}
inline bool PriorBlocker(const PriorSignedPair& prior,const Pair& next,const melee_query::FightReadings& reads){
    const auto& old=prior.pair;
    return reads.physical&&reads.physical!=reads.partner&&reads.physical!=reads.infected&&
           reads.partner==next.attacker.id&&reads.infected==next.defender.id&&
           reads.local.valid&&!reads.local.move&&!reads.local.attacker&&!reads.local.defender&&
           reads.copy.valid&&reads.copy.move==prior.action.name&&reads.copy.attacker==old.attacker.id&&
           reads.copy.defender==old.defender.id&&reads.enemy.valid&&
           reads.enemy.attacker!=reads.physical&&reads.enemy.defender!=reads.physical&&
           (!reads.enemy.attacker||reads.enemy.attacker==next.defender.id||reads.enemy.attacker==next.attacker.id)&&
           (!reads.enemy.defender||reads.enemy.defender==next.defender.id||reads.enemy.defender==next.attacker.id);
}
inline bool PriorController(const PriorSignedPair& prior,const melee_query::FightReadings& reads,
                            const Action& partner,const Action& enemy){
    const auto& p=prior.pair;
    mem::Handle target{};
    if(partner!=prior.action||!partner.generation||!FlinchRoles(partner,p,false)||
       !mem::Read(partner.instance+0x1118,target)||!vr::SameHandle(target,p.defender.handle)||
       reads.copy.move!=partner.name||reads.copy.attacker!=p.attacker.id||reads.copy.defender!=p.defender.id||
       reads.enemy.move!=enemy.name||ReentryFight(reads)!=Occupancy::Ready)return false;
    if(!enemy.instance)return !reads.enemy.attacker&&!reads.enemy.defender;
    if(enemy==partner)return melee_query::Pairs(reads.enemy,p.attacker.id,p.defender.id);
    return melee::RecordedInfectedReaction(enemy.name)&&reads.enemy.defender==p.defender.id&&
           (!reads.enemy.attacker||reads.enemy.attacker==p.attacker.id)&&FlinchRoles(enemy,p,true);
}
enum class PriorRelease { Unproved, Declined, Released };
template<class Verify,class End>
inline PriorRelease ReleasePrior(PriorSignedPair& prior,Id scope,const Move& next,const Pair& p,
                                 Id arrival,Id now,const melee_query::FightReadings& reads,Verify verify,End end){
    if(!arrival||now<arrival||now-arrival>500||prior.attempted||!scope||prior.scope!=scope||
       next.ended||!melee::ValidPlayerMelee(next)||prior.successor!=next.episode||prior.last.episode>=next.episode||
       p.attacker!=prior.pair.attacker||!PriorBlocker(prior,p,reads)||!verify()||!verify())return PriorRelease::Unproved;
    prior.attempted=true;
    return end(prior.pair,prior.action)?PriorRelease::Released:PriorRelease::Declined;
}
inline PriorRelease ReleasePriorOnObserver(void* context,const nr_enemy::Link& link,Id scope,const Move& stage,
                                         const Pair& p,Id arrival,const melee_query::FightReadings& first,const char** failure=nullptr){
    const auto& prior=priorSignedPair;const auto& old=prior.pair;
    const auto fail=[&](const char* reason){if(failure)*failure=reason;return false;};
    if(failure)*failure="signed handoff scope, order or original deadline failed";
    if(!PriorBlocker(prior,p,first))fail("current occupancy does not verify the prior partner, move and target");
    const auto verify=[&]{
        const auto now=GetTickCount64();
        if(!arrival||now<arrival||now-arrival>500||!r20_off_guard::Infected(old.defenderBody)||
           !r20_off_guard::Infected(p.defenderBody))return fail("original deadline or infected class changed");
        const auto target=PlayerIdentityBinding(p,1,link,scope,now),previous=PlayerIdentityBinding(old,1,link,scope,now);
        if(!vr::SameEnemy(stage,target,link.host)||target.killed||target.peerKilled)return fail("new signed target no longer live and mapped");
        if(!vr::SameEnemy(prior.last,previous,link.host)||previous.killed||previous.peerKilled)return fail("prior signed target no longer live and mapped");
        if(!infected_melee_frame::ContactActorsInReach(p.attackerBody,p.defenderBody))return fail("new target outside reach");
        const auto physical=guest_combat::Identify(mem::Player(0));
        const auto nextEnemy=StageController(p.defender,p.defenderBody);
        if(!physical.id||!nextEnemy)return fail("physical or new target controller unreadable");
        if(NativeStageRoles(*nextEnemy,p,physical.handle)!=Occupancy::Ready)return fail("new target has protected native participants");
        if(!PriorBlocker(prior,p,ReadFight(context,p)))return fail("prior blocker changed at live verification");
        const auto reads=ReadFight(context,old);
        const auto local=StageController(physical,mem::Player(0));
        const auto partner=StageController(old.attacker,old.attackerBody),enemy=StageController(old.defender,old.defenderBody);
        if(reads.physical!=physical.id||!local||local->instance)return fail("physical controller is not positively idle");
        if(!partner||!enemy)return fail("prior partner or target controller unreadable");
        if(!PhysicalOutsideStage(old,reads))return fail("physical player cannot be excluded from prior fight");
        if(*partner!=prior.action)return fail("prior native allocation, generation or move changed");
        if(!PriorController(prior,reads,*partner,*enemy))return fail("prior controller roles or target handle differ");
        if(StageController(old.attacker,old.attackerBody)!=partner||StageController(old.defender,old.defenderBody)!=enemy)
            return fail("prior controllers changed during verification");
        return LocalObservationAge(GetTickCount64(),arrival)<=500||fail("original handoff deadline expired");
    };
    return ReleasePrior(priorSignedPair,scope,stage,p,arrival,GetTickCount64(),first,verify,EndPartnerAction);
}
