// Included by enemies after the host root implementation.
namespace matcher_native {
using namespace infected_matcher;
using Map=enemy_animation::Map;
using Body=host_root::Body;
using Bytes=std::array<std::uint8_t,0x1e0>;
using Producer=void(__fastcall*)(void*,void*);
inline Producer original{},coverOriginal{};
struct Capture {Id frame{};Intent input{};Clip output{};std::uint32_t drawn{};bool built{},cover{};};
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
inline void Published(std::uintptr_t actor,Clip clip){
    unsigned slot{};Map m{};
    if(!enemy_animation::host.load()||!enemy_animation::Find(actor,0,0,slot,m)||enemy_animation::Family(actor)!=1)return;
    const Id frame=OrdinaryFrame();if(!frame)return;
    if(!HostOrdinary(m,GetTickCount64()))clip={};
    auto& row=actors[slot];std::lock_guard lock(row.mutex);row.Bind(m);
    auto& c=row.Frame(frame);c.built=true;c.output=clip;c.drawn=static_cast<unsigned>(enemy_animation::Micros());
}
inline bool ForPacket(const nr_enemy::Sample& s,Id scope,Intent& out){
    unsigned index{};Map m{};
    if(!producerReady.load()||!s.sourceSkeleton||s.attack.episode||!enemy_animation::host.load()||
       !enemy_animation::Find(0,s.spawner,s.occurrence,index,m)||m.scope!=scope||m.id!=s.sourceId||
       m.peerId!=s.targetId||m.generation!=s.sourceGeneration||m.look!=s.look)return false;
    auto& row=actors[index];std::lock_guard lock(row.mutex);
    if(row.body!=m)return false;
    const Capture* best=nullptr;
    for(const auto& c:row.captures){
        if(!c.frame||!c.built||!Within(s.capturedUs,c.drawn,CaptureAgeUs))continue;
        if(!best||c.frame>best->frame)best=&c;
    }
    if(!best||best->cover||!Valid(best->input)||!Within(s.capturedUs,best->input.captured,CaptureAgeUs)||best->output.gait==Gait::Unknown)return false;
    out=best->input;out.gait=best->output.gait;return true;
}
struct Current {Body body{};Map map{};unsigned index{};Endpoint endpoint{};};
inline bool Receiver(std::uintptr_t actor,Current& c,Draw& result){
    result.frame=OrdinaryFrame();result.reason=Reason::Identity;
    if(!host_root::ForActor(actor,c.body,c.map)||c.body.human||!c.map.actor)return false;
    const auto& m=c.map;
    result.id=m.id;result.peer=m.peerId;result.generation=m.generation;result.scope=m.scope;result.spawner=m.spawner;result.occurrence=m.occurrence;
    if(!result.frame||!Bound(m))return false;
    bool ordinary=false,terminal=false;
    const auto owner=host_root::Inspect(c.body,m,GetTickCount64(),&ordinary,&terminal);
    if(host_root::Acquired(owner)||owner==host_motion::Owner::Dead||terminal||(!ordinary&&owner==host_motion::Owner::Ordinary)){
        result.reason=Reason::Protected;return false;
    }
    if(owner!=host_motion::Owner::Ordinary||!ordinary)return false;
    c.index=c.body.slot;
    nr_enemy::pose::NativePose actual{};
    const bool measured=enemy_animation::ReadRoot(actor,actual);
    auto& state=host_root::slots[c.index];std::lock_guard lock(state.mutex);
    if(state.body!=c.body||state.motionEpoch!=channel.MotionEpoch()||state.matcherMotion!=state.motionEpoch||
       state.matcherSpatial!=state.spatialEpoch||!state.sourceSkeleton||state.sourceSkeleton!=state.receiverSkeleton)return false;
    const auto& r=state.render;
    if(r.owner!=host_motion::Owner::Ordinary||!r.choice.Ready()||r.frame>result.frame||result.frame-r.frame>1)return false;
    result.epoch=state.spatialEpoch;
    if(measured){
        result.measured=true;
        const std::array<float,3> position{actual.position[0],actual.position[1],actual.position[2]};
        result.error=std::sqrt(nr_enemy::Distance2(position,r.choice.pose.position));
    }
    const auto p=state.matcherInputs.At(r.choice.capture,enemy_animation::Micros());
    if(!p){result.reason=Reason::NoInput;return false;}
    result.sequence=p->sequence;result.captured=p->intent.captured;result.gait=p->intent.gait;result.moving=p->speed>=.6f;c.endpoint=*p;
    return true;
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
inline void After(std::uintptr_t object,std::uint8_t* input){
    if(!enabled.load(std::memory_order_relaxed)||!producerReady.load()||!enemy_animation::nativeCommands.load())return;
    std::uintptr_t table{},actor{};
    if(!input||!nr_enemy::Read(object,table)||table!=enemy_animation::game+0x2bc1860||
       !nr_enemy::Read(object+8,actor)||enemy_animation::Family(actor)!=1)return;
    Bytes raw{};
    auto local=native_join::native::ReadBytes(reinterpret_cast<std::uintptr_t>(input),raw.data(),raw.size())?ReadInput(raw):Intent{};
    local.captured=static_cast<unsigned>(enemy_animation::Micros());
    if(enemy_animation::host.load()){
        unsigned index{};Map m{};
        if(!enemy_animation::Find(actor,0,0,index,m)||!Bound(m))return;
        const auto frame=OrdinaryFrame();if(!frame)return;
        auto& row=actors[index];std::lock_guard lock(row.mutex);row.Bind(m);row.Frame(frame).input=local;return;
    }
    Draw d{};Current c{};
    if(!Receiver(actor,c,d)){
        if(c.map.actor&&c.body.slot<actors.size()){
            auto& row=actors[c.body.slot];std::lock_guard lock(row.mutex);
            if(row.body==c.map)row.feed={};
        }
        return;
    }
    const auto& host=c.endpoint.intent;
    d.reason=Reason::Stance;
    auto& row=actors[c.index];
    {
        std::lock_guard lock(row.mutex);row.Bind(c.map);
        if(row.Frame(d.frame).cover||row.protectedFrame==d.frame){row.feed={};return;}
        d.matched=row.resident.Allows(host,local,d.epoch);
    }
    if(d.matched){
        constexpr auto writer=root_write::Writer::EnemyMatcherInput;
        std::uintptr_t liveActor{};
        d.reason=Reason::Identity;
        if(root_write::Pose(writer,Valid(host),actor)&&
           root_write::Current(writer,Bound(c.map)&&nr_enemy::Read(object+8,liveActor)&&liveActor==actor,actor)){
            d.reason=WriteValues(input,host,local)?Reason::Admitted:Reason::NoProducer;
        }
    }
    std::lock_guard lock(row.mutex);if(row.body==c.map)row.feed=d;
}
inline void __fastcall ProducerHook(void* context,void* input){
    original(context,input);const auto error=GetLastError();
    if(reinterpret_cast<std::uintptr_t>(_ReturnAddress())==enemy_animation::game+0x1f7f9b3)
        After(reinterpret_cast<std::uintptr_t>(context),static_cast<std::uint8_t*>(input));
    SetLastError(error);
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
            if(host_root::ForActor(actor,b,live)&&live.actor==actor){
                auto& row=actors[b.slot];std::lock_guard lock(row.mutex);row.Bind(live);
                row.Frame(frame).cover=true;row.feed={};
            }
        }
    }
    SetLastError(error);
}
inline void Protected(std::uintptr_t actor){
    Body b{};Map map{};
    if(!host_root::ForActor(actor,b,map)||!map.actor||b.human)return;
    auto& row=actors[b.slot];std::lock_guard lock(row.mutex);row.Bind(map);
    row.feed={};row.phases={};row.protectedFrame=OrdinaryFrame();
}
inline bool Probe(std::uintptr_t actor,Draw& d,const Clip* stock){
    const auto before=d;Current c{};
    if(!Receiver(actor,c,d))return false;
    if(stock&&(before.frame!=d.frame||before.epoch!=d.epoch||before.sequence!=d.sequence||
               before.id!=d.id||before.generation!=d.generation)){
        d.reason=Reason::Identity;return false;
    }
    if(!producerReady.load()){d.reason=Reason::Hook;return false;}
    auto& row=actors[c.index];std::lock_guard lock(row.mutex);
    const auto& feed=row.feed;
    if(row.body==c.map&&row.protectedFrame==d.frame){d.reason=Reason::Protected;return false;}
    if(row.body==c.map&&row.Frame(d.frame).cover){d.reason=Reason::Stance;return false;}
    if(row.body!=c.map||feed.frame!=d.frame||feed.epoch!=d.epoch||feed.sequence!=d.sequence){d.reason=Reason::NoProducer;return false;}
    d.matched=feed.matched;d.reason=feed.reason;
    if(d.reason!=Reason::Admitted||!stock)return d.reason==Reason::Admitted;
    const bool usable=row.phases.Accept(d,*stock);
    if(usable)row.resident.Confirm(c.endpoint.intent,d.epoch);
    else d.reason=Reason::Output;
    return usable;
}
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
    if(!pin_match::Matches(game,{"ordinary infected matcher producer",0x615e10,40,0x518297c8bd8aa19bULL})||
       !pin_match::Matches(game,{"cover matcher producer",0x1f90b20,40,0x73c75e7b2902ce56ULL}))return;
    if(MH_CreateHook(reinterpret_cast<void*>(game+0x1f90b20),reinterpret_cast<void*>(&CoverHook),
                     reinterpret_cast<void**>(&coverOriginal))!=MH_OK)return;
    producerReady.store(MH_CreateHook(reinterpret_cast<void*>(game+0x615e10),reinterpret_cast<void*>(&ProducerHook),
                                      reinterpret_cast<void**>(&original))==MH_OK);
}
}
