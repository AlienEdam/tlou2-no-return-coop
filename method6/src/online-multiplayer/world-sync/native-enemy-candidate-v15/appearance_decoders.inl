// Unchanged native decoders from the gameplay-confirmed network probe r2.
bool Read(std::uintptr_t at,void* out,std::size_t size){
    if(at<0x10000||at>UINTPTR_MAX-size)return false;
    __try{std::memcpy(out,reinterpret_cast<const void*>(at),size);return true;}
    __except(NR_FREEZE_FILTER(13, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
template<class T> bool Read(std::uintptr_t at,T& out){return Read(at,&out,sizeof(out));}
std::uint64_t Hash(const void* bytes,std::size_t n,std::uint64_t value=0xcbf29ce484222325ULL){
    const auto* p=static_cast<const unsigned char*>(bytes);
    for(std::size_t i=0;i<n;++i){value^=p[i];value*=0x100000001b3ULL;}return value;
}
bool Pin(const pins::Pin& p){std::array<unsigned char,64> bytes{};return p.length<=bytes.size()&&Read(game+p.rva,bytes.data(),p.length)&&Hash(bytes.data(),p.length)==p.hash;}
bool InRun(){unsigned char nr{},run{};return Read(game+0x4169f98,nr)&&nr==1&&Read(game+0x4162d50,run)&&run==1;}

// r77: the infected class, and with HumanAppearance the human and Seraphite classes (same look resolver).
bool BodyClass(std::uintptr_t vtable){
    return vtable==game+RunnerVtable||(humans.load(std::memory_order_relaxed)&&(vtable==game+HumanVtable||vtable==game+PirateVtable));
}
bool Actor(std::uintptr_t actor,Snapshot& s){
    std::uintptr_t vtable{};unsigned char flags{};
    if(!Read(actor,vtable)||!BodyClass(vtable)||!Read(actor+0xc,flags)||(flags&1)||
       !Read(actor+0x94,s.generation)||!s.generation||!Read(actor+0xc0,s.id)||!s.id||
       !Read(actor+0x80,s.handle)||s.handle<0x10000)return false;
    s.actor=actor;s.vtable=vtable;return true;
}
ActorState InspectActor(std::uintptr_t actor){
    ActorState out{};out.actor=actor;
    if(actor<0x10000||actor>UINTPTR_MAX-0x188)return out;
    // Read every field independently, including on a failed guard. No game calls.
    if(Read(actor,out.vtable))out.readMask|=1;
    if(Read(actor+0xc,out.flags))out.readMask|=2;
    if(Read(actor+0x80,out.handle))out.readMask|=4;
    if(Read(actor+0x94,out.generation))out.readMask|=8;
    if(Read(actor+0xc0,out.id))out.readMask|=16;
    if(Read(actor+0x180,out.look))out.readMask|=32;
    return out;
}
bool SourceLive(const Snapshot& expected,SourceCheck& check){
    check={};check.handle=expected.handle;check.expectedId=expected.id;check.expectedLook=expected.look.look;
    check.expectedGeneration=expected.generation;check.saved=InspectActor(expected.actor);
    const char* refusal=nullptr;
    if(expected.handle<0x10000||(expected.handle&7))refusal="source_handle_invalid";
    else if(!Read(expected.handle+8,check.resolved))refusal="source_handle_unreadable";
    else if(!check.resolved)refusal="source_handle_empty";
    else if(check.resolved<0x10000||(check.resolved&7))refusal="source_pointer_invalid";
    if(!refusal){
        check.current=InspectActor(check.resolved);
        const auto& now=check.current;
        if(now.readMask!=63)refusal="source_actor_unreadable";
        else if(now.generation!=expected.generation||!now.generation)refusal="source_generation_changed";
        else if(now.flags&1)refusal="source_destroyed";
        else if(now.id!=expected.id||!now.id)refusal="source_id_changed";
        else if(now.handle!=expected.handle)refusal="source_handle_changed";
        else if(now.vtable!=(expected.vtable?expected.vtable:game+RunnerVtable))refusal="source_type_changed"; // r77: its own class
        else if(now.look!=expected.look.look||!now.look)refusal="source_look_changed";
        else{
            std::uint32_t generationAgain{};
            if(!Read(expected.handle+8,check.resolvedAgain)||check.resolvedAgain!=check.resolved||
               !Read(check.resolved+0x94,generationAgain)||generationAgain!=expected.generation)refusal="source_reference_changed_during_check";
        }
    }
    check.reason=refusal?refusal:check.resolved!=expected.actor?"valid_relocated":"valid";
    return refusal==nullptr;
}
bool Leaf(std::uint64_t id){
    if(!resolveLook)return false;
    std::array<std::uint64_t,4> ref{};std::uint64_t type{},actual{};
    __try{resolveLook(ref.data(),id);}
    __except(NR_FREEZE_FILTER(14, EXCEPTION_EXECUTE_HANDLER)){return false;}
    return Read(ref[0]-8,type)&&type==LookType&&Read(ref[0],actual)&&actual==id;
}
bool ReadScene(Scene& scene){
    if(!selectTask)return false;
    std::uintptr_t task{};
    __try{task=reinterpret_cast<std::uintptr_t>(selectTask(reinterpret_cast<void*>(game+0x933c850),false,false));}
    __except(NR_FREEZE_FILTER(15, EXCEPTION_EXECUTE_HANDLER)){return false;}
    struct Context {
        std::uintptr_t definition{};Scene scene{};std::uint32_t phase{},primary{},overrideSeed{};
        unsigned char active{},noReturn{},useOverride{};
        bool operator==(const Context&)const=default;
    } a{},b{};
    auto read=[&](Context& c){return task>=0x10000&&!(task&7)&&Read(task+0x120,c.definition)&&c.definition>=0x10000&&
        Read(task+8,c.scene.subnode)&&Read(c.definition+8,c.scene.node)&&Read(c.definition+0x18,c.scene.world)&&
        Read(c.definition+0x6c,c.phase)&&Read(game+0x4162d50,c.active)&&Read(game+0x4169f98,c.noReturn)&&
        Read(game+0x4162d70,c.scene.mode)&&Read(game+0x4169f9c,c.primary)&&Read(game+0x416ea08,c.useOverride)&&Read(game+0x416ea10,c.overrideSeed);};
    if(!read(a)||!read(b)||a!=b||a.active!=1||a.noReturn!=1||a.phase!=1)return false;
    a.scene.seed=a.useOverride?a.overrideSeed:a.primary;if(!a.scene)return false;scene=a.scene;return true;
}
bool RemoteAssets(const LookHeader& source,unsigned& loaded,unsigned& total){
    if(!resolveLook||!assetsReady||!characterDefinition)return false;
    std::array<std::uint64_t,4> ref{};std::uint64_t type{},id{};std::uint32_t definition{};loaded=total=0;
    __try{
        resolveLook(ref.data(),source.look);
        if(!Read(ref[0]-8,type)||type!=LookType||!Read(ref[0],id)||id!=source.look)return false;
        if(!assetsReady(reinterpret_cast<void*>(game+0x407c0d0),ref.data(),true,nullptr,&loaded,&total,false))return false;
        characterDefinition(&definition,source.look,source.seed,source.collection);
    }__except(NR_FREEZE_FILTER(16, EXCEPTION_EXECUTE_HANDLER)){return false;}
    return definition&&definition==source.definition;
}
Geometry Rig(std::uintptr_t actor){
    Geometry g{};std::uintptr_t instance{},resource{},hierarchy{},names{};
    std::uint32_t table{},nodes{},nodeOffset{};
    if(!Read(actor+0x1c0,instance)||!Read(instance+0x28,resource)||!Read(resource+0x34,g.skeleton)||
       !Read(resource+0x48,g.count)||!g.count||g.count>512||!Read(resource+0x50,hierarchy)||
       !Read(resource+0x68,names)||!Read(hierarchy+0x2c,table)||!table||table>0x1000000||
       !Read(hierarchy+0x16,g.segments)||!g.segments||g.segments>16||
       !Read(hierarchy+table+0x12,g.core)||!g.core||g.core>g.count||
       !Read(hierarchy+0x3c,nodes)||!nodes||nodes>0x1000000||
       !Read(hierarchy+nodes+0x14,nodeOffset)||!nodeOffset||nodeOffset>0x1000000)return g;
    g.topology=Hash(&g.skeleton,sizeof(g.skeleton));g.topology=Hash(&g.count,sizeof(g.count),g.topology);
    g.topology=Hash(&g.core,sizeof(g.core),g.topology);
    for(unsigned i=0;i<g.count;++i){std::uint64_t name{};std::int32_t parent{};
        if(!Read(names+16ULL*i,name)||!Read(hierarchy+nodes+nodeOffset+16ULL*i+4,parent)||parent< -1||parent>=static_cast<int>(g.count))return g;
        g.topology=Hash(&name,sizeof(name),g.topology);g.topology=Hash(&parent,sizeof(parent),g.topology);
    }
    for(unsigned i=0;i<g.segments;++i){auto& seg=g.layout[i];const auto p=hierarchy+table+32ULL*i;
        if(!Read(p,seg[0])||!Read(p+0x10,seg[1])||!Read(p+0x12,seg[2])||!seg[1]||seg[2]>seg[1])return g;
    }
    g.segmentsHash=Hash(g.layout.data(),g.segments*sizeof(g.layout[0]));g.valid=1;return g;
}

bool SameIdentity(const Snapshot& a,const Snapshot& b){return a.actor==b.actor&&a.handle==b.handle&&a.id==b.id&&a.generation==b.generation;}
bool SameHeader(const LookHeader& a,const LookHeader& b){
    return a.look==b.look&&a.base==b.base&&a.seed==b.seed&&a.collection==b.collection&&a.tint==b.tint&&
           a.definition==b.definition&&a.definition2==b.definition2;
}
unsigned ReplayMismatch(const LookHeader& actual,const LookHeader& source){
    // +8 records the secondary look reference. The native recipe branch
    // supplies our selected leaf there, while an ordinary source has none.
    // Validate that exact transition; never erase or ignore the native field.
    unsigned bits{};
    if(actual.look!=source.look)bits|=1;
    if(actual.base!=source.look)bits|=2;
    if(actual.seed!=source.seed)bits|=4;
    if(actual.collection!=source.collection)bits|=8;
    if(actual.tint!=source.tint)bits|=16;
    if(actual.definition!=source.definition)bits|=32;
    if(actual.definition2!=source.definition2)bits|=64;
    if(source.base)bits|=128;
    return bits;
}
