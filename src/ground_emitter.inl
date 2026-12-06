namespace foot_emitter {
using ground_mix::Emitter;
using ground_mix::Mix;
constexpr unsigned surfaceEntry=0x1c30650,additiveEntry=0x1c2fd00;
constexpr unsigned surfaceReturn=0x1c307b7,additiveReturn=0x1c2fe72;
struct Inputs {
    Id joint{},alternate{};
    std::array<float,5> values{}; // gain, pitch, gain scale, weight, water depth
};
static_assert(offsetof(Inputs,values)==0x10);
using Surface=void*(__fastcall*)(void*,Id,float,void*,const void*,const Inputs*,unsigned);
using Additive=void*(__fastcall*)(void*,Id,float,void*,const void*,const Inputs*,unsigned,std::uint8_t);
Surface surface{};Additive additive{};
std::atomic<bool> ready{};
std::atomic<Id> captured{},captureWithoutMix{},completed{},genericPlayed{};
std::atomic<Id> encounterCaptured{},encounterCompleted{};
struct Source {Emitter type;Id cue;float amount;void* actor;const Inputs* controls;unsigned flags;std::uint8_t scaled;};
thread_local const Source* source{};
void* __fastcall SurfaceHook(void* out,Id cue,float amount,void* actor,const void* world,const Inputs* c,unsigned flags){
    if(replaying||!actor||!active.load(std::memory_order_relaxed))return surface(out,cue,amount,actor,world,c,flags);
    const Source s{Emitter::Surface,cue,amount,actor,c,flags,0};const auto previous=source;source=&s;void* result{};
    __try{result=surface(out,cue,amount,actor,world,c,flags);}__finally{source=previous;}
    return result;
}
void* __fastcall AdditiveHook(void* out,Id cue,float amount,void* actor,const void* world,const Inputs* c,unsigned flags,std::uint8_t scaled){
    if(replaying||!actor||!active.load(std::memory_order_relaxed))return additive(out,cue,amount,actor,world,c,flags,scaled);
    const Source s{Emitter::Additive,cue,amount,actor,c,flags,scaled};const auto previous=source;source=&s;void* result{};
    __try{result=additive(out,cue,amount,actor,world,c,flags,scaled);}__finally{source=previous;}
    return result;
}
unsigned Site(Emitter e){return e==Emitter::Surface?surfaceReturn:e==Emitter::Additive?additiveReturn:0;}
Mix Capture(Ptr caller,Ptr desc,Body bound,const Event& e){
    const auto* s=source;
    if(!ready.load(std::memory_order_acquire)||!s||caller!=Site(s->type)||e.cue!=s->cue||!s->actor||!s->controls||
       reinterpret_cast<Ptr>(s->actor)!=Resolve(bound)||!ground_mix::Eligible(e.cue,e.joint,e.mode))return {};
    Id joint{};std::array<float,5> values{};unsigned flags{};
    const auto at=reinterpret_cast<Ptr>(s->controls);
    if(!Read(at,joint)||joint!=e.joint||!Read(at+0x10,values)||!Read(desc+0x2c0,flags)||flags!=s->flags||flags>UINT8_MAX)return {};
    const Mix m{s->type,static_cast<std::uint8_t>(flags),s->scaled,s->amount,values[0],values[1],values[2],values[3],values[4]};
    return ground_mix::Valid(m)?m:Mix{};
}
// A foot contact carries only the six scalars used by the two measured stock
// routines. The game creates its own process, binds the current local actor and
// issues its original gain, pitch, surface-blend, additive and water controls.
SoundState Invoke(const Event& e,void* actor,SoundToken& sound,bool hideout){
    const auto& m=e.mix;
    const Inputs in{e.joint,0,{m.gain,m.pitch,m.scale,m.weight,m.water}};
    struct alignas(16) Result {Ptr entry;unsigned generation,padding;};
    Result out{};SoundProbe observation{e.cue};observation.bound=BodyOf(reinterpret_cast<Ptr>(actor));
    if(!observation.bound)return SoundState::Failed;
    observation.joint=e.joint;observation.nativeSite=Site(m.emitter);
    const auto previous=probe;probe=&observation;void* returned{};
    __try{
        if(m.emitter==Emitter::Surface)returned=surface(&out,e.cue,m.amount,actor,nullptr,&in,m.flags);
        else returned=additive(&out,e.cue,m.amount,actor,nullptr,&in,m.flags,m.scaledSurface);
    }__except(NR_FREEZE_FILTER(154, EXCEPTION_EXECUTE_HANDLER)){}
    probe=previous;
    // A sound may already exist if post-creation native controls or banking were deferred.
    // Keep that exact generation through the presenter's ordinary pending-bank path.
    if(observation.token.entry)sound=observation.token;
    else if(returned==&out&&out.entry&&out.generation)sound={out.entry,out.generation};
    if(returned==&out&&sound.entry&&sound.entry==out.entry&&sound.generation==out.generation)
        ++(hideout?completed:encounterCompleted);
    return r20_melee_audio::Readiness(sound.State(),sound.entry!=0);
}
void Install(Ptr game){
    constexpr nr_r3_pin::Pin pins[]{
        {surfaceEntry,0xb925efd5288cb9dcULL,70},{additiveEntry,0xf7f26e4c20a27d91ULL,70},
        {0x1c30791,0x138950e96179c03aULL,41},{0x1c2fe4c,0xf19720c057ef6f4bULL,41},
        {0x1c30817,0xca95c6c4a152b83dULL,38},{0x1c2fed2,0xf6bce14d1f4e2bcaULL,42},
        {0x1c30a13,0xf493ddad9354ca15ULL,17},{0x1c3017f,0x24b8d8eda3d4c6a8ULL,35},
        {0x1c300bc,0x24db26185b173fedULL,16},{0x1c30266,0x6af54b3214644e2fULL,16},{0x1c30ae2,0x1c065acfc61e03faULL,16}};
    if(!std::all_of(std::begin(pins),std::end(pins),Pin))return;
    auto* first=reinterpret_cast<void*>(game+surfaceEntry);auto* second=reinterpret_cast<void*>(game+additiveEntry);
    if(MH_CreateHook(first,reinterpret_cast<void*>(&SurfaceHook),reinterpret_cast<void**>(&surface))!=MH_OK)return;
    if(MH_CreateHook(second,reinterpret_cast<void*>(&AdditiveHook),reinterpret_cast<void**>(&additive))!=MH_OK){
        MH_RemoveHook(first);surface=nullptr;return;
    }
    ready.store(true,std::memory_order_release);
}
} // namespace foot_emitter
