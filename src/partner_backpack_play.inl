struct PropLayer {
    Binding bag{};std::uint64_t binding{},last{},probe{},started{};std::uint8_t clip{};
    bool ready{};float phase{};backpack_track::Point lid{};
    std::uint64_t playing{};
    std::array<std::uint64_t,backpack_track::Clips.size()> resolved{};
};
inline PropLayer layer;
inline bool Lid(const PlayRequest& request,backpack_track::Point& p){
    const auto& bag=request.bag;
    const auto v=MeshOf(bag);unsigned index{};
    if(!v.rows){evidence::Note(evidence::Gate::LidRig,PlayEvent(request));return false;}
    if(!drawing::NamedIndex(v,backpack_track::Sid("lid_a"),index)){
        evidence::Note(evidence::Gate::LidJoint,PlayEvent(request));return false;
    }
    // Model space excludes motion of the character and its prop locator.
    using Getter=const player_math::Matrix*(__fastcall*)(Ptr,unsigned);
    __try{
        const auto matrix=reinterpret_cast<Ptr>(reinterpret_cast<Getter>(mem::game+retail::modelJoint)(v.group+0x40,index));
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
            Point current{};if(!lid(current))return false;
            const float moved=std::abs(current[0]-state.lid[0])+std::abs(current[1]-state.lid[1])+std::abs(current[2]-state.lid[2]);
            evidence::Note(moved>.003f?evidence::Gate::LidMoved:evidence::Gate::LidStationary,PlayEvent(r,state.playing,moved));
            if(moved>.003f){state.ready=true;++measure::proofs;}
        }
        if(!state.ready){
            // Twelve Weeks proves that a hidden prop accepts animation with the
            // take-off clip at half phase, then checks lid_a four frames later.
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
