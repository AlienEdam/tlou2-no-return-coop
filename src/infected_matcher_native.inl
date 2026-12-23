// Included by enemies after the host root implementation.
namespace matcher_native {
using namespace infected_matcher;
using Map=enemy_animation::Map;
using Body=host_root::Body;
using Bytes=std::array<std::uint8_t,0x1e0>;
using Producer=void(__fastcall*)(void*,void*);
inline Producer original{},coverOriginal{};
struct Capture {Id frame{};Intent input{};Clip output{};std::uint32_t drawn{};bool built{},sampled{},cover{};};
struct Actor {
    std::mutex mutex;
    Map body{};
    std::array<Capture,8> captures{};
    Draw feed{};
    Phases phases{};
    ResidentSets resident{};
    Id protectedFrame{};
    void Bind(const Map& value){
        if(body==value)return;
        body=value;captures={};feed={};phases={};resident={};protectedFrame=0;
    }
    Capture& Frame(Id frame){
        auto& c=captures[frame%captures.size()];
        if(c.frame!=frame){c={};c.frame=frame;}
        return c;
    }
};
inline std::array<Actor,enemy_animation::Slots> actors;
template<class T>T Field(const Bytes& bytes,unsigned offset){
    T value{};std::memcpy(&value,bytes.data()+offset,sizeof(value));return value;
}
inline Intent ReadInput(const Bytes& b){
    Intent i{};
    i.desired=Field<std::array<float,4>>(b,0);i.facing=Field<std::array<float,4>>(b,0x20);
    if(b[0x30]>1)return {};
    i.faceValid=b[0x30]!=0;i.set=Field<Id>(b,0x40);i.scale=Field<float>(b,0x1b0);
    Id signature=14695981039346656037ULL;
    const auto add=[&](Id value){for(unsigned j=0;j<8;++j){signature=(signature^static_cast<unsigned char>(value))*1099511628211ULL;value>>=8;}};
    add(Field<Id>(b,0x48));add(Field<Id>(b,0x50));
    for(unsigned k:{0x58u,0x60u,0x68u,0x70u}){
        const auto callback=Field<Id>(b,k);
        if(callback&&(callback<=enemy_animation::game||callback-enemy_animation::game>=0x2a00000))return {};
        add(callback?callback-enemy_animation::game:0);
    }
    const auto count=Field<unsigned>(b,0x1a0);if(count>12)return {};
    add(count);
    for(unsigned k=0;k<count;++k){
        const auto tag=Field<Id>(b,0x110+8*k);const float weight=Field<float>(b,0x170+4*k);
        if(!tag||!std::isfinite(weight))return {};
        add(tag);add(std::bit_cast<unsigned>(weight));
    }
    i.posture=signature;
    return Valid(i)?i:Intent{};
}
inline void Produced(Actor& row,Id frame,const Bytes& raw,std::uint32_t stamp){
    auto& c=row.Frame(frame);c.sampled=true;c.input=ReadInput(raw);c.input.captured=stamp;
    Note(Valid(c.input)?Step::HostIntentsCaptured:Step::HostProducerInvalidIntent);
}
inline void Completed(Actor& row,Id frame,Clip clip,std::uint32_t stamp,bool ordinary){
    auto& c=row.Frame(frame);c.built=true;c.output=ordinary?clip:Clip{};c.drawn=stamp;
    Note(!ordinary?Step::HostBuildNotOrdinary:c.output.gait==Gait::Unknown?Step::HostBuildUnclassified:Step::HostBuildOutputs);
}
// A render can verify the same gait between two ordinary producer callbacks.
// Retain only the actual sample that produced a verified ordinary gait.
inline bool Select(const Actor& row,std::uint32_t stamp,Intent& out,bool allowSelected=false){
    const Capture* latest=nullptr;
    for(const auto& c:row.captures)
        if(c.frame&&c.built&&static_cast<std::int32_t>(stamp-c.drawn)>=0&&(!latest||c.frame>latest->frame))latest=&c;
    const auto fail=[](Step why){Note(why);return false;};
    if(!latest)return fail(Step::HostMotionNoCapture);
    if(!Within(stamp,latest->drawn,CaptureAgeUs))return fail(Step::HostMotionCaptureAge);
    if(latest->cover)return fail(Step::HostMotionProtected);
    for(const auto& c:row.captures){
        if(c.frame>latest->frame&&c.sampled&&Within(stamp,c.input.captured,CaptureAgeUs))
            return fail(Step::HostMotionNoOutput);
    }
    const auto gait=latest->output.gait;
    if(gait==Gait::Unknown||(gait==Gait::Selected&&!allowSelected))return fail(Step::HostMotionNoOutput);
    for(unsigned back=0;back<row.captures.size()&&back<latest->frame;++back){
        const auto frame=latest->frame-back;
        const auto& c=row.captures[frame%row.captures.size()];
        if(c.frame!=frame)continue;
        if(c.cover||(c.built&&(c.output.gait!=gait||
           (gait==Gait::Selected&&c.output.sid!=latest->output.sid))))return fail(Step::HostMotionNoOutput);
        if(!c.sampled)continue;
        if(!Valid(c.input))return fail(Step::HostMotionNoCapture);
        if(!Within(stamp,c.input.captured,CaptureAgeUs))return fail(Step::HostMotionCaptureAge);
        if(static_cast<std::int32_t>(latest->drawn-c.input.captured)<0)return fail(Step::HostMotionNoOutput);
        out=c.input;out.gait=gait;
        if(gait==Gait::Selected){out.selectedClip=latest->output.sid;out.selectedPhase=latest->output.phase;}
        if(back)Note(Step::HostMotionRecoveredCapture);
        return true;
    }
    return fail(Step::HostMotionNoCapture);
}
inline bool Bound(const Map& m){
    return m.handle&&m.actor&&native_join::native::Resolve({m.handle,m.generation,0})==m.actor&&enemy_animation::Family(m.actor)==1;
}
inline bool HostOrdinary(const Map& m,Id now){
    const auto reader=readRootController.load();
    if(!reader||!Bound(m)||!worldActive.load()||!m.peerId||m.scope!=scopeVersion.load()||
       r97_melee::Owns(m.scope,m.id,now)||paired_melee::channel.Protect(m,now)||playback_options::Holds(m.actor,now))return false;
    const auto owner=reader(m.actor,m.id,m.generation);
    return owner.reason==enemy_motion::RootAuthority::AI&&!r97_melee::RecordedInfectedReaction(owner.move)&&
           enemy_death::retail::ReadBound(enemy_animation::game,m.actor,m.id,m.generation)==enemy_death::Life::Alive;
}
template<class Ordinary,class Clock>
inline void PublishAt(std::uintptr_t actor,Clip clip,Ordinary inspect,Clock clock){
    unsigned slot{};Map m{};
    if(!enemy_animation::host.load()||!enemy_animation::Find(actor,0,0,slot,m)||enemy_animation::Family(actor)!=1)return;
    const Id frame=OrdinaryFrame();if(!frame)return;
    const bool ordinary=inspect(m,GetTickCount64());
    auto& row=actors[slot];std::lock_guard lock(row.mutex);row.Bind(m);
    Completed(row,frame,clip,static_cast<unsigned>(clock()),ordinary);
    const auto& capture=row.Frame(frame);
    Draw job{};job.frame=frame;job.scope=m.scope;job.spawner=m.spawner;job.occurrence=m.occurrence;
    job.id=m.id;job.peer=m.peerId;job.generation=m.generation;job.motionSet=capture.input.set;job.posture=capture.input.posture;
    job.reason=!ordinary||capture.cover?Reason::Protected:clip.gait==Gait::Unknown?Reason::Output:Reason::Admitted;
    RecordBuild(true,job,Route::Stock,clip,clip.track);
}
inline void Published(std::uintptr_t actor,Clip clip){PublishAt(actor,clip,&HostOrdinary,&enemy_animation::Micros);}
inline bool ForPacket(const nr_enemy::Sample& s,Id scope,Intent& out,bool allowSelected){
    unsigned index{};Map m{};
    if(s.attack.episode){Note(Step::HostMotionProtected);return false;}
    if(!producerReady.load()||!s.sourceSkeleton||!enemy_animation::host.load()||
       !enemy_animation::Find(0,s.spawner,s.occurrence,index,m)||m.scope!=scope||m.id!=s.sourceId||
       m.peerId!=s.targetId||m.generation!=s.sourceGeneration||m.look!=s.look){
        Note(Step::HostMotionNoBinding);return false;
    }
    auto& row=actors[index];std::lock_guard lock(row.mutex);
    if(row.body!=m){Note(Step::HostMotionNoBinding);return false;}
    return Select(row,s.capturedUs,out,allowSelected);
}
struct Current {Body body{};Map map{};unsigned index{};Endpoint endpoint{};Id firstSequence{};std::uint32_t target{};};
inline bool SelectEndpoint(const History& history,std::uint32_t rootCapture,Id now,Current& c,Draw& d){
    Step miss{};
    const auto p=history.At(rootCapture,now,&miss);
    if(!p){d.step=miss;Note(miss);d.reason=Reason::NoInput;return false;}
    d.sequence=p->sequence;d.captured=p->intent.captured;d.gait=p->intent.gait;d.moving=p->speed>=.6f;
    d.motionSet=p->intent.set;d.posture=p->intent.posture;d.expectedClip=p->intent.selectedClip;d.expectedPhase=p->intent.selectedPhase;
    c.endpoint=*p;c.target=rootCapture;c.firstSequence=history.StartOf(*p);return true;
}
template<class Locate,class Inspect>
inline bool ReceiverAt(std::uintptr_t actor,Current& c,Draw& result,Id localUs,Locate locate,Inspect inspect){
    result.frame=OrdinaryFrame();result.reason=Reason::Identity;
    const auto refused=[&](Step why){result.step=why;Note(why);return false;};
    if(!locate(actor,c.body,c.map)||c.body.human||c.body.dog||!c.map.actor)return refused(Step::GuestBindingNotFound);
    const auto& m=c.map;
    result.id=m.id;result.peer=m.peerId;result.generation=m.generation;result.scope=m.scope;result.spawner=m.spawner;result.occurrence=m.occurrence;
    if(!result.frame||c.body.slot>=actors.size()||!Bound(m))return refused(Step::GuestBindingRetired);
    bool ordinary=false,terminal=false;
    const auto owner=inspect(c.body,m,GetTickCount64(),&ordinary,&terminal);
    if(host_root::Acquired(owner)||owner==host_motion::Owner::Dead||terminal||(!ordinary&&owner==host_motion::Owner::Ordinary)){
        result.reason=Reason::Protected;return false;
    }
    if(owner!=host_motion::Owner::Ordinary||!ordinary)return refused(Step::GuestBindingOwner);
    c.index=c.body.slot;
    nr_enemy::pose::NativePose actual{};
    const bool measured=enemy_animation::ReadRoot(actor,actual);
    // A replay refusal can record zero for its attempted receiver. Check this bound body directly.
    const auto localSkeleton=r97_commands::ReceiverSkeleton(actor);
    auto& state=host_root::slots[c.index];std::lock_guard lock(state.mutex);
    if(state.body!=c.body||state.motionEpoch!=channel.MotionEpoch()||state.matcherMotion!=state.motionEpoch||
       state.matcherSpatial!=state.spatialEpoch)return refused(Step::GuestBindingEpoch);
    if(!state.sourceSkeleton||!localSkeleton||state.sourceSkeleton!=localSkeleton){
        Note(Step::GuestBindingSkeleton);
        return refused(!state.sourceSkeleton?Step::GuestRigSourceMissing:!localSkeleton?Step::GuestRigLocalMissing:Step::GuestRigDifferent);
    }
    if(localSkeleton!=state.receiverSkeleton)Note(Step::GuestRigRecovered);
    const auto& r=state.render;
    if(r.owner!=host_motion::Owner::Ordinary||!r.choice.Ready()||r.frame>result.frame||result.frame-r.frame>1){
        return refused(Step::GuestBindingRender);
    }
    result.epoch=state.spatialEpoch;
    if(measured){
        result.measured=true;
        const std::array<float,3> position{actual.position[0],actual.position[1],actual.position[2]};
        result.error=std::sqrt(nr_enemy::Distance2(position,r.choice.pose.position));
    }
    return SelectEndpoint(state.matcherInputs,r.choice.capture,localUs,c,result);
}
inline bool Receiver(std::uintptr_t actor,Current& c,Draw& result){
    return ReceiverAt(actor,c,result,enemy_animation::Micros(),&host_root::ForActor,
        [&result](const Body& body,const Map& map,Id now,bool* ordinary,bool* terminal){
            return host_root::Inspect(body,map,now,ordinary,terminal,nullptr,&result.timingUnknown);
        });
}
inline void StoreValues(std::uint8_t* bytes,const Intent& state){
    std::memcpy(bytes,state.desired.data(),16);std::memcpy(bytes+0x20,state.facing.data(),16);
    bytes[0x30]=state.faceValid?1:0;std::memcpy(bytes+0x40,&state.set,8);std::memcpy(bytes+0x1b0,&state.scale,4);
}
inline bool WriteValues(std::uint8_t* bytes,const Intent& state,const Intent& prior){
    __try{StoreValues(bytes,state);return true;}
    __except(NR_FREEZE_FILTER(88,EXCEPTION_EXECUTE_HANDLER)){
        __try{StoreValues(bytes,prior);}__except(NR_FREEZE_FILTER(88,EXCEPTION_EXECUTE_HANDLER)){}
        return false;
    }
}
template<class IsCurrent>
inline void Feed(Actor& row,const Current& c,Draw d,std::uint8_t* input,const Intent& local,IsCurrent current){
    const auto& host=c.endpoint.intent;
    std::lock_guard lock(row.mutex);row.Bind(c.map);
    if(row.Frame(d.frame).cover||row.protectedFrame==d.frame){row.feed={};return;}
    d.reason=Reason::Stance;d.matched=row.resident.Allows(host,local,d.epoch);
    if(d.matched){
        constexpr auto writer=root_write::Writer::EnemyMatcherInput;
        d.reason=Reason::Identity;
        if(root_write::Pose(writer,Valid(host),c.map.actor)&&root_write::Current(writer,current(),c.map.actor)){
            d.reason=WriteValues(input,host,local)?Reason::Admitted:Reason::NoProducer;
            if(d.reason!=Reason::Admitted)d.step=Step::GuestFeedWriteFailed;
            Note(d.reason==Reason::Admitted?Step::GuestIntentsApplied:Step::GuestFeedWriteFailed);
        }
    }else{d.step=Step::GuestFeedRejectedStance;Note(d.step);}
    row.feed=d;
}
template<class Resolve,class Clock>
inline void After(std::uintptr_t object,std::uint8_t* input,Resolve resolve,Clock clock){
    if(!enabled.load(std::memory_order_relaxed)||!producerReady.load()||!enemy_animation::nativeCommands.load())return;
    std::uintptr_t table{},actor{};
    if(!input||!nr_enemy::Read(object,table)||table!=enemy_animation::game+0x2bc1860||
       !nr_enemy::Read(object+8,actor)||enemy_animation::Family(actor)!=1){
        Note(enemy_animation::host.load()?Step::HostProducerUnbound:Step::GuestProducerUnbound);return;
    }
    Bytes raw{};
    const bool readable=native_join::native::ReadBytes(reinterpret_cast<std::uintptr_t>(input),raw.data(),raw.size());
    const auto stamp=static_cast<unsigned>(clock());
    // Keep the original stock bytes even when Feed replaces the guest intent.
    struct RecordStock {
        Id object,input;
        ~RecordStock(){limb_record::Produced(object,input);}
    } record{object,readable?reinterpret_cast<Id>(raw.data()):0};
    if(enemy_animation::host.load()){
        unsigned index{};Map m{};
        const auto frame=OrdinaryFrame();
        if(!frame||!enemy_animation::Find(actor,0,0,index,m)||!Bound(m)){Note(Step::HostProducerUnbound);return;}
        auto& row=actors[index];std::lock_guard lock(row.mutex);row.Bind(m);
        Produced(row,frame,readable?raw:Bytes{},stamp);return;
    }
    auto local=readable?ReadInput(raw):Intent{};local.captured=stamp;
    Draw d{};Current c{};
    if(!resolve(actor,c,d)){
        if(c.map.actor&&c.body.slot<actors.size()){
            auto& row=actors[c.body.slot];std::lock_guard lock(row.mutex);
            if(row.body==c.map)row.feed={};
        }
        return;
    }
    Feed(actors[c.index],c,d,input,local,[&]{
        std::uintptr_t liveActor{};
        return Bound(c.map)&&nr_enemy::Read(object+8,liveActor)&&liveActor==actor;
    });
}
template<class Resolve,class Clock>
inline void ObserveProducer(std::uintptr_t context,std::uint8_t* input,std::uintptr_t caller,Resolve resolve,Clock clock){
    const bool host=enemy_animation::host.load(std::memory_order_relaxed);
    Note(host?Step::HostProducerCalls:Step::GuestProducerCalls);
    if(caller==enemy_animation::game+0x1f7f9b3)After(context,input,resolve,clock);
    else Note(host?Step::HostProducerOtherCaller:Step::GuestProducerOtherCaller);
}
inline void __fastcall ProducerHook(void* context,void* input){
    original(context,input);const auto error=GetLastError();
    ObserveProducer(reinterpret_cast<std::uintptr_t>(context),static_cast<std::uint8_t*>(input),reinterpret_cast<std::uintptr_t>(_ReturnAddress()),&Receiver,&enemy_animation::Micros);
    SetLastError(error);
}
// Guest roster slots can exceed the matcher bank. Like ReceiverAt, leave
// those bodies on their existing fallback without touching a matcher row.
inline void GuestCover(unsigned slot,const Map& live,Id frame){
    if(slot>=actors.size())return;
    auto& row=actors[slot];std::lock_guard lock(row.mutex);row.Bind(live);
    row.Frame(frame).cover=true;row.feed={};
}
// The cover/action-pack producer can delegate to the main producer. Its final
// selector and local post own this frame even if the main producer ran first.
inline void __fastcall CoverHook(void* context,void* input){
    coverOriginal(context,input);const auto error=GetLastError();
    std::uintptr_t actor{};unsigned index{};Map map{};
    if(enabled.load(std::memory_order_relaxed)&&producerReady.load()&&
       nr_enemy::Read(reinterpret_cast<std::uintptr_t>(context)+8,actor)&&enemy_animation::Family(actor)==1){
        const auto frame=OrdinaryFrame();
        if(enemy_animation::host.load()&&enemy_animation::Find(actor,0,0,index,map)){
            auto& row=actors[index];std::lock_guard lock(row.mutex);row.Bind(map);
            auto& capture=row.Frame(frame);capture.cover=true;capture.built=true;capture.drawn=static_cast<unsigned>(enemy_animation::Micros());
        }else{
            Body b{};Map live{};
            if(host_root::ForActor(actor,b,live)&&live.actor==actor)GuestCover(b.slot,live,frame);
        }
    }
    SetLastError(error);
}
inline void GuestProtected(unsigned slot,const Map& map){
    if(slot>=actors.size())return;
    auto& row=actors[slot];std::lock_guard lock(row.mutex);row.Bind(map);
    row.feed={};row.phases={};row.protectedFrame=OrdinaryFrame();
}
inline void Protected(std::uintptr_t actor){
    Body b{};Map map{};
    if(!host_root::ForActor(actor,b,map)||!map.actor||b.human||b.dog)return;
    GuestProtected(b.slot,map);
}
inline bool Admit(Actor& row,const Current& c,Draw& d,const Clip* stock){
    const auto& feed=row.feed;
    if(row.body==c.map&&row.protectedFrame==d.frame){d.reason=Reason::Protected;return false;}
    if(row.body==c.map&&row.Frame(d.frame).cover){d.reason=Reason::Stance;return false;}
    // Producer can precede the next render or the next bound-root sequence.
    // Both selections must denote the identical uninterrupted authenticated input.
    if(row.body!=c.map||!feed.frame||feed.frame>d.frame||d.frame-feed.frame>1||feed.epoch!=d.epoch||
       feed.sequence<c.firstSequence||feed.sequence>d.sequence||!Within(c.target,feed.captured,InputAgeUs)){
        d.reason=Reason::NoProducer;d.step=Step::GuestFeedChangedAtDraw;if(!stock)Note(d.step);return false;
    }
    d.matched=feed.matched;d.reason=feed.reason;d.step=feed.step;
    if(d.reason!=Reason::Admitted||!stock)return d.reason==Reason::Admitted;
    const auto& intent=c.endpoint.intent;
    if(d.gait==Gait::Selected&&(stock->sid!=intent.selectedClip||!std::isfinite(stock->phase)||std::abs(stock->phase-intent.selectedPhase)>1.f)){
        d.step=Step::GuestOutputGaitOrPhase;Note(d.step);d.reason=Reason::Output;return false;
    }
    if(!row.phases.Accept(d,*stock)){d.step=Step::GuestOutputGaitOrPhase;Note(d.step);d.reason=Reason::Output;return false;}
    if(feed.frame!=d.frame||feed.sequence!=d.sequence)Note(Step::GuestDrawSameCapture);
    row.resident.Confirm(c.endpoint.intent,d.epoch);return true;
}
template<class Resolve>
inline bool ProbeWith(std::uintptr_t actor,Draw& d,const Clip* stock,Resolve resolve){
    const auto before=d;Current c{};
    if(!resolve(actor,c,d))return false;
    if(stock&&(before.frame!=d.frame||before.epoch!=d.epoch||before.sequence!=d.sequence||
               before.id!=d.id||before.generation!=d.generation)){
        d.reason=Reason::Identity;return false;
    }
    if(!producerReady.load()){d.reason=Reason::Hook;return false;}
    auto& row=actors[c.index];std::lock_guard lock(row.mutex);
    return Admit(row,c,d,stock);
}
inline bool Probe(std::uintptr_t actor,Draw& d,const Clip* stock){return ProbeWith(actor,d,stock,&Receiver);}
// CreateAnimCmds skips registered layers whose +0x20 query returns false.
// Only these retail read-only implementations and their closed callees are admitted.
inline std::uintptr_t predicateImage{};
inline bool Dormant(std::uintptr_t layer,unsigned kind){
    const auto game=predicateImage;
    std::uintptr_t table{},query{};
    if(!game||!nr_enemy::Read(layer,table)||!nr_enemy::Read(table+0x20,query))return false;
    if(kind==1){
        if(table!=game+0x2e595a8||query!=game+0x15f8430)return false;
    }else if(kind==2){
        if(table!=game+0x2e5ab70||query!=game+0x1603ff0)return false;
    }else if(kind==16){
        std::uintptr_t weightMethod{},channelMethod{};
        if(table!=game+0x2e78750||query!=game+0x16b4240||!nr_enemy::Read(table+0x28,weightMethod)||weightMethod!=game+0x16b4210||
           !nr_enemy::Read(table+0x30,channelMethod)||channelMethod!=game+0x15f6c40)return false;
    }else return false;
    using Query=bool(__fastcall*)(std::uintptr_t);
    __try{return !reinterpret_cast<Query>(query)(layer);}
    __except(NR_FREEZE_FILTER(88,EXCEPTION_EXECUTE_HANDLER)){return false;}
}
// Ordinary host/puppet mode does not run the hybrid matcher or write its input.
inline void __fastcall ObserveOnly(void* context,void* input){
    original(context,input);const auto error=GetLastError();
    if(reinterpret_cast<Id>(_ReturnAddress())==limb_record::image+0x1f7f9b3)
        limb_record::Produced(reinterpret_cast<Id>(context),reinterpret_cast<Id>(input));
    SetLastError(error);
}
inline void InstallObserver(std::uintptr_t game){
    if(pin_match::Matches(game,{"ordinary infected matcher producer",0x615e10,40,0x518297c8bd8aa19bULL}))
        limb_record::producerInstalled=MH_CreateHook(reinterpret_cast<void*>(game+0x615e10),
            reinterpret_cast<void*>(&ObserveOnly),reinterpret_cast<void**>(&original))==MH_OK;
}
inline void Install(std::uintptr_t game){
    probe=&Probe;publish=&Published;protectedDraw=&Protected;
    if(pin_match::Matches(game,{"state selects sampler",0x15fa520,112,0x0d05eea6e8326308ULL})&&
       pin_match::Matches(game,{"sampler bank lookup",0x14d0380,48,0x66ac7942c8f2ad5dULL})&&
       pin_match::Matches(game,{"indexed sampler row",0x12a0800,192,0x89fbb8b1ee312ff8ULL})&&
       pin_match::Matches(game,{"plain clip emission",0x166b350,384,0xd14abb4a338b0dcaULL})&&
       pin_match::Matches(game,{"direct motion clip emission",0x1fb8f20,432,0x358df8596d83378dULL})&&
       pin_match::Matches(game,{"cached motion frame",0x1574bc0,64,0x657e756bef3589d0ULL}))
        samplerMethods={game+0x2e6a308,game+0x166b350,game+0x2fbc0a0,game+0x1fb8f20};
    if(pin_match::Matches(game,{"simple layer draw eligibility",0x15f8430,29,0x3d880e4fc5edb2ddULL})&&
       pin_match::Matches(game,{"state layer draw eligibility",0x1603ff0,52,0x44ec9eef16ca517cULL})&&
       pin_match::Matches(game,{"current state track",0x1614ae0,17,0x7f7f71560b8ef10cULL})&&
       pin_match::Matches(game,{"expression layer draw eligibility",0x16b4240,26,0x44ff95512642bfe1ULL})&&
       pin_match::Matches(game,{"expression weight",0x16b4210,45,0x99240d1a5c8d1eefULL})&&
       pin_match::Matches(game,{"expression channel",0x15f6c40,11,0x40371e47eed6a19bULL})){
        predicateImage=game;dormantLayer=&Dormant;
    }
    samplersPinned.store(samplerMethods.plainTable!=0);predicatesPinned.store(predicateImage!=0);
    if(!pin_match::Matches(game,{"ordinary infected matcher producer",0x615e10,40,0x518297c8bd8aa19bULL})||
       !pin_match::Matches(game,{"cover matcher producer",0x1f90b20,40,0x73c75e7b2902ce56ULL}))return;
    if(MH_CreateHook(reinterpret_cast<void*>(game+0x1f90b20),reinterpret_cast<void*>(&CoverHook),
                     reinterpret_cast<void**>(&coverOriginal))!=MH_OK)return;
    producerReady.store(MH_CreateHook(reinterpret_cast<void*>(game+0x615e10),reinterpret_cast<void*>(&ProducerHook),
                                      reinterpret_cast<void**>(&original))==MH_OK);
    limb_record::producerInstalled=producerReady.load();
}
}
