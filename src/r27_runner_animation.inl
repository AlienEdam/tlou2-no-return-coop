// Included inside enemy_animation after the mapped rig and world-cache helpers.
inline bool AnimatedRoot(Slot& slot,const Map& m,std::uintptr_t handle,Clock now,r97_roots::Pose& out){
    if(!worldJoint||!StillMapped(m,handle)||!Bind(m,slot.layout,now))return false;
    const auto& b=slot.layout;const auto joint=b.rootIndex;
    if(joint>=b.rig.core||!(b.jointNames[joint]&enemy_retarget::RootBit))return false;
    const auto expected=b.worlds+joint*sizeof(p::NativePose);
    p::NativePose world{};std::uint64_t mask{};
    __try{
        if(reinterpret_cast<std::uintptr_t>(worldJoint(reinterpret_cast<void*>(b.instance+0x40),joint))!=expected)return false;
    }__except(NR_FREEZE_FILTER(165, EXCEPTION_EXECUTE_HANDLER)){return false;}
    if(!nr_enemy::Read(b.worldMask+(joint/64)*8,mask)||!(mask&(1ULL<<(joint%64)))||
       !nr_enemy::Read(expected,world)||!p::Finite(world)||!StillMapped(m,handle))return false;
    out=pair_alignment::FromNative(world.position,world.rotation);return true;
}
inline bool HostDefensePlayer(const r97_melee::VisualPhase& phase){
    namespace mem=native_join::native;
    const auto seat=mem::Seat(1);const auto player=mem::Resolve(seat);std::uint64_t id{};
    return phase.host&&player&&player==phase.playerActor&&seat.generation==phase.playerGeneration&&
        mem::Read(player+0xc0,id)&&id==phase.playerId&&seat==mem::Seat(1)&&player==mem::Resolve(seat);
}
inline void CaptureAnimatedAttack(Slot& slot,unsigned index,const Map& m,std::uintptr_t handle,Clock now){
    auto& window=hostDefense[index];
    if(!sampleAttackRoot||!window.MayOwn(m.actor))return;
    r97_melee::VisualPhase phase{},current{};
    if(!window.TryRead(true,m.scope,now,phase)||phase.enemyActor!=m.actor||phase.enemyGeneration!=m.generation||
       phase.spawner!=m.spawner||phase.ordinal!=m.occurrence||phase.hostId!=m.id||phase.guestId!=m.peerId||
       !HostDefensePlayer(phase))return;
    const auto us=static_cast<std::uint32_t>(Micros());p::NativePose body{};r97_roots::Pose joint{},relative{};
    if(!ReadRoot(m.actor,body)||!AnimatedRoot(slot,m,handle,now,joint)||
       !pair_alignment::Relative(pair_alignment::FromNative(body.position,body.rotation),joint,relative)||
       !pair_alignment::Valid(relative)||!HostDefensePlayer(phase)||!window.TryRead(true,m.scope,now,current)||current!=phase)return;
    sampleAttackRoot(m,body,phase,relative,now,us);
    if(runner_trace::Runner(m.id)&&now>=slot.defense.traceAt&&now-slot.defense.traceAt>=30&&
       runner_trace::Push(runner_trace::Kind::RunnerMotion,16,m.spawner,phase.episode,us,
           {body.position[0],body.position[1],body.position[2],joint.position[0],joint.position[1],joint.position[2],0.f,1.f}))
        slot.defense.traceAt=now;
}
inline void RememberJointCorrection(DefenseRun& d,const r97_roots::Pose& local,const r97_roots::Pose& wanted,Clock now){
    for(unsigned i=0;i<3;++i)d.jointShift[i]=wanted.position[i]-local.position[i];
    const auto q=player_math::BlendRotation(local.rotation,local.rotation,0);
    d.jointTurn=player_math::Multiply(wanted.rotation,{-q[0],-q[1],-q[2],q[3]});d.authoredAt=now;
}
inline bool RecoverJoint(const DefenseRun& d,const r97_roots::Pose& local,Clock now,r97_roots::Pose& wanted){
    if(!d.authoredAt||now<d.authoredAt||now-d.authoredAt>=DefenseReleaseMs)return false;
    const float remaining=1.f-static_cast<float>(now-d.authoredAt)/static_cast<float>(DefenseReleaseMs);
    wanted=local;
    for(unsigned i=0;i<3;++i)wanted.position[i]+=d.jointShift[i]*remaining;
    const auto delta=player_math::BlendRotation({0,0,0,1},d.jointTurn,remaining);
    wanted.rotation=player_math::Multiply(delta,local.rotation);
    return pair_alignment::Valid(wanted);
}
inline bool DrawAttackJoint(Slot& slot,const Map& m,std::uintptr_t handle,const r97_melee::VisualPhase& phase,bool carry,
                            const r97_roots::Pose& physical,std::uint64_t sourceLook,std::uint32_t us,std::uint32_t firstUs,Clock now,
                            r97_roots::Pose& joint,bool& measured){
    // A second post job can run before another root job. Always read the stock joint,
    // never the corrected result left by our own preceding draw.
    if(slot.rootView.actor.load()){
        RestoreRootView(slot,m.actor,m.generation,now);
        if(slot.rootView.actor.load())return false;
    }
    if(!AnimatedRoot(slot,m,handle,now,joint))return false;
    measured=true;
    r97_roots::Pose local{},wanted{},world{};
    if(!pair_alignment::Relative(physical,joint,local)||!pair_alignment::Valid(local))return false;
    const bool authenticated=!carry&&r27_attack_root::At({m.scope,m.spawner,m.occurrence,sourceLook,phase.episode,phase.name,
        phase.hostId,phase.guestId},us,firstUs,now,wanted);
    if(!authenticated&&!RecoverJoint(slot.defense,local,now,wanted))return false;
    if(!pair_alignment::Compose(physical,wanted,world))return false;
    // Express the correction relative to today's actual rendered joint, including any
    // movement already produced by its local clip. Transform the shared renderer once.
    if(!pair_alignment::SamePlayerPose(joint,world)){
        if(!PlaceVictimRoot(slot,m,handle,world,now,&phase,&joint,carry))return false;
        if(!AnimatedRoot(slot,m,handle,now,joint)||!pair_alignment::SamePlayerPose(joint,world)){
            RestoreRootView(slot,m.actor,m.generation,now);measured=AnimatedRoot(slot,m,handle,now,joint);return false;
        }
    }
    if(authenticated)RememberJointCorrection(slot.defense,local,wanted,now);
    return authenticated;
}
