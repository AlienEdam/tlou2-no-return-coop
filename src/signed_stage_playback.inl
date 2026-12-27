// Signed order is observed on the encounter callback. Only native readback publishes a played stage.
inline bool SignedSuccessor(const Move& previous,const Move& next){
    return previous.episode&&!previous.ended&&previous.witnessedPair==next.witnessedPair&&next.serial>previous.serial&&
        previous.phase.index!=UINT32_MAX&&next.phase.index==previous.phase.index+1&&next.phase.previous==previous.name&&
        melee::SameVictimEpisode(previous,next);
}
// The last receipt outlives its queue entry. A newer observation of the same
// action takes over service, including any exact allocation still awaiting readback.
struct HumanStageAction {
    Id origin{},current{};
    bool host{},relocated{},confirmed{};
    HumanStageStart start{};
    std::optional<melee::NativePair> tracks{};
    Waiting::Controllers controllers{};
    FlinchRoot submitted{};
    StageBranch path{};
    Action parent{};
    paired_body::Correction placement{};
    void Remember(const Waiting& h,bool declined){
        relocated|=h.copyRelocated;
        if(confirmed||h.submitted.returned.instance){
            start.spent=true;
            if(h.submitted.returned.instance)start.local=h.submitted.returned;
        }
        else if(h.nativeStartIssued){
            if(declined&&!start.Blocked()&&!start.uncertain&&!start.retry)start.retry=true;
            else start.spent=true;
        }
        controllers=h.controllers;submitted=h.submitted;path=h.submittedAs;parent=h.nativeParent;
        if(h.move.partnerRelative)placement=h.trace.placement;
    }
    void Resume(Waiting& h)const{
        h.copyRelocated|=relocated;h.nativeStartIssued|=start.Blocked();
        h.controllers=controllers;h.submitted=submitted;h.submittedAs=confirmed?StageBranch::A:path;h.nativeParent=parent;
        h.trace.placement=placement;
    }
};
struct ReceivedStage {
    Id scope{};Move move{};Pair pair{};Id arrival{};bool human{};
    std::shared_ptr<HumanStageAction> action{};
    // A new edge can first be seen during a failed transfer. It can veto a
    // repeat, but cannot advance the signed order or authorize a new address.
    struct ObservedEdge {Id scope;bool host;Pair pair;Move first;HumanStageStart start;};
    std::shared_ptr<const ObservedEdge> observed{};
};
inline ReceivedStage receivedStage,unplayedStage;
inline bool CurrentHumanEnd(const ReceivedStage& receipt,Id scope,const Move& end,const Pair& pair){
    const auto& m=receipt.move;
    return scope&&receipt.scope==scope&&receipt.pair==pair&&!m.ended&&end.ended&&end.serial>m.serial&&
        m.witnessedPair==end.witnessedPair&&m.name==end.name&&m.phase==end.phase&&melee::SameVictimEpisode(m,end);
}
// A target that moved after its last hit must still be able to end the fight.
template<class Verify>
inline bool FollowHumanEnd(ReceivedStage& receipt,Id scope,const Move& end,const Pair& pair,Verify verify){
    if(!receipt.human||!receipt.pair.defenderBody||!pair.defenderBody||receipt.pair.defenderBody==pair.defenderBody)return false;
    auto moved=receipt;moved.pair.defenderBody=pair.defenderBody;
    if(!CurrentHumanEnd(moved,scope,end,pair)||!verify())return false;
    receipt.pair=moved.pair;return true;
}
inline bool EndOfUnplayedEpisode(const ReceivedStage& receipt,const Mirror& play,Id scope,const Move& end,const Pair& pair){
    const auto& last=receipt.move;
    return scope&&receipt.scope==scope&&receipt.pair==pair&&!(play.scope==scope&&play.episode==end.episode)&&
        end.ended&&!last.ended&&end.serial>last.serial&&last.name==end.name&&last.phase==end.phase&&
        last.witnessedPair==end.witnessedPair&&melee::SameVictimEpisode(last,end);
}
inline constexpr char ConfirmedSuccessor[]="newer signed stage confirmed by native readback";
inline Result RejectedStage(const Waiting& pending){
    return pending.trace.predicate==ConfirmedSuccessor?Result::Superseded:Result::Ignore;
}
inline constexpr char ChangedAttackerBody[]="attacker body changed";
inline constexpr char ChangedDefenderBody[]="defender body changed";

