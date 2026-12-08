struct LidSample {
    MeshView mesh{};
    std::uint64_t joint{};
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
    bool ready{};float phase{};LidSample lid{};
    std::uint64_t playing{};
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
        if(v.rig!=0x1a01b39eu||v.hierarchy!=0xfc9a47cau||!drawing::NamedIndex(v,packTop,index))return false;
        sample.joint=packTop;
        if(mem::Read(v.rows+48ull*index+32,sample.position)&&backpack_track::Bounded(sample.position,8)&&MeshOf(bag)==v){
            evidence::Note(evidence::Gate::PanelRead,PlayEvent(request));
            return true;
        }
        evidence::Note(evidence::Gate::LidRead,PlayEvent(request));
        return false;
    }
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
    if(!r.sample.clip||r.sample.clip>Clips.size())return false;
    if(!SameInstance(state.bag,r.bag)||state.binding!=r.binding||now<state.last||now-state.last>220){
        evidence::Note(evidence::Gate::LayerReset,PlayEvent(r));
        state={};state.bag=r.bag;state.binding=r.binding;
    }
    state.last=now;const auto& clip=Clips[r.sample.clip-1];
    if(!state.ready){
        if(state.probe&&now-state.probe<66)return false;
        if(state.probe){
            LidSample current{};
            if(!lid(current)){state.probe=0;return false;}
            if(current.SameJoint(state.lid)){
                const auto& a=state.lid.position;const auto& b=current.position;
                const float moved=std::abs(b[0]-a[0])+std::abs(b[1]-a[1])+std::abs(b[2]-a[2]);
                const auto event=PlayEvent(r,state.playing,moved);
                evidence::Note(moved>.003f?evidence::Gate::LidMoved:evidence::Gate::LidStationary,event);
                if(moved>.003f){
                    if(current.joint==packTop)evidence::Note(evidence::Gate::PanelMoved,event);
                    state.ready=true;++measure::proofs;
                }
            }else evidence::Note(evidence::Gate::ProbeRigChanged,PlayEvent(r,state.playing));
        }
        if(!state.ready){
            // Twelve Weeks proves that a hidden prop accepts animation with the
            // take-off clip at half phase, then checks the same opening joint for movement.
            const auto index=unsigned(r.sample.clip-1);
            const auto probeClip=Clips[index/BankSize*BankSize+IntroSlot(index)].prop;
            if(!play(probeClip,.5f,0.f)){evidence::Note(evidence::Gate::ProbeRefused,PlayEvent(r,probeClip));return false;}
            evidence::Note(evidence::Gate::ProbeStarted,PlayEvent(r,state.playing));
            state.probe=lid(state.lid)?now:0;return false;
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
    if(DriveClip(state,r,now,play,lid)&&live())
        clipProof.store({r.bag.owner,r.bag.propHandle,r.binding,now+180,r.sample.clip});
}
