// Included in standalone::enemies after the track and physical-action readers.
using NavigationStep=RootPose*(__fastcall*)(RootPose*,std::uintptr_t,const void*,const void*,const void*,RootPose*,std::uint8_t);
inline NavigationStep originalNavigationStep{};
using ReadNavigationAction=runner_guest_position::Action(*)(std::uintptr_t,std::uint64_t,std::uint32_t,std::uint64_t);
inline std::atomic<ReadNavigationAction> readNavigationAction{};
struct NavigationSample {
    std::uint64_t at{},sequence{};
    std::array<float,3> stock{},wire{},output{};
    float gap{};
};
struct NavigationRecord {
    nr_enemy::Key key{};std::uint64_t hostBoot{},guestBoot{},hostId{},count{};
    NavigationSample first{},largest{},last{},beforeMelee{},meleeEntry{};
    std::uint64_t meleeEntries{};
    std::uint64_t guestChaseSteps{};
    NavigationSample firstGuestChase{},largestGuestChase{},lastGuestChase{};
    std::uint64_t guestSwingSteps{};
    NavigationSample firstGuestSwing{},lastGuestSwing{};
};
inline std::array<NavigationRecord,encounter_join::MaxEnemies> navigationRecords{};
inline std::mutex navigationRecordLock;
inline std::atomic<std::uint64_t> navigationSteps{},navigationMeleeYields{},navigationUnreadableActions{};

inline void NoteNavigation(const nr_enemy::Key& key,unsigned slot,std::uint64_t hostId,const nr_enemy::Link& link,
                           const nr_enemy::Sample& wire,const RootPose& stock,const RootPose& chosen,
                           std::uint64_t now,bool enteringMelee=false,guest_position::Action localAction=guest_position::Action::Unreadable){
    if(!enteringMelee&&localAction==guest_position::Action::Unreadable)++navigationSteps;
    std::unique_lock guard(navigationRecordLock,std::try_to_lock);
    if(!guard)return;
    auto& row=navigationRecords[slot];
    if(row.key!=key||row.hostBoot!=link.hostBoot||row.guestBoot!=link.joinBoot||row.hostId!=hostId){
        row={};row.key=key;row.hostBoot=link.hostBoot;row.guestBoot=link.joinBoot;row.hostId=hostId;
    }
    const auto xyz=[](const RootPose& p){return std::array{p.position[0],p.position[1],p.position[2]};};
    const NavigationSample sample{now,wire.sequence,xyz(stock),wire.pose.position,xyz(chosen),enemy_roots::Distance(stock,chosen)};
    if(localAction==guest_position::Action::Swing){
        if(!row.guestSwingSteps++)row.firstGuestSwing=sample;
        row.lastGuestSwing=sample;return;
    }
    if(localAction==guest_position::Action::Chase){
        if(!row.guestChaseSteps++)row.firstGuestChase=sample;
        if(!row.largestGuestChase.at||sample.gap>row.largestGuestChase.gap)row.largestGuestChase=sample;
        row.lastGuestChase=sample;return;
    }
    if(enteringMelee){
        row.beforeMelee=row.last;row.meleeEntry=sample;++row.meleeEntries;return;
    }
    if(!row.count++)row.first=sample;
    if(!row.largest.at||sample.gap>row.largest.gap)row.largest=sample;
    row.last=sample;
}
inline std::string NavigationJson(){
    decltype(navigationRecords) rows;
    {std::lock_guard guard(navigationRecordLock);rows=navigationRecords;}
    std::ostringstream out;
    out<<"{\"steps\":"<<navigationSteps.load()<<",\"nativeMeleeSteps\":"<<navigationMeleeYields.load()
       <<",\"unreadableActionSteps\":"<<navigationUnreadableActions.load()<<",\"actors\":[";
    const auto vector=[&](const auto& p){out<<'['<<p[0]<<','<<p[1]<<','<<p[2]<<']';};
    const auto sample=[&](const NavigationSample& s){
        if(!s.at){out<<"null";return;}
        out<<"{\"at\":"<<s.at<<",\"motionSequence\":"<<s.sequence<<",\"stock\":";vector(s.stock);
        out<<",\"wire\":";vector(s.wire);out<<",\"output\":";vector(s.output);out<<'}';
    };
    bool comma=false;
    for(const auto& row:rows){
        if(!row.count&&!row.meleeEntries&&!row.guestChaseSteps&&!row.guestSwingSteps)continue;
        if(comma)out<<',';
        comma=true;
        out<<"{\"run\":"<<row.key.run<<",\"encounter\":"<<row.key.encounter<<",\"hostBoot\":"<<row.hostBoot
           <<",\"guestBoot\":"<<row.guestBoot<<",\"spawner\":"<<row.key.spawner<<",\"occurrence\":"<<row.key.occurrence
           <<",\"hostId\":"<<row.hostId<<",\"guestId\":"<<row.key.id<<",\"steps\":"<<row.count<<",\"first\":";
        sample(row.first);out<<",\"largest\":";sample(row.largest);out<<",\"last\":";sample(row.last);
        out<<",\"meleeEntries\":"<<row.meleeEntries<<",\"beforeMelee\":";sample(row.beforeMelee);
        out<<",\"meleeEntry\":";sample(row.meleeEntry);
        out<<",\"guestChaseSteps\":"<<row.guestChaseSteps<<",\"firstGuestChase\":";sample(row.firstGuestChase);
        out<<",\"largestGuestChase\":";sample(row.largestGuestChase);
        out<<",\"lastGuestChase\":";sample(row.lastGuestChase);
        out<<",\"guestSwingSteps\":"<<row.guestSwingSteps<<",\"firstGuestSwing\":";sample(row.firstGuestSwing);
        out<<",\"lastGuestSwing\":";sample(row.lastGuestSwing);out<<'}';
    }
    out<<"]}";return out.str();
}

