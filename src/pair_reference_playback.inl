// Script-thread lifetime. The post-job readers share only the immutable published draw.
struct ReferencePlayback {
    TerminalDraw draw{};
    ReferenceLayers layers{};
    Id endFrame{};
    std::optional<Frame> release{};
    bool hostOwned{};
    grab_replay::ControlGap gap{};
};
inline ReferencePlayback referencePlayback;
inline std::atomic<Id> referencePartial{},referenceRestored{};
inline bool ReferenceHolds(std::uintptr_t body,Id now){
    const auto draw=referenceDraw.load();
    if(!draw||!body)return false;
    const unsigned role=body==draw->pair.attackerBody?0:body==draw->pair.defenderBody?1:2;
    return role<2&&TerminalCurrent(*draw,role,now)&&StillPublished(draw);
}
inline void EndReference(const clips::Script& api,bool handback){
    referenceDraw.store({});
    auto& state=referencePlayback;
    auto& d=state.draw;
    if(!d.scope)return;
    if(!handback&&!state.endFrame)
        if(auto* route=grab_replay::OrdinaryGrab(d.stage,d.rescue))route->KeepPosition(d.scope,d.stage,d.wire);
    bool stopped=handback;
    for(unsigned i=0;i<2;++i){
        const auto& a=i?d.pair.defender:d.pair.attacker;
        const auto body=i?d.pair.defenderBody:d.pair.attackerBody;
        if(!a.Matches(body)||body==mem::Player(0)||(!i&&body!=mem::Player(1))){stopped=false;continue;}
        if(!state.layers.started[i])stopped=false;
        else if(!api.Fade(a.id,d.stage.clips[i],.08f)){
            if(grab_replay::enabled&&!d.rescue&&!d.stage.victim)grab_replay::receiver.FailedRelease(d.scope);
            stopped=false;
        }
        if(handback&&d.rigs){
            const auto shown=d.rigs->Read(i);
            if(shown)ArmReturn(d.scope,d.stage,d.wire,a,body,i?Destination::RunnerAI:Destination::PlayerStream,
                               shown,state.layers.phases[i],d.stage.clips[i]);
        }
    }
    if(state.release)FromOwner(state.hostOwned).Processed(d.scope,*state.release,stopped&&!Repairing());
    state={};
}
// Script thread only. A verified step displaces either kind of position
// for this life. An unrelated movement record can coexist with a reference.
inline void TakeGrabPosition(const clips::Script& game,Id scope,const Stage& s,const Pair& p,bool reference){
    const auto& d=referencePlayback.draw;
    if(d.scope==scope&&!d.rescue&&d.pair.defender==p.defender&&d.stage.action<s.action)
        EndReference(game,false);
    const auto prior=drawing.load();
    if(prior&&prior->scope==scope&&prior->enemyId==p.defender.id&&prior->infectedHandle==p.defender.handle&&
       (prior->action<s.action||(reference&&prior->action==s.action))){
        if(active.playing&&active.scope==scope&&active.stage.action==prior->action&&active.actors.defender==p.defender)
            Drop(game,true);
        else Unpublish();
    }
}
template<class Current>
inline const char* DrawReference(const clips::Script& api,Id scope,Id wire,Id through,const Stage& s,
        const Pair& p,const LayerPhases& phases,float age,bool rescue,Current current){
    auto& state=referencePlayback;
    const auto& prior=state.draw.stage;
    auto* once=grab_replay::OrdinaryGrab(s,rescue);
    const bool continuation=once&&prior.action==s.action&&prior.target==s.target&&prior.clips==s.clips&&
        ((state.layers.started[0]&&state.layers.started[1])||once->ResumeReference(scope,s,wire));
    if(state.draw.scope!=scope||(!SameTerminal(prior,s)&&!continuation)||state.draw.pair!=p||state.draw.rescue!=rescue){
        EndReference(api,false);
        state.draw.scope=scope;state.draw.pair=p;state.draw.stage=s;state.draw.reference=true;state.draw.rescue=rescue;
        state.draw.rigs=std::make_shared<TerminalRigs>();
    }
    auto& d=state.draw;
    // Keep a complete, already submitted pair through a transient read failure.
    // Partial submissions still unwind immediately.
    const auto abort=[&]{
        if(once)once->KeepPosition(scope,s,wire);
        if(grab_replay::OrdinaryGrab(s,rescue)&&state.layers.started[0]&&state.layers.started[1]&&d.wire)
            referenceDraw.store({});
        else EndReference(api,false);
    };
    Roots before{};
    if(!current()||!Displayed(p.attacker,p.attackerBody,before[0])||!Displayed(p.defender,p.defenderBody,before[1])){
        abort();return "reference participants changed before placement";
    }
    const auto why=state.layers.Draw(api,s,{p.attacker.id,p.defender.id},phases,age,current,once,scope,wire);
    if(why){
        if(state.layers.placedMask){
            ++referencePartial;
            for(unsigned i=0;i<2;++i)if((state.layers.placedMask&(1u<<i))&&current()&&api.Place(i?p.defender.id:p.attacker.id,before[i]))++referenceRestored;
        }
        abort();return why;
    }
    state.gap={};
    if(once&&once->Live(scope,s))once->position.stage=s.stage;
    d.stage=s;d.wire=wire;d.through=through;
    for(unsigned i=0;i<2;++i){d.world[i]=state.layers.world[i];++referenceRoleSets[i];}
    handbacks.Cancel(p.attackerBody);handbacks.Cancel(p.defenderBody);
    referenceDraw.store(std::make_shared<const TerminalDraw>(d));
    return nullptr;
}
// True hands a fully checked changed clip to the ordinary infected stream.
inline bool ObserveReference(const clips::Script& api,const nr_enemy::Link& link,Id scope,Id now,const Received& row){
    const auto& f=row.frame;const auto& s=f.move;
    if(s.solved)++referencePresent;else ++referenceMissing;
    auto& state=referencePlayback;
    auto* route=grab_replay::OrdinaryGrab(s);
    const auto fail=[&](const char* why,bool terminalFailure=false){
        ++referenceDeclines;
        if(route&&route->position.stream){
            const auto prior=drawing.load();
            if(prior&&prior->scope==scope&&prior->action==s.action&&prior->stage.target==s.target){
                if(terminalFailure||route->Retired(scope,s.action))Unpublish();
                else PauseGrab(scope,now);
            }
        }
        if(route&&!terminalFailure&&!f.released&&!route->Retired(scope,s.action)&&state.draw.scope==scope&&
           !state.draw.rescue&&state.draw.stage.action==s.action&&state.draw.stage.target==s.target&&
           state.draw.wire&&now<=state.draw.through&&!state.gap.Expired(now)){
            state.gap.Miss(now);
            referenceDraw.store({});
        }else EndReference(api,false);
        Journal(now,f,why,Clock(row,now),0,{},"reference declined",-1,MissingLayers,{},0u,false);
        if(f.released)current.reset();
    };
    if(f.released&&(!state.draw.scope||!SameTerminal(state.draw.stage,s))){current.reset();return false;}
    const auto transit=row.transitMs.value_or(static_cast<Id>(tw_state::frames.oneWayMs.load()));
    if(!FreshRunnerSample(row,now,transit,150)){
        if(route&&!f.released){
            // Age says nothing about the previous placement or its binding.
            route->RejectPacket(scope,s,f.sequence);
            ++referenceDeclines;
            Journal(now,f,"signed reference expired",Clock(row,now),0,{},"reference declined",-1,MissingLayers,{},0u,false);
        }else fail("signed reference expired",true);
        return false;
    }
    if(const auto* why=SourceRefusal(s)){fail(why);return false;}
    const auto v=enemies::book.TrialView(s.target.spawner,s.target.occurrence);
    if(!v.key||v.key.id!=(link.host?s.target.host:s.target.guest)||v.peerId!=(link.host?s.target.guest:s.target.host)||
       v.friendly||v.killed||v.peerKilled){fail("reference occurrence gone or dead",bool(v.key));return false;}
    const auto a=melee::Actors(api.context,v,1);
    const Pair p{v.key,v.peerId,a.player,a.enemy,a.playerBody,a.enemyBody};
    const auto bound=[&]{
        const auto tick=route?now:GetTickCount64();
        if(!route&&!FreshRunnerSample(row,tick,transit,150))return false;
        if(!route&&!pd::PlayerBound(p,1,link,scope,tick))return false;
        if(localConflict.load()==s.action){
            if(route)route->Deny(scope,s.action);
            return false;
        }
        const auto local=mem::Player(0);
        const auto physical=pd::StageController(guest_combat::Identify(local),local);
        const auto infected=pd::StageController(p.defender,p.defenderBody);
        bool known=true;
        if(CheckFight(p,physical,infected,route!=nullptr,known)){
            if(route)route->Deny(scope,s.action);
            return false;
        }
        if(!route)return physical&&infected;
        return route->Bind(scope,s.action,grab_replay::Handles(p.attacker.handle,p.defender.handle))&&
               known&&pd::PlayerBound(p,1,link,scope,tick);
    };
    if(!bound()){fail("reference identity or physical fight");return false;}
    const Id age=now-row.at+row.queueMs+transit;
    if(route&&!f.released&&route->StreamInstead(scope,s)){
        // Verify this sample independently of both old clip curves. A missed
        // read can retry while the original draw is still within its grace.
        if(f.sequence<=route->position.blocked||s.stage<route->position.stage)return false;
        ReferenceLayers fresh;
        if(const auto* missing=fresh.Prepare(api,s,{p.attacker.id,p.defender.id},*f.referencePhases,float(age)*.001f)){
            fail(missing);return false;
        }
        if(!pd::StageController(p.attacker,p.attackerBody)||!bound()){fail("reference participants changed");return false;}
        EndReference(api,false);
        route->KeepPosition(scope,s,f.sequence);
        route->position.stream=true;
        return true;
    }
    if(route&&!f.released)TakeGrabPosition(api,scope,s,p,true);
    const auto* why=DrawReference(api,scope,f.sequence,now+150-age,s,p,*f.referencePhases,
                                  f.released?0.f:float(age)*.001f,false,bound);
    if(why){fail(why);return false;}
    PlacedPhases placed{};
    for(unsigned i=0;i<2;++i)placed.Observe(i,now,s.clips[i],state.layers.phases[i],state.layers.world[i]);
    Journal(now,f,f.released?"signed reference END":"signed role phases",Clock(row,now),1,Traced(p),"owner reference",1,state.layers.phases,placed,3u,true);
    if(paired_down::Shared(scope)&&!s.victim){
        if(f.released){state.hostOwned=!link.host;state.release=f;}
        else if(state.layers.started[1])FromOwner(!link.host).Started(scope,f);
    }
    if(f.released){state.endFrame=ordinary_transition::Frame();current.reset();}
    return false;
}
inline std::string ReferenceStatus(){
    std::ostringstream out;
    out<<"{\"nativeFrames\":"<<nativeFrames<<",\"nativeWithReference\":"<<nativeWithReference
       <<",\"compatibilityNativeFrames\":"<<compatibilityNativeFrames
       <<",\"nativeObservedRoleDraws\":["<<evidence::nativeObservedRoles[0]<<','<<evidence::nativeObservedRoles[1]<<"]"
       <<",\"nativeRoleDrawsWithReference\":["<<evidence::nativeObservedWithReference[0]<<','<<evidence::nativeObservedWithReference[1]<<"]"
       <<",\"referencePresent\":"<<referencePresent<<",\"referenceMissing\":"<<referenceMissing
       <<",\"partialPlacements\":"<<referencePartial<<",\"restoredRoleLocators\":"<<referenceRestored
       <<",\"referenceDeclines\":"<<referenceDeclines<<",\"rescueReferenceFrames\":"<<rescueReferenceFrames
       <<",\"rescueNativeObservedRoles\":["<<rescueNativeObserved[0]<<','<<rescueNativeObserved[1]<<','<<rescueNativeObserved[2]<<"]"
       <<",\"rescueHelperWithoutReference\":"<<rescuePhysicalHelper[0]<<",\"rescueHelperWithReference\":"<<rescuePhysicalHelper[1]
       <<",\"referenceRoleSets\":["<<referenceRoleSets[0]<<','<<referenceRoleSets[1]<<"]"
       <<",\"referenceRigReadbacks\":["<<referenceRigReads[0]<<','<<referenceRigReads[1]<<"]"
       <<",\"nativeTerminalRigReadbacks\":["<<nativeRigReads[0]<<','<<nativeRigReads[1]<<"]}";
    return out.str();
}
