// Called on the actual selected descriptor. A signed move name alone is
// insufficient. The shield bit and both ordered nonterminal roles must exist.
inline bystander::entry::Selection ShieldDefinition(Id def,bool human){
    Id mask{};bystander::entry::Selection s{};
    if(!def||!mem::Read(def+0x60,mask)||!(mask&(1ULL<<51))||!mem::Read(def,s.move))return {};
    for(unsigned i=0;i<2;++i)
        if(!(human?vr::HumanRoleClip(def,i,s.clips[i]):vr::RoleClip(def,i,s.clips[i])))return {};
    return terminal_tracks::Matches(s.clips)?bystander::entry::Selection{}:s;
}
struct GrabSelection {
    bystander::entry::Selection selected{};
    grab_record::Watch watch{};
};
inline GrabSelection SelectGrab(void* args,Id scope,bool host,bool physical,const Move* move=nullptr){
    melee_trace::ErrorState keep;
    Id def{};const auto at=reinterpret_cast<Id>(args);
    std::array<mem::Handle,4> roles{};
    if(!scope||!at||!mem::Read(at,def)||!def||!mem::Read(at+8,roles)||
       !vr::SameHandle(roles[0],mem::Seat(physical?0:1))||vr::NoActor(roles[1])||
       !vr::NoActor(roles[2])||!vr::NoActor(roles[3]))return {};
    const auto body=mem::Resolve(roles[1]);
    if(!body||body==mem::Player(0)||body==mem::Player(1))return {};
    const bool human=enemy_animation::Family(body)==2;
    const auto choice=ShieldDefinition(def,human);
    if(!choice.move||(!human&&!r20_off_guard::Infected(body)))return {};
    grab_record::Watch w{};
    w.scope=scope;w.began=GetTickCount64();w.host=host;w.owner=physical;
    w.move=choice.move;w.clips=choice.clips;
    if(move){w.episode=move->episode;w.wire=move->serial;}
    for(unsigned i=0;i<2;++i){
        w.bodies[i]=mem::Resolve(roles[i]);
        const auto actor=guest_combat::Identify(w.bodies[i]);
        if(!actor.id||!vr::SameHandle(actor.handle,roles[i]))return {};
        w.actors[i]={actor.id,actor.handle.generation};
    }
    grab_record::Event e{"selected",human?"human shield":"infected shield"};
    mem::Read(at+0x3c0,w.selection);
    w=grab_record::journal.Select(w,e);
    if(grab_record::armDraw)grab_record::armDraw(w);
    return {choice,w};
}
inline void GrabReturn(const GrabSelection& grab,Id result){
    if(!grab.watch.record)return;
    melee_trace::ErrorState keep;
    if(!result&&grab_record::cancelDraw)grab_record::cancelDraw(grab.watch);
    grab_record::Event e{"stock return",result?"returned action":"no action"};
    e.actions[0]=grab_record::Read(result);
    grab_record::journal.Note(grab.watch,e);
}
inline void GrabWire(bool physical,Id scope,const Move& m){
    if(!(grab_record::journal.mask.load()&(1u<<unsigned(physical))))return;
    auto w=grab_record::journal.Current(physical);
    if(!w.record||scope!=w.scope||w.actors[1].id!=(w.host?m.hostId:m.guestId)||
       (w.episode?w.episode!=m.episode:w.move!=m.name)||w.wire>=m.serial)return;
    w.episode=m.episode;w.wire=m.serial;
    grab_record::Event e{m.ended?"signed END":"signed stage"};e.value=m.name;
    grab_record::journal.Note(w,e);
}
struct GrabPlayback {
    bystander::entry::Pending pending{};
    Pair actors{};
    Action returned{};
    grab_record::Watch watch{};
    bool nativeConfirmed{};
    Id cleanupUntil{};
};
inline GrabPlayback grabPlayback; // serialized encounter callback only
inline void RememberGrab(const Replay& r,const GrabSelection& g){
    if(!g.selected.move||!r.result.instance||!r.result.generation||r.move.name!=r.result.name||
       (r.link.host&&!r.nativePlayerAttack)||r.pair.attackerBody!=mem::Player(1))return;
    auto& p=grabPlayback;
    if(p.pending.playing||p.cleanupUntil||!p.pending.Begin(r.scope,r.move,g.selected,r.link.host,r.acceptedAt))return;
    p.actors=r.pair;p.returned=r.result;p.watch=g.watch;p.nativeConfirmed=false;
}
inline void GrabReadback(const Move& m,Id scope,bool confirmed,const char* why,Id now){
    auto& state=grabPlayback;auto& e=state.pending;
    if(!e.scope||scope!=e.scope||e.closed||m.serial!=e.move.serial)return;
    if(confirmed)state.nativeConfirmed=true;
    else if(!e.firstMiss)e.firstMiss=now;
    grab_record::Event event{confirmed?"native pair":"readback wait",why,now};
    const auto& p=state.actors;
    const auto player=StageController(p.attacker,p.attackerBody),npc=StageController(p.defender,p.defenderBody);
    if(player)event.actions[0]=grab_record::Read(player->instance);
    if(npc)event.actions[1]=grab_record::Read(npc->instance);
    if(!confirmed&&(!why||std::string_view(why)=="waiting for exact signed native readback")){
        if(!player||!npc)event.reason="controller unreadable";
        else if(!player->instance)event.reason="player controller empty";
        else if(*player!=state.returned)event.reason="player allocation or move changed";
        else if(!npc->instance)event.reason="victim controller empty";
        else if(*player!=*npc&&(!player->lineage.Valid()||player->lineage!=npc->lineage))event.reason="action chains differ";
        else if(!PairRoles(*player,p)||!PairRoles(*npc,p))event.reason="ordered participants differ";
        else event.reason="exact signed readback unconfirmed";
    }
    if(p.defender.Matches(p.defenderBody))event.ai=int(infected_melee_draw::OrdinaryRootController(
        p.defenderBody,p.defender.id,p.defender.handle.generation).reason);
    event.wire=m.serial;
    grab_record::journal.Note(state.watch,event);
}