// This is the stock caller's returned locator and optional second output. The
// caller tests bit 4 before consuming them. Neither output is the actor transform.
inline void CommitNavigation(RootPose* primary,RootPose* secondary,std::uintptr_t actor,const RootPose& wanted){
    std::memcpy(primary,&wanted,sizeof(wanted));
    if(secondary&&secondary!=primary)std::memcpy(secondary,&wanted,sizeof(wanted));
    _InterlockedOr8(reinterpret_cast<volatile char*>(actor+0x1ba9),0x10);
}
inline bool CommitHeldNavigation(const RootHistory& history,const ordinary_binding::Ticket& ticket,
                                 RootPose* primary,RootPose* secondary,std::uintptr_t actor){
    if(!history.HeldFor(ticket))return false;
    CommitNavigation(primary,secondary,actor,history.lastCommitted);return true;
}
#include "guest_runner_navigation.inl"
inline guest_position::Action ClickerNavigation(guest_position::Action action,bool selecting,ClickerPerformer performer){
    using Action=guest_position::Action;
    if(action!=Action::Swing)return action;
    if(!selecting||performer==ClickerPerformer::Committed)return Action::Engaged;
    return performer==ClickerPerformer::Free?Action::Chase:Action::Unreadable;
}
inline runner_guest_position::Action NavigationActionState(RootHistory& h,const Track& track,const enemy_animation::Map& map,
                                                           std::uint64_t now,const char*& reason){
    using Action=runner_guest_position::Action;
    if(r97_melee::Owns(map.scope,map.id,now)||paired_melee::channel.Protect(map,now)||h.Physical(track,map,now).attached){
        reason="signed or attached melee navigation";return Action::Engaged;
    }
    const auto reader=readNavigationAction.load(std::memory_order_acquire);
    if(!reader){reason="navigation action unreadable";return Action::Unreadable;}
    const auto state=reader(map.actor,map.id,map.generation,map.spawner);
    if(track.ordinaryInfected&&state==Action::Swing){
        const bool selecting=track.admission.Read()!=0;
        const auto read=readClickerPerformer.load(std::memory_order_acquire);
        const auto performer=selecting&&read?read(map,track.rosterSlot):ClickerPerformer::Unknown;
        const auto action=ClickerNavigation(state,selecting,performer);
        if(action==Action::Engaged)reason=selecting?"committed infected performer":"independent infected attack";
        if(action==Action::Unreadable)reason="infected performer unreadable";
        return action;
    }
    if(state==Action::Engaged)reason="native participant navigation";
    if(state==Action::Unreadable)reason="navigation action unreadable";
    return state;
}

