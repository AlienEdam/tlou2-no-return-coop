// Script-thread lifetime. The post-job readers share only the immutable published draw.
struct ReferencePlayback {
    TerminalDraw draw{};
    ReferenceLayers layers{};
    Id endFrame{};
    std::optional<Frame> release{};
    bool hostOwned{};
};
inline ReferencePlayback referencePlayback;
inline std::atomic<Id> referencePartial{},referenceRestored{};
inline bool ReferenceHolds(std::uintptr_t body,Id now){
    const auto draw=referenceDraw.load();
    if(!draw||!body)return false;
    const unsigned role=body==draw->pair.attackerBody?0:body==draw->pair.defenderBody?1:2;
    return role<2&&TerminalCurrent(*draw,role,now)&&StillPublished(draw);
}
inline void PublishReference(std::shared_ptr<const TerminalDraw> d){
    CameraPlacement placement{};
    if(d&&d->reference&&d->rescue){
        const auto& p=d->pair;
        placement={d->scope,d->stage.action,d->wire,d->through,CameraPlacement::Key(d->stage.target),
            p.attackerBody,p.defenderBody,p.attacker.id,p.defender.id,p.attacker.handle,p.defender.handle};
    }
    referencePlacement.StoreWith(placement,[&]{referenceDraw.store(std::move(d));});
}
inline void EndReference(const clips::Script& api,bool handback){
    PublishReference({});
    auto& state=referencePlayback;
    auto& d=state.draw;
    if(!d.scope)return;
    bool stopped=handback;
    for(unsigned i=0;i<2;++i){
        const auto& a=i?d.pair.defender:d.pair.attacker;
        const auto body=i?d.pair.defenderBody:d.pair.attackerBody;
        if(!a.Matches(body)||body==mem::Player(0)||(!i&&body!=mem::Player(1))){stopped=false;continue;}
        if(!state.layers.started[i]||!api.Fade(a.id,d.stage.clips[i],.08f))stopped=false;
        if(handback&&d.rigs){
            const auto shown=d.rigs->Read(i);
            if(shown)ArmReturn(d.scope,d.stage,d.wire,a,body,i?Destination::RunnerAI:Destination::PlayerStream,
                               shown,state.layers.phases[i],d.stage.clips[i]);
        }
    }
    if(state.release)FromOwner(state.hostOwned).Processed(d.scope,*state.release,stopped&&!Repairing());
    state={};
}
template<class Current>
inline const char* DrawReference(const clips::Script& api,Id scope,Id wire,Id through,const Stage& s,
        const Pair& p,const LayerPhases& phases,float age,Id life,bool rescue,Current current){
    auto& state=referencePlayback;
    if(state.draw.scope!=scope||!SameTerminal(state.draw.stage,s)||state.draw.pair!=p||state.draw.rescue!=rescue){
        EndReference(api,false);
        state.draw.scope=scope;state.draw.pair=p;state.draw.stage=s;state.draw.reference=true;state.draw.rescue=rescue;
        state.draw.rigs=std::make_shared<TerminalRigs>();
    }
    auto& d=state.draw;
    Roots before{};
    if(!current()||!Displayed(p.attacker,p.attackerBody,before[0])||!Displayed(p.defender,p.defenderBody,before[1])){
        EndReference(api,false);return "reference participants changed before placement";
    }
    const auto why=state.layers.Draw(api,s,{p.attacker.id,p.defender.id},phases,age,current,float(life)*.001f);
    if(why){
        if(state.layers.placedMask){
            ++referencePartial;
            for(unsigned i=0;i<2;++i)if((state.layers.placedMask&(1u<<i))&&current()&&api.Place(i?p.defender.id:p.attacker.id,before[i]))++referenceRestored;
        }
        EndReference(api,false);return why;
    }
    d.wire=wire;d.through=through;
    for(unsigned i=0;i<2;++i){d.world[i]=state.layers.world[i];++referenceRoleSets[i];}
    handbacks.Cancel(p.attackerBody);handbacks.Cancel(p.defenderBody);
    PublishReference(std::make_shared<const TerminalDraw>(d));
    return nullptr;
}
inline void ObserveReference(const clips::Script& api,const nr_enemy::Link& link,Id scope,Id now,const Received& row){
    const auto& f=row.frame;const auto& s=f.move;
    if(s.solved)++referencePresent;else ++referenceMissing;
    auto& state=referencePlayback;
    const auto fail=[&](const char* why){
        ++referenceDeclines;EndReference(api,false);
        Journal(now,f,why,Clock(row,now),0,{},"reference declined",-1,MissingLayers,{},0u,false);
        if(f.released)current.reset();
    };
    if(f.released&&(!state.draw.scope||!SameTerminal(state.draw.stage,s))){current.reset();return;}
    const auto transit=static_cast<Id>(tw_state::frames.oneWayMs.load());
    // Read the clock here, after anything that can wait, and only once for both roles.
    const Id pass=GetTickCount64();
    if(!FreshRunnerSample(row,pass,transit)){fail("signed reference expired");return;}
    if(const auto* why=SourceRefusal(s)){fail(why);return;}
    const auto v=enemies::book.TrialView(s.target.spawner,s.target.occurrence);
    if(!v.key||v.key.id!=(link.host?s.target.host:s.target.guest)||v.peerId!=(link.host?s.target.guest:s.target.host)||
       v.friendly||v.killed||v.peerKilled){fail("reference occurrence gone or dead");return;}
    const auto a=melee::Actors(api.context,v,1);
    const Pair p{v.key,v.peerId,a.player,a.enemy,a.playerBody,a.enemyBody};
    const auto bound=[&]{
        // Identity and the physical fight stay live between the two roles.
        if(!FreshRunnerSample(row,pass,transit)||!pd::PlayerBound(p,1,link,scope,pass)||localConflict.load()==s.action)return false;
        const auto local=mem::Player(0);
        const auto physical=pd::StageController(guest_combat::Identify(local),local);
        const auto infected=pd::StageController(p.defender,p.defenderBody);
        return physical&&infected&&!InP1Fight(p,*physical,*infected);
    };
    if(!bound()){fail("reference identity or physical fight");return;}
    const Id age=pass-row.at+row.queueMs+transit;
    const auto* why=DrawReference(api,scope,f.sequence,pass+SampleLife(transit)-age,s,p,*f.referencePhases,
                                  f.released?0.f:float(age)*.001f,SampleLife(transit),false,bound);
    if(why){fail(why);return;}
    PlacedPhases placed{};
    for(unsigned i=0;i<2;++i)placed.Observe(i,now,s.clips[i],state.layers.phases[i],state.layers.world[i]);
    Journal(now,f,f.released?"signed reference END":"signed role phases",Clock(row,now),1,Traced(p),"owner reference",1,state.layers.phases,placed,3u,true);
    if(paired_down::Shared(scope)&&!s.victim){
        if(!f.released)FromOwner(!link.host).Started(scope,f);
        else{state.hostOwned=!link.host;state.release=f;}
    }
    if(f.released){state.endFrame=ordinary_transition::Frame();current.reset();}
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
