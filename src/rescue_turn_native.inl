// Script callback only. No placement, layer, controller or input changes.
namespace turn {
namespace trace=rescue_turn;
struct Window {
    Attempt id{};
    Cast cast{};
    Family family{};
    Id until{},scope{},count{};
    bool local{},host{};
    unsigned mismatch{};
};
inline Window window;
inline void Stop(){
    window={};trace::Publish({});
}
inline void Joints(Id body,trace::Row& row){
    using namespace human_posture;
    Id rig{};
    Tables tables{};
    if(!mem::Read(body+0x1c0,rig)||!ReadTables(rig,tables))return;
    constexpr std::array names{Symbol("pelvis"),Symbol("spinec")};
    // Locate by symbol once per skeleton, then verify the names at use.
    struct Cache {Id names{};unsigned count{};std::array<unsigned,2> index{};};
    static Cache cache;
    if(cache.names!=tables.names||cache.count!=tables.named){
        cache={tables.names,tables.named,{tables.named,tables.named}};
        for(unsigned j=0;j<tables.named;++j){
            Id name{};
            if(!mem::Read(tables.names+j*16ull,name)){cache={};return;}
            for(unsigned i=0;i<2;++i)if(names[i]==name)cache.index[i]=j;
            if(cache.index[0]<tables.named&&cache.index[1]<tables.named)break;
        }
    }
    for(unsigned i=0;i<2;++i){
        const auto j=cache.index[i];
        Id name{},mask{};Pose bone{};
        if(j>=tables.named||j>=tables.total||!mem::Read(tables.names+j*16ull,name)||name!=names[i]||
           !mem::Read(tables.bits+8ull*(j/64),mask)||!(mask&(1ull<<(j%64)))||
           !mem::Read(tables.world+j*sizeof(Pose),bone)||!trace::Finite(bone))continue;
        (i?row.spine:row.pelvis)=bone;
    }
    Id current{};Tables again{};
    if(!mem::Read(body+0x1c0,current)||current!=rig||!ReadTables(rig,again)||tables!=again){
        row.pelvis.reset();row.spine.reset();
    }
}
inline void Capture(const Script& api,const Cast& cast,const Attempt& id,Family family,bool local,bool host,
                    const char* edge,Id locator=0,const Message* packet=nullptr,bool sample=false){
    if(!cast.Bound(local))return;
    trace::Row row{};
    row.key={runtimeScope,id.grab.token,id.press,ordinary_transition::Frame(),GetTickCount64(),local,host};
    row.edge=edge;
    const auto& move=id.grab.Stock(family);
    if(packet&&packet->id==id)row.reference=packet->reference;
    for(unsigned i=0;i<3;++i){
        const auto& actor=cast.actor[i];const auto body=cast.body[i];
        auto& role=row.roles[i];role.entity=actor.id;role.generation=actor.handle.generation;
        Pose pose{};
        if(pd::ReadPlacementBody(body,pose))role.body=pose;
        if(bn::Displayed(actor,body,pose))role.rendered=pose;
        const auto action=pd::StageController(actor,body);
        if(action){
            role.move=action->name;role.actionGeneration=action->generation;
            Id clip{};
            if(RoleAction(cast,i,*action,move,clip))role.clip=clip;
        }
        if(sample){
            const auto clip=role.clip?role.clip:move.clips[i];
            if(const auto phase=api.CurrentPhase(actor.id,clip)){
                role.clip=clip;role.phase=*phase;
                trace::probing=true;
                if(api.Aligned(actor.id,clip,{},*phase,pose))role.offset=pose;
                trace::probing=false;
            }
        }
        if(!actor.Matches(body))return;
    }
    if(sample)CompareTurn(row,move,window.mismatch);
    trace::Frame f{};
    if(mem::Read(cast.body[1]+0x100,f))row.bound=f;
    if(locator&&mem::Read(locator,f)&&f.tags==0x7fcccccc7fccccccULL)row.input=f;
    Joints(cast.body[1],row);
    if(cast.Bound(local))trace::poses.Add(row);
}
inline void Begin(const Attempt& id,const Cast& cast,Family family,bool local,bool host,Id now){
    window={id,cast,family,now+3500,runtimeScope,0,local,host};
    const auto& m=id.grab.Stock(family);
    trace::Publish({{runtimeScope,id.grab.token,id.press,ordinary_transition::Frame(),now,local,host},
                    cast.Ids(),m.clips,m.intro,window.until,cast.actor[1].handle.generation});
}
inline void Tick(const Script& api,Id now){
    auto& w=window;
    if(!w.id.press)return;
    if(now>w.until||w.scope!=runtimeScope||w.count>=384){Stop();return;}
    const auto c=w.cast.Resolved();
    if(!c.Bound(w.local)){Stop();return;}
    ++w.count;
    {
        std::lock_guard guard(trace::watchLock);
        trace::watch.key.frame=ordinary_transition::Frame();
    }
    auto packet=channel.Reply(runtimeScope,w.id);
    if(packet.id!=w.id)packet=channel.Published(runtimeScope,3);
    Capture(api,c,w.id,w.family,w.local,w.host,"script frame",0,&packet,true);
}
}
