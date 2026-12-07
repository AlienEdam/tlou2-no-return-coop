#pragma once
#include "rendered_stage.hpp"
#include "animation_native.hpp"
#include "enemy_animation.hpp"
#include "paired_phase_evidence.hpp"

namespace standalone::rendered_native {
namespace mem=native_join::native;
using namespace rendered_stage;
using Pin=tw_player_locator::Pin;
inline constexpr Pin Pins[]{
    {"command dispatch holds the exact command address in r12",0x169af30,0x2e,0xa50612334f298ef3ULL},
    {"clip command chooses its compatible hierarchy",0x169b1ab,0x3f,0x4182e311169fb94aULL},
    {"terminator passes execution context to the slot finalizer",0x169b17a,0xf,0xc25405940db2e66eULL},
    {"slot finalizer consumes the current joint block",0x218b310,0x25,0xf25ab3bfaf494babULL},
    {"empty command gets reference locals from the render hierarchy",0x169bb36,0x7b,0x589f2a2d9792aaf8ULL},
    {"reference joint indexed as three vectors per joint",0x218ab67,0x47,0x2409a0f34d588364ULL},
    {"object visibility wrapper inverts all-views hidden predicate",0xd4a551,0x1e,0xddfe1ee109c4daa5ULL},
    {"object visibility component",0x1b02d10,8,0x2333637175aaa7e5ULL},
    {"view masks or current render frame",0x1483aa0,0x6a,0x6d4bcfb514ae2b9aULL},
    {"native manager table",0x1270a80,0xe,0xa5a5ddf8cfb071fcULL},
    {"set-visible wrapper calls the object helper",0xd5e985,0xf,0x4a0e0ba29fb62b50ULL},
    {"visibility helper dispatches show or hide and returns output",0xd6eac0,0x199,0xcbf7e3529b231198ULL},
    {"animation job resolves handle and selects the post evaluation",0x17b9980,0x1b2,0x6a5e4ce7c89dc0f9ULL},
    {"playable pose pass calls attachment update",0xdbb2b8,8,0xe911e71fdee8b4b9ULL},
    {"character attachment evaluation",0x1ceb380,0x46,0x44c5f0ce21a78dc1ULL},
    {"job 0x20 resolves a related handle before writing its world locator",0xdbdfc1,0x27,0xda6cf38fe1a0c4cbULL},
    {"job 0x20 passes the resolved receiver to the world pose setter",0xdbe02b,0x1d,0xd6be685e195d6cf0ULL},
    {"playable locator refresh on the actual receiver",0xdb7fa0,0x77,0x3a42e2cd73dd2d80ULL}
};
inline bool Current(Binding b,Id id){
    Id actual{};std::uintptr_t slot{};
    return b.actor&&b.slot&&b.generation&&id&&mem::Resolve({b.slot,b.generation,0})==b.actor&&
           mem::Read(b.actor+0x80,slot)&&slot==b.slot&&mem::Read(b.actor+0xc0,actual)&&actual==id;
}
inline Binding Resolve(mem::Handle h,Id id){
    Binding b{mem::Resolve(h),h.slot,h.generation};return Current(b,id)?b:Binding{};
}
inline Visibility QueryVisibility(std::uintptr_t actor,std::uintptr_t& component){
    // is-object-visible? negates Hidden(component, -1). Reproduce its two integer tests
    // on a stable observation. A missing component or frame manager is unknown.
    std::uintptr_t manager{},again{},sameManager{};
    std::array<std::uint8_t,2> views{},confirmed{};
    std::int64_t last{},frame{},lastAgain{},frameAgain{};
    if(!mem::Read(actor+0x1b0,component)||!component||
       !mem::Read(mem::game+0x4250bb0+sizeof(void*),manager)||!manager||
       !mem::Read(component+0x48,views)||!mem::Read(component+0x50,last)||!mem::Read(manager+0x48,frame)||
       !mem::Read(component+0x48,confirmed)||confirmed!=views||!mem::Read(component+0x50,lastAgain)||last!=lastAgain||
       !mem::Read(manager+0x48,frameAgain)||frame!=frameAgain||!mem::Read(actor+0x1b0,again)||again!=component||
       !mem::Read(mem::game+0x4250bb0+sizeof(void*),sameManager)||manager!=sameManager)return {};
    return ObjectVisibility(views[0],views[1],last,frame);
}
struct Command {Id scope{},id{},tick{},caller{};mem::Handle handle{};bool visible{};};
inline std::mutex commandLock;
inline std::array<Command,32> commands{};
inline unsigned commandNext{};
struct VisibilityEvent {
    ConcealedModel model{};Id spawner{},tick{},caller{},frame{};unsigned occurrence{},before{},after{};
    const char* writer{};
};
struct VisibilitySlot {ConcealedModel hidden{};Id order{};};
inline std::array<VisibilitySlot,encounter_join::MaxEnemies> visibilitySlots{};
inline std::array<VisibilityEvent,512> visibilityEvents{};
inline Id visibilityCount{},visibilityOrder{};
inline std::string VisibilityJson(){
    std::ostringstream out;out<<"{\"events\":[";std::lock_guard lock(commandLock);
    const auto first=visibilityCount>visibilityEvents.size()?visibilityCount-visibilityEvents.size():0;
    for(Id n=first;n<visibilityCount;++n){
        const auto& e=visibilityEvents[n%visibilityEvents.size()];const auto& m=e.model;
        if(n!=first)out<<',';
        out<<"{\"scope\":"<<m.scope<<",\"spawner\":"<<e.spawner<<",\"occurrence\":"<<e.occurrence
           <<",\"id\":"<<m.id<<",\"handle\":"<<m.slot<<",\"generation\":"<<m.generation<<",\"model\":"<<m.model
           <<",\"rig\":"<<m.rig<<",\"activeViews\":"<<unsigned(m.views)<<",\"beforeMask\":"<<e.before<<",\"afterMask\":"<<e.after
           <<",\"render\":"<<e.frame<<",\"tick\":"<<e.tick<<",\"callerRva\":"<<e.caller<<",\"writer\":\""<<e.writer<<"\"}";
    }
    out<<"],\"dropped\":"<<first<<'}';return out.str();
}
inline bool RestoreMask(std::uintptr_t model,std::uint8_t mask){
    __try{return _InterlockedCompareExchange8(reinterpret_cast<volatile char*>(model+0x48),static_cast<char>(mask),0)==0;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
using SetVisibleFn=void*(__fastcall*)(void*,std::uintptr_t,std::uint8_t);
inline SetVisibleFn stockSetVisible{};
inline void* __fastcall Visible(void* out,std::uintptr_t actor,std::uint8_t visible){
    const auto error=GetLastError();
    const auto scope=enemies::scopeVersion.load();
    Command cmd{};
    if(actor&&scope&&enemies::worldActive.load()&&enemy_animation::Family(actor)==1){
        const auto who=guest_combat::Identify(actor);
        if(who.id&&who.Matches(actor)){
            const auto caller=reinterpret_cast<std::uintptr_t>(_ReturnAddress());
            cmd={scope,who.id,GetTickCount64(),caller>=mem::game&&caller-mem::game<0x4000000?caller-mem::game:0,who.handle,visible!=0};
        }
    }
    unsigned index{};enemy_animation::Map map{};Id component{},rig{},order{};
    Visibility before{};
    const auto eligible=[&]{
        if(!cmd.tick||enemy_animation::host||!enemies::worldActive||scope!=enemies::scopeVersion||
           !native_join::shared.actorAllowed||!enemy_animation::StillMapped(map,cmd.handle.slot))return false;
        const auto v=enemies::book.TrialView(map.spawner,map.occurrence);
        return v.alive&&v.peerAlive&&v.paired&&!v.friendly&&!v.killed&&!v.peerKilled&&v.key.id==cmd.id&&v.peerId==map.peerId&&
               cmd.handle.generation==map.generation&&Current({actor,cmd.handle.slot,cmd.handle.generation},cmd.id);
    };
    if(cmd.tick&&!enemy_animation::host&&enemy_animation::Find(actor,0,0,index,map)&&index<visibilitySlots.size()&&
       eligible()&&mem::Read(actor+0x1c0,rig)&&rig){
        before=QueryVisibility(actor,component);
        std::lock_guard g(commandLock);order=++visibilityOrder;visibilitySlots[index].order=order;
    }
    SetLastError(error);auto* result=stockSetVisible(out,actor,visible);const auto after=GetLastError();
    Id sameModel{},sameRig{};
    if(order&&before.known&&eligible()&&mem::Read(actor+0x1c0,sameRig)&&sameRig==rig){
        auto state=QueryVisibility(actor,sameModel);
        if(state.known&&sameModel==component){
            const ConcealedModel identity{scope,cmd.id,cmd.handle.slot,component,rig,cmd.handle.generation,before.mask,before.views};
            std::lock_guard g(commandLock);
            auto& slot=visibilitySlots[index];
            if(slot.order==order){
                const char* writer=visible?"native show":"native hide";
                if(!visible){
                    if(before.mask&&!state.mask)slot.hidden=identity;
                    else if(!slot.hidden.Matches(identity)||state.mask)slot.hidden={};
                }else{
                    const auto mask=slot.hidden.Restore(identity,before,state);
                    if(mask&&Current({actor,cmd.handle.slot,cmd.handle.generation},cmd.id)&&scope==enemies::scopeVersion&&
                       mem::Read(actor+0x1b0,sameModel)&&sameModel==component&&mem::Read(actor+0x1c0,sameRig)&&sameRig==rig&&
                       RestoreMask(component,mask)){writer="restore after native show";state=QueryVisibility(actor,sameModel);}
                    slot.hidden={};
                }
                visibilityEvents[visibilityCount++%visibilityEvents.size()]={identity,map.spawner,cmd.tick,cmd.caller,
                    static_cast<Id>(state.frame),map.occurrence,before.mask,state.mask,writer};
            }
        }
    }
    if(cmd.tick&&scope==enemies::scopeVersion.load()){
        std::unique_lock g(commandLock,std::try_to_lock);
        if(g)commands[commandNext++%commands.size()]=cmd;
    }
    SetLastError(after);return result;
}
inline Participant Read(Binding b,Id id,Id scope){
    Participant p{};
    if(!Current(b,id))return p;
    // Read the rig even if the logical BoundFrame is temporarily unavailable.
    p.pose.hasBody=animation::TraceBody(b.actor,p.pose.body);
    std::uintptr_t rig{},again{};
    if(mem::Read(b.actor+0x1c0,rig)&&rig){
        p.pose.hasRig=animation::TraceSkeleton(b.actor,p.pose.rig)&&mem::Read(b.actor+0x1c0,again)&&again==rig;
        if(p.pose.hasRig)p.rig=rig;
    }
    p.visibility=QueryVisibility(b.actor,p.model);
    if(!Current(b,id))return {};
    p.binding=b;p.id=id;
    std::unique_lock g(commandLock,std::try_to_lock);
    if(g)for(const auto& c:commands)
        if(c.scope==scope&&c.id==id&&c.handle.slot==b.slot&&c.handle.generation==b.generation&&c.tick>p.visibilityRequestTick){
            p.visibilityRequestTick=c.tick;p.visibilityRequestCaller=c.caller;p.requestedVisible=c.visible;
        }
    return p;
}
inline mem::Handle Job(void* data){
    mem::Handle h{};const auto at=reinterpret_cast<std::uintptr_t>(data);
    if(!data||!mem::Read(at+0x1b8,h.slot)||!mem::Read(at+0x1c0,h.generation))return {};
    return h;
}
inline bool SampleStage(const Request& req,Sample& out,mem::Handle evaluated){
    const auto& s=req.stage;
    const auto local=mem::Seat(0),copy=mem::Seat(1);
    const auto a=mem::Resolve(local),b=mem::Resolve(copy);
    if((a&&a==b)||(local.slot&&local==copy)||s.scope!=enemies::scopeVersion.load()||!native_join::shared.actorAllowed.load())return false;
    const bool host=enemy_animation::host.load();
    const Id id=host?s.host:s.guest,peer=host?s.guest:s.host;
    enemy_animation::Map map{};unsigned index{};
    const bool mapped=enemy_animation::Find(0,s.spawner,static_cast<std::uint16_t>(s.occurrence),index,map)&&
                      map.scope==s.scope&&map.id==id&&map.peerId==peer;
    if(mapped)out.mappedBody=map.actor;
    mem::Handle target{req.binding.slot,req.binding.generation,0};
    if(!target.slot&&mapped)target={map.handle,map.generation,0};
    // The job carries its own verified handle. It can establish a signed ID when a map is briefly unavailable.
    if(!req.binding.slot&&evaluated.slot&&(!mapped||map.generation==evaluated.generation)&&!Resolve(target,id).actor)
        target=evaluated;
    // A new address may carry the enrolled handle. A recycled handle cannot.
    const auto npc=Resolve(target,id);
    if(evaluated.slot&&(evaluated!=target||!npc.actor))return false;
    if(npc.actor){
        if(npc.actor==a||npc.actor==b||enemy_animation::Family(npc.actor)!=1)return false;
        out.infected=Read(npc,id,s.scope);
    }
    const bool swingJob=s.infectedSwing&&evaluated.slot&&out.infected.pose.hasRig&&
                        out.infected.visibility.known&&out.infected.visibility.frame>0;
    if(npc.actor&&(!s.ended||swingJob)){
        const auto player=s.owner?a:b;
        // On the infected channel the attacking owner's PC can target either seat.
        // Match the signed move and the two handles in the native controller on this PC.
        const auto action=player_dodge::StageController(guest_combat::Identify(npc.actor),npc.actor);
        std::array<mem::Handle,4> roles{};
        const bool readRoles=action&&action->instance&&mem::Read(action->instance+0x1108,roles)&&
                             victim_roots::NoActor(roles[2])&&victim_roots::NoActor(roles[3]);
        if(swingJob){
            auto& d=out.swingDraw;
            d.render=static_cast<Id>(out.infected.visibility.frame);d.actor=id;d.generation=npc.generation;
            d.rig=out.infected.pose.rig;
            int role=-1;Id clip{};
            if(readRoles&&((roles[0]==target)!=(roles[1]==target))){
                role=roles[0]==target?0:1;
                const auto def=tw_player_dodge_root::CurrentDefinition(*action);
                std::array<mem::Handle,4> checked{};
                if(!victim_roots::RoleClip(def,role,clip)||tw_player_dodge_root::CurrentDefinition(*action)!=def)clip=0;
                if(!mem::Read(action->instance+0x1108,checked)||roles!=checked){role=-1;clip=0;}
            }
            if(action&&action==player_dodge::StageController(guest_combat::Identify(npc.actor),npc.actor)){
                d.controllerKnown=true;d.move=action->name;d.actionGeneration=action->generation;
                d.role=role;d.definitionClip=clip;
            }
        }
        if(!s.ended&&readRoles){
            const auto partnerHandle=roles[0]==target?roles[1]:roles[1]==target?roles[0]:mem::Handle{};
            const auto paired=mem::Resolve(partnerHandle);
            if(paired&&(s.playerChannel?paired==player:(paired==a||paired==b))){
                const auto other=player_dodge::StageController(guest_combat::Identify(paired),paired);
                out.tracedParticipant=paired;
                out.nativePair=other&&other->instance&&(action->name==s.move||other->name==s.move)&&
                    (*action==*other||(action->lineage.Valid()&&action->lineage==other->lineage));
                if(out.nativePair&&melee_trace::memory.load()){
                    for(const auto* accepted:{&*action,&*other})
                        melee_trace::Edge(melee_trace::Binding,15,0,0,{s.wire,s.episode,accepted->instance,accepted->generation,s.playerChannel},s.scope);
                    for(unsigned role=0;role<2;++role)
                        melee_trace::Edge(melee_trace::Binding,roles[role]==target?1:0,0,0,
                            {roles[role]==target?npc.actor:paired,0,roles[role].slot,roles[role].generation,0},s.scope);
                }
            }
        }
    }
    if(!out.infected.binding.actor){out.infected.id=id;out.infected.binding={0,target.slot,target.generation};}
    Id p0{},p1{};
    if(a&&mem::Read(a+0xc0,p0))out.physical=Read({a,local.slot,local.generation},p0,s.scope);
    if(b&&mem::Read(b+0xc0,p1))out.partner=Read({b,copy.slot,copy.generation},p1,s.scope);
    return (!out.infected.binding.actor||Current(out.infected.binding,id))&&
           s.scope==enemies::scopeVersion.load()&&host==enemy_animation::host.load()&&
           local==mem::Seat(0)&&copy==mem::Seat(1)&&mem::Resolve(local)==a&&mem::Resolve(copy)==b&&
           native_join::shared.actorAllowed.load();
}
inline Id RenderFrame(){
    return enemies::WaveFrame();
}
inline void OrdinaryWrite(unsigned role,std::uintptr_t actor,const bystander::Pose& pose,const char* writer){
    const auto who=guest_combat::Identify(actor);const auto scope=enemies::scopeVersion.load();
    if(!who.id||!who.Matches(actor)||!native_join::shared.actorAllowed||!enemies::worldActive)return;
    if(role==1){
        const auto action=player_dodge::StageController(who,actor);
        if(!action||action->instance||bystander::Enemy(actor))return;
    }
    bystander::evidence::journal.Ordinary(scope,role,{actor,who.id,who.handle.slot,who.handle.generation},RenderFrame(),pose,writer);
}
inline void AfterPairPass(unsigned role,std::uintptr_t actor,Id now){
    auto& log=bystander::evidence::journal;
    if(!log.Wants(role)||!actor||!native_join::shared.actorAllowed.load())return;
    const auto scope=enemies::scopeVersion.load(),frame=RenderFrame();
    // r217 (GOAL 59): animation jobs also run for weapons and props. Only a character body
    // reaches the native action reads: role 0 is a player seat (AfterSeat), role 1 an NPC.
    if(bystander::WantsOrdinary(role)&&(role==0?actor==mem::Player(0):!bystander::Enemy(actor)&&enemy_animation::Family(actor)!=0)){
        const auto who=guest_combat::Identify(actor);
        const auto native=player_dodge::StageController(who,actor);bystander::Pose shown{};
        if(native&&!native->instance&&bystander::native::Displayed(who,actor,shown)&&bystander::native::ownerBodies[role].load()!=actor&&
           player_dodge::StageController(who,actor)==native&&frame==RenderFrame())
            log.Ordinary(scope,role,{actor,who.id,who.handle.slot,who.handle.generation},frame,shown,"owner native ordinary evaluation");
    }
    log.After(scope,now,frame,role,actor,[&](const bystander::evidence::Body& b,tw_trace::Pose& out){
        const Binding binding{actor,b.slot,b.generation};
        if(!Current(binding,b.id))return false;
        std::uintptr_t rig{},again{};
        return mem::Read(actor+0x1c0,rig)&&rig&&animation::TraceSkeleton(actor,out)&&
            mem::Read(actor+0x1c0,again)&&again==rig&&Current(binding,b.id)&&frame==RenderFrame()&&
            scope==enemies::scopeVersion.load()&&native_join::shared.actorAllowed.load();
    });
}
inline void ProbeWriter(ordinary_transition::WriterBracket& bracket,bool after){
    if(!enemies::worldActive||native_join::practiceProfile)return;
    auto& w=bracket.sample;auto& a=bracket.identity;
    const auto scope=enemies::scopeVersion.load();
    if(!after){
        a=ordinary_transition::journal.Retained(scope,w.actor);
        if(!a.id)return;
        bracket.open=ordinary_transition::journal.OpenGap(scope,w.actor,a.id,a.generation);
        if(!bracket.open)return;
        w.caller=w.caller>=mem::game&&w.caller-mem::game<0x4000000?w.caller-mem::game:0;
    }
    const Binding binding{w.actor,a.nativeHandle,a.generation};Id look{};
    if(a.key.scope!=scope||!Current(binding,a.id)||!mem::Read(w.actor+0x180,look)||look!=a.look){bracket.open=0;return;}
    tw_trace::Pose body{},rig{};
    const auto frame=RenderFrame();
    if(animation::TraceBody(w.actor,body))(after?w.bodyAfter:w.bodyBefore)=ordinary_transition::Position(body.position);
    if(animation::TraceSkeleton(w.actor,rig))(after?w.rigAfter:w.rigBefore)=ordinary_transition::Position(rig.position);
    if(!Current(binding,a.id)||frame!=RenderFrame()||scope!=enemies::scopeVersion.load()){bracket.open=0;return;}
    if(after){w.tick=GetTickCount64();w.frame=frame;ordinary_transition::journal.Writer(a,bracket.open,w);}
}
using TransformWriter=std::uintptr_t(__fastcall*)(std::uintptr_t,const void*);
inline std::array<TransformWriter,std::size(tw_player_root_commit::Writers)> stockTransform{};
template<unsigned I> inline std::uintptr_t __fastcall Transform(std::uintptr_t actor,const void* value){
    const auto* label=I==0&&ordinary_transition::ordinaryFrameSetter?"ordinary frame object locator":tw_player_root_commit::Writers[I].name;
    ordinary_transition::WriterBracket bracket(actor,label,reinterpret_cast<std::uintptr_t>(_ReturnAddress()));
    if constexpr(I==1){
        melee_trace::Call edge(melee_trace::World,actor,melee_trace::Word(value),0,0,_ReturnAddress());
        return edge.Result(stockTransform[I](actor,value));
    }
    return stockTransform[I](actor,value);
}
using TeleportFn=std::uint64_t*(__fastcall*)(std::uint64_t*,std::uint64_t,const std::uint64_t*,void*);
inline TeleportFn stockTeleport{};
inline std::uint64_t* __fastcall Teleport(std::uint64_t* result,std::uint64_t count,const std::uint64_t* args,void* context){
    const auto error=GetLastError();Id id{};
    if(count>=2&&args&&enemies::worldActive&&!native_join::practiceProfile)mem::Read(reinterpret_cast<Id>(args),id);
    const auto watched=ordinary_transition::journal.ById(enemies::scopeVersion.load(),id);
    if(watched.actor)enemies::CancelReleasedMotion(watched.actor);
    SetLastError(error);
    ordinary_transition::WriterBracket bracket(watched.actor,"npc-teleport-to",reinterpret_cast<std::uintptr_t>(_ReturnAddress()));
    return stockTeleport(result,count,args,context);
}
inline void OrdinaryPoseBoundary(void* data,unsigned pass){
    if(!data||!enemies::worldActive||native_join::practiceProfile)return;
    const auto h=Job(data);const auto actor=mem::Resolve(h);
    if(!actor||!h.generation)return;
    const auto scope=enemies::scopeVersion.load();const auto retained=ordinary_transition::journal.Retained(scope,actor);
    Id id{},look{};
    if(!retained.id||retained.nativeHandle!=h.slot||retained.generation!=h.generation||
       !mem::Read(actor+0xc0,id)||id!=retained.id||!mem::Read(actor+0x180,look)||look!=retained.look)return;
    const auto frame=RenderFrame();tw_trace::Pose rig{};
    if(pass==0)ordinary_transition::journal.BeginJob(scope,actor,id,h.generation,frame);
    if(frame&&animation::TraceSkeleton(actor,rig)&&Current({actor,h.slot,h.generation},id)&&mem::Read(actor+0x180,look)&&look==retained.look&&
       scope==enemies::scopeVersion.load()&&frame==RenderFrame())
        ordinary_transition::journal.PosePass(scope,actor,id,h.generation,frame,pass,ordinary_transition::Position(rig.position));
}
inline void ObserveOrdinary(mem::Handle h){
    if(!enemies::worldActive||!h.slot||!h.generation)return;
    const auto actor=mem::Resolve(h);Id id{};const auto scope=enemies::scopeVersion.load();
    if(!actor||!mem::Read(actor+0xc0,id)||!ordinary_transition::journal.Watching(scope,actor,h.slot,h.generation,id))return;
    const auto frame=RenderFrame();if(!frame)return;
    tw_trace::Pose body{},rig{};
    const bool b=animation::TraceBody(actor,body),r=animation::TraceSkeleton(actor,rig);
    if(frame!=RenderFrame()||scope!=enemies::scopeVersion.load()||!Current({actor,h.slot,h.generation},id))return;
    if(r)melee_trace::ExistingDraw(1,scope,actor,id,h.generation,frame,rig,GetTickCount64());
    if(b&&r&&!enemy_animation::host)enemies::ObserveReturn(actor,h.slot,h.generation,id,scope,frame,body,rig);
    using namespace ordinary_transition;
    ordinary_transition::journal.Post(scope,actor,id,h.generation,frame,b?std::optional{Position(body.position)}:std::nullopt,
        r?std::optional{Position(rig.position)}:std::nullopt);
}
// Read evaluated core-local transforms. World and root motion do not enter the fingerprint.
inline Id CorePoseFingerprint(Id actor){
    namespace mt=melee_trace;
    Id instance{},resource{},hier{},locals{},again{};unsigned bones{},offset{};std::uint16_t core{};
    if(!mt::Argument(actor+0x1c0,instance)||!instance||!mt::Argument(instance+0x28,resource)||!resource||
       !mt::Argument(resource+0x48,bones)||!bones||bones>animation::MaxBones||
       !mt::Argument(resource+0x50,hier)||!hier||!mt::Argument(instance+0xd8,again)||again!=hier||
       !mt::Argument(hier+0x2c,offset)||!offset||offset>=0x1000000||
       !mt::Argument(hier+offset+0x12,core)||core<2||core>bones||
       !mt::Argument(instance+0xe0,locals)||!locals)return 0;
    Id hash=14695981039346656037ull;
    for(unsigned joint=1;joint<core;++joint){
        animation::Bone local{};
        if(!mt::Argument(locals+joint*sizeof(local),local))return 0;
        for(unsigned lane=0;lane<local.size();++lane){
            if(lane==3||lane==11)continue;
            const auto value=local[lane];if(!std::isfinite(value))return 0;
            hash=(hash^std::bit_cast<std::uint32_t>(value))*1099511628211ull;
        }
    }
    return mt::Argument(actor+0x1c0,again)&&again==instance&&mt::Argument(instance+0xe0,again)&&again==locals&&
           mt::Argument(instance+0x28,again)&&again==resource?hash:0;
}
// Reuse the established post-pass skeleton reader on the validated signed handle.
inline void TraceWindowPost(unsigned role,Id actor,mem::Handle job,Id now){
    namespace mt=melee_trace;
    if(!mt::memory.load(std::memory_order_relaxed))return;
    mt::View v{};auto& watch=mt::windows[role];
    if(!watch.Get(v)||v.key.scope!=mt::currentScope.load()||now<v.start||now>v.through||!v.slot)return;
    if(role==1){if(job.slot!=v.slot||job.generation!=v.generation)return;actor=v.actor;}
    if(actor!=v.actor||!mt::MaySample())return;
    mt::Charge charge(mt::frames.load());mt::ErrorState keep;
    auto valid=[&]{
        Id body{},slot{},entity{};unsigned generation{};
        return mt::Argument(v.slot+8,body)&&body==actor&&mt::Argument(actor+0x80,slot)&&slot==v.slot&&
            mt::Argument(actor+0x94,generation)&&generation==v.generation&&mt::Argument(actor+0xc0,entity)&&entity==v.id;
    };
    auto render=[&]{
        Id manager{},frame{};return mt::Argument(mem::game+0x4250bb0+sizeof(void*),manager)&&manager&&
            mt::Argument(manager+0x48,frame)?frame:Id{};
    };
    if(!valid())return;
    const auto frame=render();if(!frame)return;
    if(v.observer&&(v.mask&mt::Evaluated)&&!(v.mask&(mt::Last|mt::Remove|mt::OrdinaryDraw))&&
       watch.poseRender.exchange(frame)!=frame){
        const auto hash=CorePoseFingerprint(actor);
        mt::View live{};
        if(hash&&frame==render()&&valid()&&watch.Get(live)&&live.key.scope==v.key.scope&&
           live.key.ticket==v.key.ticket&&live.key.wire==v.key.wire&&live.clip==v.clip&&live.mask==v.mask&&live.observer){
            const auto& k=v.key;
            evaluated_pose_runs::journal.Draw({k.scope,k.wire,k.ticket,k.stage,k.move,k.spawner,k.ordinal,k.host,k.guest,
                v.id,v.generation,v.clip,static_cast<unsigned>(k.channel),role},frame,now,
                std::bit_cast<float>(static_cast<mt::D>(v.phaseWeight)),hash);
        }
    }
    if(frame==watch.lastRender.load())return;
    const auto ordinary=watch.firstOrdinary.load();if((v.mask&mt::OrdinaryDraw)&&ordinary&&frame>ordinary+2)return;
    tw_movement::Locator pose{};
    if(animation::TraceSkeletonWith(actor,pose,[](auto address,auto& value){return mt::Argument(address,value);})&&
       frame==render()&&valid())
        mt::ExistingDraw(role,v.key.scope,actor,v.id,static_cast<unsigned>(v.generation),frame,pose,now);
}
inline void PlaceTerminalEnemy(mem::Handle job,Id now){
    namespace by=bystander::native;
    namespace ea=enemy_animation;
    const auto d=by::terminalDraw.load();
    if(!d||!d->world[1]||job!=d->pair.defender.handle||!by::TerminalCurrent(*d,1,now))return;
    const auto body=d->pair.defenderBody;
    unsigned index{};ea::Map m{};
    if(!ea::worldJoint||!ea::Find(body,0,0,index,m)||m.scope!=d->scope||m.handle!=job.slot||m.generation!=job.generation||
       m.id!=d->pair.defender.id||m.spawner!=d->stage.target.spawner||m.occurrence!=d->stage.target.occurrence)return;
    auto& s=ea::slots[index];
    if(s.busy.test_and_set())return;
    struct Release {std::atomic_flag& flag;~Release(){flag.clear();}} release{s.busy};
    const auto same=[&]{return ea::StillMapped(m,job.slot)&&ea::Bind(m,s.layout,GetTickCount64(),true);};
    const auto current=[&]{return by::terminalDraw.load()==d&&by::TerminalCurrent(*d,1,GetTickCount64());};
    if(!same()||!current()||s.rootView.actor.load())return;
    auto& layout=s.layout;victim_root::Matrix original{},corrected{};player_math::Pose before{};
    if(!mem::Read(layout.instance+0x40,original)||!animation::ValidRoot(original)||!player_math::RigidRoot(original,before))return;
    const auto basis=pair_alignment::FromNative(before.position,before.rotation);
    const auto& wanted=*d->world[1];
    if(pair_alignment::SamePlayerPose(basis,wanted)){if(current())d->rigs->Record(1,basis);return;}
    if(!victim_root::Rebase(original,basis,wanted,corrected)||!current())return;
    const victim_root::Buffers buffers{layout.instance,layout.worldMask,layout.rig.count,layout.rig.core};
    if(victim_root::Replace(buffers,original,corrected,ea::worldJoint)&&current()){
        bystander::Pose drawn{};
        if(by::Displayed(d->pair.defender,body,drawn)&&current())d->rigs->Record(1,drawn);
        return;
    }
    if(same())victim_root::Replace(buffers,corrected,original,ea::worldJoint);
}
#include "gunshot_draw_native.inl"
inline void AfterJob(void* data){
    const auto now=GetTickCount64();
    PlaceTerminalEnemy(Job(data),now);
    if(bystander::evidence::journal.Wants(1))AfterPairPass(1,mem::Resolve(Job(data)),now);
    const auto postJob=Job(data);TraceWindowPost(1,0,postJob,now);ObserveOrdinary(postJob);
    if(gunshot_draw::activeMask.load(std::memory_order_relaxed))wound_draw::Post(postJob,now);
    if(!enemy_animation::host&&enemies::worldActive&&enemies::waveOrders.WantsDraw()){
        const auto link=enemies::channel.Raw();const auto actor=mem::Resolve(postJob);
        enemy_animation::Map map{};unsigned index{};Id id{},model{},rig{};
        if(actor&&enemy_animation::Find(actor,0,0,index,map)&&map.scope==enemies::scopeVersion.load()&&
           map.generation==postJob.generation&&map.handle==postJob.slot&&
           mem::Read(actor+0xc0,id)&&mem::Read(actor+0x1c0,rig)&&rig){
            const auto visible=QueryVisibility(actor,model);
            const auto binding=enemies::book.TrialView(map.spawner,map.occurrence);
            if(binding.paired&&binding.alive&&binding.peerAlive&&!binding.killed&&!binding.peerKilled&&
               !binding.friendly&&binding.key.id==id&&binding.peerId==map.peerId&&map.scope==enemies::scopeVersion.load()&&
               visible.known&&visible.visible&&(visible.mask&visible.views)&&visible.frame>0&&
               Current({actor,postJob.slot,postJob.generation},id)&&RenderFrame()==Id(visible.frame))
                enemies::waveOrders.VisibleDraw(enemies::WaveScope(link),map.spawner,map.occurrence,
                    {id,actor,postJob.generation,postJob.slot},{Id(visible.frame),now});
        }
    }
    if(!journal.Hot(now))return;
    const auto h=Job(data);const auto actor=mem::Resolve(h);
    Id id{};if(!actor||enemy_animation::Family(actor)!=1||!mem::Read(actor+0xc0,id)||!id)return;
    const bool host=enemy_animation::host.load();
    journal.Observe(enemies::scopeVersion.load(),now,Pass::Infected,[&](const Stage& s){return id==(host?s.host:s.guest);},
        [&](const auto& r,Sample& sample){return SampleStage(r,sample,h);});
}
// A scripted locator places the player body. An authored grab layer can still
// evaluate its skeleton against a different world reference in the same frame.
inline void PlaceGrabPartnerRig(std::uintptr_t actor,Id now){
    namespace by=bystander;
    namespace anim=animation;
    if(!actor)return;
    const auto grab=by::leasedCopy.load(std::memory_order_acquire)==actor?by::drawing.load():nullptr;
    const bool authored=grab&&by::HasGrabRig(*grab,actor,now);
    const auto terminal=by::native::terminalDraw.load();
    const bool signedRole=!authored&&terminal&&actor==terminal->pair.attackerBody&&by::native::TerminalCurrent(*terminal,0,now);
    const auto returned=authored||signedRole?std::nullopt:by::handbacks.GrabReturn(actor,now);
    if(!authored&&!signedRole&&!returned)return;
    const auto seats=anim::publishedBinding.load();
    const auto current=[&]{
        Id id{};
        if(!seats||seats!=anim::publishedBinding.load()||!native_join::shared.actorAllowed.load()||!mem::Read(actor+0xc0,id))return false;
        const auto at=GetTickCount64();
        if(signedRole)return by::native::terminalDraw.load()==terminal&&seats->partner==terminal->pair.attacker.handle&&
            by::native::TerminalCurrent(*terminal,0,at);
        if(authored)return grab==by::drawing.load()&&by::HasGrabRig(*grab,actor,at)&&seats->partner==grab->playerHandle&&
            by::Copy(actor)&&id==grab->copyId;
        return id==returned->entity&&seats->partner==returned->handle&&mem::Seat(1)==returned->handle&&
            mem::Resolve(returned->handle)==actor&&mem::Player(0)!=actor&&tw_player_root_owner::AliveAtFrame(actor,returned->handle)&&
            tw_player_root_owner::StillOrdinary(actor,at)&&!by::Copy(actor)&&by::handbacks.GrabReturn(actor,at)==returned;
    };
    std::unique_lock lock(anim::renderLock,std::try_to_lock);
    if(!lock||!current()){++by::grabRigMissed;return;}
    const auto local=mem::Resolve(seats->local);
    anim::Layout layout{};
    anim::Matrix original{},corrected{};
    player_math::Pose before{};
    if(!anim::PrivateRig(*seats,local,actor,now,layout)||layout.rig.look!=seats->look||
       !mem::Read(layout.instance+0x40,original)||!anim::ValidRoot(original)||!player_math::RigidRoot(original,before)){
        ++by::grabRigMissed;return;
    }
    const auto basis=pair_alignment::FromNative(before.position,before.rotation);
    const auto& desired=signedRole?*terminal->world[0]:authored?*grab->grabbedPlayerRig:returned->pose;
    if(pair_alignment::SamePlayerPose(basis,desired)){
        if(signedRole&&current())terminal->rigs->Record(0,basis);
        ++by::grabRigMatched;return;
    }
    const auto sameLayout=[&]{
        anim::Layout check{};
        return anim::publishedBinding.load()==seats&&anim::PrivateRig(*seats,local,actor,GetTickCount64(),check)&&check==layout;
    };
    if(!victim_root::Rebase(original,basis,desired,corrected)||!sameLayout()||!current()){
        ++by::grabRigMissed;return;
    }
    const victim_root::Buffers buffers{layout.instance,layout.worldMask,layout.rig.total,layout.rig.core};
    const auto solve=reinterpret_cast<victim_root::GetJoint>(mem::game+retail::worldJoint);
    if(victim_root::Replace<anim::MaxBones>(buffers,original,corrected,solve)&&current()){
        by::Pose drawn{};
        if(signedRole&&by::native::Displayed(terminal->pair.attacker,actor,drawn)&&current())terminal->rigs->Record(0,drawn);
        ++by::grabRigCorrected;return;
    }
    // An overlapping stage may retire during a joint evaluation. Restore only
    // this exact matrix while both storage ranges still belong to these seats.
    if(sameLayout())victim_root::Replace<anim::MaxBones>(buffers,corrected,original,solve);
    ++by::grabRigMissed;
}
inline player_draw::Fact ReferencePose(std::uintptr_t actor,Id instance){
    using player_draw::Fact;
    Id res{},hier{},mirror{},locals{};unsigned count{},bonesOffset{},reference{};std::uint16_t core{};
    if(!instance||!mem::Read(instance+0x28,res)||!res||!mem::Read(res+0x48,count)||count>animation::MaxBones||
       !mem::Read(res+0x50,hier)||!hier||!mem::Read(instance+0xd8,mirror)||mirror!=hier||
       !mem::Read(hier+0x2c,bonesOffset)||!bonesOffset||bonesOffset>=0x1000000||
       !mem::Read(hier+bonesOffset+0x12,core)||core<2||core>count||!mem::Read(hier+0x20,reference)||
       !reference||reference>=0x1000000||!mem::Read(instance+0xe0,locals)||!locals)return Fact::Unknown;
    Fact result=Fact::Yes;
    for(unsigned i=1;i<core;++i){
        animation::Bone delivered{},rest{};
        if(!mem::Read(locals+i*sizeof(delivered),delivered)||!mem::Read(hier+reference+i*sizeof(rest),rest)){result=Fact::Unknown;continue;}
        const auto joint=player_draw::ReferenceJoint(delivered,rest);
        if(joint==Fact::No){result=joint;break;}
        if(joint==Fact::Unknown)result=joint;
    }
    return mem::Read(actor+0x1c0,mirror)&&mirror==instance&&mem::Read(instance+0x28,mirror)&&mirror==res&&
           mem::Read(instance+0xd8,mirror)&&mirror==hier&&mem::Read(instance+0xe0,mirror)&&mirror==locals?result:Fact::Unknown;
}
inline void PlayerDraw(std::uintptr_t actor,bool physical,Id now){
    using player_draw::Fact;const unsigned seat=physical?0:1;const auto watch=player_draw::watches[seat].load();
    if(!watch.scope||watch.scope!=enemies::scopeVersion||now>watch.through||!enemies::worldActive)return;
    const auto h=mem::Seat(seat);const auto frame=RenderFrame();Id id{},rig{},component{};
    if(!frame||!actor||!mem::Read(actor+0xc0,id)||!Current({actor,h.slot,h.generation},id))return;
    const auto vis=QueryVisibility(actor,component);const auto visible=!vis.known?Fact::Unknown:vis.visible?Fact::Yes:Fact::No;
    const auto graph=player_draw::graphs[seat].load();
    auto layer=Fact::Unknown,reference=Fact::Unknown;
    if(visible==Fact::Yes&&mem::Read(actor+0x1c0,rig)&&rig){
        if(graph.actor==actor&&graph.frame==frame&&graph.rig==rig&&graph.generation==h.generation&&
           graph.scope==watch.scope&&graph.wire==watch.wire&&graph.serial&&
           player_draw::NR_CompletedProgram[seat].load()==graph.serial)layer=graph.layer;
        reference=ReferencePose(actor,rig);
    }
    const auto state=tw_player_paired::Classify(mem::game,actor);
    const auto ordinary=state==tw_player_paired::State::Unverified?Fact::Unknown:state==tw_player_paired::State::Ordinary?Fact::Yes:Fact::No;
    if(frame==RenderFrame()&&Current({actor,h.slot,h.generation},id)&&watch==player_draw::watches[seat].load()&&watch.scope==enemies::scopeVersion)
        player_draw::journal.Draw({watch,actor,h.slot,h.generation,frame,frame,now,now,seat,visible,layer,reference,ordinary});
}
inline void AfterSeat(std::uintptr_t actor,bool physical){
    const auto now=GetTickCount64();
    if(!physical)PlaceGrabPartnerRig(actor,now);
    PlayerDraw(actor,physical,now);
    TraceWindowPost(0,actor,{},now);
    if(bystander::evidence::journal.Wants(0)&&actor==mem::Player(physical?0:1))
        AfterPairPass(0,actor,now);
    if(!journal.Hot(now)||!actor||mem::Player(physical?0:1)!=actor)return;
    journal.Observe(enemies::scopeVersion.load(),now,physical?Pass::Physical:Pass::Partner,[](const Stage&){return true;},
        [](const auto& r,Sample& sample){return SampleStage(r,sample,{});});
}
inline std::uint64_t __fastcall AroundJob(unsigned type,void* data,bool flag){
    const auto error=GetLastError();
    freeze::RenderJob();
    const auto admitted=tw_player_root_owner::passActor.load(std::memory_order_acquire);
    if(!admitted)return enemy_animation::original(type,data,flag);
    const auto h=Job(data);
    animation::copy_evaluation::JobContext job(type,flag,h);
    animation::copy_evaluation::Entry entry{};
    if((type==8||type==0x10||type==0x20)&&h==mem::Seat(1)&&mem::Resolve(h)==admitted)
        entry=animation::copy_evaluation::Begin(admitted);
    SetLastError(error);const auto result=enemy_animation::original(type,data,flag);const auto after=GetLastError();
    animation::copy_evaluation::End(entry.actor?entry:job.writtenCopy,type);
    SetLastError(after);return result;
}
extern "C" void NR_SelectPinnedLocalLocator(const void* entry);
template<class Hook> bool Prepare(std::uintptr_t base,bool practice,Hook hook){
    for(const auto& pin:Pins)if(!tw_player_inputs::detail::Matches(base,pin))return false;
    if(!practice){
        player_draw::NR_ProgramCaller.store(base+0x169b189);
        gunshot_draw::inspectCommands.store(&wound_draw::Inspect);
        enemy_animation::preserveWoundCore=&wound_draw::PreserveCore;
        if(!hook(0x218b310,&player_draw::NR_ObserveProgramEnd,player_draw::NR_StockProgramEnd))return false;
    }
    if(!hook(0xd6eac0,&Visible,stockSetVisible)||
       !hook(0xdb7fa0,&animation::copy_evaluation::LocatorChanged,animation::copy_evaluation::stockChanged))return false;
    if(!practice){
        constexpr TransformWriter callbacks[]{Transform<0>,Transform<1>,Transform<2>,Transform<3>,Transform<4>,Transform<5>,Transform<6>};
        static_assert(std::size(callbacks)==std::size(tw_player_root_commit::Writers));
        for(unsigned i=0;i<std::size(callbacks);++i){
            const auto& pin=tw_player_root_commit::Writers[i];
            if(!tw_player_inputs::detail::Matches(base,pin))return false;
            const bool local=i==2||i==4||i==6;
            const auto entry=base+pin.rva;
            if(local)NR_SelectPinnedLocalLocator(reinterpret_cast<const void*>(entry));
            const bool created=hook(pin.rva,callbacks[i],stockTransform[i]);
            if(local)NR_SelectPinnedLocalLocator(nullptr);
            if(!created)return false;
            if(local){
                std::array<std::uint8_t,12> original{},copied{};
                if(!mem::ReadBytes(entry,original.data(),original.size())||
                   !mem::ReadBytes(reinterpret_cast<std::uintptr_t>(stockTransform[i]),copied.data(),copied.size())||copied!=original)return false;
            }
        }
        if(!enemies::Matches(base,enemies::ep::TeleportTo)||!hook(enemies::ep::TeleportTo.rva,&Teleport,stockTeleport))return false;
        ordinary_transition::WriterBracket::probe=&ProbeWriter;
    }
    bystander::observeOrdinary=&OrdinaryWrite;
    ordinary_transition::frameClock=&RenderFrame;
    enemy_animation::ordinaryPoseBoundary=&OrdinaryPoseBoundary;
    animation::stageAfterAttachment=&AfterSeat;enemy_animation::stageAfterJob=&AfterJob;enemy_animation::observeJob=&AroundJob;
    return true;
}
}
