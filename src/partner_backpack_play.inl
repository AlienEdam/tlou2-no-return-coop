struct LidSample {
    MeshView mesh{};
    std::uint64_t joint{};
    unsigned index{};
    float nativePhase{-1};
    backpack_track::Point position{};
    bool SameJoint(const LidSample& other)const{
        return joint==other.joint&&mesh.prop==other.mesh.prop&&mesh.generation==other.mesh.generation&&
            mesh.group==other.mesh.group&&mesh.asset==other.mesh.asset&&mesh.hier==other.mesh.hier&&
            mesh.table==other.mesh.table&&mesh.rig==other.mesh.rig&&mesh.hierarchy==other.mesh.hierarchy;
    }
};
inline constexpr auto packTop=backpack_track::Sid("pack_top_bm");
struct PropLayer {
    Binding bag{};std::uint64_t binding{},last{},probe{},started{};std::uint8_t clip{};
    bool ready{},fallback{};float phase{};LidSample lid{};std::uint64_t sampledFrame{};
    std::uint64_t playing{},skinWindow{};
    unsigned probeBodyClip{};std::uint64_t stationaryIntro{},openingEpoch{};float requestedPhase{};
    std::array<std::uint64_t,backpack_track::Clips.size()> resolved{};
};
inline PropLayer layer;
using LidMatrix=const player_math::Matrix*(__fastcall*)(Ptr,unsigned);
inline bool Lid(const PlayRequest& request,LidSample& sample,
                LidMatrix modelJoint=reinterpret_cast<LidMatrix>(mem::game+retail::modelJoint)){
    const auto& bag=request.bag;
    const auto v=MeshOf(bag);unsigned index{};
    if(!v.rows){evidence::Note(evidence::Gate::LidRig,PlayEvent(request));return false;}
    sample.mesh=v;
    sample.joint=backpack_track::Sid("lid_a");
    if(!drawing::NamedIndex(v,sample.joint,index)){
        evidence::Note(evidence::Gate::LidJoint,PlayEvent(request));
        // Ellie's matching retail skeleton and clip bank animate a top panel.
        // Its parent-relative translation excludes both prop and character motion.
        if(v.rig!=0x1a01b39eu||v.hierarchy!=0xfc9a47cau){
            evidence::Note(evidence::Gate::UnsupportedRig,PlayEvent(request));return false;
        }
        if(!drawing::NamedIndex(v,packTop,index)){evidence::Note(evidence::Gate::PanelAbsent,PlayEvent(request));return false;}
        sample.index=index;
        sample.joint=packTop;
        if(mem::Read(v.rows+48ull*index+32,sample.position)&&backpack_track::Bounded(sample.position,8)&&MeshOf(bag)==v){
            evidence::Note(evidence::Gate::PanelRead,PlayEvent(request));
            return true;
        }
        evidence::Note(evidence::Gate::LidRead,PlayEvent(request));
        return false;
    }
    sample.index=index;
    auto& p=sample.position;
    // Model space excludes motion of the character and its prop locator.
    __try{
        const auto matrix=reinterpret_cast<Ptr>(modelJoint(v.group+0x40,index));
        Ptr models{};
        if(mem::Read(v.group+0xf0,models)&&models&&matrix==models+64ull*index&&
           mem::Read(matrix+48,p)&&backpack_track::Bounded(p,8)&&MeshOf(bag)==v)return true;
    }__except(NR_FREEZE_FILTER(71,EXCEPTION_EXECUTE_HANDLER)){}
    evidence::Note(evidence::Gate::LidRead,PlayEvent(request));return false;
}
template<class Play,class Read> bool DriveClip(PropLayer& state,const PlayRequest& r,std::uint64_t now,Play play,Read lid){
    using namespace backpack_track;
    if(!SameInstance(state.bag,r.bag)||state.binding!=r.binding||state.openingEpoch!=r.openingEpoch||(state.fallback&&!r.revealedWithoutProof)||now<state.last||now-state.last>220){
        evidence::Note(evidence::Gate::LayerReset,PlayEvent(r));
        if(state.skinWindow)probe_skin::End(state.skinWindow);
        state={};state.bag=r.bag;state.binding=r.binding;state.openingEpoch=r.openingEpoch;
    }
    state.last=now;state.fallback=r.revealedWithoutProof;
    if(state.fallback&&state.probe){
        probe_skin::End(state.skinWindow);state.probe=state.skinWindow=0;
    }
    if(!r.sample.clip||r.sample.clip>Clips.size()){evidence::Note(evidence::Gate::ClipIndex,PlayEvent(r));return false;}
    const auto& clip=Clips[r.sample.clip-1];
    if(!state.ready&&!state.fallback){
        const auto frame=probe_skin::Frame();
        if(state.probe){
            const bool due=now-state.probe>=66;
            LidSample current{};bool read=false;float moved=-1;
            if(due||frame!=state.sampledFrame){
                read=lid(current);
                if(read&&current.SameJoint(state.lid)){
                    moved=0;for(unsigned i=0;i<3;++i)moved+=std::abs(current.position[i]-state.lid.position[i]);
                }
                probe_skin::Sample(state.skinWindow,frame,current.nativePhase,moved,moved>=0?&current.position:nullptr);state.sampledFrame=frame;
            }
            if(!due){evidence::Note(evidence::Gate::ProbeDelay,PlayEvent(r,state.playing));return false;}
            const auto skins=probe_skin::End(state.skinWindow);state.skinWindow=0;
            if(!read){
                evidence::Note(evidence::Gate::ProbeFollowupMissing,PlayEvent(r,state.playing));
                state.probe=0;return false;
            }
            if(moved>=0){
                const auto& a=state.lid.position;const auto& b=current.position;
                const auto event=PlayEvent(r,state.playing,moved);
                evidence::ProbePair pair{};
                pair.start=state.probe;pair.end=now;pair.clip=state.playing;pair.joint=current.joint;
                pair.rig=current.mesh.rig;pair.hierarchy=current.mesh.hierarchy;pair.jointIndex=current.index;
                pair.startBodyClip=state.probeBodyClip;pair.endBodyClip=r.sample.clip;
                pair.actorGeneration=r.bag.owner.generation;pair.propGeneration=r.bag.propHandle.generation;
                pair.requestedPhase=state.requestedPhase;pair.startPhase=state.lid.nativePhase;pair.endPhase=current.nativePhase;
                pair.before=a;pair.after=b;pair.travel=moved;pair.skin=skins;
                evidence::outfits.Compare(event,pair,moved>.003f);
                evidence::Note(moved>.003f?evidence::Gate::LidMoved:evidence::Gate::LidStationary,event);
                if(moved>.003f){
                    if(current.joint==packTop)evidence::Note(evidence::Gate::PanelMoved,event);
                    state.ready=true;++measure::proofs;
                }else state.stationaryIntro=Clips[(state.probeBodyClip-1)/BankSize*BankSize+IntroSlot(state.probeBodyClip-1)].prop;
            }else evidence::Note(evidence::Gate::ProbeRigChanged,PlayEvent(r,state.playing));
            state.probe=0;
        }
        if(!state.ready){
            // Twelve Weeks proves that a hidden prop accepts animation with the
            // take-off clip at half phase, then checks the same opening joint for movement.
            const auto index=unsigned(r.sample.clip-1);
            const auto probeClip=Clips[index/BankSize*BankSize+IntroSlot(index)].prop;
            // If this stance just sampled a flat interval, retry at the owner's actual
            // opening phase while there is still a full observation window left.
            const bool aligned=state.stationaryIntro==probeClip&&clip.stage==Stage::Opening&&r.sample.seconds>0&&
                r.sample.phase+0.066f/r.sample.seconds<=1.f;
            state.requestedPhase=aligned?r.sample.phase:.5f;
            if(!play(probeClip,state.requestedPhase,0.f)){evidence::Note(evidence::Gate::ProbeRefused,PlayEvent(r,probeClip));return false;}
            evidence::Note(evidence::Gate::ProbeStarted,PlayEvent(r,state.playing));
            state.lid={};
            if(lid(state.lid)){
                state.probe=now;state.probeBodyClip=r.sample.clip;
                state.skinWindow=probe_skin::Begin(r.bag,state.lid.mesh,state.lid.index,PlayEvent(r,state.playing));
                state.sampledFrame=frame;probe_skin::Sample(state.skinWindow,frame,state.lid.nativePhase,0,&state.lid.position);
                evidence::Note(evidence::Gate::ProbeBaseline,PlayEvent(r,state.playing));
            }else{
                state.probe=0;evidence::Note(evidence::Gate::ProbeBaselineMissing,PlayEvent(r,state.playing));
            }
            return false;
        }
    }
    const auto phase=r.sample.phase;
    const bool wrapped=clip.loop&&state.phase>phase+.5f;
    // Restart on a clip transition, a loop wrap, or a large owner phase
    // correction. An advancing normal layer continues without a frame restart.
    const float duration=r.sample.seconds;
    const float predicted=state.phase+float(now-state.started)/(1000.f*duration);
    if(state.clip!=r.sample.clip||wrapped||std::abs(predicted-phase)>.10f){
        float blend=0;
        if(state.clip&&state.clip!=r.sample.clip)blend=clip.stage==Stage::Opening?.25f:.20f;
        else if(state.clip&&clip.loop&&(wrapped||predicted>=1.f))blend=.15f;
        if(!play(clip.prop,phase,blend)){
            ++measure::clipMisses;evidence::Note(evidence::Gate::LayerRefused,PlayEvent(r,clip.prop));return false;
        }
        evidence::Note(evidence::Gate::LayerStarted,PlayEvent(r,state.playing));
        state.clip=r.sample.clip;state.phase=phase;state.started=now;++measure::clipStarts;
    }
    return true;
}

template<class Play,class Read,class Current>
void ConfirmClip(PropLayer& state,const PlayRequest& r,std::uint64_t now,Play play,Read lid,Current live){
    if(DriveClip(state,r,now,play,lid)&&state.ready&&!state.fallback&&live()){
        clipProof.store({r.bag.owner,r.bag.propHandle,r.binding,now+180,r.sample.clip,r.openingEpoch});
        evidence::Note(evidence::Gate::Proof,PlayEvent(r,state.playing));
    }
}