inline const char* PairChange(const Pair& expected,const Pair& actual){
    if(expected.enemy!=actual.enemy)return "enemy key changed";
    if(expected.peer!=actual.peer)return "peer changed";
    if(expected.attacker!=actual.attacker)return "attacker identity changed";
    if(expected.defender!=actual.defender)return "defender identity changed";
    if(expected.attackerBody!=actual.attackerBody)return ChangedAttackerBody;
    if(expected.defenderBody!=actual.defenderBody)return ChangedDefenderBody;
    return nullptr;
}
inline bool OnlyDefenderMoved(const Pair& saved,const Pair& fresh){
    return saved.defenderBody&&fresh.defenderBody&&PairChange(saved,fresh)==ChangedDefenderBody;
}
inline bool RelocatableTerminalSuccessor(const Mirror& play,const Replay& r,const Move& first){
    if(!r.unified||(r.link.host&&!r.nativePlayerAttack)||play.scope!=r.scope||
       !play.lastSignedPlayback||play.lastSignedPlayback!=play.last.serial||
       !SignedSuccessor(play.last,first)||!first.witnessedPair||first.npcAttacks||first.partnerTarget||
       !first.performers)return false;
    const auto& pair=*first.performers;
    return melee::ValidPerformers(pair,first.name)&&pair.player.role==0&&pair.infected.move==first.name&&
           pair.infected.role==1&&terminal_tracks::Matches({pair.player.clip,pair.infected.clip});
}
// Compare the occurrence's current script actor with the saved native handle.
// An address, generation or entity ID on its own cannot identify a relocation.
inline bool ResolvedSignedDefender(const Pair& p,const Move& m,const nr_enemy::Link& link,const nr_enemy::View& v,
                                   const nr_enemy::Binding& mapped,std::uintptr_t physical){
    return vr::SameEnemy(m,v,link.host)&&!v.killed&&!v.peerKilled&&v.key==p.enemy&&v.peerId==p.peer&&
           v.key.run==link.run&&v.key.encounter==link.encounter&&v.key.id==p.defender.id&&
           mapped.id==p.defender.id&&mapped.actor==p.defenderBody&&mapped.generation==p.defender.handle.generation&&
           physical&&physical!=p.defenderBody&&physical!=p.attackerBody&&p.attackerBody!=p.defenderBody&&
           p.attacker.id!=p.defender.id&&p.defender.Matches(mapped.actor);
}
inline bool LiveSignedDefender(void* context,const nr_enemy::Link& link,Id scope,const Move& m,const Pair& p){
    if(!context||!melee::SameRoute(link,scope,GetTickCount64()))return false;
    auto v=enemies::book.TrialView(m.spawner,m.ordinal);
    if(OwnTerminalDebit(v,link,m,GetTickCount64())&&v.observedHostGeneration==p.defender.handle.generation&&
       FinisherTargetKilled(context,p,link,scope)==false){v.peerAlive=true;v.peerKilled=false;}
    if(v.key!=p.enemy||!vr::SameEnemy(m,v,link.host))return false;
    const auto mapped=enemies::Resolve(context,v.key);
    return ResolvedSignedDefender(p,m,link,v,mapped,mem::Player(0))&&
           (r20_off_guard::Infected(p.defenderBody)||SignedHumanTarget(p.defenderBody,scope))&&
           PlayerBound(p,1,link,scope,GetTickCount64(),&m,context);
}
template<class Read,class Bound,class Track>
inline bool VerifyHumanControllers(const Move& move,HumanStageStart& start,const Waiting::Controllers& saved,
                                   Read read,Bound bound,Track track){
    const auto current=[&](bool copy){
        const auto a=read(copy);
        start.Observe(move,copy,a,track);
        return a;
    };
    const auto player=current(true),target=current(false);
    if(!player||!target||!saved.Matches(*player,*target,start.CanRetry())||!bound(*player))return false;
    const auto again=current(true),other=current(false);
    return again==player&&other==target;
}
inline bool VerifyStageRelocation(const Replay& r,Id arrival,const Waiting::Controllers& saved,HumanStageStart& start){
    if(!signed_stage::InWindow(arrival,GetTickCount64())||
       !LiveSignedDefender(r.context,r.link,r.scope,r.move,r.pair))return false;
    if(r.humanTarget){
        const auto& p=r.pair;
        if(!VerifyHumanControllers(r.move,start,saved,[&](bool copy){
            return copy?StageController(p.attacker,p.attackerBody):StageController(p.defender,p.defenderBody);
        },[&](const Action& player){
            if(!SignedHumanTarget(p.defenderBody,r.scope))return false;
            if(player.instance){
                melee_query::Reading roles{};
                const auto physical=guest_combat::Identify(mem::Player(0));
                if(!physical.id||!NativeReading(player,p,physical,roles)||roles.attacker!=p.attacker.id||
                   (roles.defender&&roles.defender!=p.defender.id))return false;
            }
            return PlayerBound(p,1,r.link,r.scope,GetTickCount64());
        },[&](const Action& a){return HumanPlayerTrack(p,a);}))return false;
    }
    return signed_stage::InWindow(arrival,GetTickCount64());
}
template<class Verify>
inline bool RefreshPlayingDefender(Mirror& play,Id scope,const Pair& fresh,Verify verify){
    if(!scope||play.scope!=scope||!play.lastSignedPlayback||play.lastSignedPlayback!=play.last.serial||
       !OnlyDefenderMoved(play.pair,fresh)||!verify())return false;
    play.pair.defenderBody=fresh.defenderBody;
    return true;
}
inline bool SignedPredecessor(const Move& prior,const Move& next){
    return SignedSuccessor(prior,next)||(prior.phase==next.phase&&melee::RedundantSample(prior,next));
}
// The transport verified every coalesced self-edge. Join at the first receipt and retain the tail.
inline bool ReceiveBystanderStage(ReceivedStage& received,Id scope,const Waiting& stage,const Pair& pair){
    const auto& tail=stage.move;
    const auto first=melee::FirstSample(tail,stage.first);
    if(!scope||(received.scope&&received.scope!=scope)||!stage.arrival||!first.serial||!first.episode||first.ended||!first.performers||
       !melee::ValidPlayerMelee(first)||!melee::ValidPlayerMelee(tail))return false;
    if(received.scope==scope&&received.move.serial){
        if(first.serial<=received.move.serial||first.episode<received.move.episode)return false;
        if(first.episode==received.move.episode){
            if(PairChange(received.pair,pair)||!SignedPredecessor(received.move,first))return false;
        }else if(first.phase.index)return false;
    }else if(first.phase.index)return false;
    received={scope,tail,pair,stage.arrival};
    return true;
}
template<class Verify=std::nullptr_t>
inline bool PrepareSignedStage(Mirror& play,Waiting& h,const Replay& r,ReceivedStage& received,
                               const ReceivedStage& skipped={},Verify verify=nullptr){
    const auto first=melee::FirstSample(r.move,h.first);
    const bool sameScope=play.scope==r.scope;
    const bool sameEpisode=sameScope&&play.episode==first.episode;
    const bool haveReceipt=received.scope==r.scope&&received.move.serial;
    const bool receivedEpisode=haveReceipt&&received.move.episode==first.episode;
    auto& trace=h.trace;
    trace.orderChecked=true;
    trace.lastReceivedSerial=haveReceipt?received.move.serial:0;
    trace.lastPlayedSerial=sameScope?play.lastSignedPlayback:0;
    trace.previousEpisode=sameScope?play.last.episode:0;trace.previousIndex=sameScope?play.last.phase.index:0;
    trace.previousSerial=sameScope?play.last.serial:0;trace.previousMove=sameScope?play.last.name:0;
    const bool skippedEdge=skipped.scope==r.scope&&SignedSuccessor(skipped.move,first);
    trace.skippedEpisode=skippedEdge?skipped.move.episode:0;trace.skippedIndex=skippedEdge?skipped.move.phase.index:0;
    trace.skippedSerial=skippedEdge?skipped.move.serial:0;
    const auto& expected=h.binding.scope?h.binding.pair:receivedEpisode?received.pair:sameEpisode?play.pair:r.pair;
    trace.expectedBody=expected.defenderBody;trace.expectedGeneration=expected.defender.handle.generation;
    trace.resolvedBody=r.pair.defenderBody;trace.resolvedGeneration=r.pair.defender.handle.generation;
    const auto fail=[&](const char* why){
        trace.predicate=why;
        obs::Note(obs::Contact,"stage refused","scope episode serial move spawner ordinal host guest changedAttacker oldBodyTag newBodyTag oldGeneration newGeneration",
            {r.scope,first.episode,first.serial,first.name,first.spawner,first.ordinal,first.hostId,first.guestId,
             why==ChangedAttackerBody,obs::Tag(trace.expectedBody),obs::Tag(trace.resolvedBody),trace.expectedGeneration,trace.resolvedGeneration});
        return false;
    };
    const bool later=r.humanTarget&&!h.binding.scope&&receivedEpisode&&!received.move.ended&&first.serial>received.move.serial;
    const bool repeat=later&&first.partnerRelative==received.move.partnerRelative&&
        (melee::SameSignedMove(received.move,first)||melee::RedundantSample(received.move,first));
    const bool proof=later&&first.partnerRelative&&first.partnerRelative->proofOf&&
        first.partnerRelative!=received.move.partnerRelative;
    // An updated victim track can be signed while the owner still has the
    // same player action. Keep the last known player track across a bare phase.
    // A named proof must also agree with any known victim track.
    const auto& tracks=received.action?received.action->tracks:received.move.performers;
    const bool advance=later&&SignedSuccessor(received.move,first)&&melee::SameAction(received.move,first)&&
        (!tracks||!first.performers||tracks->player==first.performers->player);
    auto* inherited=(repeat||advance)?received.action.get():nullptr;
    auto* action=inherited?inherited:h.humanAction.get();
    const char* relocation=nullptr;
    const auto samePair=[&](const Pair& expected){
        const auto* why=PairChange(expected,r.pair);
        if(!why)return true;
        const bool attacker=expected.attacker!=r.pair.attacker||expected.attackerBody!=r.pair.attackerBody;
        trace.expectedBody=attacker?expected.attackerBody:expected.defenderBody;
        trace.expectedGeneration=attacker?expected.attacker.handle.generation:expected.defender.handle.generation;
        trace.resolvedBody=attacker?r.pair.attackerBody:r.pair.defenderBody;
        trace.resolvedGeneration=attacker?r.pair.attacker.handle.generation:r.pair.defender.handle.generation;
        if(why==ChangedDefenderBody&&!r.humanTarget&&expected.defenderBody&&r.pair.defenderBody){
            if(!relocation)relocation=why;
            return true;
        }
        // PairChange checked both handles, generations, entity IDs and the roster key
        // before comparing body addresses. The game can relocate both performers
        // between the confirmed approach and the paired stab.
        const bool pendingOpening=h.binding.scope==r.scope&&receivedEpisode&&received.move==r.move&&
            received.arrival==h.arrival&&first.serial==first.episode&&!first.phase.index&&!first.performers;
        const bool orderedStrike=first.phase.index&&first.performers&&
            !terminal_tracks::Matches({first.performers->player.clip,first.performers->infected.clip})&&first.performers->player.role==0&&first.performers->infected.role==1&&
            (!r.link.host||r.nativePlayerAttack)&&receivedEpisode&&SignedPredecessor(received.move,first);
        // Keep the original edge and service window on a same-life copy relocation.
        // The admission below rebinds both actors. The native start reads seat 1's
        // own inventory again and claims this submission only after that succeeds.
        const bool pendingInfected=!r.humanTarget&&first.witnessedPair&&!first.partnerTarget&&!first.npcAttacks&&
            !melee::RecordedInfectedReaction(first.name)&&(!r.link.host||r.nativePlayerAttack)&&
            (pendingOpening||orderedStrike||(h.binding.scope==r.scope&&receivedEpisode&&received.move==r.move&&
              received.arrival==h.arrival&&first.phase.index&&trace.receivedPredecessorSerial&&
              (!first.performers||(first.performers->player.role==0&&first.performers->infected.role==1&&
               !terminal_tracks::Matches({first.performers->player.clip,first.performers->infected.clip})))));
        const bool chain=r.unified&&(pendingInfected||infected_archetype::Stalker(first.spawner)||RunnerKnifeStage(first))&&
            melee::ValidPlayerMelee(first)&&!PresentationFinisher(first)&&
            !melee::EnemyDirectedDodge(first.name)&&!h.trace.placement.issued&&!h.trace.placement.verified&&
            (pendingInfected||pendingOpening||orderedStrike);
        // A new edge can rebind the partner after a confirmed stage.
        const bool confirmedEdge=sameEpisode&&!play.closed&&!play.terminal.ended&&play.lastSignedPlayback&&
            play.lastSignedPlayback==play.last.serial&&received.move==play.last&&!h.binding.scope&&
            SignedSuccessor(play.last,first);
        // A signed player opening can lead straight into a stock two-actor move
        // without a transmitted track pair. Only a new, confirmed edge may follow
        // the relocated partner. The target must still be in its original body.
        const bool playerEdge=confirmedEdge&&receivedEpisode&&r.unified&&!r.link.host&&!r.humanTarget&&
            !play.last.phase.index&&!play.last.performers&&!first.performers&&
            melee::ValidPlayerMelee(first)&&!melee::EnemyDirectedDodge(first.name)&&
            !melee::RecordedInfectedReaction(first.name)&&!PresentationFinisher(first)&&
            !h.trace.placement.issued&&!h.trace.placement.verified&&expected.defenderBody==r.pair.defenderBody;
        const bool humanEdge=r.humanTarget&&r.unified&&r.nativePlayerAttack&&!h.observeOnly&&
            (!action||(!action->start.Blocked()&&!action->placement.issued&&!action->placement.verified))&&
            !h.trace.placement.issued&&!h.trace.placement.verified&&
            ((h.binding.scope==r.scope&&h.binding.first.serial&&(!first.phase.index||trace.receivedPredecessorSerial))||
             (!h.binding.scope&&(inherited||(receivedEpisode&&SignedSuccessor(received.move,first))||
                (!receivedEpisode&&sameEpisode&&play.lastSignedPlayback==play.last.serial&&SignedSuccessor(play.last,first)))));
        // The human moves in memory as often as the partner does. The same live proof
        // binds the new address, or every later hit of this fight would be refused.
        if((why==ChangedAttackerBody||(why==ChangedDefenderBody&&r.humanTarget))&&
           expected.attackerBody&&expected.defenderBody&&r.pair.attackerBody&&r.pair.defenderBody&&
           !h.nativeStartIssued&&!h.submitted.returned.instance&&!h.returnedDodge.action.instance&&
           (r.humanTarget?humanEdge:(playerEdge||chain||RelocatableTerminalSuccessor(play,r,first)))){
            relocation=why;return true;
        }
        return fail(why);
    };
    if(!r.scope||!first.serial||!first.episode||first.ended||!melee::ValidPlayerAction(first))return fail("invalid signed action");
    if(sameScope&&h.binding.scope==r.scope&&play.lastSignedPlayback>r.move.serial)return fail(ConfirmedSuccessor);
    if(r.humanTarget){
        const auto& p=r.pair;
        if(h.humanAction&&h.humanAction->current!=first.serial)return fail("newer receipt owns this human action");
        if(inherited&&inherited->host!=r.link.host)return fail("human action changed seats");
        if(const auto& seen=received.observed;!action&&seen&&seen->scope==r.scope&&seen->host==r.link.host&&
           seen->start.Blocked()&&seen->pair.defenderBody==p.defenderBody&&
           (seen->pair==p||PairChange(seen->pair,p)==ChangedAttackerBody)&&
           seen->first.episode==first.episode&&seen->first.phase==first.phase&&melee::SameAction(seen->first,first)&&
           (!seen->first.performers||!first.performers||seen->first.performers->player==first.performers->player))
            return fail("human strike seen during a refused transfer");
        if(proof&&(!advance||!inherited||!first.performers||(tracks&&tracks!=first.performers)||
           first.partnerRelative->firstPhase!=first.phase.index||
           (first.partnerRelative->proofOf!=received.move.serial&&first.partnerRelative->proofOf!=inherited->origin)))
            return fail("late human proof changed the original signed action");
        if(!melee::ValidPlayerMelee(first)||InfectedFirst(first)||!p.attacker.id||!p.defender.id||
           !p.attacker.handle.slot||!p.defender.handle.slot||!p.attacker.handle.generation||!p.defender.handle.generation||
           p.attacker.id==p.defender.id||p.attacker.handle.slot==p.defender.handle.slot||
           !p.attackerBody||!p.defenderBody||p.attackerBody==p.defenderBody||
           p.enemy.spawner!=first.spawner||p.enemy.occurrence!=first.ordinal||p.defender.id!=p.enemy.id||
           p.enemy.id!=(r.link.host?first.hostId:first.guestId)||p.peer!=(r.link.host?first.guestId:first.hostId))
            return fail("human stage target or ordered performers changed");
        if(h.binding.scope&&(!h.binding.human||h.binding.host!=r.link.host||h.arrival!=h.binding.arrival||
           first.serial!=h.binding.first.serial||!melee::SameSignedMove(h.binding.first,first)||
           first.partnerRelative!=h.binding.first.partnerRelative))return fail("pending human action changed");
        if(sameEpisode&&(!melee::SameVictimEpisode(play.last,first)||InfectedFirst(play.last)))
            return fail("human fight changed");
        if(receivedEpisode&&(received.move.ended||!melee::SameVictimEpisode(received.move,first)||InfectedFirst(received.move)))
            return fail("human receipt changed");
        if(!h.binding.scope&&receivedEpisode&&first.phase==received.move.phase&&!repeat)return fail("human repeat changed");
    }
    if(first.partnerRelative&&!h.binding.scope){
        const auto& prior=receivedEpisode?received.move:play.last;
        if((receivedEpisode||sameEpisode)&&prior.serial<first.serial&&prior.partnerRelative){
            if(prior.partnerRelative->playerBodyGeneration!=first.partnerRelative->playerBodyGeneration||
               prior.partnerRelative->infectedBodyGeneration!=first.partnerRelative->infectedBodyGeneration)
                return fail("signed owner body generation changed");
            const auto anchor=first.partnerRelative->firstPhase,previous=prior.partnerRelative->firstPhase;
            if(anchor<previous||(anchor==previous&&(prior.partnerRelative!=first.partnerRelative||
               !prior.performers||!first.performers||!melee::SamePerformerTracks(*prior.performers,*first.performers))))
                return fail("signed body placement no longer matches its first stage");
        }
    }
    if(sameEpisode&&play.closed&&finisher_draw::returned==DrawKey(r.scope,first,r.pair)){
        if(play.terminal.ended||!SignedPredecessor(returnedFinisherStage,first))return fail("out of order after finisher handback");
        trace.receivedPredecessorSerial=returnedFinisherStage.serial;
        h.binding={r.scope,r.pair,first,h.arrival,r.humanTarget,r.link.host};received={r.scope,r.move,r.pair,h.arrival,r.humanTarget};
        return true;
    }
    if(h.binding.scope&&h.binding.scope!=r.scope)return fail("pending encounter scope changed");
    if(h.binding.scope&&!samePair(h.binding.pair))return false;
    if(h.returnedDodge.action.instance&&!samePair(h.returnedDodge.pair))return false;
    if(sameScope&&(first.episode<play.episode||r.move.serial<=play.last.serial))return fail("stage precedes or duplicates playback");
    if(sameEpisode){
        if(play.terminal.ended)return fail("mirror terminal ended");
        if(play.closed&&!play.bindingInterrupted)return fail("closed without binding interruption");
        if(!samePair(play.pair))return false;
    }
    Id arrival=h.arrival;
    bool opensPlacement=h.opensPlacement;
    if(!h.binding.scope){
        // Freeze this edge once. Later receipts, including the current stage itself,
        // cannot substitute for its predecessor when an approach or returned action is retried.
        if(haveReceipt&&(first.serial<=received.move.serial||first.episode<received.move.episode))
            return fail("signed receipt is out of order");
        if(receivedEpisode&&!samePair(received.pair))return false;
        if(first.phase.index||receivedEpisode||(sameEpisode&&play.last.serial)){
            if(repeat||inherited){
                if(!received.arrival)return fail("missing original human receipt time");
                arrival=(std::min)(arrival,received.arrival);
                trace.receivedPredecessorSerial=received.move.serial;
            }else if(haveReceipt&&SignedPredecessor(received.move,first)){
                trace.receivedPredecessorSerial=received.move.serial;
            }else if(!receivedEpisode&&sameEpisode&&SignedPredecessor(play.last,first)){
                trace.receivedPredecessorSerial=play.last.serial;
            }else if(skippedEdge&&!r.humanTarget){
                // A pre-script expiry has no local bodies. Only an already bound,
                // consecutive edge of this episode can identify that wire receipt.
                if(receivedEpisode&&skipped.move.serial<=received.move.serial)return fail("skipped predecessor precedes received order");
                if(skipped.pair.attacker.id||skipped.pair.defender.id){
                    if(!samePair(skipped.pair))return false;
                }else if(!(receivedEpisode&&SignedSuccessor(received.move,skipped.move))&&
                         !(sameEpisode&&SignedSuccessor(play.last,skipped.move))){
                    return fail("skipped predecessor has no matching bound pair");
                }
                trace.receivedPredecessorSerial=skipped.move.serial;
            }else return fail("missing signed predecessor on the bound pair");
        }
        if(first.partnerRelative){
            const auto& anchor=*first.partnerRelative;
            opensPlacement=first.phase.index==anchor.firstPhase&&
                !(receivedEpisode&&received.move.partnerRelative==first.partnerRelative);
            if(opensPlacement&&anchor.proofOf){
                if(!receivedEpisode||(received.move.serial!=anchor.proofOf&&!(inherited&&inherited->origin==anchor.proofOf))||received.move.name!=first.name||
                   !received.arrival||!samePair(received.pair))
                    return fail("late body proof lacks the original bound stage receipt");
                arrival=(std::min)(arrival,received.arrival);
            }
            // An unchanged anchor still needs its first placement if the selector declined.
            if(inherited&&inherited->start.CanRetry()&&
               first.partnerRelative==received.move.partnerRelative&&!inherited->placement.issued&&!inherited->placement.verified)
                opensPlacement=true;
        }
    }
    // Commit only after every saved identity, signed edge and inherited deadline
    // has passed. A relocation cannot publish a native start or reset a clock.
    HumanStageStart opening{};
    if(r.humanTarget&&!action){
        if(first.performers)opening.player=first.performers->player;
        if(sameScope&&play.pair.attacker==r.pair.attacker&&play.pair.defender==r.pair.defender){
            opening.priorPlayer=play.accepted;
            opening.priorVictim=play.confirmedPairEnemy;
        }
        // A rejected binding never updated the mirror. Its exact local action
        // still belongs to the earlier generation when the signed track changes.
        if(const auto& seen=received.observed;seen&&seen->scope==r.scope&&seen->host==r.link.host&&
           seen->pair.attacker==r.pair.attacker&&seen->pair.defender==r.pair.defender&&seen->start.local.instance)
            opening.priorObserved=seen->start.local;
        else if(receivedEpisode&&received.action)opening.priorObserved=received.action->start.local;
    }
    if(relocation){
        // The existing live proof resolves the roster enemy and the currently leased
        // partner in seat 1. StageActors still arbitrates P1's physical fight.
        const bool movedCopy=relocation==ChangedAttackerBody;
        const auto live=[&]{
            const auto& saved=inherited?inherited->controllers:h.controllers;
            auto& start=action?action->start:opening;
            if constexpr(std::is_same_v<Verify,std::nullptr_t>)return VerifyStageRelocation(r,arrival,saved,start);
            else if constexpr(std::is_invocable_v<Verify,const Replay&,Id>)return verify(r,arrival);
            else return verify(r,arrival,saved,start);
        };
        if(movedCopy&&(h.copyRelocated||(inherited&&inherited->relocated)))return fail(relocation);
        if(!live()){
            if(r.humanTarget&&!action&&opening.Blocked())
                received.observed=std::make_shared<ReceivedStage::ObservedEdge>(r.scope,r.link.host,r.pair,first,opening);
            return fail(relocation);
        }
        if(movedCopy)h.copyRelocated=true;
        if(sameEpisode)play.pair=r.pair;
        // An older, still waiting action must not change the newer one's saved copy.
        if(receivedEpisode&&(!r.humanTarget||!h.binding.scope||h.humanAction==received.action)&&
           (OnlyDefenderMoved(received.pair,r.pair)||
           (relocation==ChangedAttackerBody&&PairChange(received.pair,r.pair)==ChangedAttackerBody)))received.pair=r.pair;
        if(h.returnedDodge.action.instance)h.returnedDodge.pair.defenderBody=r.pair.defenderBody;
    }
    if(r.humanTarget){
        if(!h.binding.scope){
            if(inherited){
                h.humanAction=received.action;
                inherited->Resume(h);
            }else{
                h.humanAction=std::make_shared<HumanStageAction>();
                h.humanAction->start=opening;
                h.humanAction->origin=first.serial;h.humanAction->host=r.link.host;
            }
            h.humanAction->current=first.serial;
            if(first.performers){
                h.humanAction->tracks=first.performers;
                h.humanAction->start.player=first.performers->player;
            }
            h.observeOnly|=repeat&&(!inherited||inherited->start.Blocked());
        }
        if(h.humanAction)h.humanAction->relocated|=h.copyRelocated;
    }
    h.arrival=arrival;h.opensPlacement=opensPlacement;h.binding={r.scope,r.pair,first,arrival,r.humanTarget,r.link.host};
    // A coalesced waiting entry can receive a newer tail while retaining its original edge and clock.
    if(!haveReceipt||r.move.serial>received.move.serial)received={r.scope,r.move,r.pair,h.arrival,r.humanTarget,h.humanAction};
    const bool leftEpisode=sameScope&&first.episode>play.episode&&play.signedEvasionAt;
    const bool leftEvasion=sameEpisode&&((!first.witnessedPair&&first.name==melee::DodgeBackCounter)||
        (melee::EnemyDirectedDodge(play.last.name)&&!melee::EnemyDirectedDodge(first.name)));
    if(!play.witnessedLocatorEnded&&(leftEpisode||leftEvasion)){
        play.witnessedLocatorEnded=true;play.signedEvasionAt=0;tw_player_dodge_root::Clear();
    }
    return true;
}
template<class Verify>
inline bool PendingSignedEnd(const Waiting& pending,Id scope,const Move& end,const Pair& pair,Verify verify){
    const auto& start=pending.move;
    return scope&&pending.binding.scope==scope&&end.ended&&!start.ended&&end.serial>start.serial&&
        start.witnessedPair==end.witnessedPair&&start.name==end.name&&start.phase==end.phase&&
        melee::SameVictimEpisode(start,end)&&(pending.binding.pair==pair||(OnlyDefenderMoved(pending.binding.pair,pair)&&verify()));
}
inline bool PendingSignedEnd(const Waiting& pending,Id scope,const Move& end,const Pair& pair){
    return PendingSignedEnd(pending,scope,end,pair,[]{return false;});
}
// A signed END retires the stream receipt even after the native start deadline.
inline bool ReceiveStreamEnd(Mirror& play,Id scope,const Move& end,const Pair& pair){
    if(!scope||play.scope!=scope||!play.closed||play.episode!=end.episode||play.terminal.ended||
       finisher_draw::returned!=DrawKey(scope,end,pair))return false;
    const auto& last=returnedFinisherStage;
    if(!end.ended||!melee::ValidPlayerAction(end)||end.serial<=last.serial||last.witnessedPair!=end.witnessedPair||
       !melee::SameVictimEpisode(last,end)||end.name!=last.name||end.phase!=last.phase)return false;
    play.terminal=end;return true;
}
template<class Verify>
inline bool EndSignedInfected(Mirror& play,Id scope,const Move& end,const Pair& pair,Verify verify){
    if(play.episode!=end.episode)return false;
    if(play.closed&&finisher_draw::returned==DrawKey(scope,end,pair))return ReceiveStreamEnd(play,scope,end,pair);
    if(play.pair==pair)return end.serial>play.last.serial&&play.End(scope,end,pair);
    if(play.scope!=scope||!play.lastSignedPlayback||end.serial<=play.last.serial||
       !OnlyDefenderMoved(play.pair,pair)||!verify()||!play.End(scope,end,play.pair))return false;
    play.pair.defenderBody=pair.defenderBody;
    return true;
}
inline void RecordStage(Waiting& h,const signed_stage::Decision& d,Id now,const char* outcome,const char* reason=nullptr,const char* traceReason=nullptr,
                        const char* grabFailure=nullptr){
    host_frame::Timer cost(host_frame::Part::Journal192);
    h.trace.Observe(d,now);
    h.reason=reason?reason:d.reason;
    auto& admission=h.trace.admission;
    const bool waitingNow=std::string_view(outcome)=="waited";
    const bool firstWait=waitingNow&&!admission.firstWait;
    if(firstWait)admission.Block(d,h.reason,now,h.trace.receivedPredecessorSerial,h.trace.lastPlayedSerial);
    if(std::string_view(outcome)=="started")admission.Release(now);
    // The peer may only have combat history. Retain both edges, including
    // waits which never produced a native controller or an actor-specific hold.
    if(!h.move.ended&&(firstWait||(!waitingNow&&(admission.firstWait||admission.firstSolo||melee::ValidPlayerDodge(h.move))))){
        const auto& m=h.move;
        history_log::Keep(history_log::Action,firstWait?"stage first wait":"stage outcome",
            "hostBoot guestBoot run encounter episode serial phase move host guest arrival now predecessor priorPlayed actor blockingMove firstWait released firstReady soloReach script constructor returned branch",
            {h.link.hostBoot,h.link.joinBoot,h.link.run,h.link.encounter,m.episode,m.serial,m.phase.index,m.name,m.hostId,m.guestId,
             h.arrival,now,admission.predecessor,admission.priorPlayed,admission.blocker.actor,admission.blocker.action.move,
             admission.firstWait,admission.released,admission.firstReady,admission.firstSolo,admission.script,admission.constructor,
             admission.returned,d.branch},h.reason);
    }
    if(grab_record::journal.mask.load()&1||grabPlayback.pending.scope){
        auto& e=grabPlayback.pending;
        const bool bound=e.scope&&e.scope==h.binding.scope&&h.move.episode==e.move.episode&&h.move.serial==e.move.serial;
        if(std::string_view(outcome)=="waited"){
            const auto why=grabFailure?grabFailure:traceReason?traceReason:h.reason;
            if(bound&&!e.closed&&h.submitted.returned.instance)GrabReadback(h.move,h.binding.scope,false,why,now);
            else{
                const auto w=grab_record::journal.Current(false);
                if(w.record&&w.scope==h.binding.scope&&w.episode==h.move.episode){
                    grab_record::Event note{"stage wait",why,now};note.wire=h.move.serial;
                    grab_record::journal.Note(w,note);
                }
            }
        }else if(bound&&d.branch==StageBranch::Preserve)grabPlayback.nativeConfirmed=true;
    }
    if(d.branch==StageBranch::Preserve||d.branch==StageBranch::Expired){
        if(finisher_presentation::stageFirst||finisher_presentation::ownsDeath)
            finisher_presentation::ledger.Decide(guest_combat::Scope(h.link),h.move.serial,now,false,h.reason);
        if(finisher_presentation::noEmptyPose)
            finisher_presentation::lastRefused.store({enemies::scopeVersion.load(),h.move.episode,h.move.serial,now});
    }
    if(d.branch==StageBranch::Wait&&PresentationFinisher(h.move)&&h.reason&&
       (!h.countedWait||std::string_view(h.reason)!=h.countedWait)){
        h.countedWait=h.reason;
        finisher_draw::Wait(h.link.host,h.reason);
        if(std::string_view(h.reason)=="infected contact side or signed role alignment differs")
            ++finisher_draw::contactWaits[h.link.host];
    }
    if(melee_trace::memory.load())
        melee_trace::Edge(melee_trace::Decision,static_cast<melee_trace::H>(d.branch),h.move.serial,h.move.episode,
            {h.move.hostId,h.move.guestId,melee_trace::Label(outcome),melee_trace::Label(traceReason?traceReason:h.reason),h.trace.lastPlayedSerial});
    signed_stage::history.Put(h.link,h.move,h.arrival,now,h.trace,outcome,h.reason);
}
inline void PriorEndWhileWaiting(Waiting& h,const Replay& r,const StageSample& s){
    const auto& q=s.reads;
    if(!q.copy.valid||q.copy.attacker!=r.pair.attacker.id||!q.copy.defender||q.copy.defender==r.pair.defender.id)return;
    vr::SwingPositions proof{};proof.occupancy=q;
    if(priorSignedPair.successor!=r.move.episode){
        if(h.priorReported||!h.priorFailure||!h.priorEpisode)return;
        proof.priorEpisode=h.priorEpisode;h.priorReported=true;
        HistoryFor(r.move).Note(r.move,"copy-prior-signed-proof-failed",r.link,0,h.priorFailure,q.copy.move,proof);
        return;
    }
    if(priorSignedPair.attempted)return;
    const char* failure=nullptr;
    const auto result=ReleasePriorOnObserver(r.context,r.link,r.scope,r.move,r.pair,h.arrival,q,&failure);
    proof.priorEpisode=priorSignedPair.last.episode;proof.priorTarget=priorSignedPair.pair.defender.id;
    proof.priorGeneration=priorSignedPair.action.generation;
    if(result==PriorRelease::Unproved){
        if(!failure||priorSignedPair.failureRecorded)return;
        priorSignedPair.failureRecorded=true;
        HistoryFor(r.move).Note(r.move,"copy-prior-signed-proof-failed",r.link,0,failure,q.copy.move,proof);
    }else{
        HistoryFor(r.move).Note(r.move,result==PriorRelease::Released?"copy-prior-signed-end-applied":"copy-prior-signed-end-declined",
                               r.link,0,"exact older signed partner action",priorSignedPair.action.name,proof);
    }
}
inline Result AcceptSignedStage(Mirror& play,const Replay& r,const StageSample& s,StageBranch path,Id now,const FlinchRoot& submitted){
    const auto& m=r.move;const auto& a=s.playing;
    // The distance can change between selection, exact readback and the
    // direction. Only a direction of this same dodge inherits the restriction.
    const bool continuesSolo=play.playerOnlyDodge&&play.scope==r.scope&&play.episode==m.episode&&
        m.phase.index==1&&PlainSignedEvasion(m);
    if(play.scope!=r.scope||play.episode!=m.episode||play.closed){
        const bool reopened=play.scope==r.scope&&play.episode==m.episode&&play.bindingInterrupted;
        play={r.scope,m.episode};play.pair=r.pair;play.witnessedLocatorEnded=reopened;
    }
    const bool victim=m.witnessedPair&&!m.performers&&melee::RecordedInfectedReaction(m.name);
    if(victim){
        if(s.player.instance&&s.player!=a&&s.player.generation&&
           (s.player==play.accepted||InChain(play.root,s.player))){
            play.flinchParent=s.player;play.flinchSerial=m.serial;
        }
        play.lastVictimReaction=a;play.victimReactionSerial=m.serial;
    }else{
        if(!play.accepted.instance)play.startedAt=submitted.startedAt?submitted.startedAt:now;
        if(!InChain(play.root,a))play.root=a;
        play.accepted=a;
        if(!m.phase.index||!play.endRoot.instance)play.endRoot=a;
    }
    if(r.link.host&&a.instance&&a.generation)lethal_timing::history.Add({lethal_timing::Event::ConfirmedStart,
        guest_combat::Scope(r.link),{m.spawner,m.ordinal,m.guestId,m.hostId},now,m.serial,m.name,m.episode,m.phase.index,
        r.pair.defender.handle.generation});
    play.playerOnlyDodge=submitted.soloReach||s.soloReach||continuesSolo;
    play.last=m;play.lastSignedPlayback=m.serial;
    play.confirmedPairSerial=m.performers?m.serial:0;
    play.confirmedPairEnemy=m.performers?s.enemy:Action{};
    if(m.witnessedPair)play.signedEvasionAt=melee::EnemyDirectedDodge(m.name)?now:0;
    else if(!m.phase.index)play.signedEvasionAt=now;
    play.independentlySeen={};
    if(victim)return path==StageBranch::A?Result::VictimReacting:Result::VictimStarted;
    if(path==StageBranch::A)return Result::AlreadyPlaying;
    if(!m.phase.index)return Result::Started;
    return path==StageBranch::B&&r.previous.instance?Result::Advanced:Result::FreshPhase;
}
// StageActors has re-read both bound controllers and excluded the physical
// player's fight. Only a shared live allocation can take over the copy's
// root. Retire its earlier stream origin, never a SET issued during readback.
inline void RetirePairedOrigin(const Replay& r,const StageSample& s,Id before){
    namespace guard=motion_guard;
    const auto& p=r.pair;const auto& q=s.reads;const auto& a=s.playing;
    if(!s.rolesVerified||!a.instance||!a.generation||a.name!=r.move.name||s.player!=a||s.enemy!=a||
       q.partner!=p.attacker.id||q.infected!=p.defender.id||q.copy.move!=a.name||
       !melee_query::Pairs(q.copy,q.partner,q.infected)||!q.enemy.valid||!signed_stage::SameMoveAndRoles(q.copy,q.enemy)||
       !signed_stage::Complete(q.local)||signed_stage::Names(q.local,q.partner)||signed_stage::Names(q.local,q.infected))return;
    guard::Anchor anchor{};guard::Binding copyLease{};guard::Session session{};
    if(!guard::placement.Read(anchor)||anchor.epoch!=before||anchor.actor!=p.attackerBody||
       anchor.handle!=p.attacker.handle.slot||anchor.generation!=p.attacker.handle.generation||
       !guard::binding.Read(copyLease)||!guard::room.Read(session)||copyLease.ticket!=session.ticket||
       anchor.session!=session.serial||anchor.lease!=copyLease.traceId||!vr::SameHandle(copyLease.partner,p.attacker.handle))return;
    guard::epoch.compare_exchange_strong(before,before+1);
}
// A refusal can leave a predecessor in place. A different allocation that
// appeared during the call is inconclusive, even if its name is familiar.
inline bool HumanActionAbsent(const Move& move,const HumanStageStart& start,const Waiting::Controllers& before,
                              const StageSample& s){
    const auto other=[&](const Action& a,const melee_query::Reading& read){
        if(!signed_stage::Complete(read)||read.move!=a.name)return false;
        if(!a.instance)return a==Action{};
        return a.generation&&a.name&&read.attacker==s.reads.partner&&(!read.defender||read.defender==s.reads.infected)&&
            (a.name!=move.name||start.Earlier(a));
    };
    return s.rolesVerified&&!s.playing.instance&&before.sampled&&before.Matches(s.player,s.enemy,true)&&
        other(s.player,s.reads.copy)&&other(s.enemy,s.reads.enemy);
}
// Sample and submit are injected into the same state machine in the archived-row and timing fixtures.
template<class Sample,class Submit,class Clock,class EndPrior,class Commit=decltype(&CommitStageCopy)>
inline Result PlaySignedStage(Mirror& play,Waiting& h,Replay& r,Sample sample,Submit submit,Clock clock,EndPrior endPrior,
                              Commit commit=CommitStageCopy){
    const auto& move=r.move;
    // A proved refusal can benefit only a later signed receipt. The issuing
    // queue entry keeps its claim, even if serviced again before consumption.
    struct SaveAction {
        Waiting& entry;
        bool declined{};
        ~SaveAction(){if(entry.humanAction)entry.humanAction->Remember(entry,declined);}
    } save{h};
    r.humanStart=h.humanAction?&h.humanAction->start:nullptr;
    if(r.humanStart)r.humanStart->uncertain=false;
    const auto inspect=[&](const Action& expected){
        auto s=sample(expected);
        if(auto* start=r.humanStart){
            if(s.playing.instance||(start->CanRetry()&&!HumanActionAbsent(move,*start,h.controllers,s)))start->spent=true;
        }
        return s;
    };
    freeze::Span stage(freeze::Op::Stage,{move.spawner,move.ordinal,move.episode,move.phase.index,move.serial});
    const auto terminal=[&](signed_stage::Decision d,const char* fate,Result result){
        RecordStage(h,d,clock(),fate);
        if(result==Result::Refused)r.refusal=d.reason;
        if(play.scope==r.scope&&play.episode==r.move.episode)play.signedEvasionAt=0;
        return result;
    };
    const auto expired=[&]{return terminal({StageBranch::Expired,"original stage deadline expired"},"expired",Result::Refused);};
    if(!signed_stage::InWindow(h.arrival,clock()))return expired();
    if(finisher_draw::returned==DrawKey(r.scope,r.move,r.pair)&&r.scope&&r.move.episode){
        if(!play.terminal.ended&&!move.ended&&move.serial>returnedFinisherStage.serial&&melee::ValidPlayerAction(move))
            returnedFinisherStage=move;
        return terminal({StageBranch::Preserve,"owner stream after drawn finisher mismatch"},"preserved",Result::Refused);
    }
    const auto priorOrigin=motion_guard::epoch.load();
    const bool previouslyReturned=h.submitted.returned.instance!=0;
    r.confirmInPlace=previouslyReturned||h.returnedDodge.action.instance;
    auto s=freeze::Call(r.confirmInPlace?freeze::Op::Post:freeze::Op::Controller,[&]{
        return inspect(h.submitted.returned.instance?h.submitted.returned:h.returnedDodge.action);
    });
    const auto journalSample=[&]{
        host_frame::Timer cost(host_frame::Part::Journal192);
        const auto& reach=s.reach;
        h.trace.Sampled({s.diagnosticRead?s.diagnostic.roles:s.rolesVerified?s.reads:melee_query::FightReadings{},s.rolesVerified||s.diagnostic.verified,
            s.diagnosticRead?s.diagnostic.playerGeneration:s.player.generation,s.diagnosticRead?s.diagnostic.enemyGeneration:s.enemy.generation,reach.horizontal,reach.rise,reach.primaryToInfected,reach.secondaryToInfected,reach.partnerDistance,reach.physicalDistance});
    };
    journalSample();
    auto& admission=h.trace.admission;
    const bool startedInOwnerFrame=r.placementPlan.ownerFrame;
    auto d=s.decision;
    const auto preserve=[&]{return terminal(d,"preserved",d.physicalRole?Result::Occupied:Result::Refused);};
    const auto checkedAt=clock();
    if(!signed_stage::InWindow(h.arrival,checkedAt))return expired();
    if(s.soloReach&&!admission.firstSolo)admission.firstSolo=checkedAt;
    if(s.reachPassed)admission.Passed("waiting for bound contact reach",checkedAt);
    if(s.rolesVerified)h.trace.Read(s.reads,clock());
    if(r.humanTarget&&s.rolesVerified&&!h.controllers.sampled)h.controllers={true,s.player,s.enemy};
    if(r.humanStart&&r.humanStart->Blocked())h.observeOnly=true;
    if(d.branch==StageBranch::Preserve){r.refusal=d.reason;return preserve();}
    if(d.branch==StageBranch::Wait&&!h.returnedDodge.action.instance){
        RecordStage(h,d,clock(),"waited");
        if(d.actor&&!s.soloReach&&!h.submitted.soloReach)endPrior(s);
        return Result::Wait;
    }
    if(signed_stage::Start(d.branch)&&!admission.firstReady)admission.firstReady=checkedAt;
    if(!h.submitted.returned.instance){
        if(r.humanStart&&r.humanStart->CanRetry()&&s.player.instance){
            RecordStage(h,{StageBranch::Wait,"waiting for the earlier player action to finish"},checkedAt,"waited");
            return Result::Wait;
        }
        if(r.humanTarget&&(h.observeOnly||h.nativeStartIssued)&&d.branch!=StageBranch::A){
            RecordStage(h,{StageBranch::Wait,"waiting for the original human start"},checkedAt,"waited");
            return Result::Wait;
        }
        if(d.branch==StageBranch::A&&!h.returnedDodge.action.instance){
            h.submitted={s.playing,clock(),s.soloReach};h.submittedAs=StageBranch::A;
        }else{
            // A saved dodge is only re-read by SubmitOrConfirmReturned. Its constructor cannot run twice.
            if(!h.returnedDodge.action.instance){
                r.soloReach=s.soloReach;
                h.submittedAs=d.branch;r.submitBranch=d.branch;r.submitPlayer=s.player;r.submitEnemy=s.enemy;
                h.nativeParent=s.parent;
                if(s.rootFromPredecessor)r.rootPredecessor=s.player;
                h.trace.Observe(d,clock());
            }
            const auto attempt=freeze::Call(freeze::Op::Submit,[&]{return submit(h.nativeParent);});
            if(r.scriptCalled||r.startEvidence.constructorCalled){
                const auto at=clock();
                if(r.scriptCalled&&!admission.script)admission.script=at;
                if(r.startEvidence.constructorCalled&&!admission.constructor)admission.constructor=at;
                if(r.startEvidence.constructorReturned&&!admission.returned)admission.returned=at;
                if(r.scriptCalled)admission.Passed("copy best melee weapon unavailable",at);
            }
            if(!attempt.action.instance||!attempt.action.generation||attempt.action.name!=r.move.name){
                if(r.changedAtSubmit){
                    if(r.humanStart&&r.humanStart->CanRetry()){
                        r.humanStart->spent=true;
                        h.observeOnly=true;
                    }
                    d=*r.changedAtSubmit;
                    if(d.branch==StageBranch::Preserve){r.refusal=d.reason;return preserve();}
                    if(d.branch!=StageBranch::Wait)d={StageBranch::Wait,"stage changed before guarded submission"};
                    RecordStage(h,d,clock(),"waited");
                    return Result::Wait;
                }
                const auto* why=r.refusal?r.refusal:"guarded native selection has no action yet";
                if(!signed_stage::InWindow(h.arrival,clock()))return expired();
                if(!attempt.retryable){
                    const auto& evidence=r.startEvidence;
                    if(r.humanStart&&!r.humanStart->Blocked()&&!r.humanStart->retry&&
                       h.nativeStartIssued&&r.scriptCalled&&r.decided&&!evidence.scriptFault&&!evidence.scriptResult&&
                       !evidence.constructorReturned&&!attempt.action.instance&&!r.result.instance&&!h.returnedDodge.action.instance){
                        const auto after=freeze::Call(freeze::Op::Post,[&]{return inspect(Action{});});
                        if(!signed_stage::InWindow(h.arrival,clock()))return expired();
                        const Waiting::Controllers before{s.rolesVerified,s.player,s.enemy};
                        if(HumanActionAbsent(move,*r.humanStart,before,after)&&
                           (!after.player.instance||signed_stage::SameMoveAndRoles(s.reads.copy,after.reads.copy))&&
                           (!after.enemy.instance||signed_stage::SameMoveAndRoles(s.reads.enemy,after.reads.enemy))&&
                           (after.decision.branch==StageBranch::B||after.decision.branch==StageBranch::C)){
                            h.controllers={true,after.player,after.enemy};
                            save.declined=true;
                        }
                    }
                    d={h.submittedAs,why};return terminal(d,"native-refused",Result::Refused);
                }
                RecordStage(h,h.trace.last.branch==StageBranch::Wait?h.trace.last:d,clock(),"waited",why);
                return Result::Wait;
            }
            if(h.nativeParent.lineage.Valid()&&!vr::Follows(attempt.action.lineage,h.nativeParent.lineage)){
                r.refusal="returned action did not follow the signed predecessor";
                return terminal({h.submittedAs,r.refusal},"native-refused",Result::Refused);
            }
            h.submitted={attempt.action,r.acceptedAt,s.soloReach};
            if(r.humanStart)r.humanStart->local=attempt.action;
        }
    }
    // Every case, including an adopted opening, re-reads the exact returned allocation.
    // Pending readback never invokes the selector again.
    // An already-confirmed continuation has just revalidated both exact local
    // allocations, the signed tracks, scope and P1 on this same stable sample.
    if(!previouslyReturned&&!(h.submittedAs==StageBranch::A&&s.confirmedContinuation)){
        s=freeze::Call(freeze::Op::Post,[&]{return inspect(h.submitted.returned);});journalSample();
    }
    d=s.decision;
    const auto now=clock();
    if(!signed_stage::InWindow(h.arrival,now))return expired();
    if(s.rolesVerified)h.trace.Read(s.reads,now);
    if(d.branch==StageBranch::Preserve){r.refusal=d.reason;return preserve();}
    if(d.branch!=StageBranch::A||s.playing!=h.submitted.returned){
        const auto failure=signed_stage::Start(d.branch)?s.readbackFailure:nullptr;
        if(signed_stage::Start(d.branch))d={StageBranch::Wait,"waiting for exact signed native readback"};
        RecordStage(h,d,now,"waited",nullptr,nullptr,failure);
        return Result::Wait;
    }
    d.branch=h.submittedAs;d.reason="confirmed by native readback";
    r.previous=h.nativeParent;
    // From this point the stage has started. No selector, wait, refusal or
    // deadline check can undo this acceptance after the seat-one write.
    const auto result=AcceptSignedStage(play,r,s,h.submittedAs,now,h.submitted);
    if(h.humanAction)h.humanAction->confirmed=true;
    RetirePairedOrigin(r,s,priorOrigin);
    if(r.placement&&r.opensPlacement&&!r.confirmInPlace&&(!startedInOwnerFrame||r.usedContactFrames))commit(r,s);
    if(PresentationFinisher(r.move)&&r.pair.attackerBody&&r.pair.defenderBody){
        if(finisher_draw::Start(DrawKey(r.scope,r.move,r.pair)))++finisher_draw::starts[r.link.host];
    }
    h.trace.writer="native signed playback";
    RecordStage(h,d,now,"started");
    return result;
}
