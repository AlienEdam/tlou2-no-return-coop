#pragma once
#include <initializer_list>
#include "types.hpp"
#include "combat_observer.hpp"
#include "melee_align.hpp"
#include <Windows.h>
#include <atomic>
#include <cstring>
#include <cmath>
#include <span>
#include <intrin.h>
#include "diagnostics_r43.hpp" // r43 native timing, stall watchdog, dead objects, hook audit
#include "melee_journal.hpp" // r52 crash-safe melee journal
namespace nr_enemy {
using Native=std::uint64_t*(__fastcall*)(std::uint64_t*,std::uint64_t,const std::uint64_t*,void*);
using Resolver=void*(__fastcall*)(void*,int,bool);
template<class T> inline bool Read(std::uintptr_t at,T& v){
    if(at<0x10000||at>UINTPTR_MAX-sizeof(v))return false;
    __try{std::memcpy(&v,reinterpret_cast<const void*>(at),sizeof(v));return true;}__except(NR_FREEZE_FILTER(23, EXCEPTION_EXECUTE_HANDLER)){return false;}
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
struct ResolveCall {const std::uint64_t* argv{};std::uint64_t argc{},id{};std::uintptr_t caller{};Binding expected{},found{};unsigned observations{};bool refused{};};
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
        nr_combat_capture::capture.Resolver(pc,actor);
        nr_diag::NoteResolved(reinterpret_cast<std::uintptr_t>(actor),pc); // r43: counts objects without a game vtable, never refuses
        const bool readOnly=pc==0x63b679||pc==0x63b93b;
        const bool consumer=readOnly||pc==0x64a5cd||pc==0x633f1d||pc==0x64249c||pc==TeleportResolved;
        if(!consumer)return actor;
        Binding b;const bool valid=RawBinding(reinterpret_cast<std::uintptr_t>(actor),b);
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
    __try{return fn(out,argc,args,context)==out;}__except(NR_FREEZE_FILTER(24, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
// r43: every enemy-module native is timed (diagnostics_r43.hpp); the oldest one still running shows in stall samples.
inline bool GuardedNative(Native fn,std::uint64_t* out,std::uint64_t argc,const std::uint64_t* args,void* context){
    const auto token=nr_diag::NativeBegin(reinterpret_cast<std::uintptr_t>(fn));
    const bool ok=GuardedNativeSeh(fn,out,argc,args,context);nr_diag::NativeEnd(token);return ok;
}
class Adapter {
    std::uintptr_t game_;void* context_;unsigned thread_;
    bool Call(std::uintptr_t rva,std::uintptr_t returned,std::span<const std::uint64_t> args,const Binding& expected,std::uint64_t& answer,Binding& found){
        if(!context_||thread_!=GetCurrentThreadId()||LookupGate::active||args.empty())return false;
        ResolveCall scope{args.data(),args.size(),args[0],game_+returned,expected};LookupGate::active=&scope;
        std::uint64_t out[2]{};const auto ok=GuardedNative(reinterpret_cast<Native>(game_+rva),out,args.size(),args.data(),context_);
        LookupGate::active=nullptr;found=scope.found;answer=out[0];
        return ok&&!scope.refused&&scope.observations==1&&found;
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
    // r15: read-only script query with one character id (melee/death probe). Not a LookupGate consumer.
    bool Query(std::uintptr_t rva,std::uint64_t id,std::uint64_t& answer){
        if(!context_||thread_!=GetCurrentThreadId()||!id)return false;std::uint64_t out[2]{};
        if(!GuardedNative(reinterpret_cast<Native>(game_+rva),out,1,&id,context_))return false;answer=out[0];return true;
    }
    // r16: start-melee-action (0xe79ec0) between two characters with a move name, aligned on a script copy of the
    // defender's own locator (0xd45510, as Walk uses). Host only, for P2's paired moves on an original.
    // r17: aligned on a script copy of `align`'s locator (the attacker's: the defender is placed relative to it, as on the
    // attacker's own PC). r20: defender must be a real character - an enemy copy started with no defender hung P2's
    // game in r18 and r19.
    // r25: BoundFrame helpers (parent +0x10, position +0x30, rotation +0x40); a frame not parented to the world is refused.
    static bool ReadFrame(std::uintptr_t at,interaction::align::Frame& f){
        namespace al=interaction::align;std::array<float,8> parent{};std::array<float,3> p{};std::array<float,4> q{};
        if(!nr_combat_capture::Read(at+al::FrameParent,parent)||!nr_combat_capture::Read(at+al::FramePos,p)||!nr_combat_capture::Read(at+al::FrameRot,q)||!al::WorldParent(parent))return false;
        for(const float v:p)if(!al::Finite(v))return false;
        f.pos=p;return al::YawOf(q,f.yaw);
    }
    static bool WriteFrame(std::uintptr_t at,const interaction::align::Frame& f){
        const auto q=interaction::align::QuatOf(f.yaw);
        __try{std::memcpy(reinterpret_cast<void*>(at+interaction::align::FramePos),f.pos.data(),sizeof(float)*3);
            std::memcpy(reinterpret_cast<void*>(at+interaction::align::FrameRot),q.data(),sizeof(float)*4);return true;}
        __except(NR_FREEZE_FILTER(25, EXCEPTION_EXECUTE_HANDLER)){return false;}
    }
    enum class Aligned : std::uint8_t {Plain,Relative,Defender,Refused};
    // r25: start-melee-action aligned the way the game aligns its own moves. The frame passed is the script copy of the
    // attacker's frame (0xd45510), rewritten before the call: P2's measured frame relative to P2's character (relative),
    // else the defender's position facing the attacker. The copy is changed only when it is a separate block that
    // matches the live character frame (attackerActor+0x100); otherwise it is passed unchanged (Refused, the r24 start).
    bool StartMeleeAligned(std::uint64_t attacker,std::uintptr_t attackerActor,std::uint64_t defender,std::uint64_t name,
        const interaction::align::Local* relative,std::uint64_t& answer,Aligned& how,interaction::align::Frame* placed=nullptr){
        namespace al=interaction::align;how=Aligned::Plain;
        if(!context_||thread_!=GetCurrentThreadId()||!attacker||!defender||!name)return false;
        al::Frame d{};bool haveDefender=false;
        if(!relative){std::uint64_t df[2]{};   // read first: the next 0xd45510 call may reuse the same script storage
            haveDefender=GuardedNative(reinterpret_cast<Native>(game_+0xd45510),df,1,&defender,context_)&&df[0]&&ReadFrame(df[0],d);}
        std::uint64_t frame[2]{};if(!GuardedNative(reinterpret_cast<Native>(game_+0xd45510),frame,1,&attacker,context_)||!frame[0])return false;
        if(relative||haveDefender){
            al::Frame copy{},live{};
            const bool separate=attackerActor&&(frame[0]+0x50<=attackerActor||frame[0]>=attackerActor+0x2000);
            if(separate&&ReadFrame(frame[0],copy)&&ReadFrame(attackerActor+0x100,live)&&al::Same(copy,live)){
                const auto aligned=relative?al::FromLocal(copy,*relative):al::FacingAttacker(copy,d);
                if(!WriteFrame(frame[0],aligned))return false;if(placed)*placed=aligned;
                how=relative?Aligned::Relative:Aligned::Defender;}
            else how=Aligned::Refused;
        }
        const std::array<std::uint64_t,8> args{attacker,defender,name,frame[0],0,0,0,0};std::uint64_t out[2]{};
        nr_journal::Line("start_melee","\"attacker\":\"0x%llx\",\"defender\":\"0x%llx\",\"name\":\"0x%016llx\",\"frame\":\"0x%llx\"",
            static_cast<unsigned long long>(attacker),static_cast<unsigned long long>(defender),static_cast<unsigned long long>(name),
            static_cast<unsigned long long>(frame[0])); // r52
        const bool started=GuardedNative(reinterpret_cast<Native>(game_+0xe79ec0),out,args.size(),args.data(),context_);
        nr_journal::Line("start_melee_done","\"ok\":%d,\"answer\":\"0x%llx\"",started?1:0,static_cast<unsigned long long>(started?out[0]:0));
        if(!started)return false;answer=out[0];return true;
    }
    bool StartMelee(std::uint64_t attacker,std::uint64_t defender,std::uint64_t name,std::uint64_t align,std::uint64_t& answer){
        if(!context_||thread_!=GetCurrentThreadId()||!attacker||!defender||!name||!align)return false;
        std::uint64_t frame[2]{};if(!GuardedNative(reinterpret_cast<Native>(game_+0xd45510),frame,1,&align,context_)||!frame[0])return false;
        const std::array<std::uint64_t,8> args{attacker,defender,name,frame[0],0,0,0,0};std::uint64_t out[2]{};
        nr_journal::Line("start_melee","\"attacker\":\"0x%llx\",\"defender\":\"0x%llx\",\"name\":\"0x%016llx\",\"frame\":\"0x%llx\"",
            static_cast<unsigned long long>(attacker),static_cast<unsigned long long>(defender),static_cast<unsigned long long>(name),
            static_cast<unsigned long long>(frame[0])); // r52
        const bool started=GuardedNative(reinterpret_cast<Native>(game_+0xe79ec0),out,args.size(),args.data(),context_);
        nr_journal::Line("start_melee_done","\"ok\":%d,\"answer\":\"0x%llx\"",started?1:0,static_cast<unsigned long long>(started?out[0]:0));
        if(!started)return false;answer=out[0];return true;
    }
    // r33 hub: animate_ (0x1879350) on a character. Keyword 10 (alignment frame) is the script copy of the character's own
    // frame (0xd45510) rewritten to the given place; args[-1] is a slot the dispatcher (0x1878d00) copies and writes back;
    // args[2] is the keyword table (entry-pointer array, int32 count at +8; entry: int32 key, 64-bit value at +8).
    // 1: animate_ ran (answer = its result), 0: the call failed, -1: the frame could not be prepared (animate_ not called).
    // r34: keyword 58 = start phase (the field start-frame 57 converts into), and the sender's own settings (blend times etc.).
    // r46: maxShiftM > 0: an ap frame farther than that from the object's own locator is not used (the clip starts where the
    // object is) and *frameDropped is set (r45 play 1: copies aligned at the world origin).
    int Animate(std::uint64_t object,std::uint64_t anim,bool hasFrame,const std::array<float,3>& pos,float yaw,float startPhase,
        const std::int32_t* keys,const std::uint64_t* values,unsigned count,std::uint64_t& answer,float maxShiftM=0.f,bool* frameDropped=nullptr){
        namespace al=interaction::align;
        if(!context_||thread_!=GetCurrentThreadId()||LookupGate::active||!object||!anim)return 0;
        std::uint64_t frame[2]{};bool useFrame=hasFrame;
        if(useFrame){al::Frame current{};
            if(!GuardedNative(reinterpret_cast<Native>(game_+0xd45510),frame,1,&object,context_)||!frame[0]||!ReadFrame(frame[0],current))return -1;
            if(maxShiftM>0.f){const float dx=pos[0]-current.pos[0],dy=pos[1]-current.pos[1],dz=pos[2]-current.pos[2];
                if(!(dx*dx+dy*dy+dz*dz<=maxShiftM*maxShiftM)){useFrame=false;if(frameDropped)*frameDropped=true;}}
            if(useFrame&&!WriteFrame(frame[0],al::Frame{pos,yaw}))return -1;}
        struct Entry {std::int32_t key;std::int32_t pad;std::uint64_t value;};
        struct Table {Entry** entries;std::uint32_t count;std::uint32_t pad;};
        std::array<Entry,12> entries{};std::array<Entry*,12> list{};unsigned n{};
        if(useFrame){entries[n]={10,0,frame[0]};list[n]=&entries[n];++n;}
        if(startPhase>0.001f&&startPhase<=0.95f){std::uint32_t bits{};std::memcpy(&bits,&startPhase,4);entries[n]={58,0,bits};list[n]=&entries[n];++n;}
        for(unsigned i=0;keys&&values&&i<count&&n<entries.size();++i){entries[n]={keys[i],0,values[i]};list[n]=&entries[n];++n;}
        Table table{list.data(),n,0};
        const std::uint64_t args[4]{0,object,anim,reinterpret_cast<std::uintptr_t>(&table)};std::uint64_t out[2]{};
        if(!GuardedNative(reinterpret_cast<Native>(game_+0x1879350),out,3,args+1,context_))return 0;
        answer=out[0];return 1;
    }
    // r17: generic read-only/awareness script call with up to 4 arguments.
    bool Script(std::uintptr_t rva,std::initializer_list<std::uint64_t> args,std::uint64_t& answer){
        if(!context_||thread_!=GetCurrentThreadId()||!args.size()||args.size()>4)return false;std::array<std::uint64_t,4> a{};unsigned n{};for(const auto v:args)a[n++]=v;
        const bool cancel=rva==0xe6af90; // r52: cancel-melee-action goes to the melee journal
        if(cancel)nr_journal::Line("cancel_melee","\"object\":\"0x%llx\"",static_cast<unsigned long long>(a[0]));
        std::uint64_t out[2]{};const bool ok=GuardedNative(reinterpret_cast<Native>(game_+rva),out,n,a.data(),context_);
        if(cancel)nr_journal::Line("cancel_melee_done","\"ok\":%d,\"answer\":\"0x%llx\"",ok?1:0,static_cast<unsigned long long>(ok?out[0]:0));
        if(!ok)return false;answer=out[0];return true;
    }
    bool Walk(const Binding& expected,const std::array<float,3>& position,unsigned motion=MotionWalk){
        if(motion>MotionSprint||Foreign(expected)||!Controlled(Read(expected.id,expected)))return false;
        std::uint64_t frame[2]{};
        if(!GuardedNative(reinterpret_cast<Native>(game_+0xd45510),frame,1,&expected.id,context_)||!frame[0])return false;
        alignas(16) const std::array<float,4> point{position[0],position[1],position[2],1};
        const std::array<std::uint64_t,2> place{frame[0],reinterpret_cast<std::uintptr_t>(point.data())};std::uint64_t result[2]{};
        if(!GuardedNative(reinterpret_cast<Native>(game_+0xd5b100),result,place.size(),place.data(),context_))return false;
        // The locator belongs to native script scratch storage, as in existing
        // npc-move-to scripts. No stack-backed locator escapes this call.
        const std::array<std::uint64_t,8> args{expected.id,frame[0],motion,0,0,0,0,0};Binding found;std::uint64_t answer{};
        return Call(0x642440,0x64249c,args,expected,answer,found)&&answer!=0;
    }
    // dev4: as npc-teleport-to-locator-when-offscreen does it, from a copy of the enemy's own locator at a new place.
    // Only for a controlled copy far behind, with neither place on screen (the caller checks that).
    bool Teleport(const Binding& expected,const std::array<float,3>& position){
        if(Foreign(expected)||!Controlled(Read(expected.id,expected)))return false;
        std::uint64_t frame[2]{};
        if(!GuardedNative(reinterpret_cast<Native>(game_+0xd45510),frame,1,&expected.id,context_)||!frame[0])return false;
        alignas(16) const std::array<float,4> point{position[0],position[1],position[2],1};
        const std::array<std::uint64_t,2> place{frame[0],reinterpret_cast<std::uintptr_t>(point.data())};std::uint64_t result[2]{};
        if(!GuardedNative(reinterpret_cast<Native>(game_+0xd5b100),result,place.size(),place.data(),context_))return false;
        const std::array<std::uint64_t,2> args{expected.id,frame[0]};Binding found;std::uint64_t answer{};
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
