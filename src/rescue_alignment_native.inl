// Script-thread observations. Keep the cast after handback for the tail.
// Do not select an action, advance playback or feed a diagnostic result back.
namespace alignment {
struct Watch {
    Grab grab{};
    Cast cast{};
    Id scope{},seen{},press{};
    bool victim{},host{};
    const Move* move{};
};
inline Watch watch;
inline void Observe(const Grab& g,const Cast& c,bool victim,bool host,Id now){
    if(!alignlog::enabled||!g||!c.body[2])return;
    if(watch.scope!=runtimeScope||watch.grab!=g)watch={g,c,runtimeScope,now,0,victim,host};
    watch.cast=c;watch.seen=now;
    alignlog::journal.Bind({runtimeScope,g.token,g.target.spawner,g.target.occurrence,now,victim,host,c.body,c.Ids()});
}
// Use the existing pinned getters with private arguments. Do not emit ordinary
// gameplay trace calls or reuse a possibly invalid result from another role.
inline bool Query(const Script& api,Id entity,Id clip,float& phase,Pose* output){
    using namespace bystander::clips;
    if(!entity||!clip||!api.context||!api.base||!r15_context::OwnsIdleFrame())return false;
    __try{
        Id result[2]{};
        if(!output){
            const Id args[]{entity,2,clip};
            if(!nr_enemy::GuardedNative(reinterpret_cast<Native>(api.base+Pins[GetPhase].rva),result,3,args,api.context))return false;
            const float p=std::bit_cast<float>(static_cast<unsigned>(result[0]));
            if(!(p>=0&&p<=1.01f))return false;
            phase=(std::min)(1.f,p);return true;
        }
        BoundFrame frame{};
        const Id args[]{entity,clip,reinterpret_cast<Id>(&frame),std::bit_cast<unsigned>(phase),
                        0x509903bb65ac341eULL,0x05fed8d7a1d8cf89ULL};
        if(!nr_enemy::GuardedNative(reinterpret_cast<Native>(api.base+Pins[Expected].rva),result,6,args,api.context))return false;
        Id tags{};
        if(!result[0]||!mem::Read(result[0],tags)||tags!=0x7fcccccc7fccccccULL)return false;
        using WorldFn=const Pose*(__fastcall*)(const void*,float*);
        alignas(16) float buf[16]{};
        const auto ptr=reinterpret_cast<WorldFn>(api.base+Pins[World].rva)(reinterpret_cast<const void*>(result[0]),buf);
        if(!ptr||!mem::Read(reinterpret_cast<Id>(ptr),*output))return false;
        output->position[3]=1;return bystander::ValidPose(*output);
    }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
template<class Read>
inline void Channels(const Move& m,Read read){
    for(unsigned i=0;i<4;++i){
        const bool intro=i==3;
        const unsigned role=intro?0:i;
        const Id clip=intro?m.intro:m.clips[i];
        float phase{};
        const bool sampled=read(role,clip,phase,nullptr);
        alignlog::Row r("clip",role,intro?"intro":"main");r.clip=clip;
        if(sampled)r.phase=phase;
        alignlog::journal.Add(r);
        // The three opening channels are needed even before registration.
        // A zero reference is labelled separately from measured phase zero.
        Pose offset{};
        if(!sampled)phase=0;
        if(read(role,clip,phase,&offset)){
            alignlog::Row value("channel",role,sampled?"local phase":"opening reference");
            value.clip=clip;value.phase=phase;value.Pose(offset);alignlog::journal.Add(value);
        }
    }
}
inline void Tick(const Script& api,Id now){
    auto& w=watch;
    if(!alignlog::enabled||!w.grab||w.scope!=runtimeScope||now>w.seen+alignlog::HistoryMs)return;
    alignlog::ErrorGuard error;
    auto& j=alignlog::journal;
    bool active{};
    {
        alignlog::Journal::Guard guard(j.lock);
        if(!guard.p){++j.busy;return;}
        if(j.scene.grab!=w.grab.token||j.scene.scope!=runtimeScope)return;
        active=j.press&&now<=j.until;
        if(active&&j.press!=w.press){w.press=j.press;w.move=nullptr;}
        if(active&&j.intro)for(const auto& move:Moves)if(move.intro==j.intro)w.move=&move;
    }
    const auto& c=w.cast;
    alignlog::Row f("script");f.sequence=w.grab.target.spawner;f.detail=w.grab.target.occurrence;
    alignlog::journal.Add(f);
    std::array<bool,3> bound{};
    for(unsigned i=0;i<3;++i){
        const auto b=c.body[i];
        if(!b||!c.actor[i].Matches(b)||(i<2&&mem::Player(i==unsigned(w.victim)?0:1)!=b)){
            alignlog::journal.Add(alignlog::Row("unbound",i));continue;
        }
        Id rig{};
        j.rigs[i]=mem::Read(b+0x1c0,rig)?rig:0;
        bound[i]=true;
        for(unsigned draw=0;draw<2;++draw){
            Pose p{};
            const bool ok=draw?bn::Displayed(c.actor[i],b,p):pd::ReadPlacementBody(b,p);
            if(!ok||!c.actor[i].Matches(b))continue;
            alignlog::Row row(draw?"draw":"body",i);row.Pose(p);
            row.sequence=c.actor[i].id;row.detail=c.actor[i].handle.generation;
            alignlog::journal.Add(row);
        }
    }
    if(!active||!w.move)return;
    Channels(*w.move,[&](unsigned i,Id clip,float& phase,Pose* out){
        return bound[i]&&c.actor[i].Matches(c.body[i])&&Query(api,c.actor[i].id,clip,phase,out)&&c.actor[i].Matches(c.body[i]);
    });
}
}
