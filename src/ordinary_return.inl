// Script publishes authority. A render job may observe a release locator;
// only the verified local navigation writer consumes it.
struct ReturnSlot {
    enemy_animation::Map map{};
    nr_enemy::Key key{};
    enemy_death::Room room{};
    bool local{},pending{},waitingForBody{},watchDestination{};
    std::uint64_t pass{},at{},drawFrame{};
    ordinary_locator::Pose shown{},body{};
    ordinary_locator::Return transfer{};
};
inline std::array<ReturnSlot,encounter_join::MaxEnemies> returns{};
inline std::mutex returnLock;
inline void PublishReturn(const nr_enemy::View& view,const nr_enemy::Link& link,const enemy_animation::Map& m,
                          bool ordinary,bool local,std::uint64_t pass,std::uint64_t now){
    if(view.slot>=returns.size())return;
    const enemy_death::Room room{link.hostBoot,link.joinBoot,link.run,link.encounter,view.key.book};
    std::lock_guard g(returnLock);auto& s=returns[view.slot];
    if((!ordinary&&!local)||!room||!m.handle||!m.id||m.id!=view.key.id||m.peerId!=view.peerId||
       m.scope!=scopeVersion.load()||view.key.run!=room.run||view.key.encounter!=room.encounter){s={};return;}
    if(s.key!=view.key||s.map!=m||s.room!=room||(s.pass&&s.pass+1!=pass)){s={};s.key=view.key;s.map=m;s.room=room;}
    if(local&&!s.local){s.pending=s.drawFrame!=0;s.watchDestination=true;}
    if(!local){s.pending=false;s.waitingForBody=false;s.watchDestination=false;s.transfer={};}
    s.local=local;s.pass=pass;s.at=now;
}
inline void ObserveReturn(std::uintptr_t actor,std::uintptr_t slot,unsigned generation,std::uint64_t id,std::uint64_t scope,
                          std::uint64_t frame,const tw_movement::Locator& body,const tw_movement::Locator& rig){
    std::unique_lock g(returnLock,std::try_to_lock);if(!g)return;
    for(auto& s:returns){
        const auto& m=s.map;
        if(m.actor!=actor||m.handle!=slot||m.generation!=generation||m.id!=id||m.scope!=scope)continue;
        s.shown={{rig.position[0],rig.position[1],rig.position[2],1.f},rig.rotation};
        s.body={{body.position[0],body.position[1],body.position[2],1.f},body.rotation};
        // If the body already moved but the evaluated pose is still at the
        // outgoing locator, the transfer starts when the new writer reaches
        // that body. This also covers a handoff observed across two local frames.
        s.waitingForBody=s.local&&s.watchDestination&&!s.transfer.armed&&!ordinary_locator::SameDestination(s.body,s.shown);
        s.drawFrame=frame;return;
    }
}
inline bool LocalReturn(const r97_commands::Actor& watched,const enemy_animation::Map& m,RootPose* out,RootPose* secondary,
                        std::uint64_t frame,std::uint64_t now){
    if(!out||!frame||!nr_enemy::pose::Finite(*out)||!m.handle||!worldActive||native_join::practiceProfile||
       !native_join::shared.actorAllowed)return false;
    const auto v=book.TrialView(m.spawner,m.occurrence);
    const auto link=channel.Raw();
    if(!v.key||v.slot>=returns.size()||!v.alive||!v.peerAlive||!v.paired||v.friendly||v.peerId!=m.peerId||
       v.key.id!=m.id||!link.Fresh(now)||link.host||watched.room!=enemy_death::Room{link.hostBoot,link.joinBoot,link.run,link.encounter,v.key.book})return false;
    std::unique_lock guard(returnLock,std::try_to_lock);if(!guard)return false;
    auto& s=returns[v.slot];
    if(!s.local||s.map!=m||s.key!=v.key||s.room!=watched.room||now<s.at||now-s.at>150||
       (!s.pending&&!s.waitingForBody&&!s.transfer.armed))return false;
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
    if(!safe()){s.transfer={};s.pending=s.waitingForBody=false;return false;}
    const auto target=bystander::OrdinaryLocator({out->position,out->rotation});
    if(!s.transfer.armed){
        if(!s.drawFrame||s.drawFrame>frame||frame-s.drawFrame>1)return false;
        if(!s.pending&&(!s.waitingForBody||!ordinary_locator::SameDestination(target,s.body)))return false;
        if(!ordinary_locator::SameDestination(target,s.shown))s.watchDestination=false;
        s.transfer.Arm(s.shown);s.pending=s.waitingForBody=false;
    }
    ordinary_locator::Pose shown{};
    if(!s.transfer.Draw(target,static_cast<double>(now),shown)||!safe())return false;
    CommitNavigation(out,secondary,m.actor,{shown.position,shown.rotation});return true;
}
