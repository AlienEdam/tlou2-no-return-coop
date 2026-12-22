namespace personal {
namespace view=::standalone::victim_camera;
inline void Stamp(Row& r){
    const auto error=GetLastError();FILETIME time{};GetSystemTimeAsFileTime(&time);
    r.utc=((Id(time.dwHighDateTime)<<32)|time.dwLowDateTime)/10000-11644473600000ULL;
    r.tick=GetTickCount64();r.us=enemy_motion::Micros(tw_movement::NowMs());r.frame=enemies::WaveFrame();
    r.render=ring.renders.load();r.thread=GetCurrentThreadId();r.scope=enemies::scopeVersion.load();
    r.host=guest_combat::activeHost.load();r.run=routeRun.load();r.room=routeRoom.load();
    if(const auto* h=activeHit.Current()){
        r.hit=h->id;r.seat=unsigned(h->owner);r.subject=h->owner==Owner::Physical?Local:Remote;
        r.direction=2;r.target=h->body;
    }
    if(const auto* t=activeAction.Current();t&&t->action){
        r.cast.action=t->action;Registered(r.cast);
    }
    for(unsigned i=0;i<2;++i){
        auto h=mem::Seat(i);r.cast.seats[i]=h.slot;r.cast.lives[i]=h.generation;
        if(const auto body=mem::Resolve(h))mem::Read(body+0x5528,r.indices[i]);
    }
    SetLastError(error);
}
inline void RescueView(const Row& r,const view::View& stack){
    namespace trace=rescue_camera_trace;
    if(!trace::Relevant(r.site)||!trace::Watching(r.tick))return;
    trace::Sample s{};
    s.tick=r.tick;s.us=r.us;s.frame=r.frame;s.event=Names[unsigned(r.site)];
    s.seat=r.cast.seats[0];s.life=r.cast.lives[0];s.owner=r.seat;
    s.target=r.target;s.caller=r.caller;s.manager=r.manager;s.index=r.index;
    s.skipped=r.skipped;s.known=r.known;s.result=r.result!=0;
    if(r.site==Site::Input)s.values=r.input;
    if(r.site==Site::Render){
        s.known=r.after.valid;s.values=r.after.rotation;
        s.stack=stack.stack;s.table=stack.head.table;s.cameraLife=stack.head.generation;
        s.selector=stack.head.selector;s.next=stack.next.selector;s.matches=stack.head.matches;
        s.blend=stack.head.blend;s.phase=stack.head.phase;
        view::View source{};view::Manager(r.manager,source);
        s.pending=source.pending;s.source=source.function;s.line=source.line;
        const auto h=mem::Seat(0);
        const auto body=mem::Resolve(h);
        if(body&&h.slot==s.seat&&h.generation==s.life&&view::Viewport(body).manager==r.manager){
            const auto a=tw_player_paired::detail::Observe(mem::game,body,true);
            Cast c{};c.action=a.action.live;
            const bool registered=c.action&&Registered(c)&&c.generation==a.action.generation;
            if(a==tw_player_paired::detail::Observe(mem::game,body,true)&&
               mem::Seat(0)==h&&mem::Resolve(h)==body&&view::Viewport(body).manager==r.manager){
                s.controller=a.controller;s.state=unsigned(a.state);
                s.action=a.action.live;s.generation=a.action.generation;
                if(registered)s.move=c.move;
            }
        }
    }
    trace::Publish(r.scope,s);
}
inline void Observe(Row& r){
    if(!r.direction){
        if(r.cast.ids[0]==Remote||r.cast.ids[0]==Local)r.direction=1;
        else if(r.cast.ids[1]==Remote||r.cast.ids[1]==Local)r.direction=2;
    }
    if(!r.manager&&r.site!=Site::Pad&&r.site!=Site::Input){
        if(r.index==~0u)r.index=r.indices[r.seat==2?1:0];
        mem::Handle h{};
        if(r.index<2&&mem::Read(mem::game+melee_camera_events::CameraHandles+sizeof(h)*r.index,h))r.manager=mem::Resolve(h);
    }
    if(r.site!=Site::Render)RescueView(r,{});
    if(r.site!=Site::Render&&r.site!=Site::ControllerBefore&&r.site!=Site::ControllerAfter&&r.site!=Site::BeforeMix)return;
    view::View v{};v.position=r.after.position;v.rotation=r.after.rotation;v.valid=r.after.valid;
    view::Stack(r.manager,v);
    if(r.site==Site::Render)RescueView(r,v);
    if(!v.stack)return;
    r.stack=true;r.selector=v.head.selector;r.next=v.next.selector;r.matches=v.head.matches;
    r.blend=v.head.blend;r.phase=v.head.phase;
    Id sentinel{},node{};mem::Handle h{};
    if(!mem::Read(r.manager+0x108,sentinel)||!sentinel||!mem::Read(sentinel+8,node)||!node||node==sentinel||
       !mem::Read(node+0x10,h)||h.generation!=v.head.generation)return;
    const auto body=mem::Resolve(h);if(!body)return;
    if(!r.controller)r.controller=body;
    if(r.site==Site::BeforeMix){
        const auto location=ReadPose(body+0x2f0,0x34);
        if(location.valid&&location.position==r.before.position&&location.rotation==r.before.rotation)
            r.before=location;
    }
}
inline void Frame(){
    if(!ring.enabled||!stamp)return;
    const auto error=GetLastError();
    static Cast prior{};
    static std::atomic_flag sampling{};
    if(sampling.test_and_set(std::memory_order_acquire)){SetLastError(error);return;}
    Cast c{};const auto body=mem::Player(1);
    const auto seen=body?tw_player_paired::detail::Observe(mem::game,body,true):tw_player_paired::detail::Observation{};
    if(body&&seen.action.live){
        c.action=seen.action.live;
        if(!Registered(c)||c.generation!=seen.action.generation)c={};
    }
    if(prior.action&&(prior.action!=c.action||prior.generation!=c.generation||prior.move!=c.move)){
        auto r=Begin(Site::Release);r.cast=prior;r.seat=2;Save(r,true,false,true);
    }
    if(c.action){
        auto r=Begin(Site::Swing);c.lives=r.cast.lives;c.seats=r.cast.seats;
        r.cast=c;r.seat=2;Save(r,true);
    }
    prior=c;sampling.clear(std::memory_order_release);SetLastError(error);
}
inline void Render(Id destination){
    if(!ring.enabled||!destination||!coop_death_camera::MainDestination(destination,0x130))return;
    auto r=Begin(Site::Render);r.manager=destination-0x130;r.render=++ring.renders;
    r.after=ReadPose(destination,0x30);Save(r);
}
inline void __fastcall Controller(Id body,Id event,Id target,unsigned after){
    const auto error=GetLastError();auto r=Begin(after?Site::ControllerAfter:Site::ControllerBefore,0xb7f232);
    r.controller=body;r.anchor=event;r.function=target-mem::game;
    r.after=ReadPose(body+0x2f0,0x34);r.known=true;
    Save(r,r.seat==2,true);SetLastError(error);
}
extern "C" {
    void NrImpactController();
    extern void* NrImpactContinue;
    extern void* NrImpactObserver;
}
using MixFn=Id(__fastcall*)(Id,Id,unsigned,Id,float,std::uint8_t);
using ApplyFn=Id(__fastcall*)(Id,Id,Id,float);
inline MixFn stockMix{};inline ApplyFn stockApply{};
inline r21_enemy_evaluation::FiberValues<Id> currentMix;
inline Id __fastcall Mix(Id self,Id output,unsigned index,Id pose,float scale,std::uint8_t flag){
    const auto error=GetLastError();
    auto r=Begin(Site::BeforeMix,reinterpret_cast<Id>(_ReturnAddress())-mem::game);
    r.request=++ring.requests;r.index=index;r.target=self;r.scale=scale;r.before=ReadPose(pose);
    Save(r);SetLastError(error);
    struct Call {Id self,output;unsigned index;Id pose;float scale;std::uint8_t flag;Id result;};
    Call call{self,output,index,pose,scale,flag,0};
    currentMix.Within(&r.request,[](void* raw){
        auto& c=*static_cast<Call*>(raw);
        c.result=stockMix(c.self,c.output,c.index,c.pose,c.scale,c.flag);
    },&call);
    const auto result=call.result;
    const auto after=GetLastError();auto end=Begin(Site::AfterMix,r.caller);
    end.parent=r.request;end.index=index;end.target=self;end.before=r.before;end.after=ReadPose(pose);
    end.result=result;end.known=true;Save(end);SetLastError(after);return result;
}
inline Id __fastcall Apply(Id item,Id output,Id pose,float scale){
    const auto error=GetLastError();auto r=Begin(Site::Contribution,0x1f247da);
    if(item>=mem::game+0x955ae10&&item<mem::game+0x955ae10+100*0x78)
        r.index=unsigned((item-mem::game-0x955ae10)/(50*0x78));
    if(const auto* parent=currentMix.Current())r.parent=*parent;
    r.target=item;r.before=ReadPose(pose);r.scale=scale;
    mem::Read(item+8,r.anchor);mem::Read(item+0x10,r.cue);
    SetLastError(error);const auto result=stockApply(item,output,pose,scale);
    const auto after=GetLastError();r.after=ReadPose(result);r.result=result;r.known=true;
    camera_history::Details d{};
    if(r.index<2&&(item-mem::game-0x955ae10)%0x78==0)d.slot=1+(item-mem::game-0x955ae10)/0x78;
    Save(r,false,false,false,d);SetLastError(after);
    return result;
}
inline bool Prepare(Id base){
    for(auto pin:retail::impact::Pins)if(!pin_match::Matches(base,pin))return false;
    if(!active.Prepare())return false;
    stockPad=reinterpret_cast<PadFn>(base+0x1b77c50);
    if(MH_CreateCallHook(reinterpret_cast<void*>(base+0x1b7785e),reinterpret_cast<void*>(stockPad),
       reinterpret_cast<void*>(&Pad))!=MH_OK)return false;
    if(!ring.enabled)return true;
    if(!currentMix.Prepare())return false;
    NrImpactContinue=reinterpret_cast<void*>(base+0xb7f235);NrImpactObserver=reinterpret_cast<void*>(&Controller);
    stockApply=reinterpret_cast<ApplyFn>(base+0x1f22750);
    stamp=&Stamp;observe=&Observe;renderTap=&Render;
    return MH_CreateHook(reinterpret_cast<void*>(base+0xb7f22f),reinterpret_cast<void*>(&NrImpactController),nullptr)==MH_OK&&
        MH_CreateHook(reinterpret_cast<void*>(base+0x1f24640),reinterpret_cast<void*>(&Mix),reinterpret_cast<void**>(&stockMix))==MH_OK&&
        MH_CreateCallHook(reinterpret_cast<void*>(base+0x1f247da),reinterpret_cast<void*>(stockApply),reinterpret_cast<void*>(&Apply))==MH_OK;
}
}