#include "ordinary_return.inl"
inline void PlaceNavigationResult(std::uintptr_t actor,RootPose* primary,RootPose* secondary,const char*& fallback){
    if(primary&&enemy_animation::host.load(std::memory_order_relaxed)){
        if(bystander::handbacks.Armed()){
            bystander::Pose shown{};
            // originalNavigationStep has produced the 32-byte result the caller
            // will copy to the actor's navigation locator. Only XYZ is position.
            const auto target=bystander::OrdinaryLocator({primary->position,primary->rotation});
            if(bystander::handbacks.Present(bystander::Destination::RunnerAI,actor,target,shown))
                CommitNavigation(primary,secondary,actor,{shown.position,shown.rotation});
        }
        if(bystander::WantsOrdinary(1))
            bystander::OrdinaryWritten(1,actor,bystander::OrdinaryLocator({primary->position,primary->rotation}),"ordinary native navigation");
        return;
    }
    if(!primary||!worldActive.load(std::memory_order_relaxed)||enemy_animation::host.load()||
       !enemy_animation::nativeCommands||native_join::practiceProfile||!native_join::shared.actorAllowed)return;
    if(PlaceGuestChaseNavigation(actor,primary,secondary,GetTickCount64)){fallback="guest chase or swing navigation";return;}
    unsigned slot{};enemy_animation::Map map{};Track track{};
    if(!enemy_animation::Find(actor,0,0,slot,map))return;
    if(!InfectedClock(map.actor))return;
    const auto now=GetTickCount64();
    if(!LookupTrack(map,now,track)){fallback="no current navigation track";return;}
    if(!track.ordinaryInfected||(!track.admission.gate&&!track.firstMotionSequence))return;
    if(!enemy_animation::GuestControls(map,track.binding)){fallback="ordinary navigation ownership released";return;}
    auto& h=rootHistory[track.rosterSlot];
    if(!TryAcquireSRWLockExclusive(&h.lock)){fallback="navigation history busy";return;}
    const ReleaseRoot release{&h.lock};
    h.Select(track,map,now);
    const auto link=channel.Raw();
    const auto wire=channel.IncomingFor(map.spawner,map.occurrence);
    const auto canNavigate=[&]{
        h.navigationCheck=GetTickCount64();h.navigationFrame=ordinary_transition::Frame();
        h.navigationPerformer=OrdinaryPerformer(track,map);
        if(h.navigationPerformer==ClickerPerformer::Committed){h.performerOwned=true;h.display={};h.gapFollow={};}
        return MayPresentOrdinary(track.ordinaryInfected,h.navigationPerformer);
    };
    if(!canNavigate()){fallback="local performer owns navigation or is unreadable";return;}
    if(track.admission.gate&&!track.admission.Read()){fallback="navigation admission expired";return;}
    const auto admission=track.admission.Read();
    const auto commitOrdinary=[&](RootPose& wanted,bool followingGap=false){
        const auto frame=OrdinaryFrame();
        auto display=h.display;const char* origin{};
        Track live{};
        if(!OrdinaryPlacement(h,display,map,frame,now,wanted,false,false,origin)||
           !LookupTrack(map,GetTickCount64(),live)||live.key!=track.key||live.binding!=track.binding||
           live.ownership!=track.ownership||live.admission!=track.admission||live.admission.Read()!=admission||
           (followingGap&&(live.current.sequence!=track.current.sequence||!OrdinaryHostPair(live,map,channel.Raw(),GetTickCount64())))||
           !canNavigate()||h.Physical(live,map,GetTickCount64()).attached||frame!=OrdinaryFrame())return false;
        CommitNavigation(primary,secondary,actor,wanted);h.display=display;return true;
    };
    if(track.admission.Holding()){
        if(!h.HeldFor(track.admission)||!link.Fresh(now)||link.host||link.run!=track.key.run||link.encounter!=track.key.encounter||
           r97_melee::Owns(map.scope,map.id,now)||paired_melee::channel.Protect(map,now)||h.Physical(track,map,now).attached||
           !LiveHeldBody(map,track.binding,track.admission)||!canNavigate())return;
        const auto stock=ordinary_transition::Position(primary->position);
        auto wanted=h.lastCommitted;
        if(!commitOrdinary(wanted))return;
        h.lastCommitted=wanted;
        const bool currentWire=wire&&runner_guest_position::ScopedSource(*wire,link,track.key,now,150)&&
            wire->sequence>=track.firstMotionSequence&&wire->look==map.look;
        fallback=nullptr;
        ordinary_transition::journal.HostRoot(map,ordinary_transition::Frame(),"held navigation",h.committedSource,
            ordinary_transition::Position(h.lastCommitted.position),stock,currentWire?std::optional{wire->pose.position}:std::nullopt,false,currentWire?wire->capturedUs:0);
        return;
    }
    const auto committedNavigation=[&]{
        // The command and motion channels can be ready on different frames.
        // Keep the already accepted presentation locator in the native job's
        // input until a fresh sample on this lease actually replaces it.
        if(!h.PresentationFor(map,track.admission,admission)||!link.Fresh(now)||link.host||
           link.run!=track.key.run||link.encounter!=track.key.encounter||!nr_enemy::pose::Finite(*primary)){
            fallback="committed navigation source unavailable";return false;
        }
        using Action=runner_guest_position::Action;
        const auto action=NavigationActionState(h,track,map,now,fallback);
        if(action==Action::Engaged||action==Action::Unreadable)return false;
        if(!worldActive||scopeVersion!=map.scope||!native_join::shared.actorAllowed){fallback="navigation context changed";return false;}
        if(!enemy_animation::GuestControls(map,track.binding)){fallback="ordinary navigation ownership released";return false;}
        if(enemy_death::retail::ReadBound(enemy_animation::game,actor,map.id,map.generation)!=enemy_death::Life::Alive){
            fallback="navigation life changed or unreadable";return false;
        }
        if(track.admission.Read()!=admission){fallback="navigation admission changed";return false;}
        if(!canNavigate()){fallback="navigation performer changed or unreadable";return false;}
        const auto stock=ordinary_transition::Position(primary->position);
        auto wanted=h.lastCommitted;
        // An active catch-up has a moving host destination. The previous partial
        // placement is only the fallback when this lease lacks fresh motion.
        const bool tracking=h.FollowingGap(now)&&OrdinaryHostPair(track,map,link,now)&&
            h.follow.AcceptsSource(track.current.capturedUs,now,true)&&
            static_cast<std::int32_t>(track.current.capturedUs-h.committedSource)>=0;
        if(tracking)wanted=runner_guest_position::ToPose(track.current.pose);
        if(!commitOrdinary(wanted,tracking))return false;
        h.lastCommitted=wanted;
        if(tracking)h.committedSource=track.current.capturedUs;
        fallback=nullptr;
        const bool freshWire=wire&&runner_guest_position::ScopedSource(*wire,link,track.key,now,150)&&
            wire->sequence>=track.firstMotionSequence&&wire->received>=track.boundAt&&wire->age<=wire->received-track.boundAt&&wire->look==map.look;
        if(freshWire)NoteSelectionNavigation(track,map,link,*wire,stock,h.lastCommitted,action,now);
        ordinary_transition::journal.HostRoot(map,ordinary_transition::Frame(),"committed navigation",h.committedSource,
            ordinary_transition::Position(h.lastCommitted.position),stock,freshWire?std::optional{wire->pose.position}:std::nullopt,
            false,freshWire?wire->capturedUs:0);
        return true;
    };
    if(admission){committedNavigation();return;}
    if(!wire||!runner_guest_position::ScopedSource(*wire,link,track.key,now,150)||
       wire->sequence<track.firstMotionSequence||wire->received<track.boundAt||wire->age>wire->received-track.boundAt||
       !track.current.look||track.current.look!=wire->look){
        h.navigation.driving=false;h.navigationShared=false;return;
    }
    if(!nr_enemy::pose::Finite(*primary))return;
    const auto yieldToNative=[&](std::uint64_t at){
        using Action=runner_guest_position::Action;
        const auto action=NavigationActionState(h,track,map,at,fallback);
        if(action!=Action::Engaged&&action!=Action::Unreadable)return false;
        if(action==Action::Engaged){
            if(!h.navigationShared)NoteNavigation(track.key,track.rosterSlot,track.peerId,link,*wire,*primary,*primary,at,true);
            h.navigationShared=true;++navigationMeleeYields;
        }else ++navigationUnreadableActions;
        h.navigation.Released(*primary,at);h.bufferedNavigation.Stock(at);return true;
    };
    if(yieldToNative(now))return;
    const r97_roots::Key key{map.scope,map.spawner,map.occurrence};
    r97_roots::Display display{};
    auto target=runner_guest_position::ToPose(wire->pose);
    auto source=wire->capturedUs;const char* branch="wire navigation";
    if(r97_roots::Sample(key,enemy_animation::Micros(),display)){
        const auto us=static_cast<std::uint32_t>(display.sourceUs);
        const auto lag=static_cast<std::int32_t>(source-us);
        if(lag>=0&&lag<=150000&&h.navigation.Accepts(us)&&h.follow.AcceptsSource(us,now,true)){
            target={display.pose.position,display.pose.rotation};source=us;branch="history navigation";
        }
    }
    if(!h.navigation.Accepts(source)||!h.follow.AcceptsSource(source,now,true)||!nr_enemy::pose::Finite(target)){
        return;
    }
    auto next=h.navigation;
    auto wanted=next.Advance(target,now,source);
    if(yieldToNative(GetTickCount64()))return;
    const auto commitAt=GetTickCount64();
    const auto currentLink=channel.Raw();
    if(!link.Same(currentLink)||!runner_guest_position::ScopedSource(*wire,currentLink,track.key,commitAt,150)||
       !worldActive||!native_join::shared.actorAllowed||!enemy_animation::GuestControls(map,track.binding)||
       enemy_death::retail::ReadBound(enemy_animation::game,actor,map.id,map.generation)!=enemy_death::Life::Alive)return;
    if((track.admission.gate&&track.admission.Read()!=admission)||!canNavigate())return;
    const auto stock=*primary;
    if(!commitOrdinary(wanted))return;
    h.Committed(wanted,source);
    h.navigation=next;h.navigationShared=false;
    if(!h.FollowingGap(commitAt))h.follow.Recovered(wanted,commitAt,source);
    h.lastPhysicalDraw=0;
    enemy_animation::Presented(map,commitAt);
    fallback=nullptr;
    ordinary_transition::journal.HostRoot(map,ordinary_transition::Frame(),branch,source,ordinary_transition::Position(wanted.position),
        ordinary_transition::Position(stock.position),wire->pose.position,false,wire->capturedUs);
    NoteNavigation(track.key,track.rosterSlot,track.peerId,link,*wire,stock,wanted,commitAt);
}
inline RootPose* InfectedNavigationStepImplementation(RootPose* out,std::uintptr_t actor,const void* locator,
        const void* navigation,const void* job,RootPose* secondary,std::uint8_t flags, void* callerAddress){
    ordinary_transition::WriterBracket bracket(actor,"navigation step",reinterpret_cast<std::uintptr_t>(callerAddress));
    auto* result=originalNavigationStep(out,actor,locator,navigation,job,secondary,flags);
    if(result!=out||!out||!actor)return result;
    if(const auto lease=bystander::Enemy(actor)){
        if(host_root::Enabled()){
            host_root::Body body{};enemy_animation::Map bound{};
            if(host_root::ForActor(actor,body,bound)&&(!bound.actor||!host_root::Acquired(host_root::Inspect(body,bound,GetTickCount64()))))
                return result;
        }
        CommitNavigation(out,secondary,actor,{lease->root.position,lease->root.rotation});
        return result;
    }
    const auto scope=scopeVersion.load();
    const bool guest=worldActive&&!enemy_animation::host&&enemy_animation::nativeCommands&&!native_join::practiceProfile;
    if(guest&&host_root::Enabled()){
        host_root::Body body{};enemy_animation::Map map{};
        if(host_root::ForActor(actor,body,map)){
            const bool wrote=map.actor&&host_root::Drive(body,map,host_motion::Site::Navigation,GetTickCount64(),
                [&](const RootPose& pose,const auto& current){
                    if(!current())return false;
                    host_root::Proposal(body,*out);
                    shield_trace::Call call(actor,8,&pose);CommitNavigation(out,secondary,actor,pose);call.End();return true;
                });
            if(wrote||!body.human||host_timing::humanAllStates.load())return result;
        }
    }
    if(guest&&copyMotion.load(std::memory_order_relaxed)==ordinary_locator::CopyMotion::Puppet){
        enemy_animation::Map map{};unsigned slot{};
        if(enemy_animation::Find(actor,0,0,slot,map)){
            const auto kind=infected_archetype::registry.Find(map.spawner);
            if(PuppetKind(kind)){
                const auto d=DrivePuppet(map,kind,enemy_puppet::Site::Navigation,GetTickCount64(),[]{return GetTickCount64();},
                    [&](const RootPose& pose,const auto& current){
                        if(!current())return false;
                        CommitNavigation(out,secondary,actor,pose);return true;
                    },nullptr);
                if(d!=enemy_puppet::Decision::Signed)return result;
            }
        }
    }
    const auto retained=guest?ordinary_transition::journal.Retained(scope,actor):r97_commands::Actor{};
    const auto frame=retained.actor?ordinary_transition::Frame():0;
    const auto current=[&]{
        std::uint64_t look{};const auto id=guest_combat::Identify(actor);
        return scope==scopeVersion.load()&&id.id==retained.id&&id.handle.slot==retained.nativeHandle&&
            id.handle.generation==retained.generation&&id.Matches(actor)&&nr_enemy::Read(actor+0x180,look)&&look==retained.look;
    };
    const bool observe=frame&&current()&&nr_enemy::pose::Finite(*out);
    const auto stock=observe?ordinary_transition::Position(out->position):ordinary_transition::XYZ{};
    const char* fallback="stock navigation";
    PlaceNavigationResult(actor,out,secondary,fallback);
    if(observe&&fallback&&current()){
        const auto& r=retained;
        const enemy_animation::Map m{actor,r.id,r.look,r.key.spawner,scope,r.generation,r.key.occurrence,r.peerId,r.nativeHandle};
        const auto now=GetTickCount64();
        if(ClickerOpeningReturn(r,m,out,secondary,frame,now))fallback="clicker solo opening hand-back";
        else if(!PlaceReleasedMotion(r,m,std::string_view(fallback)=="ordinary navigation ownership released",
                                     out,secondary,frame,now,fallback))
            LocalReturn(r,m,out,secondary,frame,now,fallback);
    }
    if(guest&&bystander::handbacks.Armed()){
        bystander::Pose shown{};
        const auto ordinary=bystander::OrdinaryLocator({out->position,out->rotation});
        if(bystander::handbacks.Present(bystander::Destination::RunnerAI,actor,ordinary,shown)){
            CommitNavigation(out,secondary,actor,{shown.position,shown.rotation});
            fallback="clicker grab hand-back";
        }
    }
    if(observe&&fallback&&frame==ordinary_transition::Frame()&&current()&&nr_enemy::pose::Finite(*out)){
        const auto& r=retained;const auto& room=r.room;
        const nr_enemy::Key key{room.run,room.encounter,room.book,r.key.spawner,r.id,r.key.occurrence};
        const auto link=channel.Raw();const auto wire=channel.IncomingFor(key.spawner,key.occurrence);
        const bool valid=wire&&room.hostBoot==link.hostBoot&&room.guestBoot==link.joinBoot&&wire->look==r.look&&
                         runner_guest_position::ScopedSource(*wire,link,key,GetTickCount64(),150);
        const enemy_animation::Map m{actor,r.id,r.look,key.spawner,scope,r.generation,key.occurrence,r.peerId,r.nativeHandle};
        ordinary_transition::journal.Root(m,frame,fallback,0,ordinary_transition::Position(out->position),stock,
                                         valid?std::optional{wire->pose.position}:std::nullopt,false,valid?wire->capturedUs:0);
    }
    return result;
}
inline RootPose* __fastcall InfectedNavigationStep(RootPose* out,std::uintptr_t actor,const void* locator,
        const void* navigation,const void* job,RootPose* secondary,std::uint8_t flags){
    namespace mt=::standalone::melee_trace;
    mt::Call edge(mt::Nav,actor,mt::Word(out),mt::Word(locator),flags,_ReturnAddress(),-1);
    const auto result=InfectedNavigationStepImplementation(out,actor,locator,navigation,job,secondary,flags,_ReturnAddress());
    return edge.Result(result);
}
