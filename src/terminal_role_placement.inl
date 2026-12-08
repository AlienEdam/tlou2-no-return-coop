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
    evidence::TerminalPass Pass(const char* result)const{return {scope,wire,result};}
};
inline std::atomic<std::shared_ptr<const TerminalDraw>> terminalDraw;
struct TerminalPlayback {
    TerminalDraw draw{};
    std::array<ClipRoot,2> roots{};
    PlacedPhases shown{};
    LayerPhases layers=MissingLayers;
    std::array<RoleCalibration,2> calibration{};
    unsigned retired{};
    std::optional<Received> ending;
    Id deadline{};
    FinalRoleDraws finalDraws;
};
inline TerminalPlayback terminal;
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
    if(!pd::RoleClip(def,i,clip)||clip!=d.stage.clips[i])return "role clip unavailable or changed";
    if(!pd::PairRoles(action,p))return "registered role pair changed";
    return actor.Matches(body)?nullptr:"role body changed during check";
}
inline bool TerminalCurrent(const TerminalDraw& d,unsigned i,Id at){
    return !TerminalRefusal(d,i,at);
}
inline void ReleaseTerminalRole(unsigned i,Id wire,bool handback){
    if(terminal.retired&(1u<<i))return;
    terminal.retired|=1u<<i;
    auto& d=terminal.draw;d.world[i].reset();
    const auto& actor=i?d.pair.defender:d.pair.attacker;
    const auto body=i?d.pair.defenderBody:d.pair.attackerBody;
    if(!handback||!actor.Matches(body)||body==mem::Player(0))return;
    const auto controller=pd::StageController(actor,body);
    if(!controller||(controller->instance&&*controller!=d.actions[i]))return;
    const auto drawn=d.rigs->Read(i);
    const auto& last=drawn?drawn:terminal.shown.locator[i];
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
    if(!s.solved||s.victim!=1||!terminal_tracks::Matches(s.clips)||!s.ticket.allocation||
       !s.ticket.generation[0]||!s.ticket.generation[1])return 0;
    const bool same=terminal.draw.scope==scope&&terminal.draw.pair==p&&SameTerminal(terminal.draw.stage,s);
    if(!same&&f.released)return 0;
    if(!same){
        if(!p.attackerBody||!p.defenderBody||!pd::PlayerBound(p,1,link,scope,now))return 0;
        const auto a=pd::StageController(p.attacker,p.attackerBody);
        const auto b=pd::StageController(p.defender,p.defenderBody);
        const auto roles=a&&b?pd::ObservePerformers(p,*a,1,&*b):std::nullopt;
        if(!roles||roles->player.role!=0||roles->infected.role!=1||roles->player.move!=s.move||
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
        if(terminal.finalDraws.Passed(i,frame)){ReleaseTerminalRole(i,f.sequence,true);continue;}
        if(!actor.Matches(body)){ReleaseTerminalRole(i,f.sequence,false);continue;}
        const auto live=pd::StageController(actor,body);
        if(!live){d.world[i].reset();continue;}
        if(*live!=d.actions[i]||!pd::PairRoles(*live,p)){ReleaseTerminalRole(i,f.sequence,true);continue;}
        const auto phase=game.CurrentPhase(actor.id,s.clips[i]);
        if(!phase){d.world[i].reset();continue;}
        Pose expected{};
        const auto sample=[&](float t,Pose& out){return game.Aligned(actor.id,s.clips[i],{},t,out);};
        if(!terminal.roots[i].World(s.reference,*phase,sample,expected)){d.world[i].reset();continue;}
        auto& anchor=terminal.calibration[i];
        if(f.terminalRoles&&f.terminalRoles->wire>anchor.wire&&FreshRunnerSample(row,now,transit,150)){
            ClipRoot ownerRoot{};Pose atOwnerPhase{};
            if(!ownerRoot.World(s.reference,f.terminalRoles->phase[i],sample,atOwnerPhase)){d.world[i].reset();continue;}
            anchor={f.terminalRoles->world[i],atOwnerPhase,f.terminalRoles->wire};
            terminal.shown.sourceWire[i]=anchor.wire;terminal.shown.sourceRender[i]=f.terminalRoles->render;
        }
        if(anchor.wire){
            Pose corrected{};
            if(!anchor.At(expected,corrected)){d.world[i].reset();continue;}
            expected=corrected;
        }
        terminal.layers[i]=*phase;terminal.shown.expected[i]=expected;
        d.world[i]=expected;
        if(!TerminalCurrent(d,i,GetTickCount64())){d.world[i].reset();continue;}
        Pose shown{};
        if(Displayed(actor,body,shown)&&!pair_alignment::SamePlayerPose(shown,expected)&&
           TerminalCurrent(d,i,GetTickCount64()))game.Place(actor.id,expected);
        if(TerminalCurrent(d,i,GetTickCount64())&&Displayed(actor,body,shown)){
            terminal.shown.Observe(i,now,s.clips[i],*phase,shown);
            if(anchor.wire&&pair_alignment::SamePlayerPose(shown,expected,.09f,.99144486f))verified|=1u<<i;
        }
        terminal.finalDraws.Observe(i,frame,*phase);
    }
    if(terminal.retired==3u){terminalDraw.store({});terminal.ending.reset();}
    else terminalDraw.store(std::make_shared<const TerminalDraw>(d));
    return verified;
}
