// Script publishes authority. A render job may observe a release locator;
// only the verified local navigation writer consumes it.
struct ClickerOpening {
    std::uintptr_t instance{};unsigned generation{};std::uint64_t began{};
    bool operator==(const ClickerOpening&)const=default;
    explicit operator bool()const{return instance&&generation&&began;}
};
struct ClickerApproach {
    ClickerOpening opening{};ordinary_locator::Return transfer{};
    std::uint64_t frame{};
    bool Draw(ClickerOpening live,const ordinary_locator::Pose& shown,const ordinary_locator::Pose& host,
              const ordinary_locator::Pose& native,std::uint64_t drawFrame,std::uint64_t now,ordinary_locator::Pose& output){
        if(!live||!drawFrame||now<live.began){transfer={};return false;}
        if(opening!=live){
            opening=live;transfer={};frame=drawFrame;
            if(now-live.began>80||!bystander::ValidPose(host)||!bystander::ValidPose(shown)||!bystander::ValidPose(native)||
               ordinary_locator::Metres(shown,host)>.30f||ordinary_locator::Metres(shown,native)<=ordinary_locator::JumpMetres)return false;
            transfer.Arm(shown,true);
        }
        if(drawFrame<frame||drawFrame-frame>1){transfer={};return false;}
        frame=drawFrame;
        return transfer.Draw(native,static_cast<double>(now),output);
    }
};
using ClickerOpeningReader=ClickerOpening(*)(const enemy_animation::Map&,unsigned);
inline std::atomic<ClickerOpeningReader> readClickerOpening{};
struct ReturnSlot {
    enemy_animation::Map map{};
    nr_enemy::Key key{};
    enemy_death::Room room{};
    bool local{},pending{},waitingForBody{},watchDestination{};
    std::uint64_t pass{},at{},drawFrame{},boundAt{};
    ordinary_locator::Pose shown{},body{};
    ordinary_locator::StalkerDrawHistory stalkerDraws{};
    ordinary_locator::Return transfer{};ClickerApproach approach{};
    ordinary_locator::StalkerChaseHandoff stalkerChase{};
};
inline std::array<ReturnSlot,encounter_join::MaxEnemies> returns{};
struct ReleasedSlot {
    enemy_animation::Map map{};nr_enemy::Key key{};
    ordinary_locator::StalkerDrawHistory draws{};
    ordinary_locator::ReleasedMotion motion{};
    bool armed{},death{},ordinary{};
    void BeginDeath(){
        if(death)return;
        death=true;armed=true;motion={};
    }
};
inline std::array<ReleasedSlot,encounter_join::MaxEnemies> releasedSlots{};
inline std::mutex returnLock;
inline void PublishReturn(const nr_enemy::View& view,const nr_enemy::Link& link,const enemy_animation::Map& m,
                          bool ordinary,bool local,std::uint64_t pass,std::uint64_t now,bool trackPerformer=false,bool terminal=false){
    if(view.slot>=returns.size())return;
    const enemy_death::Room room{link.hostBoot,link.joinBoot,link.run,link.encounter,view.key.book};
    std::lock_guard g(returnLock);auto& s=returns[view.slot];
    auto& hand=releasedSlots[view.slot];
    if(hand.key!=view.key||(m.actor&&hand.map!=m)||(!ordinary&&!local&&!terminal))hand={};
    if(ordinary&&m.handle&&m.id==view.key.id){
        if(!hand.ordinary&&!hand.motion.frame)hand.armed=true;
        hand.map=m;hand.key=view.key;hand.death=false;
    }
    hand.ordinary=ordinary;
    // A stock death has its own first draw even after navigation consumed its return.
    if(terminal&&hand.key==view.key)hand.BeginDeath();
    if((!ordinary&&!local)||!room||!m.handle||!m.id||m.id!=view.key.id||m.peerId!=view.peerId||
       m.scope!=scopeVersion.load()||view.key.run!=room.run||view.key.encounter!=room.encounter){s={};return;}
    if(s.key!=view.key||s.map!=m||s.room!=room||(s.pass&&s.pass+1!=pass)){s={};s.key=view.key;s.map=m;s.room=room;s.boundAt=now;}
    if(local&&!s.local){const auto frame=ordinary_transition::Frame();s.pending=s.drawFrame&&frame>=s.drawFrame&&frame-s.drawFrame<=1;s.watchDestination=true;}
    if(!local||trackPerformer){s.pending=false;s.waitingForBody=false;s.watchDestination=false;s.transfer={};s.stalkerChase={};}
    s.local=local;s.pass=pass;s.at=now;
}
inline std::optional<ordinary_locator::Pose> PreviousDisplayed(const enemy_animation::Map& m,std::uint64_t frame){
    std::unique_lock g(returnLock,std::try_to_lock);if(!g||!frame)return {};
    for(const auto& s:returns)if(s.map==m&&s.drawFrame&&frame>=s.drawFrame&&frame-s.drawFrame<=1)return s.shown;
    return {};
}
inline std::optional<ordinary_locator::Pose> PriorOrdinaryDraw(const enemy_animation::Map& m,std::uint64_t frame){
    std::unique_lock lock(returnLock,std::try_to_lock);
    if(lock)for(const auto& s:releasedSlots)if(s.map==m){
        if(const auto* pose=s.draws.Prior(frame))return *pose;
        break;
    }
    return {};
}
inline void ObserveReturn(std::uintptr_t actor,std::uintptr_t slot,unsigned generation,std::uint64_t id,std::uint64_t scope,
                          std::uint64_t frame,const tw_movement::Locator& body,const tw_movement::Locator& rig){
    std::unique_lock g(returnLock,std::try_to_lock);if(!g)return;
    for(auto& r:releasedSlots){
        const auto& m=r.map;
        if(m.actor==actor&&m.handle==slot&&m.generation==generation&&m.id==id&&m.scope==scope){
            r.draws.Observe(frame,{{rig.position[0],rig.position[1],rig.position[2],1.f},rig.rotation});break;
        }
    }
    for(auto& s:returns){
        const auto& m=s.map;
        if(m.actor!=actor||m.handle!=slot||m.generation!=generation||m.id!=id||m.scope!=scope)continue;
        if(infected_archetype::Stalker(m.spawner))
            s.stalkerDraws.Observe(frame,{{rig.position[0],rig.position[1],rig.position[2],1.f},rig.rotation});
        // Freeze the last ordinary draw at the ownership edge. The first local
        // evaluation can precede the first navigation result on another worker.
        if(s.local&&s.pending)return;
        s.shown={{rig.position[0],rig.position[1],rig.position[2],1.f},rig.rotation};
        s.body={{body.position[0],body.position[1],body.position[2],1.f},body.rotation};
        // If the body already moved but the evaluated pose is still at the
        // outgoing locator, the transfer starts when the new writer reaches
        // that body. This also covers a handoff observed across two local frames.
        s.waitingForBody=s.local&&s.watchDestination&&!s.transfer.armed&&!ordinary_locator::SameDestination(s.body,s.shown);
        s.drawFrame=frame;return;
    }
}
// Only the unpaired attacker's returned navigation locator is blended. The
// native attack keeps advancing and supplies a new destination on every tick.
inline bool ClickerOpeningReturn(const r97_commands::Actor& watched,const enemy_animation::Map& m,RootPose* out,
                                RootPose* secondary,std::uint64_t frame,std::uint64_t now){
    if(!infected_archetype::Clicker(m.spawner)||!native_join::shared.actorAllowed)return false;
    const auto reader=readClickerOpening.load(std::memory_order_acquire);
    const auto v=book.TrialView(m.spawner,m.occurrence);const auto link=channel.Raw();
    if(!reader||!v.key||!v.paired||!v.alive||!v.peerAlive||v.friendly||v.slot>=returns.size()||
       v.key.id!=m.id||v.peerId!=m.peerId||link.host||!link.Fresh(now)||
       watched.room!=enemy_death::Room{link.hostBoot,link.joinBoot,link.run,link.encounter,v.key.book})return false;
    const auto wire=channel.IncomingFor(m.spawner,m.occurrence);
    if(!wire||wire->look!=m.look||!runner_guest_position::ScopedSource(*wire,link,v.key,now,150))return false;
    const auto live=reader(m,v.slot);
    std::unique_lock guard(returnLock,std::try_to_lock);if(!guard)return false;
    auto& state=returns[v.slot];
    if(state.map!=m||state.room!=watched.room||state.key!=v.key||!state.drawFrame||
       state.drawFrame>frame||frame-state.drawFrame>1)return false;
    auto& path=state.approach;
    if(!live){path.transfer={};return false;}
    const auto native=bystander::OrdinaryLocator({out->position,out->rotation});
    const auto host=runner_guest_position::ToPose(wire->pose);
    ordinary_locator::Pose shown{};
    if(!path.Draw(live,state.shown,{host.position,host.rotation},native,frame,now,shown))return false;
    if(scopeVersion!=m.scope||!worldActive||!native_join::shared.actorAllowed||
       enemy_death::retail::ReadBound(enemy_animation::game,m.actor,m.id,m.generation)!=enemy_death::Life::Alive||
       reader(m,v.slot)!=live){
        path.transfer={};return false;
    }
    CommitNavigation(out,secondary,m.actor,{shown.position,shown.rotation});return true;
}
inline bool LocalReturn(const r97_commands::Actor& watched,const enemy_animation::Map& m,RootPose* out,RootPose* secondary,
                        std::uint64_t frame,std::uint64_t now,const char*& branch){
    if(!out||!frame||!nr_enemy::pose::Finite(*out)||!m.handle||!worldActive||native_join::practiceProfile||
       !native_join::shared.actorAllowed)return false;
    const auto v=book.TrialView(m.spawner,m.occurrence);
    const auto link=channel.Raw();
    if(!v.key||v.slot>=returns.size()||!v.alive||!v.peerAlive||!v.paired||v.friendly||v.peerId!=m.peerId||
       v.key.id!=m.id||!link.Fresh(now)||link.host||watched.room!=enemy_death::Room{link.hostBoot,link.joinBoot,link.run,link.encounter,v.key.book})return false;
    const bool stalker=infected_archetype::Stalker(m.spawner);
    const auto wire=stalker?channel.IncomingFor(m.spawner,m.occurrence):std::nullopt;
    std::unique_lock guard(returnLock,std::try_to_lock);if(!guard)return false;
    auto& s=returns[v.slot];
    if(!s.local||s.map!=m||s.key!=v.key||s.room!=watched.room||now<s.at||now-s.at>150||
       (!s.pending&&!s.waitingForBody&&!s.transfer.armed&&!(stalker&&(s.watchDestination||s.stalkerChase.frame))))return false;
    const auto physical=readPhysicalAction.load();
    const auto read=readNavigationAction.load();
    const auto safe=[&]{
        const guest_combat::Actor actor{{m.handle,m.generation,0},m.id};
        std::uint64_t look{};std::uint8_t down{};
        return worldActive&&scopeVersion==m.scope&&native_join::shared.actorAllowed&&actor.Matches(m.actor)&&
            nr_enemy::Read(m.actor+0x180,look)&&look==m.look&&nr_enemy::Read(m.actor+0x9dc,down)&&!(down&1)&&
            !r97_melee::Owns(m.scope,m.id,now)&&!paired_melee::channel.Protect(m,now)&&physical&&!physical(m).attached&&
            read&&read(m.actor,m.id,m.generation,m.spawner)==runner_guest_position::Action::Chase&&
            enemy_death::retail::ReadBound(enemy_animation::game,m.actor,m.id,m.generation)==enemy_death::Life::Alive;
    };
    if(!safe()){
        s.transfer={};s.stalkerChase={};s.pending=s.waitingForBody=false;
        if(stalker){s.watchDestination=false;s.stalkerDraws={};}
        return false;
    }
    const auto target=bystander::OrdinaryLocator({out->position,out->rotation});
    if(stalker){
        const auto fresh=[&]{
            const auto live=channel.Raw();
            return wire&&live.Same(link)&&wire->look==m.look&&wire->received>=s.boundAt&&wire->age<=wire->received-s.boundAt&&
                   runner_guest_position::ScopedSource(*wire,live,v.key,GetTickCount64(),150);
        };
        if(fresh()){
            const auto host=runner_guest_position::ToPose(wire->pose);
            const auto recent=[&](auto observed){return observed&&observed<=frame&&frame-observed<=1;};
            const ordinary_locator::Pose hostPose{host.position,host.rotation};
            const auto* recentRig=s.stalkerDraws.Near(frame,hostPose);
            const bool edge=(recentRig||recent(s.drawFrame))&&(s.pending||s.waitingForBody||s.watchDestination);
            ordinary_locator::Pose corrected{};
            if(s.stalkerChase.Place(recentRig?*recentRig:s.shown,target,hostPose,frame,wire->sequence,wire->capturedUs,edge,corrected)){
                if(!safe()||!fresh()){s.stalkerChase={};return false;}
                CommitNavigation(out,secondary,m.actor,{corrected.position,corrected.rotation});
                s.pending=s.waitingForBody=s.watchDestination=false;s.transfer={};
                branch="stalker chase navigation hand-back";return true;
            }
        }else s.stalkerChase={};
    }
    if(!s.transfer.armed){
        if(!s.drawFrame||s.drawFrame>frame||(!s.pending&&frame-s.drawFrame>1))return false;
        if(!s.pending&&!s.waitingForBody)return false;
        // The first actual navigation write supplies its destination, even when a
        // displayed rig and a newly evaluated stock locator no longer coincide.
        if(!ordinary_locator::SameDestination(target,s.shown))s.watchDestination=false;
        s.transfer.Arm(s.shown);s.pending=s.waitingForBody=false;
    }
    ordinary_locator::Pose shown{};
    if(!s.transfer.Draw(target,static_cast<double>(now),shown)||!safe())return false;
    CommitNavigation(out,secondary,m.actor,{shown.position,shown.rotation});branch="local navigation hand-back";return true;
}

