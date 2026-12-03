// Inside player_dodge, alongside the native controller reader.
inline bool ClearForRetry(const melee_query::FightReadings& r,const std::optional<Action>& player,const std::optional<Action>& enemy){
    const auto idle=[](const auto& a){return a.valid&&!a.move&&!a.attacker&&!a.defender;};
    return signed_stage::Decide(r,{true}).branch==signed_stage::Branch::C&&idle(r.copy)&&idle(r.enemy)&&
        player&&enemy&&!player->instance&&!enemy->instance;
}
inline const char* RetryFailure(const Replay& r){
    const auto now=GetTickCount64();
    if(!r.receivedAt||now<r.receivedAt||now-r.receivedAt>500)return "original stage deadline expired";
    if(!melee::playerDodges.CurrentPlayerStage(r.scope,r.move.serial)||mirror.scope!=r.scope||mirror.closed||
       mirror.terminal.ended||mirror.episode!=r.move.episode||mirror.pair!=r.pair)return "signed stage has been superseded";
    const auto view=PlayerIdentityBinding(r.pair,1,r.link,r.scope,now);
    if(!vr::SameEnemy(r.move,view,r.link.host)||view.killed||view.peerKilled||
       !r20_off_guard::Infected(r.pair.defenderBody)||
       !infected_melee_frame::ContactActorsInReach(r.pair.attackerBody,r.pair.defenderBody))return "signed target or reach changed";
    const auto& p=r.pair;
    const auto reads=ReadFight(r.context,p);
    const auto player=StageController(p.attacker,p.attackerBody),enemy=StageController(p.defender,p.defenderBody);
    if(!ClearForRetry(reads,player,enemy)||!PhysicalOutsideStage(p,reads)||
       StageController(p.attacker,p.attackerBody)!=player||StageController(p.defender,p.defenderBody)!=enemy)
        return "both actors did not read clear";
    if(!melee::playerDodges.CurrentPlayerStage(r.scope,r.move.serial))return "signed stage has been superseded";
    return LocalObservationAge(GetTickCount64(),r.receivedAt)>500?"original stage deadline expired":nullptr;
}
inline void NoteGuardedStart(const Replay& r,const char* why){
    vr::SwingPositions evidence{};
    evidence.occupancy=ReadFight(r.context,r.pair);
    auto sample=r.startEvidence;
    const auto player=StageController(r.pair.attacker,r.pair.attackerBody),enemy=StageController(r.pair.defender,r.pair.defenderBody);
    sample.partnerRead=player.has_value();sample.enemyRead=enemy.has_value();
    if(player){sample.partnerMove=player->name;sample.partnerGeneration=player->generation;}
    if(enemy){sample.enemyMove=enemy->name;sample.enemyGeneration=enemy->generation;}
    sample.retry=r.retrying;evidence.guardedStart=sample;
    HistoryFor(r.move).Note(r.move,r.retrying?"copy-guarded-root-retry":"copy-guarded-start-no-action",r.link,0,why,0,evidence);
}
template<class Submit,class Guard,class Note>
inline void GuardedRootStart(Replay& request,bool& used,Submit submit,Guard guard,Note note){
    if(used){request.decided=true;request.refusal="single guarded root retry already used";return;}
    const auto fresh=request;
    submit();
    if(request.result.instance||request.returnedDodge.action.instance||!request.scriptCalled)return;
    const bool matched=request.decided&&request.entered&&!request.startEvidence.constructorReturned&&!request.startEvidence.scriptFault;
    if(!matched||request.previous.instance||used){
        note(request.refusal?request.refusal:"guarded submission returned no action");return;
    }
    const char* failed=guard();
    note(failed?failed:"both actors clear for the single retry");
    if(failed)return;
    used=true;request=fresh;request.retrying=true;
    submit();
    if(!request.result.instance&&!request.returnedDodge.action.instance){
        request.decided=true;
        if(!request.refusal)request.refusal="guarded root retry returned no action";
    }
    note(request.result.instance?"guarded root retry returned an action":request.refusal?request.refusal:"guarded root retry awaits target");
}
