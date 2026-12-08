// The existing paired packet carries the owner's two measured rigs and evaluated layer phases.
// The signed native stage owns the animation. Only verified observer copies can receive placement.
inline ChainEntry chainEntry,impactFrame;
struct ImpactCurves {
    Id scope{},action{},stage{};
    std::array<Id,2> clips{};
    std::array<ClipRoot,2> roots{};
    std::array<float,2> lastPhase{-1.f,-1.f};
};
inline ImpactCurves impactCurves{};
inline void PlaceNativeChain(const clips::Script& game,const nr_enemy::Link& link,Id scope,Id now,const Received& row){
    const auto& f=row.frame;const auto& s=f.move;const auto wire=s.ticket.playerWire;
    const auto& copy=pd::mirror;
    const auto& m=copy.last;const auto& p=copy.pair;
    if(copy.scope!=scope||copy.closed||copy.lastSignedPlayback!=wire||!MeasuredMeleeStage(m,scope)||!ChainTicket(m,s,link.host)||
       (m.performers&&copy.confirmedPairSerial!=wire)){
        Journal(now,f,"awaiting matching signed chain readback",f.elapsed,0,{},"no bystander write");
        return;
    }
    const bool impact=infected_archetype::Runner(m.spawner);
    const auto& seen=impact?impactFrame:chainEntry;
    if(seen.scope==scope&&seen.handledWire>=(impact?f.sequence:wire))return;
    std::optional<Action> checkedEnemy;
    const auto bound=[&]{
        const auto at=GetTickCount64();
        if(!FreshRunnerSample(row,at,static_cast<Id>(tw_state::frames.oneWayMs.load()),150)||
           !pd::PlayerBound(p,1,link,scope,at,&m,game.context)||localConflict.load()==s.action||
           Enemy(p.defenderBody)||Copy(p.attackerBody))return false;
        const auto physicalBody=mem::Player(0);
        const auto physical=pd::StageController(guest_combat::Identify(physicalBody),physicalBody);
        const auto player=pd::StageController(p.attacker,p.attackerBody),enemy=pd::StageController(p.defender,p.defenderBody);
        if(!physical||!player||!enemy||!player->instance||!enemy->instance||*player!=copy.accepted||
           (m.performers&&*enemy!=copy.confirmedPairEnemy)||(checkedEnemy&&*enemy!=*checkedEnemy)||
           !pd::PairRoles(*player,p)||!pd::PairRoles(*enemy,p))return false;
        if(physical->instance){
            std::array<mem::Handle,4> slots{};
            if(!mem::Read(physical->instance+0x1108,slots))return false;
            for(const auto& slot:slots)if(vr::SameHandle(slot,p.defender.handle)||vr::SameHandle(slot,p.attacker.handle))return false;
        }
        const auto roles=pd::ObservePerformers(p,*player,1,&*enemy);
        if(!roles||!ChainRoles(m,*roles)||roles->player.clip!=s.clips[0]||
           roles->infected.clip!=s.clips[1]||roles->infected.move!=s.enemyMove)return false;
        checkedEnemy=*enemy;
        return true;
    };
    PlacedPhases placement{};LayerPhases layers=MissingLayers;
    const auto& owner=*f.terminalRoles;
    if(impact){
        if(!bound())return;
        if(impactCurves.scope!=scope||impactCurves.action!=s.action||impactCurves.stage!=s.stage||impactCurves.clips!=s.clips)
            impactCurves={scope,s.action,s.stage,s.clips};
        Roots shown{},targets{};
        const std::array<Id,2> ids{p.attacker.id,p.defender.id};
        const std::array<const guest_combat::Actor*,2> actors{&p.attacker,&p.defender};
        const std::array<std::uintptr_t,2> bodies{p.attackerBody,p.defenderBody};
        for(unsigned i=0;i<2;++i){
            if(!Displayed(*actors[i],bodies[i],shown[i]))return;
            layers[i]=game.CurrentPhase(ids[i],s.clips[i]).value_or(-1.f);
            auto& root=impactCurves.roots[i];
            const auto curve=[&](float phase,Pose& world){
                if(root.initialized&&std::abs(phase-impactCurves.lastPhase[i])*s.seconds[i]>.15f)root={};
                if(!root.World(s.reference,phase,[&](float t,Pose& out){return game.Aligned(ids[i],s.clips[i],{},t,out);},world))return false;
                impactCurves.lastPhase[i]=phase;return true;
            };
            const auto target=ImpactRoleTarget(owner,i,layers[i],s.seconds[i],curve);
            Pose delta{};
            if(!target||!pair_alignment::Relative(shown[i],*target,delta)||!pair_alignment::Valid(delta))return;
            targets[i]=*target;
        }
        // Validate both roles before touching either copy. A partially completed
        // placement can retry against both displayed readbacks until the sample expires.
        unsigned verified{};
        for(unsigned i=0;i<2;++i){
            if(!bound())break;
            if(!pair_alignment::SamePlayerPose(shown[i],targets[i],.0144f,.99862953f)&&!game.Place(ids[i],targets[i]))break;
            Pose actual{};
            if(!bound()||!Displayed(*actors[i],bodies[i],actual))break;
            placement.expected[i]=targets[i];placement.sourceWire[i]=owner.wire;placement.sourceRender[i]=owner.render;
            placement.Observe(i,now,s.clips[i],layers[i],actual);
            if(pair_alignment::SamePlayerPose(actual,targets[i],.0144f,.99862953f))verified|=1u<<i;
        }
        if(verified==3)impactFrame.Handled(scope,f.sequence);
        Journal(now,f,"measured signed impact roles",f.elapsed,0,Traced(p),"native signed playback",-1.f,layers,placement,verified);
        return;
    }
    placement.expected[1]=owner.world[1];placement.sourceWire[1]=owner.wire;placement.sourceRender[1]=owner.render;
    Roots shown{};const char* reason="chain participants or source unavailable";
    unsigned verified{};
    if(bound()&&Displayed(p.attacker,p.attackerBody,shown[0])&&Displayed(p.defender,p.defenderBody,shown[1])){
        layers[1]=game.CurrentPhase(p.defender.id,s.clips[1]).value_or(-1.f);
        const auto action=chainEntry.Select(scope,wire,owner,shown,layers[1],s.seconds[1]);
        reason="awaiting matching chain phase and attacker draw";
        if(action!=ChainEntry::Decision::Wait&&bound()){
            chainEntry.Handled(scope,wire);
            if(action==ChainEntry::Decision::Aligned){reason="chain victim already aligned";verified=2;}
            else reason=game.Place(p.defender.id,owner.world[1])?"signed chain victim placement":"chain victim placement refused";
            Pose readback{};
            if(Displayed(p.defender,p.defenderBody,readback)){
                placement.Observe(1,now,s.clips[1],layers[1],readback);
                if(pair_alignment::SamePlayerPose(readback,owner.world[1],.0144f,.99862953f))verified=2;
            }
        }
    }
    Journal(now,f,reason,f.elapsed,0,Traced(p),"native signed playback",-1.f,layers,placement,verified);
}
