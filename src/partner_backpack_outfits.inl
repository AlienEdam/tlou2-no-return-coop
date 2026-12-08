// Included in partner_backpack::evidence. A later outfit or a successful reverse
// direction must not overwrite the evidence for a failed opening.
using ProbePoint=std::array<float,3>;
struct SkinReads {
    unsigned matched{},planned{},completed{};
    ProbePoint first{},last{};
};
struct ProbePair {
    std::uint64_t start{},end{},clip{},joint{};
    unsigned rig{},hierarchy{},jointIndex{},startBodyClip{},endBodyClip{};
    unsigned actorGeneration{},propGeneration{};
    float startPhase{-1},endPhase{-1},travel{};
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
    ProbePair firstStationary{},lastPair{};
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
           <<",\"nativePhaseBefore\":";Phase(out,p.startPhase);out<<",\"nativePhaseAfter\":";Phase(out,p.endPhase);
        out<<",\"jointBeforeM\":";Point(out,p.before);out<<",\"jointAfterM\":";Point(out,p.after);
        out<<",\"jointTravelL1M\":"<<p.travel<<",\"matchedSkinCalls\":"<<p.skin.matched
           <<",\"jointSkinPlans\":"<<p.skin.planned<<",\"completedJointSkins\":"<<p.skin.completed<<",\"firstSkinModelM\":";
        if(p.skin.completed)Point(out,p.skin.first);else out<<"null";out<<",\"lastSkinModelM\":";
        if(p.skin.completed)Point(out,p.skin.last);else out<<"null";out<<'}';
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
        ++r->comparisons;r->lastPair=p;
        if(!moved&&!r->firstStationary.end)r->firstStationary=p;
        if(p.startPhase<0||p.endPhase<0)++r->phaseUnavailable;
        else if(p.startPhase==0&&p.endPhase==0)++r->phaseZeroBoth;
        else if(p.endPhase>p.startPhase)++r->phaseAdvanced;
        else if(p.endPhase<p.startPhase)++r->phaseRegressed;
        else ++r->phaseStatic;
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
            out<<"},\"comparisons\":"<<r.comparisons<<",\"phaseUnavailable\":"<<r.phaseUnavailable
               <<",\"phaseZeroBoth\":"<<r.phaseZeroBoth<<",\"phaseAdvanced\":"<<r.phaseAdvanced
               <<",\"phaseStatic\":"<<r.phaseStatic<<",\"phaseRegressed\":"<<r.phaseRegressed<<",\"firstStationary\":";
            Pair(out,r.firstStationary);out<<",\"lastComparison\":";Pair(out,r.lastPair);
            out<<",\"holdingDraws\":"<<r.holdingDraws<<",\"ownerFloors\":"<<r.physicalFloors
               <<",\"observerFloors\":"<<r.observerFloors<<",\"pairedHolding\":"<<r.paired<<",\"worstOwnerRelativeM\":";
            if(r.paired)Point(out,r.worstOwner);else out<<"null";out<<",\"worstObserverRelativeM\":";
            if(r.paired)Point(out,r.worstObserver);else out<<"null";out<<'}';
        }
        out<<"]}";
    }
};
inline OutfitHistory outfits;
