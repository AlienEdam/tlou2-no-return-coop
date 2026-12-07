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
inline Graph ReadGraph(const Watch& w,Id frame,Id ctx,Id list,Id result,bool peer,Id& terminator){
    Id base{},resource{},rig{},model{},hier{},mirror{};unsigned count{},hierarchy{};
    if(!frame||!result||!mem::Read(list,base)||!base||result<=base||(result-base)%4||
       !mem::Read(list+12,count)||!mem::Read(ctx,resource)||!resource||!mem::Read(w.actor+0x1c0,rig)||!rig||
       !mem::Read(rig+0x28,model)||model!=resource||!mem::Read(resource+0x50,hier)||!hier||
       !mem::Read(rig+0xd8,mirror)||mirror!=hier||!mem::Read(hier+4,hierarchy)||!hierarchy)return {};
    const auto first=(result-base)/4-1;
    thread_local std::array<std::uint32_t,1280> words;
    if(first>=count||count-first<4||count-first>words.size())return {};
    const auto n=static_cast<size_t>(count-first);
    if(!mem::ReadBytes(result-4,words.data(),n*4)||words[n-2]!=0x00020004u)return {};
    const auto present=player_draw::OutputLayer(std::span<const std::uint32_t>(words).first(n),[&](Id asset){
        Id data{},symbol{};unsigned authored{};
        if(!asset||!mem::Read(asset+0x18,symbol)||!symbol||!mem::Read(asset+0x38,data)||!data||
           !mem::Read(data+4,authored)||authored!=hierarchy)return Fact::Unknown;
        return symbol==w.clip?Fact::Yes:Fact::No;
    },true);
    terminator=base+4ull*(count-2);
    return {0,frame,rig,peer?Writer::Peer:Writer::Native,present};
}
inline Address Inspect(Address ac,Address ctx,Address list,BuildCommands build){
    const auto saved=GetLastError();const auto now=GetTickCount64();
    const int i=Find(now,[&](const Watch& w){return w.control==ac;});
    bool peer=false;
    if(i<0){SetLastError(saved);return build(ac,ctx,list,false,peer);}
    auto& slot=watches[i];const auto w=slot.watch.load();
    Id rig{},resource{},jobResource{};
    if(!CurrentWatch(w)||w.control!=ac||!mem::Read(w.actor+0x1c0,rig)||!rig||
       !mem::Read(rig+0x28,resource)||!resource||!mem::Read(ctx,jobResource)||jobResource!=resource){
        SetLastError(saved);return build(ac,ctx,list,false,peer);
    }
    const auto frame=RenderFrame();
    const auto offer=slot.nativeOpportunity.exchange(0);
    const bool native=offer&&now<offer&&w.control==ac&&MayPrefer(w,now,true);
    const auto serial=player_draw::NR_ProgramSerial[i+2].fetch_add(1)+1;
    player_draw::NR_ProgramEnd[i+2].store(0);
    SetLastError(saved);const auto result=build(ac,ctx,list,native,peer);const auto after=GetLastError();
    Id end{};auto graph=ReadGraph(w,frame,ctx,list,result,peer,end);
    if(end&&w.control==ac&&w==slot.watch.load()&&CurrentWatch(w)&&frame==RenderFrame()&&
       player_draw::NR_ProgramSerial[i+2].load()==serial){
        graph.serial=serial;slot.graph.store(graph);
        player_draw::NR_ProgramEnd[i+2].store(end);
        player_draw::NR_WoundPrograms.fetch_or(std::uint32_t{1}<<i);
    }
    SetLastError(after);return result;
}
inline bool PreserveCore(const enemy_animation::Map& m,bool written){
    const auto now=GetTickCount64();
    const int i=Find(now,[&](const Watch& w){return w.actor==m.actor&&w.generation==m.generation&&w.scope==m.scope;});
    if(i<0)return false;
    auto& slot=watches[i];const auto w=slot.watch.load();const auto frame=RenderFrame();
    const auto graph=slot.graph.load();Id rig{};
    if(w.actor!=m.actor||w.entity!=m.id||w.handle!=m.handle||w.generation!=m.generation)return false;
    // The normal root placement already ran. Protect only a completed reaction
    // on this rig before the optional incoming core-local pose would replace it.
    if(written){slot.coreWriteFrame.store(frame);return false;}
    if(graph.contributes==Fact::Yes&&mem::Read(w.actor+0x1c0,rig)&&Completed(i,graph,rig,frame)&&
       MayPrefer(w,now,false)&&w==slot.watch.load()){
        slot.preservedFrame.store(frame);return true;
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
    const auto graph=slot.graph.load();gunshot_draw::Sample result{frame,now};
    if(slot.coreWriteFrame.load()==frame)result.writer=Writer::Core;
    else if(enemy_animation::nativeCommands.load()&&Completed(i,graph,rig,frame)){
        result.writer=graph.writer;result.clip=graph.contributes;result.keptCore=slot.preservedFrame.load()==frame;
    }
    const guest_combat::Actor actor{{w.handle,w.generation,0},w.entity};
    if(const auto move=player_dodge::StageController(actor,w.actor))result.move=move->name;
    Id sameRig{};
    if(frame==RenderFrame()&&w==slot.watch.load()&&CurrentWatch(w)&&mem::Read(w.actor+0x1c0,sameRig)&&sameRig==rig)
        clicker_reaction::ledger.Draw(w.key,w.actor,w.generation,w.clip,result);
}
}
