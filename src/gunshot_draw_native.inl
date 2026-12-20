// Included in rendered_native after the verified job, rig and visibility readers.
namespace wound_draw {
using namespace gunshot_draw;
inline bool CurrentWatch(const Watch& w){
    Id ac{};
    return w.scope&&w.scope==enemies::scopeVersion.load()&&enemies::worldActive.load()&&
        Current({w.actor,w.handle,w.generation},w.entity)&&mem::Read(w.actor+0x1b8,ac)&&ac==w.control;
}
inline bool MayPrefer(const Watch& w,Id now,bool afterPeerMiss){
    if(!CurrentWatch(w)||!clicker_reaction::ledger.AwaitingDraw(w.key,w.actor,w.generation,w.clip,now,afterPeerMiss))return false;
    const auto view=enemies::book.TrialView(w.key.target.spawner,w.key.target.occurrence);
    const auto peer=w.key.hostOrigin?w.key.target.hostId:w.key.target.guestId;
    if(!view.paired||!view.alive||!view.peerAlive||view.friendly||view.killed||view.peerKilled||
       view.key.id!=w.entity||view.peerId!=peer)return false;
    const guest_combat::Actor actor{{w.handle,w.generation,0},w.entity};
    const bool solo=clicker_reaction::DirectionalStun(w.clip);
    const auto c=bystander::native::WoundControl(actor,w.actor,solo).kind;
    return (c==clicker_reaction::Control::Free||(solo&&c==clicker_reaction::Control::Solo))&&CurrentWatch(w);
}
inline Address Inspect(Address ac,Address ctx,Address list,BuildCommands build){
    const auto saved=GetLastError();const auto now=GetTickCount64();
    const int i=Find(now,[&](const Watch& w){return w.control==ac;});
    bool peer=false;
    // Command storage is pooled. A later builder returning the same terminator
    // invalidates the older rig's receipt before the engine can execute the new list.
    const auto buildOnce=[&](bool native,runner_finish_draw::Receipt wound={}){
        SetLastError(saved);const auto result=build(ac,ctx,list,native,peer);const auto error=GetLastError();
        auto mask=player_draw::NR_WoundPrograms.load();Id base{};unsigned count{};
        if(mask&&result&&mem::Read(list,base)&&base&&mem::Read(list+12,count)&&count>=2){
            const auto end=base+4ull*(count-2);
            while(mask){
                const auto other=std::countr_zero(mask);Id previous=end;
                player_draw::NR_ProgramEnd[other+2].compare_exchange_strong(previous,0);
                mask&=mask-1;
            }
        }
        if(gunshot_draw::runnerFinisher.load())runner_finish_draw::Built(ac,ctx,list,result,peer,wound);
        SetLastError(error);return result;
    };
    if(i<0)return buildOnce(false);
    auto& slot=watches[i];const auto w=slot.watch.load();
    Id rig{},resource{},jobResource{};
    if(!CurrentWatch(w)||w.control!=ac||!mem::Read(w.actor+0x1c0,rig)||!rig||
       !mem::Read(rig+0x28,resource)||!resource||!mem::Read(ctx,jobResource)||jobResource!=resource){
        return buildOnce(false);
    }
    const auto frame=RenderFrame();
    const auto offer=slot.nativeOpportunity.exchange(0);
    const bool native=offer&&now<offer&&w.control==ac&&MayPrefer(w,now,true);
    const auto serial=player_draw::NR_ProgramSerial[i+2].fetch_add(1)+1;
    player_draw::NR_ProgramEnd[i+2].store(0);
    const auto result=buildOnce(native,{w.actor,serial,frame,unsigned(i)+2,w.generation});const auto after=GetLastError();
    Id end{};auto graph=ReadGraph(w,frame,ctx,list,result,peer,end);
    if(end&&w.control==ac&&w==slot.watch.load()&&CurrentWatch(w)&&frame==RenderFrame()&&
       player_draw::NR_ProgramSerial[i+2].load()==serial){
        graph.serial=serial;graph.end=end;slot.graph.store(graph);
        player_draw::NR_ProgramEnd[i+2].store(end);
        player_draw::NR_WoundPrograms.fetch_or(std::uint32_t{1}<<i);
    }
    SetLastError(after);return result;
}
inline bool PreserveCore(const enemy_animation::Map& m,CoreWrite stage){
    if(gunshot_draw::runnerFinisher.load())runner_finish_draw::Core(m,stage);
    const auto now=GetTickCount64();
    const int i=Find(now,[&](const Watch& w){return w.actor==m.actor&&w.generation==m.generation&&w.scope==m.scope;});
    if(i<0)return false;
    auto& slot=watches[i];const auto w=slot.watch.load();const auto frame=RenderFrame();
    const auto graph=slot.graph.load();Id rig{};
    if(w.actor!=m.actor||w.entity!=m.id||w.handle!=m.handle||w.generation!=m.generation)return false;
    // The normal root placement already ran. Protect only a completed reaction
    // on this rig before the optional incoming core-local pose would replace it.
    if(stage==CoreWrite::Applied){slot.coreWriteFrame.store(frame);return false;}
    if(stage==CoreWrite::Unverified){slot.uncertainFrame.store(frame);return false;}
    Id model{};
    if(graph.contributes==Fact::Yes&&mem::Read(w.actor+0x1c0,rig)&&Completed(i,graph,rig,frame)&&
       MayPrefer(w,now,false)&&w==slot.watch.load()){
        const auto vis=QueryVisibility(w.actor,model);Id expected{};
        if(vis.known&&vis.visible&&(vis.mask&vis.views)&&vis.frame==static_cast<std::int64_t>(frame)&&
           (slot.preservedFrame.compare_exchange_strong(expected,frame)||expected==frame))return true;
    }
    return false;
}
inline void Post(mem::Handle h,Id now){
    const int i=Find(now,[&](const Watch& w){return w.handle==h.slot&&w.generation==h.generation;});
    if(i<0)return;
    auto& slot=watches[i];const auto w=slot.watch.load();const auto frame=RenderFrame();Id model{},rig{};
    if(!frame||w.handle!=h.slot||w.generation!=h.generation||!CurrentWatch(w)||!mem::Read(w.actor+0x1c0,rig)||!rig)return;
    const auto vis=QueryVisibility(w.actor,model);
    if(!vis.known||!vis.visible||vis.frame!=static_cast<std::int64_t>(frame)||!(vis.views&vis.mask))return;
    auto result=VisibleOutput(i,rig,frame,now,enemy_animation::nativeCommands.load());
    const guest_combat::Actor actor{{w.handle,w.generation,0},w.entity};
    if(const auto move=player_dodge::StageController(actor,w.actor))result.move=move->name;
    Id sameRig{};
    if(frame==RenderFrame()&&w==slot.watch.load()&&CurrentWatch(w)&&mem::Read(w.actor+0x1c0,sameRig)&&sameRig==rig)
        clicker_reaction::ledger.Draw(w.key,w.actor,w.generation,w.clip,result);
}
}
