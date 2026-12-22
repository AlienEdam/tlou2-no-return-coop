// These are private commands emitted only by the verified manager overlays.
bool CoopTimeEvent(std::uint64_t* out,std::span<const std::uint64_t> a){
    namespace vm=assault_director::script::scaling_vm;
    namespace hp=hunted_prep;
    namespace ui=coop_pause;
    const auto cmd=a[0];
    if(cmd==ui::Probe||cmd==ui::Select||cmd==ui::Path){
        const auto now=GetTickCount64();
        const auto* page=ui::pages.current.load();
        const bool live=ui::enabled&&callbacksReady&&!nj::practiceProfile&&now<ui::liveUntil.load()&&
            !actors::departing&&nj::shared.actorAllowed;
        *out=0;
        if(!page||!live){ui::menu={};return true;}
        if(cmd==ui::Probe&&a.size()==1)*out=page->name;
        if(cmd==ui::Select&&a.size()==6&&a[1]==page->name&&a[3]<=1&&a[4]<=1&&a[5]<=1)
            *out=unsigned(ui::menu.Step(page,live,a[5]!=0,a[4]!=0,a[2],a[3]!=0,now));
        if(cmd==ui::Path&&a.size()==2&&a[1]==page->name&&ui::menu.owned)*out=reinterpret_cast<std::uintptr_t>(page->path);
        return true;
    }
    if(cmd!=vm::BeginPrep&&cmd!=vm::RunPrep&&cmd!=vm::ReadPrep&&cmd!=vm::OpenBag&&cmd!=vm::CloseBag&&cmd!=vm::EndPrep)return false;
    *out=0;
    static hp::ScriptClock script;
    static hp::Id edgeAt{};
    const auto now=GetTickCount64();
    if(cmd==vm::EndPrep){hp::channel.End();script={};edgeAt=0;return true;}
    if(cmd==vm::ReadPrep){
        if(a.size()==2&&a[1]<script.fields.size())*out=script.fields[a[1]];
        return true;
    }
    if(!callbacksReady||!hp::enabled||nj::practiceProfile||actors::departing)return true;
    if(cmd==vm::OpenBag||cmd==vm::CloseBag){
        if(a.size()==1&&hp::channel.Edge(cmd==vm::OpenBag,now)){*out=1;edgeAt=now;}
        return true;
    }
    const bool begin=cmd==vm::BeginPrep;
    if(a.size()!=(begin?5u:2u)||(begin&&(a[1]>hp::Limit/1000||a[2]>hp::Limit/1000)))return true;
    int inventory=begin&&a[4]==1?1:-1;
    // The actor capture already verified the physical seat and local context.
    // Never infer menu state from the partner, the loose prop or a returning clip.
    if(begin||hp::Age(now,edgeAt)>=100){
        tw_player_inputs::detail::Snapshot local;
        {std::lock_guard guard(tw_player_inputs::detail::lock);local=tw_player_inputs::detail::latest;}
        if(local.actor&&hp::Age(now,local.sampledAt)<100&&local.handle==nj::native::Seat(0)&&
           nj::native::Resolve(local.handle)==local.actor)inventory=local.flags[9]?1:0;
    }
    *out=script.Frame(hp::channel,begin,begin?unsigned(a[1]):0,begin?unsigned(a[2]):0,
                      encounter_scaling::Float(a[begin?3:1]),inventory,now);
    return true;
}
