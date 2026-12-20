// The signed runner clip is a question about the output of the completed base-joint program.
// Observe the existing builder and finalizer without changing either writer selection or placement.
namespace runner_finish_draw {
using gunshot_draw::Graph;
using gunshot_draw::Writer;
using player_draw::Fact;
constexpr unsigned Lane=66;
struct Watch {
    Id scope{},episode{},stage{},allocation{},playerWire{},clip{},actor{},entity{},handle{},control{},rig{};
    unsigned generation{};std::array<unsigned,2> sourceGeneration{};bool owner{},bite{};
    Id grabRecord{};
    bool operator==(const Watch&)const=default;
};
struct Sample {Id frame{},tick{};Writer writer{};Fact clip{};tw_trace::Pose pose{};};
struct Result {
    Watch watch{};hits::Scope room{};bystander::Target target{};
    Id entryWire{},releaseWire{},released{},lastFrame{},lastWire{};
    unsigned visible{},native{},stream{},core{},unknown{},withClip{};
    Sample first{},last{},ordinary{};
};
inline std::mutex lock;
inline std::array<Result,64> rows{};
inline Id count{},overlapSamples{};
inline std::atomic<Watch> current;
inline std::atomic<Graph> program;
inline std::atomic<Id> through{},coreFrame{},uncertainFrame{};
inline bool Bound(const Watch& w){
    Id rig{},ac{};
    return w.scope&&w.scope==enemies::scopeVersion.load()&&enemies::worldActive.load()&&
        Current({w.actor,w.handle,w.generation},w.entity)&&mem::Read(w.actor+0x1c0,rig)&&rig==w.rig&&
        mem::Read(w.actor+0x1b8,ac)&&ac==w.control;
}
inline void Close(){
    gunshot_draw::runnerFinisher.store(false);current.store({});
    player_draw::NR_ProgramSerial[Lane].fetch_add(1);player_draw::NR_ProgramEnd[Lane].store(0);
}
// Reuse only the idle completion probe. A real finisher always has priority.
// No draw is credited from a selected clip, a phase reading or an incomplete job.
inline void ArmGrab(const grab_record::Watch& grab){
    if(!grab.record||grab_record::drawn[grab.owner].load()==grab.record)return;
    std::unique_lock guard(lock,std::try_to_lock);
    if(!guard)return;
    const auto prior=current.load();
    const auto now=GetTickCount64();
    if(now<grab.began||now-grab.began>3000)return;
    if(prior.scope&&prior.scope==grab.scope&&now<=through.load()&&
       (!prior.grabRecord||prior.grabRecord==grab.record||
        grab_record::journal.Current(prior.owner).record==prior.grabRecord))return;
    Watch w{};w.scope=grab.scope;w.owner=grab.owner;w.grabRecord=grab.record;
    w.actor=grab.bodies[1];w.entity=grab.actors[1].id;w.generation=grab.actors[1].generation;w.clip=grab.clips[1];
    if(!mem::Read(w.actor+0x80,w.handle)||!mem::Read(w.actor+0x1b8,w.control)||!w.control||
       !mem::Read(w.actor+0x1c0,w.rig)||!w.rig||!Bound(w))return;
    Close();program.store({});coreFrame.store(0);uncertainFrame.store(0);
    current.store(w);through.store(grab.began+3000);
    gunshot_draw::runnerFinisher.store(true);
}
// A protected bite can use the existing finisher receipt lane only while
// vacant. An ordinary finisher always takes precedence over this observer.
struct BiteDraw {Watch watch{};Id frame{};};
inline std::atomic<BiteDraw> biteDraw{};
inline bool ObserveBite(const Watch& w,Id until){
    std::unique_lock guard(lock,std::try_to_lock);
    if(!guard||!Bound(w)||(current.load().scope&&GetTickCount64()<=through.load()))return false;
    Close();biteDraw.store({});program.store({});coreFrame=0;uncertainFrame=0;
    current.store(w);through=until;gunshot_draw::runnerFinisher=true;
    return true;
}
inline void EndBite(const Watch& w){
    std::unique_lock guard(lock,std::try_to_lock);
    if(guard&&w.bite&&current.load()==w)Close();
}
inline void Arm(void* context,const nr_enemy::Link& link,Id scope,Id now,const bystander::Frame& f,bool owner){
    const auto& s=f.move;
    if(!scope||!context||!link.Fresh(now)||s.victim!=1||!s.ticket.playerWire||!s.ticket.allocation||!s.ticket.generation[0]||!s.ticket.generation[1]||
       !infected_archetype::Runner(s.target.spawner)||!terminal_tracks::Matches(s.clips))return;
    const Id entity=link.host?s.target.host:s.target.guest;
    std::lock_guard guard(lock);
    if(count){
        auto& r=rows[(count-1)%rows.size()];const auto& w=r.watch;
        if(w.scope==scope&&w.owner!=owner&&current.load()==w&&now<=through.load()&&!r.ordinary.frame){
            ++overlapSamples;return;
        }
        if(w.scope==scope&&w.owner==owner&&f.sequence<r.lastWire)return;
        if(w.scope==scope&&w.owner==owner&&w.sourceGeneration==s.ticket.generation&&w.episode==s.action&&w.stage==s.stage&&w.allocation==s.ticket.allocation&&w.entity==entity&&
           w.clip==s.clips[1]&&r.target==s.target){
            if(current.load()!=w||!Bound(w))return;
            r.lastWire=f.sequence;
            if(f.released&&!r.released){r.released=now;r.releaseWire=f.sequence;through.store(now+(finisher_victim::enabled.load()&&!owner?4000:300));}
            else if(!r.released)through.store(now+4000);
            return;
        }
    }
    if(f.released)return;
    const auto view=enemies::book.TrialView(s.target.spawner,s.target.occurrence);
    if(!r97_melee::Bound(view)||view.key.id!=entity||view.peerId!=(link.host?s.target.guest:s.target.host))return;
    const auto binding=enemies::Resolve(context,view.key);const auto actor=guest_combat::Identify(binding.actor);
    Id ac{},rig{};
    if(!actor.id||actor.id!=entity||binding.generation!=actor.handle.generation||
       !mem::Read(binding.actor+0x1b8,ac)||!ac||!mem::Read(binding.actor+0x1c0,rig)||!rig)return;
    const Watch w{scope,s.action,s.stage,s.ticket.allocation,s.ticket.playerWire,s.clips[1],binding.actor,entity,
                  actor.handle.slot,ac,rig,binding.generation,s.ticket.generation,owner};
    if(!Bound(w))return;
    Close();program.store({});coreFrame.store(0);uncertainFrame.store(0);
    auto& r=rows[count++%rows.size()];r={};r.watch=w;r.room={link.hostBoot,link.joinBoot,link.run,link.encounter};
    r.target=s.target;r.entryWire=r.lastWire=f.sequence;current.store(w);through.store(now+4000);
    gunshot_draw::runnerFinisher.store(true);
}
inline void Built(Id control,Id ctx,Id list,Id result,bool peer){
    const auto w=current.load();
    if(!w.scope)return;
    Id base{};unsigned n{};
    if(result&&mem::Read(list,base)&&base&&mem::Read(list+12,n)&&n>=2){
        Id reused=base+4ull*(n-2);player_draw::NR_ProgramEnd[Lane].compare_exchange_strong(reused,0);
    }
    if(control!=w.control||!Bound(w)||GetTickCount64()>through.load())return;
    const auto serial=player_draw::NR_ProgramSerial[Lane].fetch_add(1)+1;
    player_draw::NR_ProgramEnd[Lane].store(0);
    gunshot_draw::Watch actor{};actor.actor=w.actor;actor.clip=w.clip;
    const auto frame=RenderFrame();Id end{};
    auto g=gunshot_draw::ReadGraph(actor,frame,ctx,list,result,peer,end);
    if(end&&frame==RenderFrame()&&w==current.load()&&Bound(w)&&serial==player_draw::NR_ProgramSerial[Lane].load()){
        g.serial=serial;program.store(g);player_draw::NR_ProgramEnd[Lane].store(end);
    }
}
inline void Core(const enemy_animation::Map& m,gunshot_draw::CoreWrite stage){
    const auto w=current.load();
    if(m.actor!=w.actor||m.scope!=w.scope||m.generation!=w.generation||m.handle!=w.handle)return;
    if(stage==gunshot_draw::CoreWrite::Applied)coreFrame.store(RenderFrame());
    if(stage==gunshot_draw::CoreWrite::Unverified)uncertainFrame.store(RenderFrame());
}
inline void Post(mem::Handle h,Id now){
    const auto w=current.load();if(!w.scope)return;
    if(now>through.load()){
        std::unique_lock guard(lock,std::try_to_lock);if(guard&&current.load()==w&&now>through.load())Close();
        return;
    }
    if(h.slot!=w.handle||h.generation!=w.generation||!Bound(w))return;
    Id model{};const auto frame=RenderFrame();const auto vis=QueryVisibility(w.actor,model);
    Sample sample{frame,now};
    if(!frame||!vis.known||!vis.visible||!(vis.mask&vis.views)||vis.frame!=static_cast<std::int64_t>(frame)||
       !animation::TraceSkeleton(w.actor,sample.pose))return;
    const auto g=program.load();
    if(coreFrame.load()==frame)sample.writer=Writer::Core;
    else if(uncertainFrame.load()!=frame&&gunshot_draw::ProgramCompleted(Lane,g,w.rig,frame)){
        sample.writer=g.writer;sample.clip=g.contributes;
    }
    std::unique_lock guard(lock,std::try_to_lock);
    if(!guard||current.load()!=w||!Bound(w)||frame!=RenderFrame())return;
    if(w.grabRecord){
        const auto grab=grab_record::journal.Current(w.owner);
        if(grab.record!=w.grabRecord){Close();return;}
        if(sample.clip==Fact::Yes){
            grab_record::Event e{"first contributing victim draw",sample.writer==Writer::Native?"native":"peer",now};
            e.render=frame;e.role=1;e.clip=1;e.value=w.clip;
            grab_record::journal.Note(grab,e);
            grab_record::drawn[w.owner]=w.grabRecord;
            Close();
        }
        return;
    }
    if(w.bite){
        if(sample.clip==Fact::Yes)biteDraw.store({w,frame});
        return;
    }
    if(!count)return;
    auto& r=rows[(count-1)%rows.size()];
    if(r.watch!=w||frame<=r.lastFrame)return;
    r.lastFrame=frame;++r.visible;
    switch(sample.writer){case Writer::Native:++r.native;break;case Writer::Peer:++r.stream;break;
        case Writer::Core:++r.core;break;default:++r.unknown;}
    if(sample.clip==Fact::Yes)++r.withClip;
    if(!r.first.frame)r.first=sample;
    if(!r.released)r.last=sample;
    else if(!r.ordinary.frame)r.ordinary=sample;
}
inline std::string Report(){
    decltype(rows) snapshot{};Id end{},overlap{};
    {std::lock_guard guard(lock);snapshot=rows;end=count;overlap=overlapSamples;}
    std::ostringstream out;
    const auto sample=[&](const Sample& s){
        if(!s.frame){out<<"null";return;}
        out<<"{\"frame\":"<<s.frame<<",\"tick\":"<<s.tick<<",\"programWriter\":"<<unsigned(s.writer)
           <<",\"signedClipContributes\":"<<unsigned(s.clip)<<",\"renderedXYZQuat\":[";
        for(float v:s.pose.position)out<<v<<',';
        for(unsigned i=0;i<4;++i){if(i)out<<',';out<<s.pose.rotation[i];}
        out<<"]}";
    };
    const auto first=end>snapshot.size()?end-snapshot.size():0;
    out<<"{\"total\":"<<end<<",\"overlapSamplesUnmeasured\":"<<overlap<<",\"rawRoleMiss\":["<<player_dodge::rawRoleMiss[0]<<','<<player_dodge::rawRoleMiss[1]
       <<"],\"retailResidentOnRawMiss\":["<<player_dodge::stockRoleConfirmed[0]<<','<<player_dodge::stockRoleConfirmed[1]
       <<"],\"retailMissingOnRawMiss\":["<<player_dodge::stockRoleMissing[0]<<','<<player_dodge::stockRoleMissing[1]
       <<"],\"ownerCompletedAnchor\":"<<bystander::native::measuredFromCompletedDraw
       <<",\"terminalObservedBeforeSignedStart\":"<<bystander::native::terminalBeforeStart
       <<",\"terminalConfirmedAfterQueue\":"<<bystander::native::terminalSameFrameStarts
       <<",\"terminalBothRolesReadBackAfterQueue\":"<<bystander::native::terminalSameFramePlaced
       <<",\"guestRunnerClipUnavailableAtEntry\":"<<bystander::native::guestRunnerClipUnavailable
       <<",\"escapeOwnerSamples\":"<<bystander::native::escapeOwnerSamples
       <<",\"escapeHeadingOver30\":"<<bystander::native::escapeDifferentHeading
       <<",\"escapeBothRolesReadBack\":"<<bystander::native::escapeBothReadBack
       <<",\"escapeEndRolesAnchored\":"<<bystander::native::escapeEndAnchors
       <<",\"stalkerOwnerRootPairs\":"<<bystander::native::stalkerOwnerRoots
       <<",\"stalkerDivergentMeasuredEntries\":"<<bystander::native::stalkerDivergentEntries
       <<",\"stalkerCorrectionRefusals\":"<<bystander::native::stalkerCorrectionRefusals
       <<",\"stalkerBothRootsSubmitted\":"<<bystander::native::stalkerRootsPlaced
       <<",\"ownerDisplayedAnchor\":"<<bystander::native::measuredFromDisplayedRoles<<",\"ownerAnchorMissing\":"<<bystander::native::missingTerminalAnchor<<",\"rows\":[";
    for(auto i=first;i<end;++i){
        const auto& r=snapshot[i%snapshot.size()];const auto& w=r.watch;if(i!=first)out<<',';
        out<<"{\"hostBoot\":"<<r.room.hostBoot<<",\"guestBoot\":"<<r.room.guestBoot<<",\"run\":"<<r.room.run
           <<",\"encounter\":"<<r.room.encounter<<",\"spawner\":"<<r.target.spawner<<",\"occurrence\":"<<r.target.occurrence
           <<",\"hostId\":"<<r.target.host<<",\"guestId\":"<<r.target.guest<<",\"bystanderAction\":"<<w.episode<<",\"stage\":"<<w.stage
           <<",\"physicalOwner\":"<<w.owner<<",\"sourceGenerations\":["<<w.sourceGeneration[0]<<','<<w.sourceGeneration[1]
           <<"],\"playerWire\":"<<w.playerWire<<",\"entryWire\":"<<r.entryWire<<",\"releaseWire\":"<<r.releaseWire
           <<",\"generation\":"<<w.generation<<",\"clip\":"<<w.clip<<",\"visible\":"<<r.visible<<",\"native\":"<<r.native
           <<",\"stream\":"<<r.stream<<",\"core\":"<<r.core<<",\"unknown\":"<<r.unknown<<",\"withSignedClip\":"<<r.withClip
           <<",\"entry\":";sample(r.first);out<<",\"lastBeforeRelease\":";sample(r.last);out<<",\"firstAfterRelease\":";sample(r.ordinary);out<<'}';
    }
    out<<"]}";return out.str();
}
}
