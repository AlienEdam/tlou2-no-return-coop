// Included inside enemies, after SetFrameLocator. Every ordinary writer uses this
// transaction. Signed actions and physics keep their existing native call sites.
struct PuppetPhysics {
    std::uintptr_t composite{};
    std::uint32_t motion{};
    bool operator==(const PuppetPhysics&)const=default;
};
inline std::optional<PuppetPhysics> ReadPuppetPhysics(std::uintptr_t actor){
    using namespace standalone::retail::motion_writer;
    PuppetPhysics state{};
    std::uintptr_t confirm{};
    if(!native_join::native::Read(actor+RagdollComposite,state.composite)||
       (state.composite&&!native_join::native::Read(state.composite+CompositeMotion,state.motion))||
       !native_join::native::Read(actor+RagdollComposite,confirm)||confirm!=state.composite)return std::nullopt;
    return state;
}
inline r20_awareness::Binding PuppetStunBinding(const enemy_animation::Map& map,const Track& track){
    return {{map.spawner,map.peerId,map.id,map.occurrence},track.key.book,{map.id,map.handle,map.generation},
        r20_awareness::Identity(guest_combat::Identify(native_join::native::Player(0))),
        r20_awareness::Identity(guest_combat::Identify(native_join::native::Player(1)))};
}
template<class Clock,class Write>
enemy_puppet::Decision DrivePuppet(const enemy_animation::Map& map,infected_archetype::Kind kind,enemy_puppet::Site site,
        std::uint64_t now,Clock clock,Write write,enemy_motion::WriterCall* witness,const r97_commands::Actor* job=nullptr){
    using D=enemy_puppet::Decision;
    using R=enemy_motion::RootAuthority;
    const auto frame=OrdinaryFrame();
    auto& counts=enemy_motion::journal.infectedRoots[static_cast<unsigned>(kind)];
    const auto finish=[&](D d){
        counts.copyMotion.Note(site,d,map.scope,frame);
        if(witness)witness->disposition=enemy_puppet::Names[static_cast<unsigned>(d)];
        return d;
    };
    Track track{};
    if(!frame||!worldActive||enemy_animation::host||native_join::practiceProfile||!enemy_animation::nativeCommands||
       !native_join::shared.actorAllowed||!LookupTrack(map,now,track)||!track.ordinaryInfected)return finish(D::Binding);
    auto& h=rootHistory[track.rosterSlot];
    std::optional<ReleaseRoot> lock;
    if(TryAcquireSRWLockExclusive(&h.lock)){
        lock.emplace(&h.lock);
        h.Select(track,map,now);
    }
    const auto refuse=[&](D d){if(lock)h.puppet={};return finish(d);};
    const auto link=channel.Raw();
    const auto word=track.admission.Read();
    const auto floor=track.admission.gate?track.admission.gate->Floor(track.admission.lease):0;
    const auto pastFence=[&](std::uint64_t at){
        if(!floor||(lock&&h.committedAdmission==word))return true;
        r97_roots::Draw draw{};
        return r97_commands::Drawn({map.scope,map.spawner,map.occurrence},map.actor,map.id,map.generation,at,draw)&&
            ordinary_binding::AfterFloor(draw.sequence,floor);
    };
    const auto bound=[&](const Track& live,std::uint64_t at){
        const auto route=channel.Raw();
        const auto v=book.TryTrialAt(track.rosterSlot);
        return !route.host&&link.Same(route)&&link.hostBoot==route.hostBoot&&link.joinBoot==route.joinBoot&&
            route.Fresh(at)&&route.run==live.key.run&&route.encounter==live.key.encounter&&
            (channel.PeerCapabilities()&nr_enemy::CapAuthority)&&live.ordinaryInfected&&
            live.key==track.key&&live.binding==track.binding&&live.peerId==map.peerId&&live.ownership==track.ownership&&
            live.rosterSlot==track.rosterSlot&&live.admission==track.admission&&live.admission.Read()==word&&
            (!live.admission.gate||(word&&ordinary_binding::Gate::State(word)==ordinary_binding::Mode::Ready&&pastFence(at)))&&
            (!job||(job->admission==live.admission&&job->room==enemy_death::Room{route.hostBoot,route.joinBoot,route.run,route.encounter,live.key.book}))&&
            v.key==live.key&&v.paired&&v.peerId==map.peerId&&v.alive&&v.peerAlive&&!v.friendly&&!v.killed&&!v.peerKilled&&
            worldActive&&native_join::shared.actorAllowed&&!enemy_animation::host&&!native_join::practiceProfile&&enemy_animation::nativeCommands&&
            map.scope==scopeVersion.load()&&enemy_animation::StillMapped(map,map.handle)&&enemy_animation::GuestControls(map,live.binding);
    };
    const auto owner=OrdinaryRootOwner(track,map,now);
    if(witness)witness->rootAction=owner;
    if(!owner.Allowed())return refuse(owner.reason==R::Signed?D::Signed:owner.Unknown()?D::Unknown:D::Controller);
    if(owner.move&&r97_melee::RecordedInfectedReaction(owner.move))return refuse(D::Reaction);
    if(!bound(track,now))return refuse(D::Binding);
    const auto sight=PuppetStunBinding(map,track);
    const auto stunned=[&](std::uint64_t at){
        const auto state=r15_awareness::channel.authority.ReadGuestState(link,map.scope,sight,at);
        return state&&state->stun==r20_awareness::Stun::Active;
    };
    if(stunned(now))return refuse(D::Stun);
    const auto alive=[&]{return enemy_death::retail::ReadBound(enemy_animation::game,map.actor,map.id,map.generation)==enemy_death::Life::Alive;};
    if(!alive())return refuse(D::Life);
    const auto physics=ReadPuppetPhysics(map.actor);
    if(!physics)return refuse(D::PhysicsUnreadable);
    if(physics->motion==standalone::retail::motion_writer::PhysicsDriven)return refuse(D::Ragdoll);
    tw_player_root_commit::Parent parent{};
    if(!native_join::native::Read(map.actor+0x100,parent)||!tw_player_root_commit::Unparented(parent))return refuse(D::Parent);
    tw_movement::Locator rig{};
    if(!animation::TraceSkeleton(map.actor,rig))return refuse(D::Rig);
    RootPose displayed{{rig.position[0],rig.position[1],rig.position[2],1.f},rig.rotation};
    if(!nr_enemy::pose::Finite(displayed))return refuse(D::Rig);
    const auto fresh=[&](const Track& t,std::uint64_t at){
        return DefenseSample(t,map,link,at)&&t.current.look==map.look&&t.current.age<=t.current.received-t.boundAt;
    };
    const bool hasSource=fresh(track,now);
    // A reentrant setter or a script-side lock cannot wait for the owning writer.
    // A validated zero-step hold suppresses local travel without reading that writer's history.
    auto next=lock&&h.committedAdmission==word?h.puppet:enemy_puppet::Playback{};
    const auto sample=HostMotionSample(track,map,now);
    auto decision=D::BusyHold;
    if(lock)decision=next.Draw(displayed,hasSource?&sample:nullptr,track.current.sequence,track.current.received,frame,now);
    else next.shown=displayed;
    if(lock&&h.display.warpFrame==frame){
        next.frame=frame;next.at=now;next.shown=h.display.shown;next.last=decision=D::Spatial;
    }
    const auto current=[&]{
        const auto at=clock();
        Track live{};
        tw_player_root_commit::Parent again{};
        return OrdinaryFrame()==frame&&LookupTrack(map,at,live)&&bound(live,at)&&
            live.current.sequence==track.current.sequence&&live.current.capturedUs==track.current.capturedUs&&
            live.current.received==track.current.received&&fresh(live,at)==hasSource&&alive()&&ReadPuppetPhysics(map.actor)==physics&&
            native_join::native::Read(map.actor+0x100,again)&&tw_player_root_commit::SameParent(parent,again)&&
            OrdinaryRootOwner(live,map,at)==owner&&!stunned(at);
    };
    if(!current()||!write(next.shown,current))return refuse(D::Changed);
    if(lock){
        h.puppet=next;
        h.Committed(next.shown,track.current.capturedUs,word);
    }
    ordinary_transition::journal.Root(map,frame,enemy_puppet::Names[static_cast<unsigned>(decision)],track.current.capturedUs,
        ordinary_transition::Position(next.shown.position),{},hasSource?std::optional{track.current.pose.position}:std::nullopt);
    if(decision==D::Spatial&&h.display.warpFrame!=frame){
        h.display.Place(next.shown,next.shown,frame,now,true);
        const auto who=enemy_motion::GuestActor(map.spawner,map.occurrence,map.peerId,map.id,map.generation,static_cast<unsigned>(kind));
        if(who.room.run==link.run&&who.room.encounter==link.encounter)
            enemy_motion::journal.Relocated({who,frame,enemy_motion::Micros(tw_movement::NowMs()),"confirmed host teleport",
                "puppet host stream",ordinary_transition::Position(displayed.position),ordinary_transition::Position(next.shown.position),
                ordinary_transition::Position(next.shown.position),frame});
    }
    return finish(decision);
}
