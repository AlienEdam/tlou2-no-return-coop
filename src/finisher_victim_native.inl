// The signed player's lease outlives the infected controller on a terminal move.
struct HeldVictim {
    finisher_victim::Clock clock{};
    Id scope{},action{},clip{},control{},rig{};
    Pair pair{};
    finisher_victim::PlayerStage signedPlayer{};
};
inline std::atomic<std::shared_ptr<const HeldVictim>> heldVictim;
inline std::array<Id,2> lastVictimLease{}; // script thread only
inline std::atomic<Id> victimStarts{},victimFrames{},lastVictimFrame{};
inline std::array<std::atomic<Id>,static_cast<unsigned>(finisher_victim::Release::Count)> victimReleases{};
inline std::string VictimHoldStatus(){
    if(!finisher_victim::enabled.load())return {};
    std::ostringstream out;out<<",\"finisherVictimHold\":{\"started\":"<<victimStarts<<",\"framesHeld\":"<<victimFrames<<",\"releases\":{";
    for(unsigned i=1;i<victimReleases.size();++i){
        if(i>1)out<<',';out<<'"'<<finisher_victim::names[i]<<"\":"<<victimReleases[i].load();
    }
    out<<"}}";return out.str();
}
inline void ReleaseHeldVictim(std::shared_ptr<const HeldVictim> lease,finisher_victim::Release why){
    if(lease&&heldVictim.compare_exchange_strong(lease,{}))++victimReleases[static_cast<unsigned>(why)];
}
inline bool VictimBodies(const HeldVictim& h){
    const auto& p=h.pair;Id control{},rig{};
    return p.attackerBody==mem::Player(1)&&p.defenderBody!=mem::Player(0)&&p.defenderBody!=p.attackerBody&&
        p.defender.Matches(p.defenderBody)&&p.attacker.Matches(p.attackerBody)&&
        mem::Read(p.defenderBody+0x1b8,control)&&control==h.control&&mem::Read(p.defenderBody+0x1c0,rig)&&rig==h.rig;
}
inline bool VictimTaken(const HeldVictim& h){
    if(localConflict.load()==h.action)return true;
    const auto local=mem::Player(0);
    const auto action=pd::StageController(guest_combat::Identify(local),local);
    const auto enemy=pd::StageController(h.pair.defender,h.pair.defenderBody);
    // A corpse can retire its melee action while its original rig still draws.
    // The physical player's own participant slots continue to identify takeover.
    return !action||InP1Fight(h.pair,*action,enemy.value_or(Action{}));
}
inline void UpdateHeldVictim(void* context,Id now,bool suspended){
    if(!finisher_victim::enabled.load(std::memory_order_relaxed))return;
    using R=finisher_victim::Release;
    const auto signedPlayer=finisher_victim::received.load();const auto link=enemies::CurrentLink();const auto scope=enemies::scopeVersion.load();
    const auto activeLease=[&]{return context&&!suspended&&melee::SameRoute(link,scope,now)&&
        enemies::worldActive&&native_join::shared.actorAllowed&&signedPlayer.scope==scope;};
    if(auto prior=heldVictim.load()){
        const auto& h=*prior;
        const bool ended=signedPlayer.scope==h.scope&&signedPlayer.episode==h.clock.episode&&signedPlayer.ended;
        const auto row=enemies::book.TrialView(h.pair.enemy.spawner,h.pair.enemy.occurrence);
        const bool same=activeLease()&&scope==h.scope&&signedPlayer==h.signedPlayer&&
            row.key==h.pair.enemy&&row.paired&&row.peerId==h.pair.peer&&!row.friendly;
        const bool body=VictimBodies(h);
        const auto why=h.clock.Check(now,same,body,same&&body&&VictimTaken(h),ended);
        if(why==R::Keep)return;
        ReleaseHeldVictim(prior,why);
    }
    if(!activeLease()||signedPlayer.ended||!signedPlayer.episode)return;
    const auto ref=playback_options::reference?referenceDraw.load():nullptr;
    const auto d=ref?ref:terminalDraw.load();
    if(!d||d->scope!=scope||d->through<now||!d->world[1]||d->stage.victim!=1||d->rescue||
       !terminal_tracks::Matches(d->stage.clips)||!d->stage.solved||!d->stage.ticket.allocation||
       !d->stage.ticket.generation[0]||!d->stage.ticket.generation[1]||
       signedPlayer.wire!=d->stage.ticket.playerWire||signedPlayer.move!=d->stage.move||
       signedPlayer.spawner!=d->stage.target.spawner||signedPlayer.occurrence!=d->stage.target.occurrence||
       signedPlayer.host!=d->stage.target.host||signedPlayer.guest!=d->stage.target.guest||
       !Duration(d->stage.seconds[1])||!Duration(d->stage.seconds[0])||!TerminalCurrent(*d,1,now))return;
    const std::array<Id,2> identity{scope,signedPlayer.wire};
    if(lastVictimLease==identity)return;
    const auto phase=d->reference?referencePlayback.layers.phases[1]:terminal.layers[1];
    if(!std::isfinite(phase)||phase<0||phase>1)return;
    auto h=std::make_shared<HeldVictim>();
    h->scope=scope;h->action=d->stage.action;h->clip=d->stage.clips[1];h->pair=d->pair;h->signedPlayer=signedPlayer;
    h->clock={now,signedPlayer.episode,signedPlayer.wire,phase,d->stage.seconds[1]};
    if(!mem::Read(h->pair.defenderBody+0x1b8,h->control)||!h->control||!mem::Read(h->pair.defenderBody+0x1c0,h->rig)||!h->rig||
       !VictimBodies(*h)||VictimTaken(*h)||!r97_players::HasDrawableRole(h->pair.defenderBody,h->clip))return;
    lastVictimLease=identity;lastVictimFrame=0;heldVictim.store(h);++victimStarts;
}
inline bool VictimProgramCurrent(std::uintptr_t actor,std::uintptr_t control,const clicker_pose::Demand& d){
    const auto h=heldVictim.load();
    if(!h||h->control!=control||actor!=h->pair.defenderBody||d.scope!=h->scope||d.action!=h->clock.episode||
       d.stage!=h->clock.wire||d.clip!=h->clip)return false;
    const auto now=GetTickCount64();
    using R=finisher_victim::Release;
    const bool body=VictimBodies(*h);
    const auto signedPlayer=finisher_victim::received.load();
    const bool ended=signedPlayer.scope==h->scope&&signedPlayer.episode==h->clock.episode&&signedPlayer.ended;
    const auto why=h->clock.Check(now,scopeLive&&scopeLive(h->scope)&&signedPlayer==h->signedPlayer,body,body&&VictimTaken(*h),ended);
    if(why!=R::Keep){ReleaseHeldVictim(h,why);return false;}
    return heldVictim.load()==h;
}
inline std::uintptr_t DrawHeldVictim(std::uintptr_t control,std::uintptr_t context,std::uintptr_t list){
    const auto h=heldVictim.load();
    if(!h||control!=h->control)return 0;
    const auto now=GetTickCount64();const auto& clock=h->clock;
    if(now<clock.since)return 0;
    const auto demand=clock.Demand(h->clip,h->scope,now);
    if(!VictimProgramCurrent(h->pair.defenderBody,control,demand))return 0;
    bool missing=false;
    const auto result=r97_players::VictimProgram(h->pair.defenderBody,control,context,list,demand,VictimProgramCurrent,missing);
    if(missing)ReleaseHeldVictim(h,finisher_victim::Release::Asset);
    if(result){const auto frame=ordinary_transition::Frame();if(lastVictimFrame.exchange(frame)!=frame)++victimFrames;}
    return result;
}
