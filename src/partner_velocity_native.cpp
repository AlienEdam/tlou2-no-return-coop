#include "tw_player_locator.hpp"
#include "rescue_alignment.hpp"
#include "partner_velocity.hpp"
#include "partner_input_trace.hpp"
#include "partner_motion_guard.hpp"
#include "ground_probe_origin.hpp"
#include <intrin.h>
#include <new>
#include "partner_leg_solver.hpp"
extern "C" bool NrCheckAnkle(const float* q,const float* operands,std::uintptr_t slot,const void* stockSecond){
    return standalone::leg_solver::Checked(q,operands,slot,stockSecond);
}

namespace standalone::partner_velocity {
namespace mem=native_join::native;
using Pin=tw_player_locator::Pin;
inline constexpr Pin pins[]{
    {"player probe velocity in player space",0xdade90,133,0x64c173d76e8e074dULL},
    {"controller reset",0x1d36370,794,0x0d1408d1e536e2e5ULL},
    {"controller velocity assignment",0x1d379f0,13,0xe752ce1d5036305fULL},
    {"controller velocity adjustment",0x1d37a00,104,0x8e71a9867cec9455ULL},
    {"ground probe inputs and job submission",0x1b0a000,1224,0xd6577ca421145fd9ULL},
    {"ground probe submits ray",0x1b0a471,5,0xb88d8c9b7e947788ULL},
    {"mesh job receives calculated ray",0x1643230,587,0xbf16c4c93ce64145ULL}
};
extern "C" {
    void NR_SelectPinnedLocalLocator(const void* entry);
    void NrVelocityReset();void NrVelocitySet();void NrVelocityAdjust(W,const post_anim_velocity::Vector*);void NrVelocityProbe();void NrVelocitySelector();
    void NrProbeWorld();void NrProbeFallback();
    void* NrVelocityTargets[7]{};
}
struct WriterFrame {unsigned method;Journal* journal;W controller,prior,caller;WriterFrame* enclosing;Row row;
    motion_warning::Key key;
    motion_warning::Operation op;
};
namespace warn=motion_warning;
struct Intent {warn::Key key{};warn::Operation op{};};
inline thread_local Intent nextAdjust{};
inline thread_local const Intent* stopping{};
static unsigned Site(W caller){return caller>=game+5&&caller-game<gameSize?unsigned(caller-game-5):0u;}
inline thread_local WriterFrame* activeWriter{};
inline constexpr W ResetStore=0x1d36386,SetStore=0x1d379f4,AdjustedStore=0x1d37a3e,DirectStore=0x1d37a55;
inline constexpr W SelectCall=0x1d37a10,SelectTarget=0x156f490;
static_assert(sizeof(WriterFrame)<=576);
static bool Current(const Identity& id){
    const auto slot=mem::Seat(1);
    return id.body&&slot.slot==id.handle&&slot.generation==id.generation&&mem::Resolve(slot)==id.body&&
        mem::Player(0)!=id.body&&who.Load()==id;
}
extern "C" void NrVelocityBefore(WriterFrame* storage,W controller,unsigned method,W caller){
    const auto error=GetLastError();
    auto* f=::new(storage) WriterFrame;
    f->method=method;f->controller=controller;f->caller=caller;
    const auto context=partner_input::Controller(controller);
    if(method==2){
        f->key=nextAdjust.key;f->op=nextAdjust.op;nextAdjust={};
    }else if(method==1&&stopping&&stopping->key.controller==controller){
        f->key=stopping->key;f->op=stopping->op;f->op.flags|=warn::Stopped;
    }else if(method==0||method==1){
        f->key=partner_input::KeyFor(context);f->op.caller=Site(caller);
    }
    f->op.method=method;
    if(context.life.actor)motion_journal::Record(context,motion_journal::Operand,Site(caller),1+method,reinterpret_cast<void*>(controller+0x5a0),4);
    if(f->key.actor&&warn::Copy(&f->op.velocityIn,reinterpret_cast<void*>(controller+0x5a0),sizeof(warn::Vec)))
        f->op.present|=warn::VelocityIn;
    partner_input::Native(context,partner_input::Stage::VelocityBefore,
                          reinterpret_cast<const void*>(controller+0x5a0),4,method);
    f->journal=nullptr;f->enclosing=activeWriter;activeWriter=f;
    const auto id=who.Load();W live{};
    if(auto* j=journal.load();j&&id.body&&mem::Read(id.body+0x50c0,live)&&live==controller&&Current(id)){
        f->journal=j;f->controller=controller;f->prior=parent;
        auto& r=f->row;r=Start(id,Event::WriterBefore,++calls);parent=r.invocation;
        if(const auto src=latestSource.Load();src.id==id){
            const auto now=GetTickCount64();
            r.mode=src.mode;r.reason=src.reason;r.packet=src.packet;r.age=now>=src.received?now-src.received:0;
        }
        r.site=method==0?ResetStore:method==1?SetStore:0;Caller(r,caller);++inside;
        if(r.site){Sample(r,controller+0x5a0,Velocity,r.velocity);Put(*j,r);}
    }
    SetLastError(error);
}
// The clock selector precedes extraction on the same stock job thread.
inline thread_local warn::ClockSample jobClock{};
extern "C" void NrVelocitySelected(float value,W caller,W actor){
    const auto error=GetLastError();
    if(caller==game+retail::partner_post_anim::JobClockCall+5){
        jobClock={partner_input::KeyFor(partner_input::Actor(actor)),value};
        SetLastError(error);return;
    }
    if(auto* f=activeWriter;f&&f->method==2&&f->key.actor){
        f->op.physics=value;f->op.present|=warn::Physics;
    }
    if(auto* f=activeWriter;f&&f->journal&&!f->row.site){
        auto& r=f->row;
        // The pinned normal controller compares the returned scalar with 1e-4f.
        // Its below-or-unordered arm uses the direct store.
        r.site=value>1.e-4f?AdjustedStore:DirectStore;W live{};
        if(Current(r.actor)&&mem::Read(r.actor.body+0x50c0,live)&&live==f->controller)
            Sample(r,live+0x5a0,Velocity,r.velocity);
        else ++f->journal->missing;
        Put(*f->journal,r);
    }
    SetLastError(error);
}
extern "C" void NrVelocityAfter(WriterFrame* f){
    const auto error=GetLastError();
    const auto c=partner_input::Controller(f->controller);
    if(c.life.actor)motion_journal::Record(c,motion_journal::Operand,Site(f->caller),4+f->method,reinterpret_cast<void*>(f->controller+0x5a0),4);
    partner_input::Native(c,partner_input::Stage::VelocityAfter,reinterpret_cast<const void*>(f->controller+0x5a0),4,f->method);
    if(f->key.actor&&f->key==partner_input::KeyFor(c)){
        if(warn::Copy(&f->op.velocityOut,reinterpret_cast<void*>(f->controller+0x5a0),sizeof(warn::Vec)))
            f->op.present|=warn::VelocityOut;
        warn::Edit(f->key,[&](auto& r){warn::Commit(r,f->op);});
    }
    if(f->method==0)partner_input::Native(c,partner_input::Stage::CollisionStore,reinterpret_cast<const void*>(f->controller+0x5c0),4,0x1d3643d);
    if(f->method==2&&f->caller==game+retail::partner_post_anim::BeforeClearCall+5)
        post_anim_velocity::JumpClear(c,retail::partner_post_anim::BeforeClearCall);
    if(auto* j=f->journal){
        auto& r=f->row;r.event=static_cast<W>(Event::WriterAfter);W live{};
        r.previous=r.velocity;r.fields=(r.fields&Interval)|((r.fields&Velocity)?Previous:0);
        if(Current(r.actor)&&mem::Read(r.actor.body+0x50c0,live)&&live==f->controller){
            Sample(r,live+0x5a0,Velocity,r.velocity);
        }else ++j->missing;
        if(r.site)Put(*j,r);else ++j->missing;
        --inside;parent=f->prior;
    }
    activeWriter=f->enclosing;
    SetLastError(error);
}
extern "C" void NrProbeOriginInputs(W actor,W output,const float* position,const float* rotation,W caller){
    if(caller==game+retail::partner_probe::OriginReturn)
        ground_probe::Remember(actor,output,position,rotation);
}
extern "C" void NrVelocityRay(W actor,const Vec* consumed,const Vec* ray,float seconds){
    const auto error=GetLastError();
    partner_input::Native(partner_input::Actor(actor),partner_input::Stage::VelocityProbe,consumed,3);
    // The pinned caller keeps its consumed velocity, direction, request context,
    // and start in this stack frame until the mesh submit returns.
    const auto start=reinterpret_cast<W>(ray);
    if(ground_probe::Outside(*ray)){
        W slot{};unsigned generation{};Vec direction{};
        std::memcpy(&slot,reinterpret_cast<const void*>(start-0x38),sizeof(slot));
        std::memcpy(&generation,reinterpret_cast<const void*>(start-0x30),sizeof(generation));
        std::memcpy(&direction,reinterpret_cast<const void*>(start-0x20),sizeof(direction));
        ground_probe::Record(actor,start-0x1b0,slot,generation,*consumed,direction,*ray,seconds);
    }
    ground_probe::inputs={};
    const auto id=who.Load();
    if(auto* j=journal.load();j&&id.body==actor&&Current(id)){
        Row r=Start(id,Event::Probe,++calls);r.site=pins[5].rva;r.callerModule=1;r.caller=pins[5].rva;
        r.interval=std::bit_cast<unsigned>(seconds);r.fields|=Interval;
        Sample(r,actor+0x130,Previous,r.previous);
        Sample(r,reinterpret_cast<W>(consumed),Velocity,r.velocity);Vec point{};
        if(mem::Read(reinterpret_cast<W>(ray),point)){
            r.ray=Bits(point);r.fields|=Ray;
            const float length=point[0]*point[0]+point[1]*point[1]+point[2]*point[2];
            r.squared=std::bit_cast<unsigned>(length);
        }else ++j->missing;
        Put(*j,r);
    }
    SetLastError(error);
}
static float* __fastcall GetProbeVelocity(W actor,float* output){
    return ReadForProbe(stockGetter,admitProbe,actor,output,reinterpret_cast<W>(_ReturnAddress()));
}
// The stock extractor returns two vectors used to compose the displacement.
using ResolveParent=void*(__fastcall*)(W);
inline ResolveParent resolveParent{};
static void* __fastcall TraceParent(W handle){
    const auto c=partner_input::Actor(handle-0x108);
    partner_input::Native(c,partner_input::Stage::BoundLocal,reinterpret_cast<const void*>(handle+8),8,1);
    auto* result=resolveParent(handle);
    if(result)partner_input::Native(c,partner_input::Stage::BoundWorld,result,8,1);
    return result;
}
// The pinned extractor subtracts bound.local directly from the first
// vector of this returned transform. Capture both operands of the helper.
using Target=void*(__fastcall*)(void*,void*,W,const void*);
inline Target targetHelper{};
inline thread_local warn::Job extracting{},returned{};
struct Evaluation {W actor{};bool held{};};
inline thread_local Evaluation evaluation{};
namespace mj=motion_journal;
static void* __fastcall TraceTarget(void* context,void* output,W state,const void* input){
    const auto job=extracting;
    if(!evaluation.actor)return targetHelper(context,output,state,input);
    const auto trace=motion_journal::Actor(evaluation.actor);
    mj::Event beforeTarget(trace,mj::TargetIn,retail::partner_post_anim::TargetCall,state,reinterpret_cast<W>(context));
    beforeTarget.Add(0,input,8);beforeTarget.Add(8,static_cast<char*>(context)+0x10,20);
    beforeTarget.Add(28,static_cast<char*>(context)+0x60,8);
    beforeTarget.Add(36,reinterpret_cast<void*>(trace.life.controller+0x5c0),4);
    beforeTarget.Send();
    const auto incoming=GetLastError();
    motion_warning::Pose before{},after{};
    const bool have=motion_warning::Copy(&before,input,sizeof(before));
    SetLastError(incoming);
    rescue_alignment::Operation op("post animation",evaluation.actor,retail::partner_post_anim::TargetCall);
    if(have){op.Raw("asked",before.data());op.Raw("issued",before.data());}
    auto* result=targetHelper(context,output,state,input);
    const auto error=GetLastError();
    op.Emit("finished",{},result==output);
    if(result==output&&motion_warning::Copy(&after,result,sizeof(after))){
        op.Raw("readback",after.data());
        mj::Event target(trace,mj::TargetOut,retail::partner_post_anim::TargetCall,state,reinterpret_cast<W>(result));
        target.Add(0,&after,8);target.Add(8,static_cast<char*>(context)+0x10,20);
        target.Add(28,static_cast<char*>(context)+0x60,8);target.Send(warn::Bad(after.data(),3)?mj::Position:mj::Rolling);
        const auto decision=motion_guard::Evaluate(evaluation.actor,motion_guard::Target,after,
            retail::partner_post_anim::TargetCall,have?&before:nullptr);
        if(decision.refused){
            evaluation.held=true;
            std::memcpy(output,&decision.hold,sizeof(decision.hold));
        }
        if(rescue_alignment::Watching()){
            if(have)rescue_alignment::Raw("post input",evaluation.actor,before.data());
            rescue_alignment::Raw(decision.refused?"post rejected":"post animation",evaluation.actor,after.data());
            if(decision.refused)rescue_alignment::Raw("post hold",evaluation.actor,decision.hold.data());
        }
        mj::Record(trace,mj::Retained,retail::partner_post_anim::TargetCall,evaluation.held,output,8);
        if(have&&job.id&&job.key.frame==partner_input::frameNumber.load())
            warn::Edit(job.key,[&](auto& r){warn::Desired(r,before,after,job.id);});
    }
    SetLastError(error);
    return result;
}
using Extract=void*(__fastcall*)(void*,W,W,W,float);
inline Extract extract{};
static void* __fastcall TraceMotion(void* out,W actor,W state,W bound,float scale){
    const auto c=motion_journal::Actor(actor);
    const auto clock=jobClock;jobClock={};
    const auto key=clock.key.actor==actor?clock.key:partner_input::KeyFor(c);

    const auto prior=extracting;
    extracting={key,0};
    if(key.actor&&key==partner_input::KeyFor(c))motion_warning::Edit(key,[&](auto& r){
        using namespace motion_warning;
        extracting.id=StartJob(r,clock);
        if(extracting.id!=r.job)return;
        r.scale=scale;r.state=state;
        Read(r,r.local,reinterpret_cast<void*>(bound+0x30),Local);
        Read(r,r.reference,reinterpret_cast<void*>(bound+0x10),Reference);
        Read(r,r.parent,reinterpret_cast<void*>(bound+8),Parent);
    });
    const auto outer=evaluation;
    evaluation={actor&&bound==actor+0x100?actor:0};
    mj::CallScope scope(c.life.actor!=0);
    mj::Event entry(c,mj::Operand,retail::partner_post_anim::ExtractCall,state,bound);
    entry.Add(0,reinterpret_cast<void*>(bound),20);entry.Add(20,&scale,1);entry.Send();
    // Never let the extractor subtract a non-finite local operand. A reset of
    // the returned target alone cannot make that subtraction safe.
    motion_guard::Pose input{};
    if(evaluation.actor&&out&&mem::Read(bound+0x30,input)&&warn::Bad(input.data(),8))
        evaluation.held=motion_guard::Evaluate(actor,motion_guard::Extraction,input,
            retail::partner_post_anim::ExtractCall,&input).refused;
    void* result=out;
    if(evaluation.held)std::memcpy(out,&motion_guard::Stationary,sizeof(input));
    else{
        partner_input::Native(c,partner_input::Stage::MotionInput,reinterpret_cast<void*>(bound+0x30),8,0);
        partner_input::Observe(c,partner_input::Stage::MotionInput,&scale,1,1);
        result=extract(out,actor,state,bound,scale);
    }
    const auto error=GetLastError();
    const auto inner=evaluation;evaluation=outer;
    returned=extracting;extracting=prior;
    if(inner.actor&&result&&result==out){
        motion_guard::Pose delta{},local{};
        std::memcpy(&delta,result,sizeof(delta));
        bool stop=inner.held;
        if(!stop){
            const bool haveLocal=mem::Read(bound+0x30,local);
            auto destination=delta;
            if(haveLocal)for(unsigned i=0;i<3;++i)destination[i]+=local[i];
            // W of the extracted translation is scratch, not a coordinate.
            destination[3]=1.f;
            if(haveLocal||warn::Bad(destination.data(),8))
                stop=motion_guard::Evaluate(actor,motion_guard::Extraction,destination,
                    retail::partner_post_anim::ExtractCall,haveLocal?&local:nullptr).refused;
        }
        if(stop)std::memcpy(result,&motion_guard::Stationary,sizeof(delta));
        mj::Event done(c,mj::Step,retail::partner_post_anim::ExtractCall,stop);
        done.Add(0,&delta,8);done.Add(8,result,8);done.Send();
    }
    motion_warning::Pose step{};
    if(returned.id&&key.frame==partner_input::frameNumber.load()&&warn::Copy(&step,result,sizeof(step)))
        warn::Edit(key,[&](auto& r){warn::Step(r,step,returned.id);});
    partner_input::Native(c,partner_input::Stage::MotionInput,result,8,2);
    SetLastError(error);
    return result;
}
extern "C" void NrDisplacementStored();
extern "C" {void* NrAfterDisplacement{};}
extern "C" void NrObserveDisplacement(W actor,W controller,const void* stored){
    const auto c=partner_input::Controller(controller);
    const auto job=returned;returned={};
    if(job.id&&c.life.actor==actor&&job.key==partner_input::KeyFor(c))warn::Edit(job.key,[&](auto& r){
        if(r.job!=job.id)return;
        motion_warning::Read(r,r.stored,stored,motion_warning::Stored);
        if(motion_warning::Bad(r.stored.data(),3))motion_warning::Trigger(r,motion_warning::Invalid);
    });
    if(c.life.actor==actor)mj::Record(c,mj::Operand,0xdcf7b2,0,stored,4);
    if(c.life.actor==actor)partner_input::Observe(c,partner_input::Stage::CollisionStore,stored,4,0xdcf7b2,controller+0x5c0);
}
// The adjust entry is shared by ordinary movement, landing and special moves.
// Return 0 for the writer trace, 1 after a non-finite stop, 2 for stock only.
extern "C" unsigned NrVelocityGuard(W controller,const post_anim_velocity::Vector* delta,W caller){
    const auto error=GetLastError();
    const auto site=Site(caller);
    Intent entry{};
    if(partner_input::enabled){
        const auto current=partner_input::Controller(controller);
        mj::Record(current,mj::Operand,site,7,delta,4);
        entry.key=partner_input::KeyFor(current);
        entry.op.caller=site;
        if(entry.key.actor&&warn::Copy(&entry.op.delta,delta,sizeof(warn::Vec)))entry.op.present|=warn::Conversion;
    }
    // Reject invokes the stock setter synchronously on the stopped arm.
    const auto prior=stopping;stopping=&entry;
    SetLastError(error);
    const bool rejected=post_anim_velocity::Reject(controller,delta,site);
    stopping=prior;
    if(rejected)return 1;
    nextAdjust=entry;
    return enabled.load(std::memory_order_relaxed)||partner_input::enabled.load(std::memory_order_relaxed)?0u:2u;
}
bool Prepare(W base){
    if(!pin_match::Matches(base,retail::partner_probe::VelocityCall))return false;
    for(const auto& pin:pins)if(!tw_player_inputs::detail::Matches(base,pin))return false;
    if(!tw_player_locator::MatchImagePointers(base,[&](auto image){
        W getter{};return mem::Read(base+tw_player_locator::PlayerVtable+0x6a8,getter)&&getter==image+pins[0].rva;
    }))return false;
    const auto* dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    game=base;gameSize=reinterpret_cast<const IMAGE_NT_HEADERS*>(base+dos->e_lfanew)->OptionalHeader.SizeOfImage;
    if(MH_CreateHook(reinterpret_cast<void*>(base+pins[0].rva),reinterpret_cast<void*>(&GetProbeVelocity),
                     reinterpret_cast<void**>(&stockGetter))!=MH_OK)return false;
    namespace post=retail::partner_post_anim;
    if(!pin_match::Matches(base,post::TargetSource)||!pin_match::Matches(base,post::MotionSource)||
       !pin_match::Matches(base,post::Evaluator))return false;
    targetHelper=reinterpret_cast<Target>(base+post::TargetHelper);
    extract=reinterpret_cast<Extract>(base+post::Extract);
    if(MH_CreateCallHook(reinterpret_cast<void*>(base+post::TargetCall),reinterpret_cast<void*>(targetHelper),reinterpret_cast<void*>(&TraceTarget))!=MH_OK||
       MH_CreateCallHook(reinterpret_cast<void*>(base+post::ExtractCall),reinterpret_cast<void*>(extract),reinterpret_cast<void*>(&TraceMotion))!=MH_OK)return false;
    if(partner_input::enabled){
        for(auto pin:{post::MotionParent,post::JobClockSource,post::TargetSource,post::MotionSource,post::ControllerRead,post::MotionStore,post::ClearStore})
            if(!pin_match::Matches(base,pin))return false;
        resolveParent=reinterpret_cast<ResolveParent>(base+post::ParentResolve);
        NrAfterDisplacement=reinterpret_cast<void*>(base+post::AfterStore);
        NrVelocityTargets[4]=reinterpret_cast<void*>(base+SelectTarget);
        if(MH_CreateCallHook(reinterpret_cast<void*>(base+post::JobClockCall),NrVelocityTargets[4],reinterpret_cast<void*>(&NrVelocitySelector))!=MH_OK||
           MH_CreateCallHook(reinterpret_cast<void*>(base+post::ParentCall),reinterpret_cast<void*>(resolveParent),reinterpret_cast<void*>(&TraceParent))!=MH_OK||
           MH_CreateCallHook(reinterpret_cast<void*>(base+post::AfterStoreCall),NrAfterDisplacement,reinterpret_cast<void*>(&NrDisplacementStored))!=MH_OK)return false;
    }
    if(MH_CreateHook(reinterpret_cast<void*>(base+pins[3].rva),reinterpret_cast<void*>(&NrVelocityAdjust),
                     &NrVelocityTargets[2])!=MH_OK)return false;
    if(!enabled.load()&&!partner_input::enabled)return true;
    namespace origin=retail::partner_probe;
    if(!pin_match::Matches(base,origin::OriginGetter)){
        MH_RemoveHook(reinterpret_cast<void*>(base+pins[0].rva));return false;
    }
    readVec=[](W at,Vec& v){return mem::Read(at,v);};sameActor=Current;
    const std::array observers{&NrVelocityReset,&NrVelocitySet};
    unsigned registered=0;
    for(;registered<observers.size();++registered){
        auto* entry=reinterpret_cast<void*>(base+pins[registered+1].rva);
        if(registered==1)NR_SelectPinnedLocalLocator(entry);
        const auto result=MH_CreateHook(entry,reinterpret_cast<void*>(observers[registered]),&NrVelocityTargets[registered]);
        if(registered==1)NR_SelectPinnedLocalLocator(nullptr);
        if(result!=MH_OK)break;
    }
    struct Call {W site,target;void (*observer)();unsigned slot;};
    const std::array<Call,5> callsToObserve{{
        {SelectCall,SelectTarget,&NrVelocitySelector,4},
        {retail::partner_post_anim::PhysicsCall,SelectTarget,&NrVelocitySelector,4},
        {pins[5].rva,pins[6].rva,&NrVelocityProbe,3},
        {origin::WorldCall,origin::WorldTarget,&NrProbeWorld,5},
        {origin::FallbackCall,origin::FallbackTarget,&NrProbeFallback,6}
    }};
    if(registered==observers.size()){
        size_t count=0;
        for(const auto& call:callsToObserve){
            auto* target=reinterpret_cast<void*>(base+call.target);
            NrVelocityTargets[call.slot]=target;
            if(MH_CreateCallHook(reinterpret_cast<void*>(base+call.site),target,
                                 reinterpret_cast<void*>(call.observer))!=MH_OK)break;
            ++count;
        }
        if(count==callsToObserve.size())return true;
        while(count)MH_RemoveHook(reinterpret_cast<void*>(base+callsToObserve[--count].site));
    }
    MH_RemoveHook(reinterpret_cast<void*>(base+pins[0].rva));
    MH_RemoveHook(reinterpret_cast<void*>(base+pins[3].rva));
    while(registered)MH_RemoveHook(reinterpret_cast<void*>(base+pins[registered--].rva));
    return false;
}
}
