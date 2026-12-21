// The diagnostic never invokes script, reads a controller or resolves a resource.
namespace turn {
struct Window {
    Attempt id{};
    Cast cast{};
    Id until{},scope{},count{};
    bool local{},host{};
    RescueDraws samples{};
    const char* phaseSource{};
    std::optional<Pose> reference;
    Id sampledAt{},sampledFrame{};
};
inline Window window;
inline void Stop(){
    window={};trace::Publish({});
}
inline void Joints(Id body,trace::Row& row){
    using namespace human_posture;
    Id rig{};Tables tables{};
    if(!mem::Read(body+0x1c0,rig)||!ReadTables(rig,tables))return;
    constexpr std::array names{Symbol("pelvis"),Symbol("spinec")};
    // Copy bounded chunks of the published symbol table. No resolver or cache.
    std::array<std::array<Id,2>,64> block{};
    const unsigned limit=(std::min)(tables.named,tables.total);
    for(unsigned first=0;first<limit&&(!row.pelvis||!row.spine);first+=64){
        const unsigned count=(std::min)(64u,limit-first);
        if(!mem::ReadBytes(tables.names+first*16ull,block.data(),count*16ull))break;
        for(unsigned i=0;i<count;++i){
            const auto name=block[i][0];
            if(name!=names[0]&&name!=names[1])continue;
            const auto j=first+i;
            Id mask{};Pose bone{};
            if(!mem::Read(tables.bits+8ull*(j/64),mask)||!(mask&(1ull<<(j%64)))||
               !mem::Read(tables.world+j*sizeof(Pose),bone)||!trace::Finite(bone))continue;
            (name==names[0]?row.pelvis:row.spine)=bone;
        }
    }
    Id current{};Tables again{};
    if(!mem::Read(body+0x1c0,current)||current!=rig||!ReadTables(rig,again)||tables!=again){
        row.pelvis.reset();row.spine.reset();
    }
}
inline void Capture(const Cast& cast,const Attempt& id,bool local,bool host,const char* edge,
                    Id locator=0,const RescueDraws* draws=nullptr,const char* source="none",
                    const std::optional<Pose>& reference={}){
    trace::Row row{};
    row.key={runtimeScope,id.grab.token,id.press,ordinary_transition::Frame(),GetTickCount64(),local,host};
    row.edge=edge;row.phaseSource=source;row.reference=reference;
    if(!ReadPoses(cast,local,row,draws,bn::Displayed))return;
    trace::Frame f{};
    if(locator&&mem::Read(locator,f)&&f.tags==0x7fcccccc7fccccccULL)row.input=f;
    Joints(cast.body[1],row);
    if(cast.Bound(local))trace::poses.Add(row);
}
inline void Begin(const Attempt& id,const Cast& cast,Family family,bool local,bool host,Id now){
    window={id,cast,now+3500,runtimeScope,0,local,host};
    const auto& m=id.grab.Stock(family);
    trace::Publish({{runtimeScope,id.grab.token,id.press,ordinary_transition::Frame(),now,local,host},
                    cast.Ids(),m.clips,m.intro,window.until,cast.actor[1].handle.generation});
    WatchDamage(id,cast,family,host,now);
}
// These are copies of values already used for playback in this same tick.
inline void Sample(const Attempt& id,const RescueDraws& draws,const char* source,const std::optional<Pose>& ref={}){
    if(window.id!=id||!id.press)return;
    window.samples=draws;window.phaseSource=source;window.reference=ref;
    if(history_log::On()){
        window.sampledAt=GetTickCount64();window.sampledFrame=ordinary_transition::Frame();
        const Pose p=ref.value_or(Pose{});
        history_log::Keep(history_log::Rescue,"reference",
            "scope grab press frame tick valid xBits yBits zBits qxBits qyBits qzBits qwBits",
            {window.scope,id.grab.token,id.press,window.sampledFrame,window.sampledAt,ref.has_value(),
             p.position[0],p.position[1],p.position[2],p.rotation[0],p.rotation[1],p.rotation[2],p.rotation[3]},source?source:"none");
    }
}
inline void Tick(Id now){
    auto& w=window;
    if(!w.id.press)return;
    // Keep the rendered roots through the first frames after release, even
    // when the continuation outlasts the initial diagnostic window.
    const auto current=[&](const auto& source){
        const auto active=source.load();
        return active&&active->scope==w.scope&&active->id==w.id&&now<=active->through;
    };
    if(current(nativeSync)||current(observerSync))
        w.until=(std::max)(w.until,now+350);
    if(now>w.until||w.scope!=runtimeScope||!w.cast.Bound(w.local)){Stop();return;}
    ++w.count;
    {
        std::unique_lock guard(trace::watchLock,std::try_to_lock);
        if(!guard)++trace::poses.missed;
        else if(trace::watch.key.scope==w.scope&&trace::watch.key.press==w.id.press&&
                trace::watch.key.grab==w.id.grab.token){
            trace::watch.key.frame=ordinary_transition::Frame();
            trace::watch.until=w.until;
        }
    }
    Capture(w.cast,w.id,w.local,w.host,"script frame",0,w.phaseSource?&w.samples:nullptr,
            w.phaseSource?w.phaseSource:"none",w.reference);
    w.phaseSource=nullptr;w.reference.reset();
}
}
