// Included after CommitNavigation. A nearby runner can use ordinary P2 AI to
// select a move. The script pass publishes only runners it actually verified
// in that state. They do not belong to the regular host-controlled draw map.
struct ChaseBody {
    nr_enemy::Key key{};
    nr_enemy::Binding binding{};
    guest_combat::Actor player{};
    std::uint64_t scope{},hostId{},hostBoot{},guestBoot{},hostLook{};
    bool operator==(const ChaseBody&)const=default;
};
struct ChaseSlot {
    ChaseBody body{};
    std::uint64_t frame{},since{},at{},firstSequence{},lastSequence{};
    std::uint32_t firstSourceUs{};
    bool withdrawn{};
    infected_navigation::Playback playback{};
    guest_position::NavigationAtContact lastCommit{};
};
inline std::array<ChaseSlot,encounter_join::MaxEnemies> chaseSlots{};
inline std::array<unsigned,chaseSlots.size()> chaseRoster{};
inline std::mutex chaseLock;
inline std::atomic<unsigned> chaseCount{};
inline std::uint64_t chaseFrame{};

inline bool IndependentNavigation(guest_position::Action action){
    return action==guest_position::Action::Chase||action==guest_position::Action::Swing;
}
inline void BeginChaseFrame(std::uint64_t frame){
    std::lock_guard guard(chaseLock);
    chaseCount=0;
    chaseFrame=frame;
}
inline void PublishChase(const nr_enemy::View& view,const nr_enemy::Binding& binding,const guest_combat::Actor& player,
                         std::uint64_t scope,std::uint64_t frame,const nr_enemy::Link& link,
                         const guest_position::MotionRead& motion,const guest_position::Step& step){
    if(!IndependentNavigation(step.action)||
       (step.outcome!=guest_position::Outcome::Following&&step.outcome!=guest_position::Outcome::Corrected)||
       !player.id||!scope||!frame||!binding||binding.id!=view.key.id||!view.paired||!view.peerId||!view.alive||
       !view.peerAlive||view.friendly||view.slot>=chaseSlots.size()||!motion.Current(link,view.key,motion.at)||
       step.motionSequence!=motion.sample->sequence)return;
    const ChaseBody body{view.key,binding,player,scope,view.peerId,link.hostBoot,link.joinBoot,motion.sample->look};
    std::lock_guard guard(chaseLock);
    if(chaseFrame!=frame)return;
    auto& slot=chaseSlots[view.slot];
    if(slot.frame==frame)return;
    if(slot.withdrawn||slot.frame+1!=frame||slot.body!=body||motion.at<slot.at||motion.at-slot.at>150){
        slot={};
        slot.body=body;
        slot.since=motion.bindingAt;
        slot.firstSequence=motion.sample->sequence;
        slot.firstSourceUs=motion.sample->capturedUs;
    }
    slot.frame=frame;
    slot.at=motion.at;
    chaseRoster[chaseCount++]=view.slot;
}
inline guest_position::Action LocalRunnerAction(const ChaseBody& body,unsigned slot,std::uint64_t now){
    using Action=guest_position::Action;
    const auto& binding=body.binding;
    const auto live=book.TryTrialAt(slot);
    if(live.key!=body.key||live.peerId!=body.hostId||!live.paired||!live.alive||!live.peerAlive||live.friendly||
       scopeVersion.load()!=body.scope||!worldActive||native_join::practiceProfile||!native_join::shared.actorAllowed||
       !body.player.Matches(native_join::native::Player(0))||enemy_animation::Family(binding.actor)!=1)return Action::Unreadable;
    const auto map=enemy_animation::Mapping(binding,body.key,body.scope,body.hostId);
    if(r97_melee::Owns(body.scope,binding.id,now)||paired_melee::channel.Protect(map,now))return Action::Engaged;
    r97_melee::VisualPhase move{};
    if(r97_melee::visual.MayOwn(binding.actor)&&r97_melee::visual.Read(false,body.scope,now,move)&&
       move.enemyActor==binding.actor&&move.enemyGeneration==binding.generation)return Action::Engaged;
    // Mode 0 was read by the script when it published this binding. Verify
    // the same ordinary behavior, priority and perception in the navigation job.
    nr_enemy::Binding current{};
    std::uint8_t script{},priority{},perception{};
    if(!nr_enemy::RawBinding(binding.actor,current)||current!=binding||nr_enemy::lookup.Foreign(binding)||
       !nr_enemy::Read(binding.behavior+0x84,script)||!nr_enemy::Read(binding.actor+0x4560,priority)||
       !nr_enemy::Read(binding.perception+0x38,perception)||
       !nr_enemy::Ordinary({binding,{},0,script,priority,perception,true}))return Action::Unreadable;
    const auto read=readIndependentRunner.load(std::memory_order_acquire);
    return read?read(binding.actor,binding.id,binding.generation):Action::Unreadable;
}
// The native reader checks the runner and both player seats. A solo windup or
// strike keeps its navigation history. A shared or unreadable move retires it.
inline guest_position::Action RecheckChase(const ChaseSlot& observed,unsigned slotIndex,std::uint64_t now){
    const auto action=LocalRunnerAction(observed.body,slotIndex,now);
    if(IndependentNavigation(action))return action;
    std::unique_lock guard(chaseLock,std::try_to_lock);
    if(guard){
        auto& slot=chaseSlots[slotIndex];
        if(chaseFrame==observed.frame&&slot.frame==observed.frame&&slot.body==observed.body)slot.withdrawn=true;
    }
    return action;
}
template<class Uptime>
bool PlaceGuestChaseNavigation(std::uintptr_t actor,RootPose* primary,RootPose* secondary,Uptime uptime){
    if(!chaseCount.load(std::memory_order_relaxed))return false;
    ChaseSlot observed{};
    unsigned slotIndex{};
    {
        std::unique_lock guard(chaseLock,std::try_to_lock);
        if(!guard)return false;
        const auto end=chaseRoster.begin()+chaseCount.load();
        const auto found=std::find_if(chaseRoster.begin(),end,[&](unsigned i){return chaseSlots[i].body.binding.actor==actor;});
        if(found==end)return false;
        slotIndex=*found;
        observed=chaseSlots[slotIndex];
        if(observed.withdrawn)return false;
    }
    const auto& body=observed.body;
    const auto link=channel.Raw();
    const auto wire=channel.IncomingFor(body.key.spawner,body.key.occurrence);
    const auto now=uptime();
    if(now<observed.at||now-observed.at>100||link.hostBoot!=body.hostBoot||link.joinBoot!=body.guestBoot||
       !(channel.PeerCapabilities()&nr_enemy::CapAuthority)||!wire||wire->look!=body.hostLook||
       wire->sequence<observed.firstSequence||static_cast<std::int32_t>(wire->capturedUs-observed.firstSourceUs)<0||
       wire->received<observed.since||wire->age>wire->received-observed.since||
       !guest_position::Source(*wire,link,body.key,now)||!nr_enemy::pose::Finite(*primary)||
       !IndependentNavigation(RecheckChase(observed,slotIndex,now)))return false;
    const auto target=guest_position::ToPose(wire->pose);
    const auto stock=*primary;
    if(enemy_roots::Distance(stock,target)>6.f||std::fabs(stock.position[1]-target.position[1])>nr_enemy::HeadHeight)return false;
    const auto action=RecheckChase(observed,slotIndex,uptime());
    if(!IndependentNavigation(action)||
       enemy_death::retail::ReadBound(enemy_animation::game,actor,body.binding.id,body.binding.generation)!=enemy_death::Life::Alive)return false;
    const auto liveLink=channel.Raw();
    const auto commitAt=uptime();
    if(commitAt<now||commitAt-observed.at>100||!liveLink.Same(link)||!guest_position::Source(*wire,liveLink,body.key,commitAt)||
       !(channel.PeerCapabilities()&nr_enemy::CapAuthority)||scopeVersion.load()!=body.scope||!worldActive||
       !native_join::shared.actorAllowed||native_join::practiceProfile)return false;
    {
        std::unique_lock guard(chaseLock,std::try_to_lock);
        if(!guard)return false;
        auto& slot=chaseSlots[slotIndex];
        if(slot.withdrawn||chaseFrame!=observed.frame||slot.frame!=observed.frame||slot.body!=body||
           wire->sequence<slot.lastSequence||!slot.playback.Accepts(wire->capturedUs))return false;
        if(!slot.playback.Recent(commitAt))slot.playback.Recovered(stock,commitAt,wire->capturedUs);
        const auto wanted=slot.playback.Advance(target,commitAt,wire->capturedUs);
        CommitNavigation(primary,secondary,actor,wanted);
        slot.lastSequence=wire->sequence;
        const auto xyz=[](const RootPose& p){return std::array{p.position[0],p.position[1],p.position[2]};};
        slot.lastCommit={commitAt,wire->sequence,action,xyz(stock),wire->pose.position,xyz(wanted)};
    }
    NoteNavigation(body.key,slotIndex,body.hostId,link,*wire,stock,*primary,commitAt,false,action);
    return true;
}
inline void NoteSelectionNavigation(const Track& track,const enemy_animation::Map& map,const nr_enemy::Link& link,
                                    const nr_enemy::Sample& wire,const std::array<float,3>& stock,const RootPose& result,
                                    guest_position::Action action,std::uint64_t now){
    if(!track.selecting||track.rosterSlot>=chaseSlots.size()||!infected_archetype::Runner(map.spawner))return;
    std::unique_lock guard(chaseLock,std::try_to_lock);if(!guard)return;
    auto& slot=chaseSlots[track.rosterSlot];
    slot.body={track.key,track.binding,{},map.scope,track.peerId,link.hostBoot,link.joinBoot,map.look};
    slot.lastCommit={now,wire.sequence,action,stock,wire.pose.position,
        {result.position[0],result.position[1],result.position[2]}};
}
inline std::optional<guest_position::NavigationAtContact> RecentRunnerNavigation(const nr_enemy::View& view,
        const nr_enemy::Link& link,const nr_enemy::Binding& binding,std::uint64_t scope,std::uint64_t seq,std::uint64_t now){
    std::unique_lock guard(chaseLock,std::try_to_lock);
    if(!guard||view.slot>=chaseSlots.size())return {};
    const auto& slot=chaseSlots[view.slot];
    const auto& b=slot.body;
    const auto& n=slot.lastCommit;
    if(b.key!=view.key||b.hostId!=view.peerId||b.hostBoot!=link.hostBoot||b.guestBoot!=link.joinBoot||
       b.scope!=scope||b.binding.actor!=binding.actor||b.binding.id!=binding.id||b.binding.generation!=binding.generation||
       !n.at||!n.sequence||n.sequence>seq||now<n.at||now-n.at>100)return {};
    return n;
}
