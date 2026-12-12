// Included on the script thread after the signed pair and hand-back services.
struct TerminalRigs {
    std::mutex mutex;
    std::array<std::optional<Pose>,2> last{};
    void Record(unsigned role,const Pose& pose){
        std::unique_lock lock(mutex,std::try_to_lock);
        if(lock)last[role]=pose;
    }
    std::optional<Pose> Read(unsigned role){
        std::lock_guard lock(mutex);
        return last[role];
    }
};
struct TerminalDraw {
    Id scope{},through{};
    Stage stage{};
    Pair pair{};
    std::array<Action,2> actions{};
    std::array<std::optional<Pose>,2> world{};
    std::shared_ptr<TerminalRigs> rigs;
    Id wire{};
    bool reference{},rescue{};
    evidence::TerminalPass Pass(const char* result)const{return {scope,wire,result};}
};
inline std::atomic<std::shared_ptr<const TerminalDraw>> terminalDraw,referenceDraw;
inline std::array<std::atomic<Id>,2> referenceRigReads{},nativeRigReads{},referenceRoleSets{};
inline std::array<std::atomic<Id>,3> rescueNativeObserved{};
inline std::array<std::atomic<Id>,2> rescuePhysicalHelper{};
inline std::atomic<Id> referencePresent{},referenceMissing{},referenceDeclines{},nativeFrames{},nativeWithReference{},compatibilityNativeFrames{},rescueReferenceFrames{};
inline std::shared_ptr<const TerminalDraw> PresentedDraw(unsigned role,std::uintptr_t body,mem::Handle job={}){
    if(playback_options::reference.load(std::memory_order_relaxed)){
        const auto d=referenceDraw.load();
        if(d&&(role?d->pair.defender.handle==job:d->pair.attackerBody==body))return d;
    }
    return terminalDraw.load();
}
inline bool StillPublished(const std::shared_ptr<const TerminalDraw>& d){
    return (d->reference?referenceDraw:terminalDraw).load()==d;
}
inline void RecordRig(const TerminalDraw& d,unsigned role,const Pose& drawn){
    d.rigs->Record(role,drawn);
    if(d.reference)++referenceRigReads[role];else ++nativeRigReads[role];
}
struct TerminalPlayback {
    TerminalDraw draw{};
    std::array<ClipRoot,2> roots{};
    PlacedPhases shown{};
    LayerPhases layers=MissingLayers;
    std::array<RoleCalibration,2> calibration{};
    unsigned retired{};
    Id divergentWire{},verifiedWire{};
    std::optional<Received> ending;
    Id deadline{};
    FinalRoleDraws finalDraws;
};
inline TerminalPlayback terminal;
inline bool (*rescueReferenceCurrent)(const TerminalDraw&,Id){};
inline const char* TerminalRefusal(const TerminalDraw& d,unsigned i,Id at){
    if(i>1||!scopeLive||!scopeLive(d.scope))return "placement scope ended";
    if(at>d.through)return "placement expired";
    if(!d.world[i])return "no role target";
    const auto& p=d.pair;
    const auto& actor=i?p.defender:p.attacker;
    const auto body=i?p.defenderBody:p.attackerBody;
    const auto physical=mem::Player(0);
    if(!physical||physical==body||p.attackerBody!=mem::Player(1))return "seat binding changed";
    if(!actor.Matches(body))return "role body changed";
    if(d.reference){
        if(!p.attacker.Matches(p.attackerBody)||!p.defender.Matches(p.defenderBody)||
           p.defenderBody==physical||p.attackerBody==p.defenderBody||localConflict.load()==d.stage.action)
            return "reference participants changed";
        if(d.rescue)return rescueReferenceCurrent&&rescueReferenceCurrent(d,at)?nullptr:"rescue cast changed";
        const auto a=pd::StageController(guest_combat::Identify(physical),physical);
        const auto e=pd::StageController(p.defender,p.defenderBody);
        if(!a||!e||(!d.rescue&&InP1Fight(p,*a,*e)))return "physical fight or unreadable participants";
        return nullptr;
    }
    tw_player_paired::detail::Process live{};
    if(i){
        const auto slot=infected_melee_draw::ControllerActionSlot(mem::game,body);
        if(!slot)return "infected controller slot unavailable";
        if(!tw_player_paired::detail::Resolve(slot,live))return "infected controller action unavailable";
    }else{
        const auto seen=tw_player_paired::detail::Observe(mem::game,body,true);
        if(seen.state==tw_player_paired::State::Unverified)return "player controller unverified";
        live=seen.action;
    }
    const auto& action=d.actions[i];std::uintptr_t def{};Id move{},clip{};
    if(!action.instance||live.live!=action.instance||live.generation!=action.generation)return "controller action changed";
    if(!mem::Read(action.instance+0xe90,def)||!def||!mem::Read(def,move))return "action definition unreadable";
    if(move!=action.name)return "controller move changed";
    if(!pd::RoleClip(def,d.stage.victim==0?1-i:i,clip)||clip!=d.stage.clips[i])return "role clip unavailable or changed";
    if(!pd::PairRoles(action,pd::NativeOrder(p,d.stage.victim==0)))return "registered role pair changed";
    return actor.Matches(body)?nullptr:"role body changed during check";
}
inline bool TerminalCurrent(const TerminalDraw& d,unsigned i,Id at){
    return !TerminalRefusal(d,i,at);
}
inline void ReleaseTerminalRole(unsigned i,Id wire,bool handback,const std::optional<Pose>& endpoint={}){
    if(terminal.retired&(1u<<i))return;
    terminal.retired|=1u<<i;
    auto& d=terminal.draw;d.world[i].reset();
    const auto& actor=i?d.pair.defender:d.pair.attacker;
    const auto body=i?d.pair.defenderBody:d.pair.attackerBody;
    if(!handback||!actor.Matches(body)||body==mem::Player(0))return;
    const auto controller=pd::StageController(actor,body);
    if(!controller||(controller->instance&&*controller!=d.actions[i]))return;
    const auto drawn=d.rigs->Read(i);
    const auto& last=endpoint?endpoint:drawn?drawn:terminal.shown.locator[i];
    if(last)ArmReturn(d.scope,d.stage,wire,actor,body,i?Destination::RunnerAI:Destination::PlayerStream,
                      last,terminal.shown.phase[i],d.stage.clips[i]);
}
inline void EndTerminal(Id wire,bool handback){
    terminalDraw.store({});
    if(terminal.draw.scope)for(unsigned i=0;i<2;++i)ReleaseTerminalRole(i,wire,handback);
    terminal={};
}
// Keep the signed native start. Only evaluated, registered roles can acquire a placement.
inline unsigned NativeTerminal(const clips::Script& game,const nr_enemy::Link& link,Id scope,Id now,
                               const Received& row,const Pair& p){
    const auto& f=row.frame;const auto& s=f.move;
    const bool escape=RunnerEscape(s);
    if(!s.solved||(!escape&&(s.victim!=1||!terminal_tracks::Matches(s.clips)))||!s.ticket.allocation||
       !s.ticket.generation[0]||!s.ticket.generation[1])return 0;
    const bool same=terminal.draw.scope==scope&&terminal.draw.pair==p&&SameTerminal(terminal.draw.stage,s);
    if(!same&&(f.released||(escape&&!ValidTerminalMeasurement(f))))return 0;
    if(!same){
        if(!p.attackerBody||!p.defenderBody||!pd::PlayerBound(p,1,link,scope,now))return 0;
        const auto a=pd::StageController(p.attacker,p.attackerBody);
        const auto b=pd::StageController(p.defender,p.defenderBody);
        const auto roles=a&&b?pd::ObservePerformers(p,*a,1,&*b):std::nullopt;
        if(!roles||roles->player.role!=(escape?1u:0u)||roles->infected.role!=(escape?0u:1u)||roles->player.move!=s.move||
           roles->infected.move!=s.enemyMove||roles->player.clip!=s.clips[0]||roles->infected.clip!=s.clips[1])return 0;
        EndTerminal(f.sequence,false);
        terminal.draw={scope,0,s,p,{*a,*b},{},std::make_shared<TerminalRigs>()};
    }
    auto& d=terminal.draw;
    const auto transit=static_cast<Id>(tw_state::frames.oneWayMs.load());
    if(!terminal.ending){
        if(!FreshRunnerSample(row,now,transit,150)){EndTerminal(f.sequence,true);return 0;}
        if(f.released){
            terminal.ending=row;
            // The signed durations bound the remaining local layer after the owner's END.
            const auto seconds=(std::max)(s.seconds[0],s.seconds[1]);
            terminal.deadline=now+150+static_cast<Id>(1000.f*seconds);
        }
    }
    if(terminal.ending&&now>terminal.deadline){EndTerminal(f.sequence,true);return 0;}
    const auto physicalBody=mem::Player(0);
    const auto physical=pd::StageController(guest_combat::Identify(physicalBody),physicalBody);
    const auto enemy=pd::StageController(p.defender,p.defenderBody);
    if(!physical||(!enemy&&p.defender.Matches(p.defenderBody))||InP1Fight(p,*physical,enemy.value_or(Action{}))){
        EndTerminal(f.sequence,false);return 0;
    }
    d.through=terminal.ending?(std::min)(now+150,terminal.deadline):row.at+150-row.queueMs-transit;
    d.wire=f.sequence;
    const auto frame=ordinary_transition::Frame();
    unsigned verified{};terminal.layers=MissingLayers;
    for(unsigned i=0;i<2;++i){
        if(terminal.retired&(1u<<i))continue;
        const auto& actor=i?p.defender:p.attacker;
        const auto body=i?p.defenderBody:p.attackerBody;
        if((!escape||terminal.ending)&&terminal.finalDraws.Passed(i,frame)){ReleaseTerminalRole(i,f.sequence,true);continue;}
        if(!actor.Matches(body)){ReleaseTerminalRole(i,f.sequence,false);continue;}
        const auto live=pd::StageController(actor,body);
        if(!live){d.world[i].reset();continue;}
        if(*live!=d.actions[i]||!pd::PairRoles(*live,pd::NativeOrder(p,escape))){
            std::optional<Pose> endRoot;
            if(escape&&!live->instance)endRoot=EscapeEndpoint(f,i,FreshRunnerSample(row,now,transit,150),terminal.calibration[i].wire);
            if(endRoot)++escapeEndAnchors;
            if(!escape&&!live->instance&&f.released&&ValidTerminalMeasurement(f)&&terminal.calibration[i].wire&&
               f.terminalRoles->wire>=terminal.calibration[i].wire&&FreshRunnerSample(row,now,transit,150))
                endRoot=f.terminalRoles->world[i];
            ReleaseTerminalRole(i,f.sequence,true,endRoot);continue;
        }
        const auto phase=game.CurrentPhase(actor.id,s.clips[i]);
        if(!phase){d.world[i].reset();continue;}
        Pose expected{};
        const auto sample=[&](float t,Pose& out){return game.Aligned(actor.id,s.clips[i],{},t,out);};
        if(!terminal.roots[i].World(s.reference,*phase,sample,expected)){d.world[i].reset();continue;}
        auto& anchor=terminal.calibration[i];
        if(f.terminalRoles&&(f.terminalRoles->wire>anchor.wire||
           (f.released&&f.terminalRoles->wire==anchor.wire&&f.terminalRoles->render>terminal.shown.sourceRender[i]))&&
           FreshRunnerSample(row,now,transit,150)){
            ClipRoot ownerRoot{};Pose atOwnerPhase{};
            if(!ownerRoot.World(s.reference,f.terminalRoles->phase[i],sample,atOwnerPhase)){d.world[i].reset();continue;}
            anchor={f.terminalRoles->world[i],atOwnerPhase,f.terminalRoles->wire};
            terminal.shown.sourceWire[i]=anchor.wire;terminal.shown.sourceRender[i]=f.terminalRoles->render;
        }
        if(escape&&!anchor.wire){d.world[i].reset();continue;}
        if(anchor.wire){
            Pose corrected{};
            if(!anchor.At(expected,corrected)){d.world[i].reset();continue;}
            expected=corrected;
        }
        terminal.layers[i]=*phase;terminal.shown.expected[i]=expected;
        d.world[i]=expected;
        if(!TerminalCurrent(d,i,GetTickCount64())){d.world[i].reset();continue;}
        Pose shown{};
        if(Displayed(actor,body,shown)&&!pair_alignment::SamePlayerPose(shown,expected)&&TerminalCurrent(d,i,GetTickCount64())){
            if(escape&&terminal.divergentWire!=f.sequence&&Degrees(Yaw(shown)-Yaw(expected))>30.f){
                terminal.divergentWire=f.sequence;++escapeDifferentHeading;
            }
            game.Place(actor.id,expected);
        }
        if(TerminalCurrent(d,i,GetTickCount64())&&Displayed(actor,body,shown)){
            terminal.shown.Observe(i,now,s.clips[i],*phase,shown);
            if(anchor.wire&&pair_alignment::SamePlayerPose(shown,expected,.09f,.99144486f))verified|=1u<<i;
        }
        terminal.finalDraws.Observe(i,frame,*phase);
    }
    if(escape&&verified==3u&&terminal.verifiedWire!=f.sequence){terminal.verifiedWire=f.sequence;++escapeBothReadBack;}
    if(terminal.retired==3u){terminalDraw.store({});terminal.ending.reset();}
    else terminalDraw.store(std::make_shared<const TerminalDraw>(d));
    return verified;
}
