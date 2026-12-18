// Keep the displayed handback and the original actor checks for a normal END.
inline void FinishNative(const clips::Script& game,const nr_enemy::Link& link,Id scope,Id now,
                         const Received& row,const std::shared_ptr<const Lease>& prior,const auto& v,float elapsed){
    const auto& f=row.frame;const auto& s=f.move;
    const auto localEnemy=link.host?s.target.host:s.target.guest;
    const auto peerEnemy=link.host?s.target.guest:s.target.host;
    if(!f.released||!playback.action||playback.action==s.action){
        LayerPhases layers=MissingLayers;
        PlacedPhases placed{};
        const char* finalWriter="ordinary hand-back requested";
        float releaseWeight=-1.f;
        if(prior&&prior->scope==scope&&prior->action==s.action&&prior->stage.target==s.target){
            const Pair pair{v.key,v.peerId,{prior->playerHandle,prior->copyId},{prior->infectedHandle,prior->enemyId},
                            prior->copy,prior->infected};
            const auto body=mem::Player(0);
            const auto physical=pd::StageController(guest_combat::Identify(body),body);
            const auto enemy=pd::StageController(pair.defender,pair.defenderBody);
            bool knownFight=true;
            const bool guarded=grab_replay::OrdinaryGrab(s)!=nullptr;
            if(CheckFight(pair,physical,enemy,guarded,knownFight)){
                const bool measuredRelease=f.released&&s.victim==0&&active.playing&&
                    active.scope==scope&&active.actors==pair&&active.stage.action==s.action&&active.stage.stage==s.stage&&
                    active.stage.target==s.target&&active.grabPlacement.performers[0].wire&&
                    active.grabPlacement.performers[1].wire&&FreshRunnerSample(row,now,static_cast<Id>(tw_state::frames.oneWayMs.load()),150);
                if(!measuredRelease||!physical||!enemy||!ClickerTargetOnly(pair,*physical,*enemy))localConflict.store(s.action);
            }
            const bool sameStage=prior->stage.stage==s.stage&&prior->wire<f.sequence;
            const bool living=f.released&&physical&&enemy&&knownFight&&localConflict.load()!=s.action&&
                v.key.id==localEnemy&&v.peerId==peerEnemy&&v.key.spawner==s.target.spawner&&
                v.key.occurrence==s.target.occurrence&&
                pd::PlayerBound(pair,1,link,scope,now)&&!v.killed&&!v.peerKilled&&!v.friendly;
            const bool standing=prior->writer==Writer::Authored&&StandingVictimPair(prior->stage);
            const auto standingExit=[&]{
                if(!standing||!prior->stage.ticket.allocation||!prior->stage.ticket.generation[0]||
                   !prior->stage.ticket.generation[1])return true;
                if(!living||!EnemyValid(*prior)||!StandingReleaseMatches(prior->stage,f,prior->wire,
                   FreshRunnerSample(row,now,static_cast<Id>(tw_state::frames.oneWayMs.load()),150)))return false;
                const auto copyAction=pd::StageController(pair.attacker,pair.attackerBody);
                const auto seat=mem::Seat(0);
                return copyAction&&(!copyAction->instance||pd::NativeStageRoles(*copyAction,pair,seat)==pd::Occupancy::Ready)&&
                    (!enemy->instance||pd::NativeStageRoles(*enemy,pair,seat)==pd::Occupancy::Ready||
                     ClickerTargetOnly(pair,*physical,*enemy));
            }();
            if(f.released&&sameStage&&mem::Player(1)==prior->copy&&EnemyValid(*prior)){
                placed=prior->placed;
                if(active.playing&&active.stage.stage==s.stage)placed=active.lastPlaced;
                const auto copyAction=pd::StageController(pair.attacker,pair.attackerBody);
                if(copyAction&&enemy){
                    auto observed=placed;
                    layers=SampleDisplayed(game,s,pair,*copyAction,*enemy,now,observed);
                    for(unsigned i=0;i<2;++i){
                        if(prior->writer==Writer::Authored&&placed.phaseTick[i]&&observed.clip[i]==placed.clip[i]){
                            observed.phase[i]=placed.phase[i];observed.phaseTick[i]=placed.phaseTick[i];
                        }
                    }
                    placed=observed;
                }
            }
            // psync_pup_release samples the displayed hand-back origin after the living attacker's fade starts.
            const bool deadVictim=s.victim==1&&(v.killed||v.peerKilled)&&v.key.id==localEnemy&&v.peerId==peerEnemy;
            const bool copyBound=mem::Player(1)==prior->copy&&pair.attacker.Matches(prior->copy);
            const auto tailPhase=deadVictim&&active.playing&&active.actors==pair&&copyBound&&localConflict.load()!=s.action&&
                prior->writer==Writer::Authored?game.CurrentPhase(pair.attacker.id,prior->clips[0]):std::nullopt;
            const bool keptTail=tailPhase&&BeginTail(scope,now,f,pair,*tailPhase);
            if(keptTail)finalWriter="surviving authored attacker layer";
            else FadeActive(game,false);
            bool placedSignedExit=false;
            if(living&&FinalStreamSample(*prior,scope,f)&&FreshRunner(row,GetTickCount64())&&EnemyValid(*prior)){
                Pose shown{};
                const auto& finalRoot=handbacks.Present(Destination::RunnerStream,prior->infected,f.infected,shown)?shown:f.infected;
                auto released=*prior;released.root=finalRoot;released.wire=f.sequence;
                released.stage=s;released.writer=Writer::OwnerStream;
                PublishLease(released);
                if(Enemy(prior->infected)&&game.Place(prior->enemyId,finalRoot)){
                    finalWriter=link.host?"final P2 runner stream":"final P1 clicker stream";
                    placed.locator[1]=finalRoot;placed.tick[1]=now;
                    if(finisher_presentation::StreamLayerShown(s.clips[1],placed.clip[1],layers[1],placed.phaseTick[1],now))
                        RememberHostVictim(link,scope,now,s,pair,finisher_presentation::ShownBy::StreamLayer);
                    placedSignedExit=true;
                }
            }
            if(!keptTail&&f.released&&sameStage&&prior->writer==Writer::Authored&&active.playing&&localConflict.load()!=s.action){
                // psync_pup_release takes the displayed body. Re-solving from END's sent_ms
                // would rewind either layer, or force an incomplete entrance to full weight.
                finalWriter="authored-pair displayed release";
                releaseWeight=active.lastWeight;
            }
            const auto escapeEnd=[&](unsigned role){
                return EscapeEndpoint(f,role,standingExit&&sameStage&&localConflict.load()!=s.action&&
                    FreshRunnerSample(row,now,static_cast<Id>(tw_state::frames.oneWayMs.load()),150),
                    active.grabPlacement.performers[role].wire);
            };
            if(!keptTail&&knownFight&&standingExit&&(prior->roles&1)&&localConflict.load()!=s.action&&copyBound&&(deadVictim||(f.released&&prior->wire<f.sequence))){
                const bool sameGrab=living&&!StandingVictimPair(prior->stage)&&SameGrabExit(*prior,scope,f,prior->copy,pair.attacker.handle,pair.attacker.id)&&
                    infected_archetype::Clicker(s.target.spawner);
                Pose displayed{};
                // A preceding missing-track edge can already own this return.
                if(const auto endRoot=escapeEnd(0)){
                    ArmReturn(scope,s,f.sequence,pair.attacker,prior->copy,Destination::PlayerStream,endRoot,layers[0],prior->clips[0]);++escapeEndAnchors;
                }else if(sameGrab&&HasGrabRig(*prior,prior->copy,now)){
                    ArmReturn(scope,s,f.sequence,pair.attacker,prior->copy,Destination::PlayerStream,prior->grabbedPlayerRig,
                              layers[0],prior->clips[0],false,prior->grabRigThrough);
                }else if(!(sameGrab&&prior->grabReturnStarted)&&Displayed(pair.attacker,prior->copy,displayed)){
                    ArmReturn(scope,s,f.sequence,pair.attacker,prior->copy,Destination::PlayerStream,displayed,
                              tailPhase.value_or(layers[0]>=0?layers[0]:placed.phase[0]),prior->clips[0]);
                }
            }
            if(living&&standingExit&&(prior->roles&2)){
                const auto endRoot=escapeEnd(1);
                if(endRoot)++escapeEndAnchors;
                ArmReturn(scope,s,f.sequence,pair.defender,prior->infected,Destination::RunnerAI,
                    endRoot?endRoot:standing?std::nullopt:placed.locator[1],layers[1]>=0?layers[1]:placed.phase[1],placed.clip[1],placedSignedExit);
            }
            else if(!living)handbacks.Cancel(prior->infected);
        }else FadeActive(game,false);
        if(active.stage.action==s.action&&active.stage.stage==s.stage)active.wire=f.sequence;
        ReleaseActive();playback.StageSeen(f);playback.Release();
        auto bodies=Traced(prior.get(),scope,s);
        if(f.released&&grabConflict.scope==scope&&grabConflict.action==s.action&&grabConflict.target==s.target){
            if(localConflict.load()==s.action&&pd::PlayerBound(grabConflict.pair,1,link,scope,now)){
                bodies=Traced(grabConflict.pair);
                finalWriter="local physical selection committed";
            }
            grabConflict={};
        }
        Journal(now,f,f.released?"signed release":"terminal or changed identity",elapsed,0,
            bodies,finalWriter,releaseWeight,layers,placed);
    }
}

