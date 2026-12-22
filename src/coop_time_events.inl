// These are private commands emitted only by the verified manager overlays.
bool CoopTimeEvent(std::uint64_t* out,std::span<const std::uint64_t> a){
    namespace vm=assault_director::script::scaling_vm;
    namespace hp=hunted_prep;
    namespace ui=coop_pause;
    if(a.empty())return false;
    const auto cmd=a[0];
    if(cmd==ui::Probe||cmd==ui::Select||cmd==ui::Path||cmd==ui::Result){
        const auto now=GetTickCount64();
        const auto* page=ui::pages.current.load();
        const bool live=ui::enabled&&callbacksReady&&!nj::practiceProfile&&now<ui::liveUntil.load()&&
            !actors::departing&&nj::shared.actorAllowed;
        *out=ui::menu.Event(page,live,a);
        return true;
    }
    if(cmd!=vm::BeginPrep&&cmd!=vm::RunPrep&&cmd!=vm::ReadPrep&&cmd!=vm::CommitPrep&&
       cmd!=vm::OpenBag&&cmd!=vm::CloseBag&&cmd!=vm::EndPrep)return false;
    *out=hp::RetryRead;
    static hp::ScriptClock script;
    static hp::Id edgeAt{};
    const auto now=GetTickCount64();
    hp::Inputs inputs{.script=callbacksReady&&!actors::departing};
    if(cmd==vm::EndPrep){
        if(a.size()==1&&inputs.Valid()){hp::channel.End();script={};edgeAt=0;}
        return true;
    }
    if(cmd==vm::ReadPrep){
        if(a.size()==2&&inputs.Valid())*out=script.Value(a[1]);
        return true;
    }
    if(cmd==vm::CommitPrep){
        if(a.size()!=7)return true;
        inputs.hud=a[6]==1;
        *out=script.Commit(hp::channel,a.subspan(1,5),inputs);
        return true;
    }
    if(cmd==vm::OpenBag||cmd==vm::CloseBag){
        if(a.size()!=1||!inputs.Valid())return true;
        if(hp::channel.Edge(cmd==vm::OpenBag,now)){*out=hp::Update;edgeAt=now;}
        else if(!script.started&&!script.retrying)*out=hp::Stock;
        return true;
    }
    const bool begin=cmd==vm::BeginPrep;
    if(begin&&(!hp::enabled||nj::practiceProfile)){*out=hp::Stock;return true;}
    if(a.size()!=6||a[5]>1)return true;
    // During the callback grace interval the edge itself is the observation.
    // Otherwise require an up-to-date physical seat, never the partner's prop.
    int inventory=-1;
    if(begin||!edgeAt||hp::Age(now,edgeAt)>=100){
        tw_player_inputs::detail::Snapshot local;
        {std::lock_guard guard(tw_player_inputs::detail::lock);local=tw_player_inputs::detail::latest;}
        inputs.player=local.actor&&local.sampledAt&&now>=local.sampledAt&&now-local.sampledAt<100&&
            local.handle==nj::native::Seat(0)&&nj::native::Resolve(local.handle)==local.actor;
        if(inputs.player)inventory=local.flags[9]?1:0;
    }
    *out=script.Poll(hp::channel,begin,a[1],a[2],a[4],encounter_scaling::Float(a[3]),inventory,now,inputs,a[5]!=0);
    return true;
}
