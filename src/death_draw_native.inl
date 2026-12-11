// Called from the existing completed infected pose pass. Only registered, locally killed
// occurrences enter the observation window. These measurements never request a native writer.
namespace wound_draw {
inline gunshot_draw::Address Inspect(gunshot_draw::Address,gunshot_draw::Address,gunshot_draw::Address,gunshot_draw::BuildCommands);
}
namespace death_draw {
using gunshot_draw::Graph;
using gunshot_draw::Address;
constexpr unsigned Lane(unsigned i){return 34+i;}
constexpr Id WindowMs=4000;
struct Watch {
    enemy_death::Identity who{};
    Id handle{},rig{},control{},began{};
    bool host{};
    bool operator==(const Watch&)const=default;
};
struct Program {Graph graph{};Id clip{};};
struct Result {
    Watch watch{};
    tw_trace::Pose pose{};
    Id first{},last{},frame{},core{},stillSince{},clip{},clipFrame{},clipTick{};
    Id precedingLive{},lastObservedClip{};unsigned draws{};
};
inline std::mutex guard;
inline std::array<Result,128> history{};
inline Id written{};
inline std::array<Id,32> active{};
inline std::array<std::atomic<Watch>,32> watched{};
inline std::array<std::atomic<Program>,32> programs{};

inline bool CurrentWatch(const Watch& w){
    const auto& k=w.who;Id rig{},control{};
    return w.handle&&w.rig&&w.control&&k.scope&&enemies::worldActive&&enemies::scopeVersion.load()==k.scope&&
        Current({k.actor,w.handle,k.generation},w.host?k.hostId:k.guestId)&&
        mem::Read(k.actor+0x1c0,rig)&&rig==w.rig&&mem::Read(k.actor+0x1b8,control)&&control==w.control;
}
inline void Retire(unsigned i){
    gunshot_draw::deathMask.fetch_and(~(1u<<i));
    player_draw::NR_DeathPrograms.fetch_and(~(1u<<i));
    player_draw::NR_ProgramSerial[Lane(i)].fetch_add(1);
    player_draw::NR_ProgramEnd[Lane(i)].store(0);
    watched[i].store({});
}
inline Address Inspect(Address control,Address ctx,Address list,gunshot_draw::BuildCommands build){
    const auto error=GetLastError();
    const auto now=GetTickCount64();
    auto mask=gunshot_draw::deathMask.load();
    unsigned index=32;Watch w{};
    while(mask){
        const unsigned i=std::countr_zero(mask);mask&=mask-1;
        const auto candidate=watched[i].load();
        if(candidate.began&&now-candidate.began>WindowMs){
            std::unique_lock lock(guard,std::try_to_lock);
            if(lock&&watched[i].load()==candidate)Retire(i);
        }else if(candidate.control==control&&candidate.began&&CurrentWatch(candidate)){
            index=i;w=candidate;break;
        }
    }
    Id serial{},frame{};
    if(index<32){
        serial=player_draw::NR_ProgramSerial[Lane(index)].fetch_add(1)+1;
        player_draw::NR_ProgramEnd[Lane(index)].store(0);
        frame=RenderFrame();
    }
    SetLastError(error);
    const auto result=wound_draw::Inspect(control,ctx,list,build);
    const auto after=GetLastError();
    Id begin{};unsigned count{};
    // Retire an old receipt whenever another builder reuses its command storage.
    if(result&&mem::Read(list,begin)&&begin&&mem::Read(list+12,count)&&count>=2){
        mask=player_draw::NR_DeathPrograms.load();
        while(mask){
            const unsigned i=std::countr_zero(mask);mask&=mask-1;
            Id previous=begin+4ull*(count-2);
            player_draw::NR_ProgramEnd[Lane(i)].compare_exchange_strong(previous,0);
        }
    }
    if(frame&&CurrentWatch(w)&&w==watched[index].load()&&frame==RenderFrame()){
        gunshot_draw::Watch binding{};binding.actor=w.who.actor;
        Id end{},clip{};auto graph=gunshot_draw::ReadGraph(binding,frame,ctx,list,result,false,end,&clip);
        if(end&&clip&&serial==player_draw::NR_ProgramSerial[Lane(index)].load()){
            graph.serial=serial;programs[index].store({graph,clip});
            player_draw::NR_ProgramEnd[Lane(index)].store(end);
            player_draw::NR_DeathPrograms.fetch_or(1u<<index);
        }
    }
    SetLastError(after);return result;
}
inline std::string Report(){
    decltype(history) rows;Id count{};
    {std::lock_guard lock(guard);rows=history;count=written;}
    std::ostringstream out;out<<"{\"overwritten\":"<<(count>rows.size()?count-rows.size():0)<<",\"rows\":[";
    bool comma=false;
    for(const auto& r:rows){
        const auto& w=r.watch;if(!w.began)continue;const auto& k=w.who;
        if(comma)out<<',';comma=true;
        out<<"{\"hostBoot\":"<<k.room.hostBoot<<",\"guestBoot\":"<<k.room.guestBoot<<",\"run\":"<<k.room.run
           <<",\"encounter\":"<<k.room.encounter<<",\"spawner\":"<<k.spawner<<",\"occurrence\":"<<k.occurrence
           <<",\"hostId\":"<<k.hostId<<",\"guestId\":"<<k.guestId<<",\"id\":"<<(w.host?k.hostId:k.guestId)
           <<",\"precedingLiveTick\":"<<r.precedingLive<<",\"generation\":"<<k.generation<<",\"firstTick\":"<<r.first<<",\"lastTick\":"<<r.last
           <<",\"draws\":"<<r.draws<<",\"clip\":"<<r.clip<<",\"clipFrame\":"<<r.clipFrame<<",\"clipTick\":"<<r.clipTick
           <<",\"stillSince\":"<<r.stillSince<<",\"renderedXYZQuat\":[";
        for(auto v:r.pose.position)out<<v<<',';
        for(unsigned i=0;i<4;++i){if(i)out<<',';out<<r.pose.rotation[i];}
        out<<"]}";
    }
    out<<"]}";return out.str();
}
}
inline void ObserveDeadDraw(mem::Handle h,const nr_enemy::View& row,const VisibilitySample& s,Id now,Id precedingLive){
    using namespace death_draw;
    if(row.slot>=active.size()||!s.visible||!(s.body.mask&s.body.views))return;
    const auto i=row.slot;
    std::unique_lock lock(guard,std::try_to_lock);
    if(!lock)return;
    auto seq=active[i];auto* r=seq?&history[(seq-1)%history.size()]:nullptr;
    const auto& b=s.body;
    if(!r||written-seq>=history.size()||r->watch.who.scope!=b.scope||r->watch.who.actor!=mem::Resolve(h)||
       r->watch.who.generation!=h.generation||r->watch.who.spawner!=s.spawner||r->watch.who.occurrence!=s.occurrence||
       r->watch.who.hostId!=(s.host?b.id:s.peer)||r->watch.who.guestId!=(s.host?s.peer:b.id)){
        const auto link=enemies::channel.Raw();Id control{};
        const auto actor=mem::Resolve(h);
        if(!link.Fresh(now)||link.host!=s.host||link.run!=row.key.run||link.encounter!=row.key.encounter||
           !actor||!mem::Read(actor+0x1b8,control)||!control)return;
        Watch watch{{{link.hostBoot,link.joinBoot,link.run,link.encounter,row.key.book},b.scope,s.spawner,
            s.host?b.id:s.peer,s.host?s.peer:b.id,0,row.key.occurrence,actor,h.generation},h.slot,b.rig,control,now,s.host};
        if(!CurrentWatch(watch))return;
        Retire(i);
        active[i]=++written;r=&history[(written-1)%history.size()];*r={};r->watch=watch;r->precedingLive=precedingLive;
        watched[i].store(watch);gunshot_draw::deathMask.fetch_or(1u<<i);
    }
    const auto& w=r->watch;
    if(now-w.began>WindowMs||r->frame>=s.frame||!CurrentWatch(w))return;
    tw_trace::Pose pose{};
    if(!animation::TraceSkeleton(w.who.actor,pose))return;
    const auto hash=CorePoseFingerprint(w.who.actor);
    if(!hash||RenderFrame()!=s.frame||!CurrentWatch(w))return;
    if(!r->draws||r->frame+1!=s.frame||now-r->last>100||hash!=r->core||
       r->pose.position!=pose.position||r->pose.rotation!=pose.rotation)r->stillSince=now;
    if(!r->draws)r->first=now;
    ++r->draws;r->pose=pose;r->last=now;r->core=hash;r->frame=s.frame;
    const auto program=programs[i].load();
    enemy_animation::Map mapped{};unsigned mapIndex{};
    if((!r->clip||finisher_presentation::ownsDeath)&&program.clip&&!enemy_animation::Find(w.who.actor,0,0,mapIndex,mapped)&&
       gunshot_draw::ProgramCompleted(Lane(i),program.graph,w.rig,s.frame)){
        if(!r->clip){r->clip=program.clip;r->clipFrame=s.frame;r->clipTick=now;}
        if(finisher_presentation::ownsDeath&&r->lastObservedClip!=program.clip){
            r->lastObservedClip=program.clip;
            const auto& k=w.who;
            finisher_presentation::ledger.DeadClip({{k.room.hostBoot,k.room.guestBoot,k.room.run,k.room.encounter},
                {k.spawner,k.occurrence,k.guestId,k.hostId},k.room.book,k.generation},program.clip);
        }
    }
}