// Route an END by the draw it closes, even after a different cue won.
// A late END must never replace the saved sample or release another pair.
inline bool FinishGrab(const clips::Script& game,const nr_enemy::Link& link,Id scope,Id now,const Received& row){
    const auto& f=row.frame;const auto& s=f.move;
    const auto matches=[&](Id room,const Stage& stage,Id wire){
        return grab_replay::EndsGrab(f,scope,room,stage,wire);
    };
    if(matches(terminal.draw.scope,terminal.draw.stage,terminal.draw.wire))return false;
    grab_replay::receiver.CloseReference(scope,f);
    if(traceKillStage)traceKillStage(link,scope,f,true);
    if(current&&matches(scope,current->frame.move,current->frame.sequence))current.reset();
    auto& ref=referencePlayback;
    const auto prior=drawing.load();
    const auto owns=[&](const auto& player,const auto& enemy){
        return grab_replay::receiver.Owns(scope,s.action,grab_replay::Handles(player,enemy));
    };
    const bool position=prior&&matches(prior->scope,prior->stage,prior->wire)&&owns(prior->playerHandle,prior->infectedHandle);
    const bool draw=matches(active.scope,active.stage,active.wire)&&owns(active.actors.attacker.handle,active.actors.defender.handle);
    const bool reference=!ref.draw.rescue&&matches(ref.draw.scope,ref.draw.stage,ref.draw.wire)&&
        owns(ref.draw.pair.attacker.handle,ref.draw.pair.defender.handle);
    const bool finishing=draw&&active.playing&&SameTerminal(active.stage,s)&&(active.drawRoles&2);
    stoppedAttacker=false;
    if(reference){
        if(paired_down::Shared(scope)){ref.hostOwned=!link.host;ref.release=f;}
        EndReference(game,true);
    }
    if((position||draw)&&(!prior||position)&&(!active.scope||draw)&&
       (!playback.action||(playback.action==s.action&&playback.target==s.target))){
        const auto v=enemies::book.TrialView(s.target.spawner,s.target.occurrence);
        const float elapsed=active.playing&&active.stage.stage==s.stage?
            active.elapsedAtStart+float(now>=active.began?now-active.began:0)/1000.f:Clock(row,now);
        FinishNative(game,link,scope,now,row,prior,v,elapsed);
    }else{
        if(position)Unpublish();
        if(draw){
            FadeActive(game,false);ReleaseDraw();
        }
    }
    if(!reference&&paired_down::Shared(scope))
        FromOwner(!link.host).Processed(scope,f,finishing&&stoppedAttacker&&!active.playing&&!Repairing());
    return true;
}
