#include "action_draw.inl"
namespace runner_finish_draw {
inline void Arm(void* context,const nr_enemy::Link& link,Id scope,Id now,const bystander::Frame& f,bool owner){
    const auto& s=f.move;
    if(!scope||!context||!link.Fresh(now)||s.victim!=1||!s.ticket.playerWire||!s.ticket.allocation||!s.ticket.generation[0]||!s.ticket.generation[1]||
       !infected_archetype::Runner(s.target.spawner)||!terminal_tracks::Matches(s.clips))return;
    const Id entity=link.host?s.target.host:s.target.guest;
    std::lock_guard guard(primary.lock);
    if(count){
        auto& r=rows[(count-1)%rows.size()];const auto& w=r.watch;
        if(w.scope==scope&&w.owner!=owner&&primary.current.load()==w&&now<=primary.through.load()&&!r.ordinary.frame){
            ++overlapSamples;return;
        }
        if(w.scope==scope&&w.owner==owner&&f.sequence<r.lastWire)return;
        if(w.scope==scope&&w.owner==owner&&w.sourceGeneration==s.ticket.generation&&w.episode==s.action&&w.stage==s.stage&&w.allocation==s.ticket.allocation&&w.entity==entity&&
           w.clip==s.clips[1]&&r.target==s.target){
            if(primary.current.load()!=w||!Bound(w))return;
            r.lastWire=f.sequence;
            if(f.released&&!r.released){r.released=now;r.releaseWire=f.sequence;primary.through.store(now+(finisher_victim::enabled.load()&&!owner?4000:300));}
            else if(!r.released)primary.through.store(now+4000);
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
    auto& r=rows[count++%rows.size()];r={};r.watch=w;r.room={link.hostBoot,link.joinBoot,link.run,link.encounter};
    r.target=s.target;r.entryWire=r.lastWire=f.sequence;
    StartFinisher(w,now+4000);
}
inline std::string Report(){
    decltype(rows) snapshot{};Id end{},overlap{};
    {std::lock_guard guard(primary.lock);snapshot=rows;end=count;overlap=overlapSamples;}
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
