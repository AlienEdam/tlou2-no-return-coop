#pragma once
#include <initializer_list>
#include "types.hpp"
#include "../../script_context.hpp"
#include "../../root_write.hpp"
#include "../join-run/body.hpp"
#include <Windows.h>
#include <atomic>
#include <cstring>
#include <cmath>
#include <span>
#include <intrin.h>
namespace nr_enemy {
using Native=std::uint64_t*(__fastcall*)(std::uint64_t*,std::uint64_t,const std::uint64_t*,void*);
using Resolver=void*(__fastcall*)(void*,int,bool);
template<class T> inline bool Read(std::uintptr_t at,T& v){
    if(at<0x10000||at>UINTPTR_MAX-sizeof(v))return false;
    __try{std::memcpy(&v,reinterpret_cast<const void*>(at),sizeof(v));return true;}__except(NR_FREEZE_FILTER(201, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool RawBinding(std::uintptr_t actor,Binding& out){
    Binding b;b.actor=actor;unsigned char flags{};std::uintptr_t array{},again{};
    if(actor<0x10000||(actor&7)||!Read(actor+0xc,flags)||(flags&1)||!Read(actor+0x94,b.generation)||!b.generation
        ||!Read(actor+0xc0,b.id)||!b.id||!Read(actor+0x180,b.look)||!b.look
        ||!Read(actor+0x3008,b.behaviors)||!Read(b.behaviors+8,array)||!Read(array,b.behavior)
        ||!Read(actor+0x3038,b.perception)||!Read(actor+0x31a0,b.movement)||!b)return false;
    // 7866c0(control,0) is precisely control->array[0]. No virtual/native
    // helper is invoked to inspect whether a low-priority script is active.
    if(!Read(actor+0x3008,again)||again!=b.behaviors)return false;
    unsigned generation{};std::uint64_t id{};
    if(!Read(actor+0x94,generation)||generation!=b.generation||!Read(actor+0xc0,id)||id!=b.id)return false;
    out=b;return true;
}
inline bool RawPose(const Binding& b,Pose& out){
    std::array<unsigned char,80> locator{},again{};Binding current{};
    if(!Read(b.actor+0x100,locator))return false;
    // Scope the first trial to world-space, unparented ordinary bodies.
    std::uint64_t parent{};std::array<float,4> parentPosition{},parentRotation{};
    std::memcpy(&parent,locator.data()+8,8);std::memcpy(parentPosition.data(),locator.data()+16,16);std::memcpy(parentRotation.data(),locator.data()+32,16);
    for(float f:parentPosition)if(!std::isfinite(f))return false;for(float f:parentRotation)if(!std::isfinite(f))return false;
    if(parent||std::fabs(parentPosition[0])+std::fabs(parentPosition[1])+std::fabs(parentPosition[2])>.0001f
        ||std::fabs(parentRotation[0])+std::fabs(parentRotation[1])+std::fabs(parentRotation[2])>.0001f
        ||std::fabs(std::fabs(parentRotation[3])-1)>.0001f)return false;
    std::memcpy(out.position.data(),locator.data()+48,12);std::memcpy(out.rotation.data(),locator.data()+64,16);
    return Valid(out)&&Read(b.actor+0x100,again)&&again==locator&&RawBinding(b.actor,current)&&current==b;
}
inline bool RootBinding(std::uintptr_t actor,Binding& result){
    Binding b{};b.actor=actor;std::uintptr_t slot{},current{};unsigned char flags{};
    if(!actor||(actor&7)||!Read(actor+0xc,flags)||(flags&1)||!Read(actor+0x80,slot)||!slot||(slot&7)||
       !Read(slot+8,current)||current!=actor||!Read(actor+0x94,b.generation)||!b.generation||
       !Read(actor+0xc0,b.id)||!b.id)return false;
    Read(actor+0x180,b.look);
    std::uint64_t verifyId{};unsigned verifyGeneration{};
    if(!Read(slot+8,current)||current!=actor||!Read(actor+0xc0,verifyId)||verifyId!=b.id||
       !Read(actor+0x94,verifyGeneration)||verifyGeneration!=b.generation)return false;
    result=b;return true;
}
struct ResolveCall {const std::uint64_t* argv{};std::uint64_t argc{},id{};std::uintptr_t caller{};Binding expected{},found{};unsigned observations{};bool refused{},rootOnly{};};
// npc-teleport-to (0x64d140) resolves its NPC with 0x402a60 and returns to 0x64d199.
inline constexpr std::uintptr_t TeleportRva=0x64d140,TeleportResolved=0x64d199,OnScreenRva=0xd4bf60;
class LookupGate {
    struct Protection {Binding binding{};bool foreign{};};
    SRWLOCK lock_=SRWLOCK_INIT;std::array<Protection,128> protected_{};std::atomic<bool> ambiguous_{};
public:
    inline static thread_local ResolveCall* active{};
    std::uintptr_t game{};std::atomic<Resolver> original{};std::atomic<std::uint64_t> observed{},blocked{},foreignCalls{};
    void Protect(const Binding& b){AcquireSRWLockExclusive(&lock_);
        if(!b){protected_={};ambiguous_=false;}else{
            Protection* empty=nullptr;bool found=false;for(auto& p:protected_){if(p.binding==b){found=true;break;}if(!p.binding&&!empty)empty=&p;}
            if(!found){if(empty)*empty={b,false};else ambiguous_=true;}}
        ReleaseSRWLockExclusive(&lock_);}
    void Unprotect(const Binding& b){AcquireSRWLockExclusive(&lock_);for(auto& p:protected_)if(p.binding==b){p={};break;}ReleaseSRWLockExclusive(&lock_);}
    bool Foreign(const Binding& b){bool foreign=ambiguous_.load();AcquireSRWLockShared(&lock_);
        for(const auto& p:protected_)if(p.binding==b){foreign|=p.foreign;break;}ReleaseSRWLockShared(&lock_);return foreign;}
    void* Result(void* parsed,std::uintptr_t caller,void* actor){
        auto* call=active;const auto pc=caller>=game?caller-game:0;
        const bool readOnly=pc==0x63b679||pc==0x63b93b;
        const bool consumer=readOnly||pc==0x64a5cd||pc==0x633f1d||pc==0x64249c||pc==TeleportResolved;
        if(!consumer)return actor;
        Binding b;const auto at=reinterpret_cast<std::uintptr_t>(actor);
        const bool valid=readOnly&&call&&caller==call->caller&&call->rootOnly?RootBinding(at,b):RawBinding(at,b);
        if(call&&caller==call->caller){
            ++observed;++call->observations;std::uintptr_t argv{};unsigned argc{},cursor{};std::uint64_t id{};
            if(!valid||!Read(reinterpret_cast<std::uintptr_t>(parsed),argv)||argv!=reinterpret_cast<std::uintptr_t>(call->argv)
                ||!Read(reinterpret_cast<std::uintptr_t>(parsed)+8,argc)||argc!=call->argc
                ||!Read(reinterpret_cast<std::uintptr_t>(parsed)+0xc,cursor)||cursor!=1||!Read(argv,id)||id!=call->id||b.id!=call->id
                ||(call->expected&&b!=call->expected)||call->observations!=1
                ||(!readOnly&&call->expected&&Foreign(call->expected))){call->refused=true;++blocked;return nullptr;}
            call->found=b;return actor;
        }
        if(valid&&!readOnly){
            if(TryAcquireSRWLockExclusive(&lock_)){for(auto& p:protected_)if(p.binding==b){p.foreign=true;++foreignCalls;break;}ReleaseSRWLockExclusive(&lock_);}
            else ambiguous_=true; // ambiguous overlap cannot authorize another command
        }
        return actor;
    }
};
inline LookupGate lookup;
inline void* __fastcall ResolverHook(void* parsed,int advance,bool optional){
    const auto caller=reinterpret_cast<std::uintptr_t>(_ReturnAddress());
    auto* answer=lookup.original.load(std::memory_order_acquire)(parsed,advance,optional);const auto error=GetLastError();
    answer=lookup.Result(parsed,caller,answer);SetLastError(error);return answer;
}
inline bool GuardedNativeSeh(Native fn,std::uint64_t* out,std::uint64_t argc,const std::uint64_t* args,void* context){
    __try{return fn(out,argc,args,context)==out;}__except(NR_FREEZE_FILTER(202, standalone::r15_context::NativeException(GetExceptionCode()))){return false;}
}
inline bool GuardedNative(Native fn,std::uint64_t* out,std::uint64_t argc,const std::uint64_t* args,void* context){
    return GuardedNativeSeh(fn,out,argc,args,context);
}
inline bool ValidLocator(std::uintptr_t address,standalone::root_write::Writer writer){
    struct Frame {std::uint64_t context[2];native_join::Body parent,local;};
    static_assert(sizeof(Frame)==0x50&&offsetof(Frame,local)==0x30);
    Frame snapshot{};
    return address&&Read(address,snapshot)&&standalone::root_write::Pose(writer,native_join::ValidBody(snapshot.parent)&&native_join::ValidBody(snapshot.local));
}
inline bool ValidPoint(const std::array<float,3>& position,standalone::root_write::Writer writer){
    return standalone::root_write::Pose(writer,std::isfinite(position[0])&&std::isfinite(position[1])&&std::isfinite(position[2]));
}
class Adapter {
    std::uintptr_t game_;void* context_;unsigned thread_;
    bool Call(std::uintptr_t rva,std::uintptr_t returned,std::span<const std::uint64_t> args,const Binding& expected,std::uint64_t& answer,Binding& found,bool rootOnly=false){
        if(!context_||thread_!=GetCurrentThreadId()||LookupGate::active||args.empty())return false;
        ResolveCall scope{args.data(),args.size(),args[0],game_+returned,expected};scope.rootOnly=rootOnly;LookupGate::active=&scope;
        std::uint64_t out[2]{};const auto ok=GuardedNative(reinterpret_cast<Native>(game_+rva),out,args.size(),args.data(),context_);
        LookupGate::active=nullptr;found=scope.found;answer=out[0];
        return ok&&!scope.refused&&scope.observations==1&&(rootOnly?found.id!=0:static_cast<bool>(found));
    }
public:
    Adapter(std::uintptr_t game,void* context):game_(game),context_(context),thread_(GetCurrentThreadId()){}
    bool Target(const Binding& expected,std::uint64_t& id){
        Binding found;return Call(0x63b8e0,0x63b93b,std::span(&expected.id,1),expected,id,found);
    }
    void Protect(const Binding& b){lookup.Protect(b);}void Unprotect(const Binding& b){lookup.Unprotect(b);}bool Foreign(const Binding& b){return lookup.Foreign(b);}
    bool Removed(const Binding& b)const{
        unsigned generation{};std::uint64_t id{};unsigned char flags{};
        return nr_enemy::Read(b.actor+0x94,generation)&&nr_enemy::Read(b.actor+0xc0,id)&&nr_enemy::Read(b.actor+0xc,flags)
            &&(generation!=b.generation||id!=b.id||(flags&1));
    }
    Reading Read(std::uint64_t id,const Binding& expected={}){
        Reading r;Binding found;std::uint64_t answer{};
        if(!Call(0x63b620,0x63b679,std::span(&id,1),expected,answer,found)||answer>2)return r;
        r.binding=found;r.mode=static_cast<unsigned>(answer);unsigned char script{},priority{},perception{};Binding again;
        if(!nr_enemy::Read(found.behavior+0x84,script)||!nr_enemy::Read(found.actor+0x4560,priority)||!nr_enemy::Read(found.perception+0x38,perception)
            ||!RawPose(found,r.pose)||!RawBinding(found.actor,again)||again!=found)return r;
        r.scriptFlags=script;r.priority=priority;r.perceptionFlags=perception;r.valid=true;return r;
    }
    Binding RootIdentity(std::uint64_t id){
        Binding found;std::uint64_t ignored{};
        return Call(0x63b620,0x63b679,std::span(&id,1),{},ignored,found,true)?found:Binding{};
    }
    Binding IdentityBinding(std::uint64_t id){
        Binding found;std::uint64_t mode{};
        return Call(0x63b620,0x63b679,std::span(&id,1),{},mode,found)&&mode<=2?found:Binding{};
    }
    bool SetMode(const Binding& expected,unsigned mode,unsigned priority){
        if((mode!=0&&mode!=2)||priority!=(mode==2?1u:0u))return false;
        const std::array<std::uint64_t,3> args{expected.id,mode,priority};Binding found;std::uint64_t answer{};
        return Call(0x64a570,0x64a5cd,args,expected,answer,found);
    }
    bool Clear(const Binding& expected){
        Binding found;std::uint64_t answer{};return Call(0x633ec0,0x633f1d,std::span(&expected.id,1),expected,answer,found)&&answer==1;
    }
    std::uintptr_t Destination(const Binding& expected,const std::array<float,3>& position,standalone::root_write::Writer writer){
        if(!ValidPoint(position,writer)||Foreign(expected)||!Controlled(Read(expected.id,expected)))return 0;
        std::uint64_t frame[2]{},result[2]{};
        if(!GuardedNative(reinterpret_cast<Native>(game_+0xd45510),frame,1,&expected.id,context_)||!ValidLocator(frame[0],writer))return 0;
        alignas(16) const std::array<float,4> point{position[0],position[1],position[2],1};
        const std::array<std::uint64_t,2> place{frame[0],reinterpret_cast<std::uintptr_t>(point.data())};
        if(!GuardedNative(reinterpret_cast<Native>(game_+0xd5b100),result,place.size(),place.data(),context_))return 0;
        return ValidLocator(frame[0],writer)?frame[0]:0;
    }
    bool Walk(const Binding& expected,const std::array<float,3>& position,unsigned motion=MotionWalk){
        if(motion>MotionSprint)return false;
        const auto frame=Destination(expected,position,standalone::root_write::Writer::ScriptLocator);
        if(!frame)return false;
        const std::array<std::uint64_t,8> args{expected.id,frame,motion,0,0,0,0,0};Binding found;std::uint64_t answer{};
        return Call(0x642440,0x64249c,args,expected,answer,found)&&answer!=0;
    }
    bool Teleport(const Binding& expected,const std::array<float,3>& position){
        const auto frame=Destination(expected,position,standalone::root_write::Writer::Teleport);
        if(!frame)return false;
        const std::array<std::uint64_t,2> args{expected.id,frame};Binding found;std::uint64_t answer{};
        return Call(TeleportRva,TeleportResolved,args,expected,answer,found);
    }
    // is-on-screen? for a point. Anything unknown counts as on screen, so it never allows a jump.
    bool OnScreen(const std::array<float,3>& position){
        if(!context_||thread_!=GetCurrentThreadId())return true;
        alignas(16) const std::array<float,4> point{position[0],position[1],position[2],1};
        const std::array<std::uint64_t,2> args{reinterpret_cast<std::uintptr_t>(point.data()),0};std::uint64_t out[2]{};
        if(!GuardedNative(reinterpret_cast<Native>(game_+OnScreenRva),out,args.size(),args.data(),context_))return true;
        return out[0]!=0;
    }
};
}