inline void CancelReleasedMotion(std::uintptr_t body){
    std::lock_guard guard(returnLock);
    for(auto& s:releasedSlots)if(s.map.actor==body)s={};
}
inline bool PlaceReleasedMotion(const r97_commands::Actor& actor,const enemy_animation::Map& m,bool navReleased,
                                RootPose* out,RootPose* secondary,std::uint64_t frame,std::uint64_t now,const char*& branch){
    const auto v=book.TrialView(m.spawner,m.occurrence);const auto link=channel.Raw();
    if(!v.key||v.slot>=releasedSlots.size()||!v.paired||v.friendly||v.key.id!=m.id||v.peerId!=m.peerId||
       !link.Fresh(now)||link.host||actor.room!=enemy_death::Room{link.hostBoot,link.joinBoot,link.run,link.encounter,v.key.book})return false;
    const auto physical=readPhysicalAction.load();
    if(!physical||physical(m).attached||r97_melee::Owns(m.scope,m.id,now)||paired_melee::channel.Protect(m,now)||
       r97_melee::defense.MayOwn(m.actor)||r97_melee::visual.MayOwn(m.actor)||bystander::Enemy(m.actor)){
        CancelReleasedMotion(m.actor);return false;
    }
    const auto live=[&]{
        const guest_combat::Actor who{{m.handle,m.generation,0},m.id};std::uint64_t look{};
        return worldActive&&scopeVersion==m.scope&&native_join::shared.actorAllowed&&who.Matches(m.actor)&&
               nr_enemy::Read(m.actor+0x180,look)&&look==m.look&&!physical(m).attached;
    };
    std::unique_lock guard(returnLock,std::try_to_lock);if(!guard)return false;
    auto& s=releasedSlots[v.slot];
    if(s.key!=v.key||s.map!=m||(!s.armed&&!s.motion.frame)||(!navReleased&&!s.death&&!s.motion.frame))return false;
    const bool dying=v.killed||v.peerKilled||v.guestDeathReported;
    if((s.death&&!dying)||!live())return false;
    const auto* prior=s.draws.Prior(frame);
    if(!prior&&!s.motion.frame)return false;
    ordinary_locator::Pose shown{};
    if(!s.motion.Place(prior?*prior:s.motion.last,bystander::OrdinaryLocator({out->position,out->rotation}),frame,now,shown)){
        s.armed=false;return false;
    }
    if(!live()){s={};return false;}
    CommitNavigation(out,secondary,m.actor,{shown.position,shown.rotation});
    s.armed=false;
    branch=dying?"prior evaluated rig to stock death":"prior evaluated rig to released navigation";
    return true;
}
