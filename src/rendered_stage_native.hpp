#pragma once
#include "knowledge_slot_native.hpp"
#include "knowledge_watch.hpp"
#include "shield_observe.hpp"
#include "paired_kill_native.hpp"
#include "rescue_trace.hpp"
#include "partner_leg_solver.hpp"
#include "partner_motion_guard.hpp"
#include <memory>
#include "rendered_stage.hpp"
#include "infected_visibility.hpp"
#include "boss_infected.hpp"
#include "animation_native.hpp"
#include "enemy_animation.hpp"
#include "replica_bound_frame.hpp"
#include "tw_player_frame.hpp"
#include "paired_phase_evidence.hpp"
#include "infected_root_locator.hpp"
#include "human_draw_posture.hpp"
#include "partner_layer_packages.hpp"
#include "partner_blend_trace.hpp"

namespace standalone::rendered_native {
namespace mem=native_join::native;
using namespace rendered_stage;
using Pin=tw_player_locator::Pin;
inline constexpr Pin Pins[]{
    {"blend input slots and mask tables before either input is overwritten",retail::PartnerBlendEntry,0x96,0xf10bd60a9a15eb27ULL},
    {"blend transform and mask table selection",0x2189370,0x190,0xf914e645f1bcd7baULL},
    {"joint mask high-bit-first lane selection",0x218ab06,0x65,0x79b14ea3f3e62641ULL},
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
inline std::array<Command,64> humanCommands{};
inline Command HumanVisibilityCommand(const nr_enemy::View& row,mem::Handle handle,Id scope){
    std::unique_lock guard(commandLock,std::try_to_lock);
    if(!guard)return {};
    const auto& c=humanCommands[row.key.id%humanCommands.size()];
    return c.scope==scope&&c.id==row.key.id&&c.handle==handle?c:Command{};
}
using VisibilitySample=infected_visibility::Sample;
struct VisibilityEvent {
    VisibilitySample before{},after{};
    Id tick{},caller{};
    const char* writer{};
};
struct VisibilitySlot {
    infected_visibility::Track track{};
    Id lastLiveDraw{};
    VisibilityEvent firstChange{};
    VisibilitySample awaitDraw{};
};
inline std::array<VisibilitySlot,encounter_join::MaxEnemies> visibilitySlots{};
inline std::array<VisibilityEvent,512> visibilityEvents{};
inline Id visibilityCount{},visibilityOrder{};
inline void WriteVisibility(std::ostream& out,const VisibilityEvent& e){
    const auto& s=e.after;const auto& m=s.body;
    out<<"{\"scope\":"<<m.scope<<",\"spawner\":"<<s.spawner<<",\"occurrence\":"<<s.occurrence
       <<",\"id\":"<<m.id<<",\"handle\":"<<m.slot<<",\"generation\":"<<m.generation<<",\"model\":"<<m.model
       <<",\"previousModel\":"<<e.before.body.model<<",\"previousRig\":"<<e.before.body.rig<<",\"rig\":"<<m.rig
       <<",\"activeViews\":"<<unsigned(m.views)<<",\"beforeMask\":"<<unsigned(e.before.body.mask)
       <<",\"afterMask\":"<<unsigned(m.mask)<<",\"render\":"<<s.frame<<",\"tick\":"<<e.tick<<",\"callerRva\":"<<e.caller
       <<",\"living\":"<<(s.living?"true":"false")<<",\"peerKilled\":"<<(s.peerKilled?"true":"false")<<",\"host\":"<<(s.host?"true":"false")<<",\"writer\":\""<<e.writer<<"\"}";
}
inline std::string VisibilityJson(){
    std::ostringstream out;out<<"{\"events\":[";
    struct Snapshot {
        decltype(visibilityCount) total;
        decltype(visibilityEvents) events;
        decltype(visibilitySlots) slots;
    };
    auto snapshot=std::make_unique<Snapshot>();
    {
        std::lock_guard lock(commandLock);
        snapshot->total=visibilityCount;
        snapshot->events=visibilityEvents;
        snapshot->slots=visibilitySlots;
    }
    const auto first=snapshot->total>snapshot->events.size()?snapshot->total-snapshot->events.size():0;
    for(Id n=first;n<snapshot->total;++n){if(n!=first)out<<',';WriteVisibility(out,snapshot->events[n%snapshot->events.size()]);}
    out<<"],\"dropped\":"<<first<<",\"firstChanges\":[";
    bool comma=false;
    for(const auto& slot:snapshot->slots)if(slot.firstChange.writer){
        if(comma)out<<',';WriteVisibility(out,slot.firstChange);comma=true;
    }
    out<<"]}";return out.str();
}
inline bool RestoreMask(std::uintptr_t model,std::uint8_t views,std::uint8_t mask){
    const auto expected=static_cast<short>(unsigned(views)<<8);
    const auto desired=static_cast<short>((unsigned(views)<<8)|mask);
    __try{return !(model&1)&&_InterlockedCompareExchange16(reinterpret_cast<volatile short*>(model+0x48),desired,expected)==expected;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline bool VisibilityOf(mem::Handle h,nr_enemy::View& row,VisibilitySample& s,bool requirePair=true,unsigned* observedFamily=nullptr){
    const auto scope=enemies::scopeVersion.load();
    if(!scope||!enemies::worldActive||!native_join::shared.actorAllowed||!h.slot||!h.generation)return false;
    const auto actor=mem::Resolve(h);
    Id id{},model{},rig{},again{};
    if(!actor||!mem::Read(actor+0xc0,id)||!id)return false;
    auto family=enemy_animation::Family(actor);
    if(!family&&observedFamily&&!requirePair&&enemies::book.TryLocal(id,row)&&dog::Recipe(row.key.spawner)){
        const auto e=dog::entries[row.slot].load();
        if(e.token&&e.life.Matches(row)&&e.life.handle==h.slot&&e.life.generation==h.generation&&
           e.life.actor==actor&&e.life.scope==scope)family=enemy_motion::Dog;
    }
    if(observedFamily)*observedFamily=family;
    if(family!=1&&family!=enemy_motion::Dog&&!(observedFamily&&family==2)){row={};return false;}
    const bool tracingHuman=family==2&&!requirePair&&human_melee_trace::enabled.load(std::memory_order_relaxed);
    const auto readRoster=[&]{
        if(!tracingHuman)return enemies::book.TryLocal(id,row);
#ifdef NR_HUMAN_MELEE_TIMING
        human_melee_trace::TimedAttempt sample;
#endif
        return enemies::book.TryObserveLocal(id,row);
    };
    if(!readRoster()){
        if(!requirePair)++enemy_motion::journal.rosterBusy;
        if(tracingHuman&&mem::Read(actor+0x1c0,rig)){
            const auto a=enemy_motion::journal.TraceRig(rig);
            if(a.handle==h.slot&&a.generation==h.generation&&a.bodyAddress==actor)
                human_melee_trace::journal.MissedDraw({enemy_motion::TraceLife(a),a.handle,a.generation,rig},
                    human_melee_trace::Contended,enemy_motion::Micros(tw_movement::NowMs()));
        }
        return false;
    }
    if(!row.key||(requirePair&&(!row.paired||!row.peerId))||row.friendly||row.slot>=visibilitySlots.size()||
       !mem::Read(actor+0x1c0,rig)||!rig)return false;
    const auto state=QueryVisibility(actor,model);
    if(!state.known||state.frame<=0||!mem::Read(actor+0x1c0,again)||again!=rig||
       !Current({actor,h.slot,h.generation},id)||scope!=enemies::scopeVersion.load())return false;
    s={{scope,id,h.slot,model,rig,h.generation,state.mask,state.views},row.key.spawner,row.peerId,Id(state.frame),
       row.key.occurrence,row.alive&&!row.killed,enemy_animation::host.load(),state.visible,row.peerKilled};
    return true;
}
inline void RecordVisibility(VisibilitySlot& slot,const VisibilitySample& s,Id now,Id caller,const char* writer,bool command=false){
    const auto before=slot.track.last;
    if(!before.SameActor(s))slot.firstChange={};
    if(!slot.awaitDraw.SameActor(s)||!slot.awaitDraw.body.Matches(s.body)||!s.living)slot.awaitDraw={};
    const bool changed=slot.track.Observe(s);
    if(!changed&&!command)return;
    const VisibilityEvent event{before.SameActor(s)?before:VisibilitySample{},s,now,caller,writer};
    visibilityEvents[visibilityCount++%visibilityEvents.size()]=event;
    if(changed&&!slot.firstChange.writer)slot.firstChange=event;
}
inline void ApplyShow(VisibilitySlot& slot,mem::Handle h,const VisibilitySample& s,Id now){
    const auto mask=slot.track.Restore(s);if(!mask)return;
    const auto actor=mem::Resolve(h);std::uintptr_t component{};float hp{};
    if(!guest_combat::ReadHealth(mem::game,{h,s.body.id},actor,0,component,hp)||hp<=0)return;
    nr_enemy::View row{};VisibilitySample fresh{};
    if(!VisibilityOf(h,row,fresh)||!s.SameActor(fresh)||!s.body.Matches(fresh.body)||
       slot.track.Restore(fresh)!=mask||!RestoreMask(fresh.body.model,fresh.body.views,mask))return;
    slot.track.show={};
    if(VisibilityOf(h,row,fresh)&&s.SameActor(fresh)&&s.body.Matches(fresh.body))
    {
        RecordVisibility(slot,fresh,now,slot.track.caller,"restore after native show",true);
        slot.awaitDraw=fresh;
    }
}
namespace human_job {inline human_layers::Result Draw(const enemy_motion::Draw&,Id,Id);}
void ObserveDeadDraw(mem::Handle,const nr_enemy::View&,const VisibilitySample&,Id,Id);
inline void ObserveMotionDraw(mem::Handle h,const nr_enemy::View& row,const VisibilitySample& s,Id now,bool human=false){
    const auto room=enemy_motion::journal.CurrentRoom();
    if(!room||room.run!=row.key.run||room.encounter!=row.key.encounter)return;
    const auto actor=mem::Resolve(h);
    const auto& b=s.body;
    enemy_motion::Draw d{};
    d.actor={room,s.spawner,s.host?b.id:s.peer,s.host?s.peer:b.id,s.occurrence,h.generation,
             human?enemy_motion::Human:dog::Recipe(s.spawner)?enemy_motion::Dog:static_cast<unsigned>(infected_archetype::registry.Find(s.spawner)),s.host,actor,h.slot,b.rig,b.model};
    d.frame=s.frame;d.us=enemy_motion::Micros(tw_movement::NowMs());
    if(human){
        d.humanDrawTick=now;d.humanViewMask=b.mask;d.humanActiveViews=b.views;d.humanObjectVisible=s.visible;
        const auto command=HumanVisibilityCommand(row,h,b.scope);
        d.humanVisibilityTick=command.tick;d.humanVisibilityCaller=command.caller;d.humanRequestedVisible=command.visible;
    }
    unsigned shieldGeneration{};
    std::optional<host_motion::Pose> drawnRoot;
    d.alive=s.living;d.visible=s.visible&&(b.mask&b.views);
    if(!human&&!s.living&&!d.visible&&paired_corpse::journal.MayWatch(b.rig)&&
       Current({actor,h.slot,h.generation},b.id)&&s.frame==enemies::WaveFrame())
        paired_corpse::journal.Death(b.scope,actor,b.rig,h.generation,s.frame,now);
    if(!human&&paired_corpse::journal.MayWatch(b.rig)&&d.visible){
        tw_movement::Locator pose{};
        if(animation::TraceSkeleton(actor,pose)&&Current({actor,h.slot,h.generation},b.id)&&s.frame==enemies::WaveFrame())
            paired_corpse::journal.Draw(b.scope,actor,b.rig,h.generation,s.frame,now,s.living,{pose.position,pose.rotation});
    }
    if(s.living||human){
        tw_trace::Pose rig{},body{};
        animation::Matrix rigMatrix{};
        if(animation::TraceSkeletonWith(actor,rig,[](auto address,auto& value){return mem::Read(address,value);},&rigMatrix)){
            d.rig=ordinary_transition::Position(rig.position);
            d.rigRotation=rig.rotation;
            if(!s.host&&(!human||host_timing::humanEnabled.load()))drawnRoot=host_motion::Pose{*d.rig,rig.rotation};
            {
                const auto& q=rig.rotation;
                if(human&&human_melee_trace::enabled.load(std::memory_order_relaxed))d.humanTraceRotation=q;
                const auto x=2.f*(q[0]*q[2]+q[3]*q[1]),z=1.f-2.f*(q[0]*q[0]+q[1]*q[1]);
                if(std::hypot(x,z)>.0001f){
                    const auto yaw=std::atan2(x,z)*57.2957795f;
                    if(human)d.humanYaw=yaw;else d.renderedYaw=yaw;
                }
            }
        }
        if(human&&row.slot<enemy_motion::humanSamples.size()){
            const auto sample=enemy_motion::humanSamples[row.slot].load();
            if(sample.scope==b.scope&&sample.id==b.id&&sample.generation==h.generation&&
               sample.tick&&now>=sample.tick&&now-sample.tick<=250)d.humanState=sample;
            const auto fire=enemy_motion::emissions[row.slot].load();
            d.shooting=fire.scope==b.scope&&fire.id==b.id&&fire.generation==h.generation&&fire.frame==s.frame;
        }
        if((human||d.actor.kind==static_cast<unsigned>(infected_archetype::Kind::Stalker))&&
           s.living&&d.visible&&d.rig&&enemies::traceHumanStance.load(std::memory_order_relaxed))
            d.torsoWorld=human_posture::Read(b.rig,now,d.torsoRefusal,&d.rootJointHeights,&rigMatrix,&d.rigPostureHeights);
        if(animation::TraceBody(actor,body))d.body=ordinary_transition::Position(body.position);
        d.context=ordinary_transition::journal.MotionContext(b.scope,actor,b.id,h.generation,s.frame);
        if(!s.host){
            if(d.actor.kind==static_cast<unsigned>(infected_archetype::Kind::Stalker)&&enemy_motion::journal.NeedsDrawState(d)){
                d.drawState=enemies::SampleRootState(d.actor,now);
                if(d.context.navFrame==d.frame)d.drawState->solver=d.context.nav;
            }
            const auto wire=enemies::channel.TryMotionEvidence(row.key.spawner,row.key.occurrence);
            if(wire&&wire->hostBoot==room.hostBoot&&wire->joinBoot==room.guestBoot&&wire->run==room.run&&
               wire->encounter==room.encounter&&wire->received&&now>=wire->received){
                d.wireAgeMs=static_cast<int>((std::min<Id>)(2147483647,wire->age+now-wire->received));
                if(human&&wire->sourceId==s.peer&&wire->targetId==b.id&&wire->sourceGeneration&&
                   wire->humanStance!=nr_enemy::HumanStance::Unknown&&d.wireAgeMs<=150){
                    d.stanceSequence=wire->sequence;d.signedHumanStance=static_cast<unsigned>(wire->humanStance);
                }
                if(wire->sourceId==s.peer&&wire->targetId==b.id)shieldGeneration=wire->sourceGeneration;
                d.wire=wire->pose.position;
            }
        }
    }
    if(d.alive)d.motionPair=enemy_motion::CurrentPair(d.actor);
    Id rigAgain{},modelAgain{};
    if(s.frame==enemies::WaveFrame()&&b.scope==enemies::scopeVersion.load()&&Current({actor,h.slot,h.generation},b.id)&&
       mem::Read(actor+0x1c0,rigAgain)&&rigAgain==b.rig&&mem::Read(actor+0x1b0,modelAgain)&&modelAgain==b.model){
        if(d.actor.kind==enemy_motion::Dog){
            if(d.visible&&d.rig)++dog::visible;
            if(!s.host)enemies::host_root::Draw(row,d,drawnRoot?&*drawnRoot:nullptr);
            enemy_motion::journal.Observe(d);
            return;
        }
        if(!human&&!s.host){
            d.infectedRender=true;
            d.animation=infected_render::journal.Read({b.scope,row.key.spawner,row.key.occurrence},d.frame,b.id,s.peer,h.generation);
            const bool hostProgram=d.animation.terminalOutput&&d.animation.drawn.sequence&&
                (d.animation.hostJobs||d.animation.heldJobs)&&!d.animation.stockJobs;
            if(s.living&&d.visible&&d.rig&&
               (d.animation.coreWritten?d.animation.terminalCore:hostProgram)){
                finisher_presentation::ledger.Presented(row.slot,{{room.hostBoot,room.guestBoot,room.run,room.encounter},
                    {row.key.spawner,row.key.occurrence,b.id,s.peer},row.key.book,h.generation},now,
                    d.animation.coreWritten?finisher_presentation::ShownBy::StreamCore:finisher_presentation::ShownBy::StreamProgram);
            }
            enemies::host_root::Draw(row,d,drawnRoot?&*drawnRoot:nullptr);
            if(d.hostRoot.owner)d.renderOwner=d.hostRoot.owner;
            else if(const auto inspect=enemies::host_root::controller.load()){
                const auto action=inspect(actor,b.id,h.generation);
                if(!action.Unknown())d.renderOwner=enemy_motion::RootReasons[static_cast<unsigned>(action.reason)];
            }
            if(d.rig){
                const auto landed=[&](const auto& point){
                    float sq{};for(unsigned i=0;i<3;++i){const auto delta=(*d.rig)[i]-point[i];sq+=delta*delta;}
                    return sq<=.000001f;
                };
                if(d.animation.writer && landed(d.animation.finalWrite))d.renderWriter=d.animation.writer;
            }
        }
        if(human&&human_state::enabled.load(std::memory_order_relaxed))d.layers=human_job::Draw(d,b.scope,now);
        if(human&&!s.host&&host_timing::humanEnabled.load())enemies::host_root::Draw(row,d,drawnRoot?&*drawnRoot:nullptr);
        shield_trace::Enemy(d,b.scope,actor,now,shieldGeneration,human);
        if(limb_record::Watching()){
            if(s.living&&d.visible&&d.rig&&!d.rigPostureHeights&&limb_record::Find(actor).ref){
                human_posture::Tables tables{};std::array<unsigned,2> joints{};
                std::optional<human_posture::Heights> projected{};
                animation::Matrix matrix{};
                tw_movement::Locator measuredPose{};
                if(human_posture::ReadTables(b.rig,tables)&&tables.named<=512&&
                   effect_row_detail::JointIndex(tables.names,tables.named,human_posture::jointNames[0],joints[0])&&
                   effect_row_detail::JointIndex(tables.names,tables.named,human_posture::jointNames[1],joints[1])&&
                   animation::TraceSkeletonWith(actor,measuredPose,[](auto p,auto& v){return mem::Read(p,v);},&matrix))
                    human_posture::RootJointHeights(b.rig,tables,joints,&matrix,&projected);
                if(Current({actor,h.slot,h.generation},b.id)&&s.frame==enemies::WaveFrame())
                    limb_record::Displayed(actor,d,projected);
            }else limb_record::Displayed(actor,d,d.rigPostureHeights);
        }
        enemy_motion::journal.Observe(d,human&&row.killed);
        knowledge_watch::watch.Check(knowledge_slot::image,actor,{b.id,h.generation},now,[](auto p,auto& v){return mem::Read(p,v);});
    }
    else{
        if(human&&shield_trace::enabled.load())++shield_trace::invalid;
        ++enemy_motion::journal.unstableReads;
        if(human&&d.actor.hostId&&d.actor.guestId&&human_melee_trace::enabled.load(std::memory_order_relaxed)&&
           b.scope==enemies::scopeVersion.load()&&Current({actor,h.slot,h.generation},b.id)){
            const auto& a=d.actor;
            human_melee_trace::journal.MissedDraw({enemy_motion::TraceLife(a),a.handle,a.generation,a.rigAddress},
                human_melee_trace::BindingLost,d.us);
        }
    }
}
inline void ObserveVisibility(mem::Handle h,Id now,bool signedStage){
    std::unique_lock g(commandLock,std::try_to_lock);
    nr_enemy::View row{};VisibilitySample s{};
    if(signedStage&&!g)return;
    unsigned family{};
    if(!VisibilityOf(h,row,s,signedStage,signedStage?nullptr:&family)){
        if(family==enemy_motion::Dog){++dog::rejectedJobs;return;}
        if(!signedStage&&family==2&&shield_trace::enabled)++shield_trace::invalid;
        if(!signedStage&&row.key&&!row.friendly){
            if(g)g.unlock();
            const auto room=enemy_motion::journal.CurrentRoom();
            const auto actor=mem::Resolve(h),frame=enemies::WaveFrame();
            const bool host=enemy_animation::host.load();
            if(room.run==row.key.run&&room.encounter==row.key.encounter&&Current({actor,h.slot,h.generation},row.key.id)){
                enemy_motion::Draw missing{};
                missing.actor={room,row.key.spawner,host?row.key.id:row.peerId,host?row.peerId:row.key.id,
                    row.key.occurrence,h.generation,family==2?enemy_motion::Human:static_cast<unsigned>(infected_archetype::registry.Find(row.key.spawner)),host};
                missing.frame=frame;missing.us=enemy_motion::Micros(tw_movement::NowMs());missing.alive=row.alive&&!row.killed;
                if(family!=2)enemies::host_root::Draw(row,missing);
                enemy_motion::journal.Observe(missing);
            }
        }
        return;
    }
    if(family==enemy_motion::Dog){
        if(g)g.unlock();
        ObserveMotionDraw(h,row,s,now);
        return;
    }
    if(family==2){
        if(g)g.unlock();
        ObserveMotionDraw(h,row,s,now,true);
        if(!s.living&&row.killed&&row.paired&&row.peerId&&
           enemy_death::retail::ReadBound(mem::game,mem::Resolve(h),s.body.id,h.generation)==enemy_death::Life::Dead)
            ObserveDeadDraw(h,row,s,now,0);
        return;
    }
    if(!g||!row.paired||!row.peerId){
        if(g)g.unlock();
        if(!signedStage)ObserveMotionDraw(h,row,s,now);
        return;
    }
    auto& slot=visibilitySlots[row.slot];
    const auto previous=slot.track.last;
    if(!s.SameActor(previous))slot.lastLiveDraw=0;
    if(s.living)slot.lastLiveDraw=(!signedStage&&s.visible)?now:slot.lastLiveDraw;
    const Id precedingLive=!s.living&&s.SameActor(previous)&&previous.living?slot.lastLiveDraw:0;
    RecordVisibility(slot,s,now,0,signedStage?"signed stage readback":"ordinary post-pose readback");
    if(!signedStage&&slot.awaitDraw.frame&&s.frame>=slot.awaitDraw.frame&&s.visible&&(s.body.mask&s.body.views)){
        RecordVisibility(slot,s,now,slot.track.caller,"visible draw after show",true);slot.awaitDraw={};
    }
    ApplyShow(slot,h,s,now);
    g.unlock();
    if(!signedStage)ObserveMotionDraw(h,row,s,now);
    if(!signedStage&&!s.living&&row.killed)ObserveDeadDraw(h,row,s,now,precedingLive);
}
using SetVisibleFn=void*(__fastcall*)(void*,std::uintptr_t,std::uint8_t);
inline SetVisibleFn stockSetVisible{};
inline void* __fastcall Visible(void* out,std::uintptr_t actor,std::uint8_t visible){
    const auto error=GetLastError();
    const auto family=actor&&enemies::worldActive&&enemies::scopeVersion.load()?enemy_animation::Family(actor):0;
    if(family==2){
        // Observe the native request. Human culling and show decisions remain stock.
        const auto who=guest_combat::Identify(actor);const auto address=reinterpret_cast<Id>(_ReturnAddress());
        const Id caller=address>=mem::game&&address-mem::game<0x4000000?address-mem::game:0;
        if(who.id&&who.Matches(actor)){
            std::unique_lock guard(commandLock,std::try_to_lock);
            if(guard)humanCommands[who.id%humanCommands.size()]={enemies::scopeVersion.load(),who.id,GetTickCount64(),caller,who.handle,visible!=0};
        }
    }
    if(family!=1){
        SetLastError(error);return stockSetVisible(out,actor,visible);
    }
    const auto who=guest_combat::Identify(actor);
    nr_enemy::View row{};VisibilitySample before{};
    const auto callerAddress=reinterpret_cast<Id>(_ReturnAddress());
    const Id caller=callerAddress>=mem::game&&callerAddress-mem::game<0x4000000?callerAddress-mem::game:0;
    const auto now=GetTickCount64();Id order{};
    if(who.id){
        std::lock_guard g(commandLock);
        commands[commandNext++%commands.size()]={enemies::scopeVersion.load(),who.id,now,caller,who.handle,visible!=0};
        if(VisibilityOf(who.handle,row,before)){
            auto& slot=visibilitySlots[row.slot];
            RecordVisibility(slot,before,now,0,"before native setter");
            order=++visibilityOrder;slot.track.Requested(order);slot.awaitDraw={};
        }else{
            // A hide can race a roster update or temporarily lose its component.
            for(auto& slot:visibilitySlots)if(slot.track.last.body.slot==who.handle.slot)
                slot.track.Requested(++visibilityOrder);
        }
    }
    SetLastError(error);auto* result=stockSetVisible(out,actor,visible);const auto after=GetLastError();
    if(order){
        std::lock_guard g(commandLock);
        VisibilitySample s{};nr_enemy::View current{};
        if(VisibilityOf(who.handle,current,s)&&current.slot==row.slot&&before.SameActor(s)){
            auto& slot=visibilitySlots[row.slot];
            if(slot.track.request==order){
                RecordVisibility(slot,s,now,caller,visible?"native show":"native hide",true);
                if(visible){slot.track.Shown(s,order,caller);ApplyShow(slot,who.handle,s,now);}
            }
        }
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
    if(!data||!mem::ReadBytes(at+0x1b8,&h,offsetof(mem::Handle,reserved)))return {};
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
        const auto family=enemy_animation::Family(npc.actor);
        if(npc.actor==a||npc.actor==b||(family!=1&&family!=2))return false;
        // Partner attachment passes can witness a signed enemy before its next ordinary job.
        if(family==1)ObserveVisibility(target,GetTickCount64(),true);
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
    if(s.playerChannel&&s.ended){
        const auto player=s.owner?a:b;
        out.freePlayer=player&&tw_player_paired::Classify(mem::game,player)==tw_player_paired::State::Ordinary;
    }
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
using TerminalPass=bystander::evidence::TerminalPass;
inline void AfterPairPass(unsigned role,std::uintptr_t actor,Id now,Id writerFrame,TerminalPass pass){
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
    },writerFrame==frame?pass:TerminalPass{});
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
    auto* caller=_ReturnAddress();
    // Reuse all five existing translation-capable setter taps. Inspect only
    // seat zero and use actual world readbacks, including parented writes.
    struct PhysicalWrite {
        Id actor{},caller{},id{};const char* label{};
        evidence::Point before{};
        ~PhysicalWrite(){
            if(!actor)return;
            const auto saved=GetLastError();
            const auto after=actor==mem::Player(0)?enemies::SpawnPosition(actor):evidence::Point{};
            const auto rva=caller>=mem::game&&caller-mem::game<0x2b00000?caller-mem::game:0;
            evidence::Write e{GetTickCount64(),id,rva,label,before,after};
            evidence::physical.Add(e);
            if(before.known&&after.known&&before.Distance(after)>=1.f)evidence::jumps.Add(e);
            SetLastError(saved);
        }
    } physical;
    if constexpr(I!=3&&I!=4){
        const auto saved=GetLastError();
        if(actor&&actor==mem::Player(0)){
            physical.actor=actor;physical.caller=reinterpret_cast<Id>(caller);physical.label=label;
            mem::Read(actor+0xc0,physical.id);physical.before=enemies::SpawnPosition(actor);
        }
        SetLastError(saved);
    }
    constexpr unsigned lanes[]{8,8,8,4,4,3,3};
    const auto input=reinterpret_cast<Id>(value);
    const auto trace=motion_journal::Actor(actor);
    namespace journal=motion_journal;
    const Id site=reinterpret_cast<Id>(caller)-mem::game;
    journal::CallScope callScope(trace.life.actor!=0);
    if(trace.life.actor){
        journal::Event e(trace,journal::Write,site,I,input);
        e.Add(0,value,I==0?20:lanes[I]);e.Add(20,reinterpret_cast<void*>(actor+0x100),20);
        e.Send(I==5&&(e.row.mask&1)&&motion_warning::Bad(static_cast<const float*>(value),3)?journal::Position:journal::Rolling);
    }
    alignas(16) motion_guard::Pose hold{};
    if constexpr(I==5){
        motion_guard::Pose request{};
        if(motion_warning::Copy(&request,value,3*sizeof(float))&&
           (!tw_player_root_commit::networkSetDepth||motion_warning::Bad(request.data(),3))){
            auto decision=motion_guard::Evaluate(actor,motion_guard::World,request,site);
            if(decision.refused){
                if(!decision.have||!motion_guard::Same(decision)){
                    journal::Frame(trace,journal::Written,site,0x105);return 0;
                }
                hold=decision.hold;value=hold.data();
            }
        }
    }
    if(trace.life.actor){
        if constexpr(I==0)partner_input::Native(trace,partner_input::Stage::RootInput,reinterpret_cast<const void*>(input?input+0x10:0),8,7);
        partner_input::Native(trace,partner_input::Stage::RootInput,I==5?value:reinterpret_cast<const void*>(I==0&&input?input+0x30:input),lanes[I],I);
    }
    struct RootResult {
        partner_input::Context context;
        ~RootResult(){
            if(context.life.actor&&partner_input::fastActor.load()==context.life.actor)
                partner_input::Native(context,partner_input::Stage::RootOutput,reinterpret_cast<const void*>(context.life.actor+0x130),8,I);
        }
    } resultTrace{trace};
    motion_writes::CorpseWrite witness(actor,false,label,reinterpret_cast<Id>(caller),I==0&&input?input+0x30:input,lanes[I]);
    ordinary_transition::WriterBracket bracket(actor,label,reinterpret_cast<std::uintptr_t>(caller));
    const auto issue=[](Id who,const void* arg){
        shield_trace::Call call(who,I,arg);
        const auto result=stockTransform[I](who,arg);
        call.End();return result;
    };
    Id hostResult{};
    if((I!=2 || reinterpret_cast<Id>(caller)!=mem::game+retail::motion_writer::RootLocalPoseReturn) &&
        motion_writes::HostTransform<I>(actor,value,reinterpret_cast<Id>(caller),issue,hostResult))return hostResult;
    if constexpr(I==2){
        const auto result=infected_root::Submit(actor,reinterpret_cast<Id>(caller),value,issue);
        journal::Frame(trace,journal::Written,site,I);return result;
    }
    const auto forward=[&]{
        if constexpr(I==1){
            melee_trace::Call edge(melee_trace::World,actor,melee_trace::Word(value),0,0,caller);
            return edge.Result(issue(actor,value));
        }else return issue(actor,value);
    };
    using motion_writes::Input;
    constexpr Input inputs[]{Input::BoundFrame,Input::World,Input::Local,Input::None,Input::None,Input::World,Input::Local};
    const auto result=motion_writes::AroundBody(actor,inputs[I],label,reinterpret_cast<Id>(caller),reinterpret_cast<Id>(value),[&]{
        return motion_writes::TraceSetter<I>("native setter",actor,reinterpret_cast<Id>(caller),input,
            reinterpret_cast<Id>(value),forward);
    });
    if(trace.life.actor){
        journal::Event e(trace,journal::Written,site,I,result);
        e.Add(0,reinterpret_cast<void*>(actor+0x100),20);
        if constexpr(I==5)e.Add(20,value,3);
        e.Send();
    }
    return result;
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
            if(role==1&&terminal_tracks::VictimClip(v.clip)&&
               finisher_presentation::visibleVictim&&finisher_presentation::visibleVictim(actor)){
                const auto link=enemies::channel.Raw();
                const auto row=enemies::book.Local(v.id);
                if(!link.host&&link.Fresh(now)&&k.scope==enemies::scopeVersion.load()&&row.paired&&row.alive&&
                   row.key.run==link.run&&row.key.encounter==link.encounter&&row.key.spawner==k.spawner&&
                   row.key.occurrence==k.ordinal&&row.key.id==k.guest&&row.peerId==k.host)
                    finisher_presentation::ledger.Presented(row.slot,{guest_combat::Scope(link),
                        {row.key.spawner,row.key.occurrence,v.id,row.peerId},row.key.book,job.generation},now,
                        finisher_presentation::ShownBy::SignedRole);
            }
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
inline TerminalPass PlaceTerminalEnemy(mem::Handle job,Id now){
    namespace by=bystander::native;
    namespace ea=enemy_animation;
    const auto d=by::PresentedDraw(1,0,job);
    if(!d||job!=d->pair.defender.handle)return {0,0,"no published terminal for this body"};
    if(const auto reason=by::TerminalRefusal(*d,1,now))return d->Pass(reason);
    const auto body=d->pair.defenderBody;
    unsigned index{};ea::Map m{};
    if(!ea::worldJoint||!ea::Find(body,0,0,index,m)||m.scope!=d->scope||m.handle!=job.slot||m.generation!=job.generation||
       m.id!=d->pair.defender.id||m.spawner!=d->stage.target.spawner||m.occurrence!=d->stage.target.occurrence)
        return d->Pass("mapped enemy unavailable");
    auto& s=ea::slots[index];
    if(s.busy.test_and_set())return d->Pass("enemy slot busy");
    struct Release {std::atomic_flag& flag;~Release(){flag.clear();}} release{s.busy};
    const auto same=[&]{return ea::StillMapped(m,job.slot)&&ea::Bind(m,s.layout,GetTickCount64(),true);};
    const auto current=[&]{return by::StillPublished(d)&&by::TerminalCurrent(*d,1,GetTickCount64());};
    if(!same())return d->Pass("mapped rig or cached layout unavailable");
    if(!current())return d->Pass("lease changed before root read");
    if(s.rootView.actor.load())return d->Pass("another root writer active");
    auto& layout=s.layout;victim_root::Matrix original{},corrected{};player_math::Pose before{};
    if(!mem::Read(layout.instance+0x40,original)||!animation::ValidRoot(original)||!player_math::RigidRoot(original,before))
        return d->Pass("rig root unreadable");
    const auto basis=pair_alignment::FromNative(before.position,before.rotation);
    const auto& wanted=*d->world[1];
    if(pair_alignment::SamePlayerPose(basis,wanted)){
        if(!current())return d->Pass("lease changed after root read");
        by::RecordRig(*d,1,basis);return d->Pass("root already aligned");
    }
    if(!victim_root::Rebase(original,basis,wanted,corrected))return d->Pass("root rebase refused");
    if(!current())return d->Pass("lease changed before root write");
    const victim_root::Buffers buffers{layout.instance,layout.worldMask,layout.rig.count,layout.rig.core};
    const auto storage=[&]{std::uintptr_t rig{};return mem::Resolve(job)==body&&mem::Read(body+0x1c0,rig)&&rig==buffers.instance;};
    if(victim_root::Replace(buffers,original,corrected,ea::worldJoint,storage)&&current()){
        bystander::Pose drawn{};
        if(!by::Displayed(d->pair.defender,body,drawn)||!current())return d->Pass("root written without readback");
        by::RecordRig(*d,1,drawn);return d->Pass("root written and read back");
    }
    if(same())victim_root::Replace(buffers,corrected,original,ea::worldJoint,storage);
    return d->Pass("write failed or lease changed during write");
}
#include "human_layer_native.inl"
#include "runner_finisher_draw.inl"
#include "death_draw_native.inl"
#include "gunshot_draw_native.inl"
inline void AfterJob(void* data){
    const auto now=GetTickCount64();
    const auto writerFrame=bystander::evidence::journal.Wants(1)?RenderFrame():0;
    const auto pass=PlaceTerminalEnemy(Job(data),now);
    if(bystander::evidence::journal.Wants(1))AfterPairPass(1,mem::Resolve(Job(data)),now,writerFrame,pass);
    const auto postJob=Job(data);TraceWindowPost(1,0,postJob,now);ObserveOrdinary(postJob);
    paired_kill::native::Draw(0,postJob);
    ObserveVisibility(postJob,now,false);
    if(gunshot_draw::runnerFinisher.load(std::memory_order_relaxed))runner_finish_draw::Post(postJob,now);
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
    const auto family=actor?enemy_animation::Family(actor):0;
    Id id{};if((family!=1&&family!=2)||!mem::Read(actor+0xc0,id)||!id)return;
    const bool host=enemy_animation::host.load();
    journal.Observe(enemies::scopeVersion.load(),now,Pass::Infected,[&](const Stage& s){return id==(host?s.host:s.guest);},
        [&](const auto& r,Sample& sample){return SampleStage(r,sample,h);});
}
// A scripted locator places the player body. An authored grab layer can still
// evaluate its skeleton against a different world reference in the same frame.
inline TerminalPass PlaceGrabPartnerRig(std::uintptr_t actor,Id now){
    namespace by=bystander;
    namespace anim=animation;
    if(!actor)return {};
    const auto grab=by::leasedCopy.load(std::memory_order_acquire)==actor?by::drawing.load():nullptr;
    const auto terminal=by::native::PresentedDraw(0,actor);
    const bool authored=!(terminal&&terminal->reference)&&grab&&by::HasGrabRig(*grab,actor,now);
    const bool target=terminal&&actor==terminal->pair.attackerBody;
    const char* refusal=!authored&&target?by::native::TerminalRefusal(*terminal,0,now):nullptr;
    const bool signedRole=!authored&&target&&!refusal;
    const auto returned=authored||signedRole?std::nullopt:by::handbacks.GrabReturn(actor,now);
    const auto outcome=[&](const char* result)->TerminalPass{
        if(!target)return {0,0,"no published terminal for this body"};
        if(authored)return terminal->Pass("authored grab owns the player");
        return terminal->Pass(refusal?refusal:result);
    };
    if(!authored&&!signedRole&&!returned)return outcome("no placement");
    const auto seats=anim::publishedBinding.load();
    const auto current=[&]{
        Id id{};
        if(!seats||seats!=anim::publishedBinding.load()||!native_join::shared.actorAllowed.load()||mem::Resolve(seats->partner)!=actor||!mem::Read(actor+0xc0,id))return false;
        const auto at=GetTickCount64();
        if(signedRole)return by::native::StillPublished(terminal)&&seats->partner==terminal->pair.attacker.handle&&
            by::native::TerminalCurrent(*terminal,0,at);
        if(authored)return grab==by::drawing.load()&&by::HasGrabRig(*grab,actor,at)&&seats->partner==grab->playerHandle&&
            by::Copy(actor)&&id==grab->copyId;
        return id==returned->entity&&seats->partner==returned->handle&&mem::Seat(1)==returned->handle&&
            mem::Resolve(returned->handle)==actor&&mem::Player(0)!=actor&&tw_player_root_owner::AliveAtFrame(actor,returned->handle)&&
            tw_player_root_owner::StillOrdinary(actor,at)&&!by::Copy(actor)&&by::handbacks.GrabReturn(actor,at)==returned;
    };
    std::unique_lock lock(anim::renderLock,std::try_to_lock);
    if(!lock){++by::grabRigMissed;return outcome("player render lock busy");}
    if(!current()){++by::grabRigMissed;return outcome("lease changed before root read");}
    const auto local=mem::Resolve(seats->local);
    anim::Layout layout{};
    anim::Matrix original{},corrected{};
    player_math::Pose before{};
    if(!anim::PrivateRig(*seats,local,actor,now,layout)||layout.rig.look!=seats->look||
       !mem::Read(layout.instance+0x40,original)||!anim::ValidRoot(original)||!player_math::RigidRoot(original,before)){
        ++by::grabRigMissed;return outcome("private rig or root unavailable");
    }
    const auto basis=pair_alignment::FromNative(before.position,before.rotation);
    const auto& desired=signedRole?*terminal->world[0]:authored?*grab->grabbedPlayerRig:returned->pose;
    if(pair_alignment::SamePlayerPose(basis,desired)){
        ++by::grabRigMatched;
        if(signedRole){
            if(!current())return outcome("lease changed after root read");
            by::native::RecordRig(*terminal,0,basis);
        }
        return outcome("root already aligned");
    }
    const auto sameLayout=[&]{
        anim::Layout check{};
        return anim::publishedBinding.load()==seats&&anim::PrivateRig(*seats,local,actor,GetTickCount64(),check)&&check==layout;
    };
    if(!victim_root::Rebase(original,basis,desired,corrected)||!sameLayout()||!current()){
        ++by::grabRigMissed;return outcome("root rebase or lease recheck refused");
    }
    const victim_root::Buffers buffers{layout.instance,layout.worldMask,layout.rig.total,layout.rig.core};
    const auto solve=reinterpret_cast<victim_root::GetJoint>(mem::game+retail::worldJoint);
    const auto storage=[&]{std::uintptr_t rig{};return mem::Resolve(seats->partner)==actor&&mem::Read(actor+0x1c0,rig)&&rig==buffers.instance;};
    if(victim_root::Replace<anim::MaxBones>(buffers,original,corrected,solve,storage,root_write::Writer::PlayerRig)&&current()){
        by::Pose drawn{};
        ++by::grabRigCorrected;
        if(signedRole&&by::native::Displayed(terminal->pair.attacker,actor,drawn)&&current()){
            by::native::RecordRig(*terminal,0,drawn);return outcome("root written and read back");
        }
        return outcome("root written without readback");
    }
    // An overlapping stage may retire during a joint evaluation. Restore only
    // this exact matrix while both storage ranges still belong to these seats.
    if(sameLayout())victim_root::Replace<anim::MaxBones>(buffers,corrected,original,solve,storage,root_write::Writer::PlayerRig);
    ++by::grabRigMissed;return outcome("write failed or lease changed during write");
}
inline player_draw::Fact UpperBodyReference(Id res,Id locals,Id rest,unsigned core){
    using native_join::menu::Sid;
    using player_draw::Fact;
    constexpr std::array joints{Sid("spinec"),Sid("l_clavicle"),Sid("r_clavicle"),Sid("l_shoulder"),
                                Sid("r_shoulder"),Sid("l_elbow"),Sid("r_elbow")};
    Id names{};unsigned named{};
    if(!mem::Read(res+0x68,names)||!names||!mem::Read(res+0x44,named)||!named||named>4096)return Fact::Unknown;
    struct Mapping { Id names{};unsigned core{};std::array<unsigned,joints.size()> index{}; };
    thread_local std::array<Mapping,2> cache{};
    thread_local unsigned next{};
    auto matches=[&](const Mapping& m){
        if(m.names!=names||m.core!=core)return false;
        for(size_t j=0;j<joints.size();++j){
            Id name{};
            if(m.index[j]>=named||!mem::Read(names+16ull*m.index[j],name)||name!=joints[j])return false;
        }
        return true;
    };
    auto found=std::find_if(cache.begin(),cache.end(),matches);
    if(found==cache.end()){
        Mapping m{names,core};m.index.fill(core);
        for(unsigned i=0;i<core&&i<named;++i){
            Id name{};if(!mem::Read(names+16ull*i,name))return Fact::Unknown;
            for(size_t j=0;j<joints.size();++j)if(name==joints[j]){
                if(m.index[j]!=core)return Fact::Unknown;
                m.index[j]=i;
            }
        }
        if(std::find(m.index.begin(),m.index.end(),core)!=m.index.end())return Fact::Unknown;
        found=cache.begin()+(next++%cache.size());*found=m;
    }
    auto result=Fact::Yes;
    for(const auto i:found->index){
        animation::Bone actual{},reference{};
        if(!mem::Read(locals+i*sizeof(actual),actual)||!mem::Read(rest+i*sizeof(reference),reference))return Fact::Unknown;
        auto joint=player_draw::NearReferenceRotation(actual,reference);
        if(joint==Fact::No)return joint;
        if(joint==Fact::Unknown)result=joint;
    }
    return result;
}
inline player_draw::Fact ReferencePose(std::uintptr_t actor,Id instance,player_draw::Fact& upper,bool measureWhole=true){
    using player_draw::Fact;
    Id res{},hier{},mirror{},locals{};unsigned count{},bonesOffset{},reference{};std::uint16_t core{};
    if(!instance||!mem::Read(instance+0x28,res)||!res||!mem::Read(res+0x48,count)||count>animation::MaxBones||
       !mem::Read(res+0x50,hier)||!hier||!mem::Read(instance+0xd8,mirror)||mirror!=hier||
       !mem::Read(hier+0x2c,bonesOffset)||!bonesOffset||bonesOffset>=0x1000000||
       !mem::Read(hier+bonesOffset+0x12,core)||core<2||core>count||!mem::Read(hier+0x20,reference)||
       !reference||reference>=0x1000000||!mem::Read(instance+0xe0,locals)||!locals)return Fact::Unknown;
    Fact result=Fact::Yes;
    for(unsigned i=1;measureWhole&&i<core;++i){
        animation::Bone delivered{},rest{};
        if(!mem::Read(locals+i*sizeof(delivered),delivered)||!mem::Read(hier+reference+i*sizeof(rest),rest)){result=Fact::Unknown;continue;}
        const auto joint=player_draw::ReferenceJoint(delivered,rest);
        if(joint==Fact::No){result=joint;break;}
        if(joint==Fact::Unknown)result=joint;
    }
    const auto partial=UpperBodyReference(res,locals,hier+reference,core);
    if(!mem::Read(actor+0x1c0,mirror)||mirror!=instance||!mem::Read(instance+0x28,mirror)||mirror!=res||
       !mem::Read(instance+0xd8,mirror)||mirror!=hier||!mem::Read(instance+0xe0,mirror)||mirror!=locals)return Fact::Unknown;
    upper=partial;
    return measureWhole?result:Fact::Unknown;
}
// The TW receiver retains its last clean sample in anim-hooks.inl. At this
// boundary a translated list has already run, so retain its evaluated locals
// only. Restore rebuilds model and world joints under the current root.
inline void HoldDrawnPose(Id actor,mem::Handle handle,Id rig,Id frame,Id now,player_draw::Fact upper,bool empty){
    using namespace animation;
    using player_draw::Fact;
    const auto lease=publishedBinding.load();
    if(!lease||lease->partner!=handle||!rig||(!empty&&upper==Fact::Unknown))return;
    std::unique_lock guard(renderLock,std::try_to_lock);
    if(!guard)return;
    const auto local=mem::Resolve(lease->local);
    Layout layout{};
    if(!PrivateRig(*lease,local,actor,now,layout)||layout.instance!=rig||
       publishedBinding.load()!=lease||frame!=RenderFrame())return;
    static Layout savedLayout;
    static partner_blend::DrawHistory history;
    static Id sourceFrame{};
    static DrawnLocals locals;
    if(!history.Next(lease->traceId,enemies::scopeVersion.load(),frame,now,savedLayout==layout))return;
    savedLayout=layout;
    partner_blend::completedDraw.store({actor,rig,frame,handle.generation,empty||upper==Fact::Yes});
    if(!empty&&upper==Fact::No){
        history.lastGood=0;
        if(locals.Capture(layout)){
            sourceFrame=frame;history.lastGood=now;
        }
        return;
    }
    if(!history.CanHold(now)||!SeatsCurrent(local,actor)||publishedBinding.load()!=lease||frame!=RenderFrame())return;
    if(locals.Restore(layout,reinterpret_cast<Getter>(mem::game+retail::worldJoint))){
        partner_blend::heldSourceFrame=sourceFrame;partner_blend::heldFrame=frame;
        partner_blend::heldGeneration=handle.generation;++partner_blend::heldDraws;
        const auto watch=player_draw::DrawWatch(1,now);
        const bool currentWatch=watch.scope==enemies::scopeVersion.load()&&now<=watch.through;
        partner_blend::NoteHold(frame,sourceFrame,handle.generation,false,now,currentWatch?watch:player_draw::Watch{});
        partner_blend::trace.KeepHeldGraph(frame,sourceFrame,handle.generation);
    }
}
inline void PlayerDraw(std::uintptr_t actor,bool physical,Id now){
    using player_draw::Fact;const unsigned seat=physical?0:1;const auto watch=player_draw::DrawWatch(seat,now);
    const bool watched=watch.scope&&watch.scope==enemies::scopeVersion&&now<=watch.through;
    const bool probe=!physical&&partner_blend::enabled.load(std::memory_order_relaxed);
    const bool guardPose=!physical;
    const auto injury=rescue_trace::watch[seat].load();
    const bool observing=injury.body&&injury.body==actor;
    if(!enemies::worldActive||(!watched&&!probe&&!guardPose&&!observing))return;
    const auto h=mem::Seat(seat);const auto frame=RenderFrame();Id id{},rig{},component{};
    if(!frame||!actor||!mem::Read(actor+0xc0,id)||!Current({actor,h.slot,h.generation},id))return;
    const auto vis=QueryVisibility(actor,component);const auto visible=!vis.known?Fact::Unknown:vis.visible?Fact::Yes:Fact::No;
    const bool visibleProbe=(probe||guardPose)&&visible==Fact::Yes&&(vis.mask&vis.views)&&vis.frame>0&&Id(vis.frame)==frame;
    if(observing&&injury.actor==id&&injury.slot==h.slot&&injury.generation==h.generation){
        const auto sample=rescue_trace::graph[seat].load();
        const bool complete=mem::Read(actor+0x1c0,rig)&&rescue_trace::Completed(sample,seat,injury,frame,rig,
            player_draw::NR_ProgramSerial[seat].load(),player_draw::NR_CompletedProgram[seat].load());
        const auto layer=complete?sample.layer:rescue_trace::Layer{0,0,0,true};
        const bool seen=visible==Fact::Yes&&(vis.mask&vis.views)&&vis.frame>0&&Id(vis.frame)==frame;
        const bool fitted=complete&&seen&&sample.program.fit&&rescue_trace::Confirmed(sample,seat,now,standing_draw::Memory{});
        if(frame==RenderFrame())rescue_trace::Draw(seat,injury,frame,seen,complete,layer,
            fitted?sample.program:rescue_trace::Program{});
    }
    if(!watched&&!visibleProbe)return;
    const auto graph=watched?player_draw::graphs[seat].load():player_draw::Graph{};
    auto layer=Fact::Unknown,reference=Fact::Unknown,upper=Fact::Unknown;
    auto evidence=player_draw::LayerEvidence::NoJob;
    player_draw::BaseSample base{};
    if(mem::Read(actor+0x1c0,rig)&&rig){
        if(graph.actor==actor&&graph.frame==frame&&graph.rig==rig&&graph.generation==h.generation&&
           graph.scope==watch.scope&&graph.wire==watch.wire){
            base=graph.base;
            if(!graph.serial)evidence=player_draw::LayerEvidence::Unclassified;
            else if(player_draw::NR_CompletedProgram[seat].load()!=graph.serial)evidence=player_draw::LayerEvidence::Incomplete;
            else{
                layer=graph.layer;
                evidence=layer==Fact::Unknown?(graph.bodyPredicate?player_draw::LayerEvidence::BodyPredicate:
                        graph.maskPredicate?player_draw::LayerEvidence::MaskPredicate:player_draw::LayerEvidence::UnknownSource):player_draw::LayerEvidence::Classified;
            }
        }
        reference=ReferencePose(actor,rig,upper,watched);
        if(probe&&visibleProbe&&upper==Fact::Yes&&frame==RenderFrame()&&Current({actor,h.slot,h.generation},id)){
            Id resource{};
            if(mem::Read(rig+0x28,resource)&&resource)
                partner_blend::trace.Draw({actor,h.slot,h.generation,frame,rig,resource},upper,true,partner_blend::NR_BlendDone.load());
        }
        if(guardPose&&visibleProbe&&Current({actor,h.slot,h.generation},id)&&frame==RenderFrame())
            HoldDrawnPose(actor,h,rig,frame,now,upper,reference==Fact::Yes);
    }
    if(!watched)return;
    const auto state=tw_player_paired::Classify(mem::game,actor);
    const auto ordinary=state==tw_player_paired::State::Unverified?Fact::Unknown:state==tw_player_paired::State::Ordinary?Fact::Yes:Fact::No;
    if(frame==RenderFrame()&&Current({actor,h.slot,h.generation},id)&&watch==player_draw::DrawWatch(seat,now)&&watch.scope==enemies::scopeVersion)
        player_draw::journal.Draw({watch,actor,h.slot,h.generation,frame,frame,now,now,seat,visible,layer,reference,ordinary,upper,evidence,base});
}
inline void CompletedHumanPlayerDraw(std::uintptr_t actor,bool physical){
    if(human_melee_trace::enabled.load(std::memory_order_relaxed)){
        human_melee_trace::ErrorGuard guard;
        if(auto row=human_melee_trace::journal.PlayerDraw(actor)){
            tw_movement::Locator rig{};
            Id model{};const auto visible=QueryVisibility(actor,model);
            if(row->seat==(physical?0u:1u)&&visible.known&&(visible.mask&visible.views)&&
               human_melee_trace::journal.currentDraw&&human_melee_trace::journal.currentDraw(*row)&&animation::TraceSkeleton(actor,rig)){
                auto pending=human_melee_trace::journal.PlayerDraw(actor,row->call);
                if(pending&&pending->call==row->call){
                    row->event=human_melee_trace::Event::FirstDraw;row->actor=actor;
                    row->locator=human_melee_trace::Pose{rig.position[0],rig.position[1],rig.position[2],rig.rotation[0],rig.rotation[1],rig.rotation[2],rig.rotation[3]};
                    human_melee_trace::Emit(*row);
                }
            }
        }
    }
}
inline void AfterSeat(std::uintptr_t actor,bool physical,const tw_trace::Observation& post={}){
    const auto now=GetTickCount64();
    const auto writerFrame=!physical&&bystander::evidence::journal.Wants(0)?RenderFrame():0;
    const auto pass=physical?TerminalPass{}:PlaceGrabPartnerRig(actor,now);
    paired_kill::native::Draw(actor);
    if(!physical&&actor&&finisher_draw::published.load().epoch)
        player_dodge::ObserveFinisherDraw(actor,RenderFrame(),now);
    if(!physical){
        const auto g=partner_packages::graph.load();
        if(g.Completed()&&g.frame==RenderFrame()){
            const auto h=mem::Seat(1);Id rig{},component{};
            if(partner_packages::monitor.Token(actor,h.generation)==g.epoch&&mem::Resolve(h)==actor&&
               mem::Read(actor+0x1c0,rig)&&rig==g.rig){
                const auto vis=QueryVisibility(actor,component);
                if(vis.known&&vis.visible&&g.frame==RenderFrame()&&g.Completed())
                    partner_packages::monitor.Render(g.epoch,g.frame,now,g.mask,g.empty);
            }
        }
    }
    if(shield_trace::enabled.load()&&shield_trace::scope.load()&&enemies::worldActive){
        shield_trace::Row r{};r.tick=now;r.frame=RenderFrame();r.flags=physical;
        const auto h=mem::Seat(physical?0:1);r.generation=h.generation;
        if(actor&&mem::Resolve(h)==actor&&mem::Read(actor+0xc0,r.actor)){
            tw_trace::Pose rig{};Id component{};
            const auto vis=QueryVisibility(actor,component);
            if(vis.known&&vis.frame>0&&Id(vis.frame)==r.frame)r.flags|=vis.visible&&(vis.mask&vis.views)?6u:2u;
            if(post.hasBody)r.PointAt(0,post.body.position);
            else {
                tw_player_root_commit::Frame a{},b{};
                if(mem::Read(actor+0x100,a)&&tw_player_root_commit::Unparented(a.parent)&&
                   mem::Read(actor+0x100,b)&&!std::memcmp(&a,&b,sizeof(a)))r.PointAt(0,a.local.v);
            }
            if(post.hasRig)r.PointAt(1,post.rig.position);
            else if(animation::TraceSkeleton(actor,rig))r.PointAt(1,rig.position);
            if(mem::Resolve(h)!=actor||h!=mem::Seat(physical?0:1)||r.frame!=RenderFrame())r.present=0;
        }
        if(r.present!=3)++shield_trace::invalid;
        shield_trace::Put(r,shield_trace::Player);
    }
    PlayerDraw(actor,physical,now);
    TraceWindowPost(0,actor,{},now);
    if(bystander::evidence::journal.Wants(0)&&actor==mem::Player(physical?0:1))
        AfterPairPass(0,actor,now,writerFrame,pass);
    CompletedHumanPlayerDraw(actor,physical);
    if(!journal.Hot(now)||!actor||mem::Player(physical?0:1)!=actor)return;
    journal.Observe(enemies::scopeVersion.load(),now,physical?Pass::Physical:Pass::Partner,[](const Stage&){return true;},
        [](const auto& r,Sample& sample){return SampleStage(r,sample,{});});
}
inline std::array<replica_bound_frame::Checkpoint,enemy_animation::Slots+1> jobFrames;
struct JobRepair {
    replica_bound_frame::Life life{};
    std::uintptr_t actor{};
    native_join::Body world{};
    unsigned index{},type{};
};
inline thread_local const JobRepair* activeRepair{};
inline std::atomic<std::uint64_t> pendingRepairs{};
inline std::atomic<DWORD> frameThread{};
using PoseReader=void*(__fastcall*)(void*,native_join::Body*);
inline PoseReader stockLegPose{};

inline void GuardJobFrame(unsigned type,mem::Handle h,bool player,unsigned index,JobRepair* job,
                          const replica_bound_frame::Life* expected=nullptr){
    namespace frame=replica_bound_frame;
    if(!h.slot||!h.generation||!stockTransform[0]||!stockTransform[1])return;
    const auto actor=mem::Resolve(h);
    if(!actor)return;
    const auto physical=mem::Seat(0);
    const auto local=mem::Resolve(physical);
    if(!local||actor==local||h==physical)return;
    const auto lease=player?animation::publishedBinding.load(std::memory_order_acquire):animation::LeasePtr{};
    if(player&&(!lease||h!=lease->partner))return;
    enemy_animation::Map map{};

    Id scope{},id{};
    if(player){
        if(!mem::Read(actor+0xc0,id)||!id)return;
        scope=lease->traceId;
    }else{
        if(h==mem::Seat(1)||enemy_animation::host.load()||!enemy_animation::GetMap(index,map)||map.actor!=actor||
           map.handle!=h.slot||map.generation!=h.generation||!map.id)return;
        scope=map.scope;id=map.id;
    }
    const auto current=[&]{
        if(mem::Seat(0)!=physical||mem::Resolve(physical)!=local||mem::Resolve(h)!=actor)return false;
        if(!player){
            enemy_animation::Map confirmed{};Id actual{};
            return enemy_animation::active.load()&&!enemy_animation::host.load()&&enemy_animation::activeScope.load()==scope&&
                h!=mem::Seat(1)&&enemy_animation::GetMap(index,confirmed)&&confirmed==map&&
                mem::Read(actor+0xc0,actual)&&actual==id&&mem::Resolve(h)==actor;
        }
        Id live{};
        return native_join::shared.actorAllowed.load()&&lease==animation::publishedBinding.load()&&
               lease->local==physical&&h==mem::Seat(1)&&mem::Read(actor+0xc0,live)&&live==id&&mem::Resolve(h)==actor;
    };
    const frame::Life key{scope,id,h.slot,h.generation};
    if(expected&&key!=*expected)return;
    const auto read=[&](frame::Sample& sample){
        tw_player_root_commit::Frame check{};
        alignas(16) native_join::Body world{};
        if(!mem::Read(actor+0x100,sample.frame)||!enemy_animation::ParentKeyReadable(sample.frame.parent.handle,mem::game+0x8f0b080))return false;
        if(player)partner_input::Observe(partner_input::Actor(actor),partner_input::Stage::BoundLocal,sample.frame.local.v.data(),8,type);
        alignas(16) auto input=sample.frame;
        if(!animation::ReadBoundBody(&input,world)||mem::Resolve(h)!=actor||!mem::Read(actor+0x100,check)||
           std::memcmp(&sample.frame,&check,sizeof check))return false;
        if(player)partner_input::Observe(partner_input::Actor(actor),partner_input::Stage::BoundWorld,world.v.data(),8,type);
        sample.world=world;return true;
    };
    const auto restore=[&](const frame::Sample& seen,const frame::Sample& good){
        alignas(16) auto prior=good.frame;
        alignas(16) auto world=good.world;
        world.v[3]=1.f;
        // Reuse the native frame only while its attachment still identifies the same parent.
        // If the live parent now composes an invalid world, use the saved absolute pose.
        const bool sameAttachment=prior.parent.handle==seen.frame.parent.handle&&
            !std::memcmp(prior.parent.names,seen.frame.parent.names,sizeof prior.parent.names);
        alignas(16) native_join::Body evaluated{};
        const bool raw=sameAttachment&&frame::SafeRaw(good)&&current()&&animation::ReadBoundBody(&prior,evaluated)&&frame::FiniteWorld(evaluated);
        tw_player_root_commit::Frame check{};
        if(!current()||!mem::Read(actor+0x100,check)||std::memcmp(&check,&seen.frame,sizeof check)||!current())return false;
        if(job||GetCurrentThreadId()!=frameThread.load(std::memory_order_acquire))return false;
        if(raw)stockTransform[0](actor,&prior);
        else stockTransform[1](actor,&world);
        return true;
    };
    auto& checkpoint=jobFrames[index];frame::Sample good{};
    const auto result=frame::Before(checkpoint,key,current,read,restore,job?&good:nullptr);
    if(result==frame::Outcome::Finite||result==frame::Outcome::Unobserved)return;
    const auto now=GetTickCount64();
    if(job&&result==frame::Outcome::Prepared){
        *job={key,actor,good.world,index,type};
        if(!frame::Request(checkpoint,key,type,now))return;
        pendingRepairs.fetch_or(std::uint64_t{1}<<index,std::memory_order_release);
    }
    frame::Record(checkpoint,result,player,key,type,actor,now);
}
inline bool RepairStillOwned(const JobRepair& r){
    const auto& k=r.life;
    const mem::Handle h{k.handle,k.generation,0};
    Id id{};
    const auto local=mem::Player(0);
    if(!local||local==r.actor||mem::Resolve(h)!=r.actor||!mem::Read(r.actor+0xc0,id)||id!=k.actorId)return false;
    if(r.index==enemy_animation::Slots){
        const auto lease=animation::publishedBinding.load();
        return lease&&lease->traceId==k.scope&&lease->partner==h&&h==mem::Seat(1)&&
               mem::Resolve(lease->local)==local&&native_join::shared.actorAllowed.load()&&mem::Resolve(h)==r.actor;
    }
    enemy_animation::Map m{};
    return !enemy_animation::host.load()&&enemy_animation::active.load()&&enemy_animation::activeScope.load()==k.scope&&
           h!=mem::Seat(1)&&enemy_animation::GetMap(r.index,m)&&m.scope==k.scope&&m.actor==r.actor&&
           m.handle==k.handle&&m.generation==k.generation&&m.id==id&&mem::Resolve(h)==r.actor;
}
// Only the signed leg-IK read calls this adapter. Stock has already composed
// the live pose. Its output is private to this invocation's stack frame.
inline void* __fastcall LegIkPose(void* bound,native_join::Body* out){
    auto* result=stockLegPose(bound,out);
    if(out&&result==out)partner_input::Native(partner_input::Actor(reinterpret_cast<Id>(bound)-0x100),
                                              partner_input::Stage::LegBound,out,8);
    const auto source=motion_journal::Actor(reinterpret_cast<Id>(bound)-0x100);
    const auto* repair=activeRepair;
    struct DecisionTrace {
        partner_input::Context c;
        native_join::Body* pose;
        unsigned reason;
        ~DecisionTrace(){motion_journal::Record(c,motion_journal::Repair,retail::leg_ik::BoundPoseCall,reason,pose,8);}
    } decision{source,out,0};
    motion_journal::Record(source,motion_journal::Bound,retail::leg_ik::BoundPoseCall,result==out,out,8);
    if(!repair||!out||result!=out||reinterpret_cast<std::uintptr_t>(bound)!=repair->actor+0x100)return result;
    decision.reason=1;
    const auto* stack=reinterpret_cast<const NT_TIB*>(NtCurrentTeb());
    const auto dst=reinterpret_cast<std::uintptr_t>(out);
    if(dst<reinterpret_cast<std::uintptr_t>(stack->StackLimit)||dst>reinterpret_cast<std::uintptr_t>(stack->StackBase)-sizeof(*out)||
       replica_bound_frame::FiniteWorld(*out))return result;
    const auto error=GetLastError();
    decision.reason=2;
    if(RepairStillOwned(*repair)){
        decision.reason=3;
        *out=repair->world;out->v[3]=1.f;
        replica_bound_frame::Record(jobFrames[repair->index],replica_bound_frame::Outcome::JobRestored,
            repair->index==enemy_animation::Slots,repair->life,repair->type,repair->actor,GetTickCount64());
    }
    SetLastError(error);return result;
}
inline void __fastcall ServiceJobFrames() noexcept {
    const auto thread=GetCurrentThreadId();
    DWORD first=0;
    auto owner=frameThread.load(std::memory_order_acquire);
    if(!owner){
        frameThread.compare_exchange_strong(first,thread,std::memory_order_acq_rel);
        owner=frameThread.load(std::memory_order_acquire);
    }
    if(owner!=thread||!pendingRepairs.load(std::memory_order_acquire))return;
    auto bits=pendingRepairs.exchange(0,std::memory_order_acq_rel);
    while(bits){
        const auto i=static_cast<unsigned>(std::countr_zero(bits));bits&=bits-1;
        replica_bound_frame::Life key{};unsigned type{};
        {
            auto& checkpoint=jobFrames[i];std::lock_guard guard(checkpoint.lock);
            key=checkpoint.requested;type=checkpoint.job;
        }
        GuardJobFrame(type,{key.handle,key.generation,0},i==enemy_animation::Slots,i,nullptr,&key);
    }
}
struct RepairScope {
    const JobRepair* previous=activeRepair;
    explicit RepairScope(const JobRepair* repair){activeRepair=repair;}
    ~RepairScope(){activeRepair=previous;}
};
inline std::uint64_t CheckedJob(unsigned type,void* data,bool flag,mem::Handle h,bool player,unsigned index,DWORD error){
    JobRepair repair{};
    GuardJobFrame(type,h,player,index,&repair);
    RepairScope scope(repair.actor?&repair:nullptr);
    SetLastError(error);return enemy_animation::original(type,data,flag);
}
inline std::uint64_t __fastcall AroundJob(unsigned type,void* data,bool flag){
    const auto error=GetLastError();
    freeze::RenderJob();
    const auto admitted=tw_player_root_owner::passActor.load(std::memory_order_acquire);
    const auto h=Job(data);
    // The existing-body census is gameplay, so it must not depend on the wave
    // recording switch; only the trace row is optional.
    const auto scope=enemies::scopeVersion.load();
    const bool census=scope&&boss_infected::census.Enabled()==scope;
    // A refusal is not an invisible draw. Keep the first matching job even when
    // the model visibility query below cannot run. Never call the type API here.
    if(type==0x10&&scope&&h.slot&&h.generation&&enemies::worldActive&&dog::observed.load()){
        const auto actor=mem::Resolve(h);
        Id id{};nr_enemy::View v{};
        if(actor&&mem::Read(actor+0xc0,id)&&id&&enemies::book.TryLocal(id,v)&&dog::Recipe(v.key.spawner)){
            const auto first=dog::first[v.slot].load().life;
            if(first.scope==scope&&first.key==v.key&&first.handle==h.slot&&first.generation==h.generation){
                const auto e=dog::entries[v.slot].load();
                const bool accepted=e.token&&e.life.Matches(v)&&e.life.actor==actor&&e.life.handle==h.slot&&
                    e.life.generation==h.generation&&e.life.scope==scope;
                if(!accepted)++dog::rejectedJobs;
                if(!dog::jobs[v.slot].load().scope){
                    const auto inspect=enemies::host_root::dogController.load();
                    const auto owner=accepted&&inspect?inspect(actor,id,h.generation):enemy_motion::RootAction{};
                    const dog::Rig rig{}; // BuildJob supplies the actual job rig, including on a rejected draw.
                    dog::Job empty{};
                    if(mem::Resolve(h)==actor)dog::jobs[v.slot].compare_exchange_strong(empty,
                        {scope,h.slot,owner.move,h.generation,unsigned(owner.reason),rig,accepted});
                }
            }
        }
    }
    if((trace_options::wave||census)&&h.slot&&h.generation&&enemies::worldActive.load(std::memory_order_relaxed)){
        const auto actor=mem::Resolve(h);
        Id id{};
        if(actor&&mem::Read(actor+0xc0,id)&&id){
            const auto tick=GetTickCount64();
            if(census&&boss_infected::census.AcceptsId(scope,id))
                boss_infected::census.Draw(scope,{id,h.slot,h.generation},tick,enemies::BossFamily(actor));
            if(trace_options::wave){
                wave_trace::Row r{};r.event=wave_trace::Event::Draw;r.tick=tick;
                r.frame=RenderFrame();r.scope=scope;r.generation=h.generation;
                r.host=enemy_animation::host.load();(r.host?r.hostId:r.guestId)=id;
                wave_trace::journal.Note(r,true);
            }
        }
    }
    const bool player=h.slot&&h.slot==replica_jobs::partner.load(std::memory_order_acquire);
    const auto jobBody=player?mem::Resolve(h):0;
    auto input=partner_input::Actor(jobBody);
    if(player&&jobBody&&partner_input::enabled&&!input.life.actor){
        // A same-generation job can arrive before the next frame binding.
        auto moved=partner_input::Current();
        if(moved.life.handle==h.slot&&moved.life.generation==h.generation&&mem::Seat(1)==h&&
           mem::Read(jobBody+0x50c0,moved.life.controller)&&mem::Read(jobBody+0x1c0,moved.life.rig)&&
           partner_collision::native::WarningOwner(moved.life.controller,jobBody,h,mem::Player(0))&&mem::Resolve(h)==jobBody){
            moved.life.actor=jobBody;input=moved;
        }
    }
    struct RestoreJob {
        const partner_input::Context* previous;
        ~RestoreJob(){partner_input::activeJob=previous;}
    } restoreJob{partner_input::activeJob};
    partner_input::activeJob=input.life.actor?&input:nullptr;
    motion_journal::JobScope motionJob(input,type);
    if(input.life.actor&&(type==8||type==16))r97_players::TraceEvaluated(input.life.actor,true);
    const auto index=player?enemy_animation::Slots:replica_jobs::enemies.Find(h.slot);
    const auto run=[&]{
        if(player||index<enemy_animation::Slots)return CheckedJob(type,data,flag,h,player,index,error);
        if(activeRepair){
            RepairScope nested(nullptr);SetLastError(error);return enemy_animation::original(type,data,flag);
        }
        SetLastError(error);return enemy_animation::original(type,data,flag);
    };
    if(!admitted)return run();
    animation::copy_evaluation::JobContext job(type,flag,h);
    animation::copy_evaluation::Entry entry{};
    if(player&&(type==8||type==0x10||type==0x20)&&h==mem::Seat(1)&&mem::Resolve(h)==admitted)
        entry=animation::copy_evaluation::Begin(admitted);
    const auto result=run();const auto after=GetLastError();
    animation::copy_evaluation::End(entry.actor?entry:job.writtenCopy,type);
    SetLastError(after);return result;
}
extern "C" void NR_SelectPinnedLocalLocator(const void* entry);
template<class Hook> bool Prepare(std::uintptr_t base,bool practice,Hook hook){
    for(const auto& pin:Pins)if(!tw_player_inputs::detail::Matches(base,pin))return false;
    if(!practice){
        if(!pin_match::Matches(base,retail::leg_ik::FrameRead))return false;
        stockLegPose=reinterpret_cast<PoseReader>(base+native_join::pin::GetPose.rva);
        if(MH_CreateCallHook(reinterpret_cast<void*>(base+retail::leg_ik::BoundPoseCall),
            reinterpret_cast<void*>(stockLegPose),reinterpret_cast<void*>(&LegIkPose))!=MH_OK)return false;
        if((leg_ground_trace::enabled||partner_input::enabled)&&pin_match::Matches(base,retail::leg_ik::GroundInputs)&&
            pin_match::Matches(base,retail::leg_ik::JointSelection)&&pin_match::Matches(base,retail::leg_ik::JointBank)){
            leg_ground_trace::stock=reinterpret_cast<leg_ground_trace::Apply>(base+retail::leg_ik::ApplyGround);
            // Optional diagnostic. Failure leaves the stock call and the other hooks available.
            leg_ground_trace::stockJoint=reinterpret_cast<leg_ground_trace::JointReader>(base+retail::leg_ik::ReadJoint);
            if(MH_CreateCallHook(reinterpret_cast<void*>(base+retail::leg_ik::GroundCall),
                reinterpret_cast<void*>(leg_ground_trace::stock),reinterpret_cast<void*>(&leg_ground_trace::Observe))==MH_OK){
                MH_CreateCallHook(reinterpret_cast<void*>(base+retail::leg_ik::JointCall),
                    reinterpret_cast<void*>(leg_ground_trace::stockJoint),reinterpret_cast<void*>(&leg_ground_trace::ObserveJoint));
            }
        }
        if(partner_input::enabled&&(!leg_ground_trace::stockJoint||!leg_solver::Prepare(base,hook)))return false;
        tw_player_frame::serviceReplicaFrames=&ServiceJobFrames;
        if(!hook(retail::PartnerBlendEntry,&partner_blend::NR_ObserveBlend,partner_blend::NR_BlendOriginal))return false;
        player_draw::NR_ProgramCaller.store(base+0x169b189);
        gunshot_draw::inspectCommands.store(&death_draw::Inspect);
        human_layers::inspect=&human_job::Inspect;
        enemy_animation::preserveWoundCore=&wound_draw::PreserveCore;
        bystander::native::watchRunnerFinish=&runner_finish_draw::Arm;
        grab_record::armDraw=&runner_finish_draw::ArmGrab;
        grab_record::cancelDraw=&runner_finish_draw::CancelGrab;
        finisher_presentation::visibleVictim=+[](std::uintptr_t actor){
            Id model{};const auto v=QueryVisibility(actor,model);
            return v.known&&v.visible&&(v.mask&v.views)!=0;
        };
        enemy_animation::hostMeleeDeathBeforeCapture=+[](const enemy_animation::Map& m){
            const auto link=enemies::channel.Raw();
            if(!link.host||m.scope!=enemies::scopeVersion.load())return false;
            const auto room=guest_combat::Scope(link);
            const hits::Target victim{m.spawner,m.occurrence,m.peerId,m.id};
            std::lock_guard guard(lethal_contacts::lock);
            return std::any_of(lethal_contacts::dispatched.begin(),lethal_contacts::dispatched.end(),[&](const auto& d){
                return d.physical&&d.zero&&d.returned&&finisher_presentation::Melee(d.blow.cause)&&d.body==m.actor&&
                    d.key.scope==room&&d.key.target==victim&&d.key.victim.generation==m.generation;
            });
        };
        enemy_animation::corePoseWritten=+[](const enemy_animation::Map& m,bool dead){
            infected_render::journal.Core({m.scope,m.spawner,m.occurrence},ordinary_transition::Frame(),m.id,m.peerId,m.generation,dead);
        };
        if(!hook(0x218b310,&player_draw::NR_ObserveProgramEnd,player_draw::NR_StockProgramEnd))return false;
    }
    if(!hook(0xd6eac0,&Visible,stockSetVisible)||
       !hook(0xdb7fa0,&animation::copy_evaluation::LocatorChanged,animation::copy_evaluation::stockChanged))return false;
    if(!practice){
        constexpr TransformWriter callbacks[]{Transform<0>,Transform<1>,Transform<2>,Transform<3>,Transform<4>,Transform<5>,Transform<6>};
        for(const auto& pin:retail::motion_writer::Pins)if(!pin_match::Matches(base,pin))return false;
        if(!hook(retail::motion_writer::MatrixCommit,&motion_writes::Publish,motion_writes::stockMatrix))return false;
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
        enemies::human_root::setterInstalled.store(true,std::memory_order_release);
    }
    bystander::observeOrdinary=&OrdinaryWrite;
    ordinary_transition::frameClock=&RenderFrame;
    enemy_animation::ordinaryPoseBoundary=&OrdinaryPoseBoundary;
    animation::visibleTraversalRig=[](std::uintptr_t actor){
        std::uintptr_t component{};const auto view=QueryVisibility(actor,component);return view.known&&view.visible;
    };
    animation::stageAfterAttachment=&AfterSeat;enemy_animation::stageAfterJob=&AfterJob;enemy_animation::observeJob=&AroundJob;
    return true;
}
}
