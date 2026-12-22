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
    ::standalone::paired_down::RoleAsset fit{};
    bool operator==(const Watch&)const=default;
};
struct Sample {Id frame{},tick{};Writer writer{};Fact clip{};tw_trace::Pose pose{};};
struct Result {
    Watch watch{};hits::Scope room{};bystander::Target target{};
    Id entryWire{},releaseWire{},released{},lastFrame{},lastWire{};
    unsigned visible{},native{},stream{},core{},unknown{},withClip{};
    Sample first{},last{},ordinary{};
};
inline std::array<Result,64> rows{};
inline Id count{},overlapSamples{};
struct BiteDraw {Watch watch{};Id frame{};};
inline std::atomic<BiteDraw> biteDraw{};
// Only checks registered by this same builder call can share its completion.
// A pooled list address alone never identifies a job. Each check still reads
// its own graph, including its own requested clip and current serial.
struct Receipt {
    Id actor{},serial{},frame{};unsigned lane{},generation{};
    bool Done(const Watch& w,Id at)const{
        return serial&&actor==w.actor&&generation==w.generation&&frame==at&&
            player_draw::NR_CompletedProgram[lane].load()==serial;
    }
};
struct Program {
    Graph graph{};Receipt wound{},grab{};
    bool Finalize(unsigned lane,const Watch& w,Id frame)const{
        if(!lane||!graph.serial)return false;
        auto& done=player_draw::NR_CompletedProgram[lane];
        auto prior=done.load();
        if(prior!=graph.serial&&(graph.contributes!=Fact::Yes||(!wound.Done(w,frame)&&!grab.Done(w,frame))))return false;
        if(!gunshot_draw::ProgramMatches(lane,graph,w.rig,frame,w.bite?&w.fit:nullptr,w.actor))return false;
        if(prior!=graph.serial)done.compare_exchange_strong(prior,graph.serial);
        return done.load()==graph.serial;
    }
};
struct Probe {
    const unsigned char bit;
    explicit Probe(unsigned char value,unsigned fixed=0):bit(value),lane(fixed){}
    std::mutex lock;
    std::atomic<Watch> current{};
    std::atomic<Program> program{};
    std::atomic<Id> through{},coreFrame{},uncertainFrame{};
    std::atomic<unsigned> lane{};
    void Close(){
        current.store({});
        gunshot_draw::runnerFinisher.fetch_and(static_cast<unsigned char>(~bit));
        const auto i=lane.load();
        if(!i)return;
        ++player_draw::NR_ProgramSerial[i];player_draw::NR_ProgramEnd[i]=0;
        if(i!=Lane){
            lane=0;
            player_draw::NR_HumanPrograms.fetch_and(~(1u<<(i-player_draw::FirstDynamicProgram)));
            player_draw::ReleaseProgram(i-player_draw::FirstDynamicProgram);
        }
    }
    void Start(const Watch& w,Id until){
        program.store({});coreFrame=0;uncertainFrame=0;through=until;
        current.store(w);gunshot_draw::runnerFinisher.fetch_or(bit);
    }
};
inline Probe primary{1,Lane},bite{2};
// Keep recording controllers after a refusal, but never retry that draw.
inline std::atomic<Id> refused[2]{};
inline bool Refused(const Watch& w){return w.grabRecord&&w.grabRecord<=refused[w.owner].load();}
inline void CancelGrab(const grab_record::Watch& grab){
    auto& last=refused[grab.owner];
    auto old=last.load();
    while(old<grab.record&&!last.compare_exchange_weak(old,grab.record)){}
    std::unique_lock guard(primary.lock,std::try_to_lock);
    if(guard&&Refused(primary.current.load()))primary.Close();
}
inline bool Bound(const Watch& w){
    Id rig{},ac{};
    return w.scope&&w.scope==enemies::scopeVersion.load()&&enemies::worldActive.load()&&
        Current({w.actor,w.handle,w.generation},w.entity)&&mem::Read(w.actor+0x1c0,rig)&&rig==w.rig&&
        mem::Read(w.actor+0x1b8,ac)&&ac==w.control;
}
// Reuse only the idle completion probe. A real finisher always has priority.
// No draw is credited from a selected clip, a phase reading or an incomplete job.
inline void ArmGrab(const grab_record::Watch& grab){
    if(!grab.record||grab_record::drawn[grab.owner].load()==grab.record)return;
    std::unique_lock guard(primary.lock,std::try_to_lock);
    if(!guard||grab.record<=refused[grab.owner].load())return;
    const auto prior=primary.current.load();
    const auto now=GetTickCount64();
    if(now<grab.began||now-grab.began>3000)return;
    if(prior.scope&&!Refused(prior)&&prior.scope==grab.scope&&now<=primary.through.load()&&
       (!prior.grabRecord||prior.grabRecord==grab.record||
        grab_record::journal.Current(prior.owner).record==prior.grabRecord))return;
    Watch w{};w.scope=grab.scope;w.owner=grab.owner;w.grabRecord=grab.record;
    w.actor=grab.bodies[1];w.entity=grab.actors[1].id;w.generation=grab.actors[1].generation;w.clip=grab.clips[1];
    if(!mem::Read(w.actor+0x80,w.handle)||!mem::Read(w.actor+0x1b8,w.control)||!w.control||
       !mem::Read(w.actor+0x1c0,w.rig)||!w.rig||!Bound(w))return;
    primary.Close();primary.Start(w,grab.began+3000);
    if(Refused(w))primary.Close();
}
// A grab never takes this lock or this completion slot. A real finisher can
// cancel both observers, and blocks new requests until its own window ends.
inline bool ObserveBite(const Watch& w,Id until){
    std::unique_lock guard(bite.lock,std::try_to_lock);
    if(!guard||!w.bite||!w.fit||w.fit.controller!=w.control||w.fit.name!=w.clip||w.grabRecord||!Bound(w))return false;
    const auto now=GetTickCount64();
    const auto other=primary.current.load();
    if(other.scope==w.scope&&!other.grabRecord&&now<=primary.through.load())return false;
    if(bite.current.load().scope){
        if(now<=bite.through.load()&&bite.current.load().scope==w.scope)return false;
        bite.Close();
    }
    biteDraw.store({});bite.Start(w,until);
    return true;
}
inline void EndBite(const Watch& w){
    std::unique_lock guard(bite.lock,std::try_to_lock);
    if(guard&&w.bite&&bite.current.load()==w)bite.Close();
}
inline void StartFinisher(const Watch& w,Id until){
    std::lock_guard guard(bite.lock);
    if(bite.current.load().scope)bite.Close();
    primary.Close();primary.Start(w,until);
}
inline void Built(Probe& slot,Id control,Id ctx,Id list,Id result,bool peer,Receipt wound,Receipt& grab){
    const auto w=slot.current.load();
    if(!w.scope)return;
    auto lane=slot.lane.load();
    Id base{};unsigned n{};
    if(lane&&result&&mem::Read(list,base)&&base&&mem::Read(list+12,n)&&n>=2){
        Id reused=base+4ull*(n-2);player_draw::NR_ProgramEnd[lane].compare_exchange_strong(reused,0);
    }
    if(control!=w.control||Refused(w)||!Bound(w)||GetTickCount64()>slot.through.load())return;
    // A dynamic slot may be returned to a human job while a builder runs.
    std::unique_lock guard(slot.lock,std::defer_lock);
    if(w.bite&&(!guard.try_lock()||w!=slot.current.load()||lane!=slot.lane.load()))return;
    // Claim on the first matching build. A full pool can retry on the next
    // build without losing the one registration or extending its deadline.
    if(!lane){
        auto available=~player_draw::claimedPrograms.load();
        while(available){
            const unsigned i=std::bit_width(available)-1;
            available^=1u<<i;
            if(!player_draw::ClaimProgram(i))continue;
            slot.lane=lane=player_draw::FirstDynamicProgram+i;
            player_draw::NR_HumanPrograms.fetch_or(1u<<i);
            break;
        }
        if(!lane)return;
    }
    const auto serial=player_draw::NR_ProgramSerial[lane].fetch_add(1)+1;
    player_draw::NR_ProgramEnd[lane].store(0);
    gunshot_draw::Watch actor{};actor.actor=w.actor;actor.clip=w.clip;
    const auto frame=RenderFrame();Id end{};
    auto g=gunshot_draw::ReadGraph(actor,frame,ctx,list,result,peer,end,nullptr,w.bite?&w.fit:nullptr);
    if(end&&frame==RenderFrame()&&w==slot.current.load()&&Bound(w)&&serial==player_draw::NR_ProgramSerial[lane].load()){
        g.serial=serial;slot.program.store({g,wound,grab});player_draw::NR_ProgramEnd[lane].store(end);
        if(w.grabRecord)grab={w.actor,serial,frame,lane,w.generation};
    }
}
inline void Core(Probe& slot,const enemy_animation::Map& m,gunshot_draw::CoreWrite stage){
    const auto w=slot.current.load();
    if(!w.scope||m.actor!=w.actor||m.scope!=w.scope||m.generation!=w.generation||m.handle!=w.handle)return;
    if(stage==gunshot_draw::CoreWrite::Applied)slot.coreFrame.store(RenderFrame());
    if(stage==gunshot_draw::CoreWrite::Unverified)slot.uncertainFrame.store(RenderFrame());
}
inline void Post(Probe& slot,mem::Handle h,Id now){
    const auto w=slot.current.load();if(!w.scope)return;
    if(Refused(w)||now>slot.through.load()){
        std::unique_lock guard(slot.lock,std::try_to_lock);if(guard&&slot.current.load()==w&&(Refused(w)||now>slot.through.load()))slot.Close();
        return;
    }
    if(h.slot!=w.handle||h.generation!=w.generation||!Bound(w))return;
    Id model{};const auto frame=RenderFrame();const auto vis=QueryVisibility(w.actor,model);
    Sample sample{frame,now};
    if(!frame||!vis.known||!vis.visible||!(vis.mask&vis.views)||vis.frame!=static_cast<std::int64_t>(frame)||
       !animation::TraceSkeleton(w.actor,sample.pose))return;
    std::unique_lock guard(slot.lock,std::try_to_lock);
    if(!guard||slot.current.load()!=w||!Bound(w)||frame!=RenderFrame())return;
    const auto job=slot.program.load();const auto& g=job.graph;
    if(slot.coreFrame.load()==frame)sample.writer=Writer::Core;
    else if(slot.uncertainFrame.load()!=frame&&job.Finalize(slot.lane.load(),w,frame)){
        sample.writer=g.writer;sample.clip=g.contributes;
    }
    if(!Bound(w)||frame!=RenderFrame())return;
    if(w.grabRecord){
        const auto grab=grab_record::journal.Current(w.owner);
        if(Refused(w)||grab.record!=w.grabRecord){slot.Close();return;}
        if(sample.clip==Fact::Yes){
            grab_record::Event e{"first contributing victim draw",sample.writer==Writer::Native?"native":"peer",now};
            e.render=frame;e.role=1;e.clip=1;e.value=w.clip;
            grab_record::journal.Note(grab,e);
            grab_record::drawn[w.owner]=w.grabRecord;
            slot.Close();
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

inline void Built(Id control,Id ctx,Id list,Id result,bool peer,Receipt wound={}){
    Receipt grab{};
    for(auto* s:{&primary,&bite})Built(*s,control,ctx,list,result,peer,wound,grab);
}
inline void Core(const enemy_animation::Map& m,gunshot_draw::CoreWrite stage){
    for(auto* s:{&primary,&bite})Core(*s,m,stage);
}
inline void Post(mem::Handle h,Id now){
    for(auto* s:{&primary,&bite})Post(*s,h,now);
}
}
