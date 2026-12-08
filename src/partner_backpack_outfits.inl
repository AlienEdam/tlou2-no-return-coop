// Included in partner_backpack::evidence. A later outfit or a successful reverse
// direction must not overwrite the evidence for a failed opening.
using ProbePoint=std::array<float,3>;
enum class FrameMark : unsigned {Sample,PoseJob,Skinned,PhaseRead,PhaseAdvanced,Evaluated,Count};
struct FrameReading {unsigned flags{};float phase{-1},motion{-1};};
struct SkinReads {
    std::uint64_t firstFrame{},lastFrame{};
    unsigned outsideFrameWindow{};
    std::array<FrameReading,24> frames{};
    unsigned matched{},planned{},completed{};
    ProbePoint first{},last{};
};
struct ProbePair {
    std::uint64_t start{},end{},clip{},joint{};
    unsigned rig{},hierarchy{},jointIndex{},startBodyClip{},endBodyClip{};
    unsigned actorGeneration{},propGeneration{};
    float startPhase{-1},endPhase{-1},travel{},requestedPhase{};
    ProbePoint before{},after{};
    SkinReads skin{};
};
struct OutfitKey {
    std::uint64_t outfit{},bag{};
    bool physical{};
    bool operator==(const OutfitKey&)const=default;
};
struct OutfitRow {
    OutfitKey key{};
    std::array<std::uint64_t,gateNames.size()> counts{};
    Event last{},firstWrongLook{};
    Gate lastGate{Gate::Count};
    unsigned comparisons{},phaseUnavailable{},phaseZeroBoth{},phaseAdvanced{},phaseStatic{},phaseRegressed{};
    ProbePair firstStationary{},lastPair{},lastMoved{};
    std::array<std::uint64_t,unsigned(FrameMark::Count)> frameCounts{},latestFrame{};
    float maxLidMotion{};
    std::uint64_t fallbackOwnerSpanUs{},coveredFrames{},lastCoveredFrame{},probeWindows{},frameOverflows{};
    std::uint64_t holdingDraws{},physicalFloors{},observerFloors{},paired{};
    float worstSquared{};
    ProbePoint worstOwner{},worstObserver{};
};
class OutfitHistory {
    static constexpr unsigned capacity=64;
    std::mutex lock_;
    std::array<OutfitRow,capacity> rows_{};
    unsigned used_{};
    std::uint64_t overflow_{};
    OutfitRow* Find(OutfitKey key){
        for(unsigned i=0;i<used_;++i)if(rows_[i].key==key)return &rows_[i];
        if(used_==capacity){++overflow_;return nullptr;}
        auto& row=rows_[used_++];row.key=key;return &row;
    }
    static void Point(std::ostream& out,const ProbePoint& p){out<<'['<<p[0]<<','<<p[1]<<','<<p[2]<<']';}
    static void Phase(std::ostream& out,float v){if(v>=0)out<<v;else out<<"null";}
    static void Pair(std::ostream& out,const ProbePair& p){
        if(!p.end){out<<"null";return;}
        out<<"{\"startMs\":"<<p.start<<",\"endMs\":"<<p.end<<",\"propClipSid\":"<<p.clip
           <<",\"jointSid\":"<<p.joint<<",\"rig\":"<<p.rig<<",\"hierarchy\":"<<p.hierarchy
           <<",\"jointIndex\":"<<p.jointIndex<<",\"actorGeneration\":"<<p.actorGeneration
           <<",\"propGeneration\":"<<p.propGeneration<<",\"startBodyClip\":"<<p.startBodyClip<<",\"endBodyClip\":"<<p.endBodyClip
           <<",\"requestedIntroPhase\":"<<p.requestedPhase<<",\"nativePhaseBefore\":";Phase(out,p.startPhase);out<<",\"nativePhaseAfter\":";Phase(out,p.endPhase);
        out<<",\"jointBeforeM\":";Point(out,p.before);out<<",\"jointAfterM\":";Point(out,p.after);
        out<<",\"jointTravelL1M\":"<<p.travel<<",\"matchedSkinCalls\":"<<p.skin.matched
           <<",\"jointSkinPlans\":"<<p.skin.planned<<",\"completedJointSkins\":"<<p.skin.completed<<",\"firstSkinModelM\":";
        if(p.skin.completed)Point(out,p.skin.first);else out<<"null";out<<",\"lastSkinModelM\":";
        if(p.skin.completed)Point(out,p.skin.last);else out<<"null";
        out<<",\"firstFrame\":"<<p.skin.firstFrame<<",\"lastFrame\":"<<p.skin.lastFrame
           <<",\"frameWindowOverflow\":"<<p.skin.outsideFrameWindow<<",\"frames\":[";
        for(unsigned i=0;p.skin.firstFrame&&i<p.skin.frames.size()&&p.skin.firstFrame+i<=p.skin.lastFrame;++i){
            if(i)out<<',';const auto& f=p.skin.frames[i];
            out<<"{\"frame\":"<<p.skin.firstFrame+i<<",\"sampled\":"<<bool(f.flags&1)
               <<",\"poseJobCompleted\":"<<bool(f.flags&2)<<",\"jointSkinCompleted\":"<<bool(f.flags&4)
               <<",\"evaluationObserved\":"<<bool(f.flags&(1u<<unsigned(FrameMark::Evaluated)))
               <<",\"nativePhase\":";Phase(out,f.phase);out<<",\"lidMotionL1M\":";Phase(out,f.motion);out<<'}';
        }
        out<<"]}";
    }
public:
    void GateHit(Gate gate,const Event& e){
        if(!e.art&&!e.outfit)return;
        const bool physical=gate==Gate::OwnerBinding||gate==Gate::OwnerClipMissing||gate==Gate::OwnerClip;
        std::lock_guard guard(lock_);
        if(auto* r=Find({e.outfit,e.art,physical})){
            ++r->counts[unsigned(gate)];r->last=e;r->lastGate=gate;
            if(gate==Gate::WrongLook&&!r->firstWrongLook.tick)r->firstWrongLook=e;
        }
    }
    void Compare(const Event& e,const ProbePair& p,bool moved){
        std::lock_guard guard(lock_);auto* r=Find({e.outfit,e.art,false});if(!r)return;
        ++r->comparisons;r->lastPair=p;r->maxLidMotion=(std::max)(r->maxLidMotion,p.travel);
        if(moved)r->lastMoved=p;
        else if(!r->firstStationary.end)r->firstStationary=p;
        if(p.startPhase<0||p.endPhase<0)++r->phaseUnavailable;
        else if(p.startPhase==0&&p.endPhase==0)++r->phaseZeroBoth;
        else if(p.endPhase>p.startPhase)++r->phaseAdvanced;
        else if(p.endPhase<p.startPhase)++r->phaseRegressed;
        else ++r->phaseStatic;
    }
    void Frame(const Event& event,std::uint64_t frame,FrameMark mark,float motion=-1){
        if(!frame)return;
        std::lock_guard guard(lock_);auto* r=Find({event.outfit,event.art,false});if(!r)return;
        const auto n=unsigned(mark);
        if(frame>r->latestFrame[n]){++r->frameCounts[n];r->latestFrame[n]=frame;}
        if(motion>=0)r->maxLidMotion=(std::max)(r->maxLidMotion,motion);
    }
    void Window(const Event& event,const SkinReads& s){
        if(!s.firstFrame||s.lastFrame<s.firstFrame)return;
        std::lock_guard guard(lock_);auto* r=Find({event.outfit,event.art,false});if(!r)return;
        ++r->probeWindows;if(s.outsideFrameWindow)++r->frameOverflows;
        const auto first=(std::max)(s.firstFrame,r->lastCoveredFrame+1);
        if(first<=s.lastFrame)r->coveredFrames+=s.lastFrame-first+1;
        r->lastCoveredFrame=(std::max)(r->lastCoveredFrame,s.lastFrame);
    }
    void FallbackSpan(const Event& event,std::uint64_t span){
        std::lock_guard guard(lock_);
        if(auto* r=Find({event.outfit,event.art,false}))r->fallbackOwnerSpanUs=span;
    }
    void Draw(OutfitKey key,const ProbePoint& seen,bool floor,const ProbePoint* expected,bool ownerFloor){
        std::lock_guard guard(lock_);auto* r=Find(key);if(!r)return;
        ++r->holdingDraws;
        if(key.physical){if(floor)++r->physicalFloors;return;}
        if(floor)++r->observerFloors;
        if(!expected)return;
        if(ownerFloor)++r->physicalFloors;
        float squared=0;
        for(unsigned i=0;i<3;++i){const float delta=seen[i]-(*expected)[i];squared+=delta*delta;}
        if(!r->paired||squared>r->worstSquared){r->worstSquared=squared;r->worstOwner=*expected;r->worstObserver=seen;}
        ++r->paired;
    }
    void Write(std::ostream& out){
        // Copy one row at a time. Render and VM threads never wait for JSON formatting.
        unsigned count;std::uint64_t overflow;
        {std::lock_guard guard(lock_);count=used_;overflow=overflow_;}
        out<<"{\"overflow\":"<<overflow<<",\"rows\":[";
        for(unsigned i=0;i<count;++i){
            OutfitRow r;{std::lock_guard guard(lock_);r=rows_[i];}
            if(i)out<<',';
            out<<"{\"outfit\":"<<r.key.outfit<<",\"bagLook\":"<<r.key.bag<<",\"physical\":"<<(r.key.physical?"true":"false")
               <<",\"lastGate\":";
            if(r.lastGate==Gate::Count)out<<"null";else out<<'"'<<gateNames[unsigned(r.lastGate)]<<'"';
            out<<",\"firstWrongBoundBagLook\":"<<r.firstWrongLook.boundArt
               <<",\"firstWrongLookMs\":"<<r.firstWrongLook.tick<<",\"lastBoundBagLook\":"<<r.last.boundArt<<",\"lastMs\":"<<r.last.tick<<",\"lastBinding\":"<<r.last.binding
               <<",\"lastActorGeneration\":"<<r.last.actorGeneration<<",\"lastPropGeneration\":"<<r.last.propGeneration<<",\"gates\":{";
            bool first=true;
            for(unsigned g=0;g<r.counts.size();++g)if(r.counts[g]){
                if(!first)out<<',';first=false;out<<'"'<<gateNames[g]<<"\":"<<r.counts[g];
            }
            out<<"},\"probeWindows\":"<<r.probeWindows<<",\"probeFramesInWindows\":"<<r.coveredFrames
               <<",\"truncatedFrameWindows\":"<<r.frameOverflows<<",\"probeFramesObserved\":"<<r.frameCounts[unsigned(FrameMark::Sample)]
               <<",\"probeFramesEvaluated\":"<<r.frameCounts[unsigned(FrameMark::Evaluated)]
               <<",\"probePoseJobFrames\":"<<r.frameCounts[unsigned(FrameMark::PoseJob)]
               <<",\"probeFramesSkinned\":"<<r.frameCounts[unsigned(FrameMark::Skinned)]
               <<",\"probePhaseReadFrames\":"<<r.frameCounts[unsigned(FrameMark::PhaseRead)]
               <<",\"probePhaseAdvancedFrames\":"<<r.frameCounts[unsigned(FrameMark::PhaseAdvanced)]
               <<",\"maximumLidMotionL1M\":"<<r.maxLidMotion<<",\"fallbackReveals\":"<<r.counts[unsigned(Gate::RevealFallback)]
               <<",\"proofReveals\":"<<r.counts[unsigned(Gate::RevealProof)]<<",\"lastFallbackOwnerSpanUs\":"<<r.fallbackOwnerSpanUs
               <<",\"comparisons\":"<<r.comparisons<<",\"phaseUnavailable\":"<<r.phaseUnavailable
               <<",\"phaseZeroBoth\":"<<r.phaseZeroBoth<<",\"phaseAdvanced\":"<<r.phaseAdvanced
               <<",\"phaseStatic\":"<<r.phaseStatic<<",\"phaseRegressed\":"<<r.phaseRegressed<<",\"firstStationary\":";
            Pair(out,r.firstStationary);out<<",\"lastComparison\":";Pair(out,r.lastPair);
            out<<",\"lastMovingComparison\":";Pair(out,r.lastMoved);
            out<<",\"holdingDraws\":"<<r.holdingDraws<<",\"ownerFloors\":"<<r.physicalFloors
               <<",\"observerFloors\":"<<r.observerFloors<<",\"pairedHolding\":"<<r.paired<<",\"worstOwnerRelativeM\":";
            if(r.paired)Point(out,r.worstOwner);else out<<"null";out<<",\"worstObserverRelativeM\":";
            if(r.paired)Point(out,r.worstObserver);else out<<"null";out<<'}';
        }
        out<<"]}";
    }
};
inline OutfitHistory outfits;
