// Script-thread only. Resolve the original handle and generation using
// guarded reads. Never call an engine getter or refresh a life by address.
namespace alignment {
struct Watch {
    Grab grab{};
    Cast cast{};
    Id scope{},seen{};
    bool victim{},host{};
    std::array<bool,3> broken{};
};
inline Watch watch;
inline alignlog::Connection route;
inline Id serial{};
inline void Reset(){
    watch={};route={};alignlog::journal.Reset();
}
inline void Connect(const nr_enemy::Link& link){
    const alignlog::Connection next{link.hostBoot,link.joinBoot,(Id(link.run)<<32)|link.encounter};
    if(route!=next){if(route.hostBoot)Reset();route=next;}
}
inline bool Verified(const Actor& actor,Id b,unsigned i,bool victim){
    return b&&actor.Matches(b)&&(i==2||SameActor(mem::Seat(i==unsigned(victim)?0:1),actor.handle));
}
inline void Bind(Id now){
    auto& w=watch;
    auto ids=w.cast.Ids();
    for(unsigned i=0;i<3;++i)if(!w.cast.body[i])ids[i]=0;
    alignlog::journal.Bind({AlignmentKey(w.scope,w.grab),route,now,w.victim,w.host,w.cast.body,ids});
}
inline void Observe(const Grab& g,const Cast& c,bool victim,bool host,Id now){
    if(!alignlog::journal.Open()||!g)return;
    alignlog::ErrorGuard error;
    if(watch.scope!=runtimeScope||watch.grab!=g)watch={g,{},runtimeScope,now,victim,host};
    auto& w=watch;w.seen=now;
    for(unsigned i=0;i<3;++i){
        if(!Verified(c.actor[i],c.body[i],i,victim))continue;
        if(w.cast.actor[i].id&&w.cast.actor[i]!=c.actor[i])continue;
        if(w.cast.actor[i].id&&w.cast.body[i]!=c.body[i])w.broken[i]=true;
        w.cast.actor[i]=c.actor[i];w.cast.body[i]=c.body[i];
    }
    Bind(now);
}
inline void Tick(Id now){
    auto& w=watch;auto& j=alignlog::journal;
    if(!j.Open()||!w.grab||w.scope!=runtimeScope)return;
    if(now>w.seen+alignlog::HistoryMs){Reset();return;}
    alignlog::ErrorGuard error;
    auto& c=w.cast;
    for(unsigned i=0;i<3;++i){
        const auto& a=c.actor[i];
        Id b=a.id?mem::Resolve(a.handle):0;
        if(!Verified(a,b,i,w.victim))b=0;
        if(c.body[i]!=b){w.broken[i]=true;c.body[i]=b;j.rigs[i]=0;}
    }
    Bind(now);
    const auto ticket=j.Stamp();
    const auto sample=++serial;
    const auto submit=[&](alignlog::Row r){
        r.sample=sample;r.key=AlignmentKey(w.scope,w.grab);r.press=ticket.press;
        j.Add(r,0,false,false,0,ticket);
    };
    submit(alignlog::Row("script"));
    const auto physical=c.body[0];
    if(ticket.press&&ordinary_transition::Frame()&&!w.victim&&physical&&j.helper==physical&&Verified(c.actor[0],physical,0,false)){
        auto row=alignlog::helper::Sample(physical);
        row.sample=sample;row.key=AlignmentKey(w.scope,w.grab);row.press=ticket.press;
        if(Verified(c.actor[0],physical,0,false))j.Add(row,physical,false,false,0,ticket);
    }
    for(unsigned i=0;i<3;++i){
        const auto b=c.body[i];const auto& a=c.actor[i];
        if(w.broken[i]){
            alignlog::Row edge("binding break",i);edge.flags|=alignlog::Critical;
            submit(edge);w.broken[i]=false;
        }
        if(!b||!Verified(a,b,i,w.victim)){j.rigs[i]=0;submit(alignlog::Row("unbound",i));continue;}
        Id rig{};
        j.rigs[i]=mem::Read(b+0x1c0,rig)?rig:0;
        for(unsigned draw=0;draw<2;++draw){
            alignlog::Row row(draw?"draw":"body",i);
            row.sequence=a.id;row.detail=a.handle.generation;
            if(draw){
                Pose p{};
                if(bn::Displayed(a,b,p)&&Verified(a,b,i,w.victim))row.Pose(p);
            }else{
                tw_player_root_commit::Frame f{},check{};
                if(mem::Read(b+0x100,f)&&mem::Read(b+0x100,check)&&!std::memcmp(&f,&check,sizeof f)&&Verified(a,b,i,w.victim)){
                    if(!tw_player_root_commit::Unparented(f.parent))row.flags|=alignlog::Local;
                    row.Pose(f.local.v.data(),f.local.v.data()+4);
                }
            }
            if(!(row.flags&alignlog::Full))row.Text(row.reason,"unavailable");
            submit(row);
        }
    }
}
}
