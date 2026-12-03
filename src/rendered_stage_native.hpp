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
    SetLastError(error);auto* result=stockSetVisible(out,actor,visible);const auto after=GetLastError();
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
    if(npc.actor&&!s.ended){
        const auto player=s.owner?a:b;
        // On the infected channel the attacking owner's PC can target either seat.
        // Match the signed move and the two handles in the native controller on this PC.
        const auto action=player_dodge::StageController(guest_combat::Identify(npc.actor),npc.actor);
        std::array<mem::Handle,4> roles{};
        if(action&&action->instance&&mem::Read(action->instance+0x1108,roles)&&
           victim_roots::NoActor(roles[2])&&victim_roots::NoActor(roles[3])){
            const auto partnerHandle=roles[0]==target?roles[1]:roles[1]==target?roles[0]:mem::Handle{};
            const auto paired=mem::Resolve(partnerHandle);
            if(paired&&(s.playerChannel?paired==player:(paired==a||paired==b))){
                const auto other=player_dodge::StageController(guest_combat::Identify(paired),paired);
                out.nativePair=other&&other->instance&&(action->name==s.move||other->name==s.move)&&
                    (*action==*other||(action->lineage.Valid()&&action->lineage==other->lineage));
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
    std::uintptr_t manager{};Id frame{};
    return mem::Read(mem::game+0x4250bb0+sizeof(void*),manager)&&manager&&mem::Read(manager+0x48,frame)?frame:0;
}
inline void AfterPairPass(unsigned role,std::uintptr_t actor,Id now){
    auto& log=bystander::evidence::journal;
    if(!log.Wants(role)||!actor||!native_join::shared.actorAllowed.load())return;
    const auto scope=enemies::scopeVersion.load(),frame=RenderFrame();
    log.After(scope,now,frame,role,actor,[&](const bystander::evidence::Body& b,tw_trace::Pose& out){
        const Binding binding{actor,b.slot,b.generation};
        if(!Current(binding,b.id))return false;
        std::uintptr_t rig{},again{};
        return mem::Read(actor+0x1c0,rig)&&rig&&animation::TraceSkeleton(actor,out)&&
            mem::Read(actor+0x1c0,again)&&again==rig&&Current(binding,b.id)&&frame==RenderFrame()&&
            scope==enemies::scopeVersion.load()&&native_join::shared.actorAllowed.load();
    });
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
    if(frame&&animation::TraceSkeleton(actor,rig)&&Current({actor,h.slot,h.generation},id)&&mem::Read(actor+0x180,look)&&look==retained.look&&
       scope==enemies::scopeVersion.load()&&frame==RenderFrame())
        ordinary_transition::journal.PosePass(scope,actor,id,h.generation,frame,pass,ordinary_transition::Position(rig.position));
}
inline void ObserveOrdinary(mem::Handle h){
    if(enemy_animation::host||!enemies::worldActive||!h.slot||!h.generation)return;
    const auto actor=mem::Resolve(h);Id id{};const auto scope=enemies::scopeVersion.load();
    if(!actor||!mem::Read(actor+0xc0,id)||!ordinary_transition::journal.Watching(scope,actor,h.slot,h.generation,id))return;
    const auto frame=RenderFrame();if(!frame)return;
    tw_trace::Pose body{},rig{};
    const bool b=animation::TraceBody(actor,body),r=animation::TraceSkeleton(actor,rig);
    if(frame!=RenderFrame()||scope!=enemies::scopeVersion.load()||!Current({actor,h.slot,h.generation},id))return;
    if(b&&r)enemies::ObserveReturn(actor,h.slot,h.generation,id,scope,frame,body,rig);
    using namespace ordinary_transition;
    ordinary_transition::journal.Post(scope,actor,id,h.generation,frame,b?std::optional{Position(body.position)}:std::nullopt,
        r?std::optional{Position(rig.position)}:std::nullopt);
}
inline void AfterJob(void* data){
    const auto now=GetTickCount64();
    if(bystander::evidence::journal.Wants(1))AfterPairPass(1,mem::Resolve(Job(data)),now);
    if(!enemy_animation::host)ObserveOrdinary(Job(data));
    if(!journal.Hot(now))return;
    const auto h=Job(data);const auto actor=mem::Resolve(h);
    Id id{};if(!actor||enemy_animation::Family(actor)!=1||!mem::Read(actor+0xc0,id)||!id)return;
    const bool host=enemy_animation::host.load();
    journal.Observe(enemies::scopeVersion.load(),now,Pass::Infected,[&](const Stage& s){return id==(host?s.host:s.guest);},
        [&](const auto& r,Sample& sample){return SampleStage(r,sample,h);});
}
inline void AfterSeat(std::uintptr_t actor,bool physical){
    const auto now=GetTickCount64();
    if(bystander::evidence::journal.Wants(0)&&physical!=enemy_animation::host.load()&&actor==mem::Player(physical?0:1))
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
template<class Hook> bool Prepare(std::uintptr_t base,Hook hook){
    for(const auto& pin:Pins)if(!tw_player_inputs::detail::Matches(base,pin))return false;
    if(!hook(0xd6eac0,&Visible,stockSetVisible)||
       !hook(0xdb7fa0,&animation::copy_evaluation::LocatorChanged,animation::copy_evaluation::stockChanged))return false;
    ordinary_transition::frameClock=&RenderFrame;
    enemy_animation::ordinaryPoseBoundary=&OrdinaryPoseBoundary;
    animation::stageAfterAttachment=&AfterSeat;enemy_animation::stageAfterJob=&AfterJob;enemy_animation::observeJob=&AroundJob;
    return true;
}
}
