// The existing paired packet carries the owner's two measured rigs and evaluated layer phases.
// The signed native stage owns the animation. Only its nonphysical infected victim can be placed here.
inline ChainEntry chainEntry;
inline void PlaceNativeChain(const clips::Script& game,const nr_enemy::Link& link,Id scope,Id now,const Received& row){
    const auto& f=row.frame;const auto& s=f.move;const auto wire=s.ticket.playerWire;
    const auto& copy=pd::mirror;
    const auto& m=copy.last;const auto& p=copy.pair;
    if(copy.scope!=scope||copy.closed||copy.lastSignedPlayback!=wire||!StalkerChain(m)||!ChainTicket(m,s,link.host)||
       (m.performers&&copy.confirmedPairSerial!=wire)){
        Journal(now,f,"awaiting matching signed chain readback",f.elapsed,0,{},"no bystander write");
        return;
    }
    if(chainEntry.scope==scope&&chainEntry.handledWire>=wire)return;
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
