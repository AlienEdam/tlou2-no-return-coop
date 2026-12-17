// SPDX-License-Identifier: GPL-3.0-only
// Runs before the ordinary publisher can drop a missing controller, change
// stage or publish END. Only the owner clock decision ends a held source.
inline bool PublishHeld(Id scope,Id now){
    if(!paired_down::holding||!paired_down::holding(scope))return false;
    // Keep running ordinary acquisition until it can promote this stage.
    // An unsolved opening has neither an align reference nor a playable edge.
    if(!source.last.move.solved)return false;
    auto frame=source.last;
    if(frame.referencePhases){
        // No packet is better than restamping an old phase with today's age.
        if(!paired_down::measure||!paired_down::measure(scope,*frame.referencePhases))return true;
    }else if(!GrabPairSample(frame))return false;
    const auto& p=source.actors;
    Pose player{},npc{};
    if(!Displayed(p.attacker,p.attackerBody,player)||
       !Displayed(p.defender,p.defenderBody,npc)||!paired_down::holding(scope))return true;
    frame.sequence=++sourceSequence;frame.grabbedPlayer=player;frame.infected=npc;
    frame.elapsed=float(now-source.start)/1000.f;
    frame.terminalRoles.reset();frame.playerLayer={};
    source.last=frame;source.rootAt=now;
    FromOwner(source.hostOwned).Publish(scope,now,frame,false);
    return true;
}
inline void PublishEnd(Id scope,Id sampled,const Frame& end){
    FromOwner(source.hostOwned).Publish(scope,sampled,end,true);
    if(paired_down::Shared(scope)&&!end.move.victim)
        releasedPair={scope,end.sequence,source.actors.attacker,source.actors.defender,source.player,source.enemy};
}
