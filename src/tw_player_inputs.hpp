// SPDX-License-Identifier: GPL-3.0-only
// Native input capture and remote sprint behavior from Twelve Weeks 461f22bc.
// The target addresses below are the registered wrapper entries of the supported retail executable.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <mutex>
#include "third_party/minhook/include/MinHook.h"
#include "lib/join-run/native_memory.hpp"
#include "script_context.hpp"

namespace standalone::tw_player_inputs {
using Flags=std::array<std::uint8_t,13>;
namespace detail {
namespace mem=native_join::native;
using Native=std::uint64_t*(__fastcall*)(std::uint64_t*,std::uint64_t,const std::uint64_t*,void*);
using Getter=std::uintptr_t(__fastcall*)();
using Sprint=char(__fastcall*)(std::uintptr_t);
struct Pin {const char* name;std::uintptr_t rva;std::size_t length;std::uint64_t fingerprint;};
struct Binding {Pin entry,registration;};
enum Query : std::size_t {Aim,Crouch,Prone,Command,InState,Fire,Reload,Melee,MouseKeyboard,Delta,QueryCount};
inline constexpr std::array<Binding,QueryCount> Queries{{
    {{"player-is-aiming?",0xca12e0,0x39,0x56d5d9a8768ee995ULL},{"player-is-aiming? registration",0x13d7a0,0x35,0x81d7b4db910b598bULL}},
    {{"player-is-crouched?",0xca13b0,0x61,0xee3e1cd20e5471bfULL},{"player-is-crouched? registration",0x13d890,0x35,0x6e1a91c7066dab94ULL}},
    {{"player-is-prone?",0xca1680,0x9f,0x12c117472a02e0eeULL},{"player-is-prone? registration",0x13da70,0x35,0x211b09d503821b76ULL}},
    {{"joypad-command-active?",0xd4c710,0xf6,0xf2d7726147df4e36ULL},{"joypad-command-active? registration",0x152a50,0x35,0xbb02a16c0c76addbULL}},
    {{"player-in-state?",0xca0b60,0xca,0x5f89867ea12e9c89ULL},{"player-in-state? registration",0x13d3e0,0x35,0x263eb31947c2948ULL}},
    {{"player-is-firing?",0xb95cf0,0x46,0x6b6e53bee3282d55ULL},{"player-is-firing? registration",0x1253e0,0x35,0x239cd9ccde99f4c0ULL}},
    {{"player-is-reloading?",0xca17c0,0x4b,0x488828258d0efab6ULL},{"player-is-reloading? registration",0x13db10,0x35,0xd54fa903dc7c8590ULL}},
    {{"character-in-melee-attack?",0xe6bb50,0x96,0x1aa34d8227456642ULL},{"character-in-melee-attack? registration",0x1663f0,0x35,0xea0b8d95e5450e65ULL}},
    {{"is-mnk-primary-input-device?",0xd4bd50,0x2b,0x31838d01590451deULL},{"is-mnk-primary-input-device? registration",0x152600,0x35,0x65041d31ecdbb781ULL}},
    {{"get-delta-time",0xd42790,0x22,0x25e400dfe1bd72f5ULL},{"get-delta-time registration",0x14f2c0,0x35,0x292e00d31c469980ULL}}
}};
inline constexpr Pin SprintCheck{"ShouldSprint",0xcd3d50,0x4f4,0x53c18773b4d09effULL};
inline constexpr Pin ContextPlayer{"context player",0xdabea0,0x87,0x5987fea7657ee89fULL};
inline constexpr Pin CurrentProcess{"current process",0x1340a20,0x5d,0x424e84939380493aULL};
inline constexpr Pin ClockDelta{"process clock delta",0x156f490,0x122,0xf529457e9f711e90ULL};
inline constexpr Pin ServiceLookup{"service table",0x1270a80,0xe,0xa5a5ddf8cfb071fcULL};
inline constexpr Pin GripVirtual{"arm controller grip vcall",0xc534eb,0x10,0x17de759010498309ULL};
inline constexpr Pin MirroredSide{"gun side comparison",0xae92e6,0x17,0xa31c5b97f77777f0ULL};
inline constexpr auto Pins=std::array{SprintCheck,ContextPlayer,CurrentProcess,ClockDelta,ServiceLookup,GripVirtual,MirroredSide};
inline constexpr std::uintptr_t CodeBegin=0x1000,CodeEnd=0x2a8bc2c,ReadOnlyBegin=0x2a8c000,ReadOnlyEnd=0x35407d4;
inline constexpr std::uint64_t PlayerId=0x4580fab03b7eb9c0ULL,SprintHold=0x25b6e81e5a62f305ULL,
    Jump=0x15a477e9f9a165adULL,DebugFly=0x35c1933e705ebae1ULL,Inventory=0x1f0d05eb8a0e0f3fULL;
inline std::uintptr_t image{};
inline Sprint originalSprint{};
inline std::atomic<std::uintptr_t> sprintActor{};
inline std::atomic<std::uint32_t> sprintGeneration{};

inline bool Matches(std::uintptr_t base,const Pin& pin){
    if(!base||!pin.length||pin.rva>UINTPTR_MAX-base||pin.length-1>UINTPTR_MAX-base-pin.rva)return false;
    std::array<std::uint8_t,0x500> bytes{};
    std::uint64_t hash=0xcbf29ce484222325ULL;
    for(std::size_t offset=0;offset<pin.length;){
        const auto count=(std::min)(bytes.size(),pin.length-offset);
        if(!mem::ReadBytes(base+pin.rva+offset,bytes.data(),count))return false;
        for(std::size_t i=0;i<count;++i)hash=(hash^bytes[i])*0x100000001b3ULL;
        offset+=count;
    }
    return hash==pin.fingerprint;
}
inline bool Invoke(Query query,void* vm,const std::uint64_t* arg,std::uint64_t& result){
    alignas(16) std::uint64_t out[2]{};
    const auto fn=reinterpret_cast<Native>(image+Queries[query].entry.rva);
    __try{
        if(fn(out,arg?1:0,arg,vm)!=out)return false;
        result=out[0];return true;
    }__except(NR_FREEZE_FILTER(187, r15_context::NativeException(GetExceptionCode()))){return false;}
}
inline bool IsLocalContext(std::uintptr_t local){
    __try{return reinterpret_cast<Getter>(image+ContextPlayer.rva)()==local;}
    __except(NR_FREEZE_FILTER(188, r15_context::NativeException(GetExceptionCode()))){return false;}
}
inline bool Grip(std::uintptr_t local,std::uint8_t& result){
    result=0;
    std::uintptr_t controller{},table{},method{};
    if(!mem::Read(local+0x2fc8,controller))return false;
    if(!controller)return true;
    if(!mem::Read(controller,table))return false;
    if(!table)return true;
    if(table<image+ReadOnlyBegin||table>image+ReadOnlyEnd-0x240||!mem::Read(table+0x238,method))return false;
    if(!method)return true;
    if(method<image+CodeBegin||method>=image+CodeEnd)return false;
    float f;
    __try{f=reinterpret_cast<float(__fastcall*)(std::uintptr_t)>(method)(controller);}
    __except(NR_FREEZE_FILTER(189, r15_context::NativeException(GetExceptionCode()))){return false;}
    // Same NaN/negative behavior, .5 rounding, and upper saturation as GetWeaponIkFade.
    result=static_cast<std::uint8_t>((f>0.f?(f>1.f?1.f:f):0.f)*255.f+.5f);
    return true;
}
inline bool NativeDelta(float& seconds){
    if(!image)return false;
    std::uintptr_t manager{},process{},clock{};
    std::uint64_t result{};
    __try{
        // get-delta-time requires a process and process+0xd0. The service getter can
        // use the calling fiber's process or fall back to the process manager (id 19).
        if(!mem::Read(image+0x4250c48,manager)||!manager)return false;
        process=reinterpret_cast<Getter>(image+CurrentProcess.rva)();
        if(!process||!mem::Read(process+0xd0,clock)||!clock)return false;
        // This registered leaf never opens SsArgs and never consumes vm or argv.
        alignas(16) std::uint64_t out[2]{};
        const auto fn=reinterpret_cast<Native>(image+Queries[Delta].entry.rva);
        if(fn(out,0,nullptr,nullptr)!=out)return false;
        result=out[0];
    }__except(NR_FREEZE_FILTER(190, GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION||GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR?
              EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH)){return false;}
    const auto value=std::bit_cast<float>(static_cast<std::uint32_t>(result));
    if(!std::isfinite(value)||value<0.f)return false;
    seconds=value;return true;
}
inline char __fastcall ShouldSprint(std::uintptr_t controller){
    const auto actor=sprintActor.load(std::memory_order_acquire);
    if(actor&&controller){
        std::uintptr_t owner{};
        if(mem::Read(controller+8,owner)&&owner==actor){
            const auto partner=mem::Seat(1);
            if(partner.generation==sprintGeneration.load(std::memory_order_relaxed)&&
               mem::Resolve(partner)==actor&&sprintActor.load(std::memory_order_acquire)==actor)return 1;
        }
    }
    return originalSprint(controller);
}
struct Snapshot {
    std::uintptr_t actor{};
    mem::Handle handle{};
    std::uint64_t frame{},sampledAt{};
    Flags flags{};
    float dt{};
};
inline std::mutex lock;
inline Snapshot latest;
inline std::uint64_t revision{};
} // namespace detail

inline bool Prepare(std::uintptr_t base){
    using namespace detail;
    if(!base)return false;
    for(const auto& query:Queries)if(!Matches(base,query.entry)||!Matches(base,query.registration))return false;
    for(const auto& pin:Pins)if(!Matches(base,pin))return false;
    if(MH_CreateHook(reinterpret_cast<void*>(base+SprintCheck.rva),reinterpret_cast<void*>(&ShouldSprint),
                     reinterpret_cast<void**>(&originalSprint))!=MH_OK)return false;
    detail::image=base;
    return true;
}
inline void Remote(std::uintptr_t actor,bool sprint){
    using namespace detail;
    if(sprint&&actor){
        const auto partner=mem::Seat(1);
        if(mem::Resolve(partner)==actor){
            sprintGeneration.store(partner.generation,std::memory_order_relaxed);
            sprintActor.store(actor,std::memory_order_release);
            return;
        }
    }
    sprintActor.store(0,std::memory_order_release);
}
inline void Reset(){
    Remote(0,false);
    std::lock_guard guard(detail::lock);
    ++detail::revision;detail::latest={};
}
// Call while the retail VM owns its idle SsArgs frame. A script can be running
// in a partner context here, so establish local seat AND context before reading
// no-argument local-player queries, then re-resolve the same handle on commit.
inline bool Script(void* vm,std::uintptr_t local,std::uint64_t frame){
    using namespace detail;
    if(!image||!vm||!local||!r15_context::OwnsIdleFrame())return false;
    const auto seat=mem::Seat(0);
    if(!seat.slot||mem::Resolve(seat)!=local)return false;
    std::uint64_t generation;
    {
        std::lock_guard guard(lock);
        generation=revision;
        if(latest.actor==local&&latest.handle==seat&&latest.frame==frame)return true;
    }
    if(!IsLocalContext(local))return false;
    Snapshot sample{local,seat,frame,GetTickCount64()};
    // CaptureLocalState reads the queries in this order. The field indices are
    // their positions in PlayerNetState, which has a different declaration order.
    const struct {Query query;std::size_t field;const std::uint64_t* arg;} calls[]={
        {Aim,0,nullptr},{Prone,2,nullptr},{Crouch,1,nullptr},{Command,3,&SprintHold},
        {InState,4,&Jump},{InState,8,&DebugFly},{InState,9,&Inventory},{Fire,5,nullptr},
        {Reload,6,nullptr},{Melee,7,&PlayerId},{MouseKeyboard,10,nullptr}
    };
    for(const auto& call:calls){
        std::uint64_t value{};
        if(!Invoke(call.query,vm,call.arg,value))return false;
        sample.flags[call.field]=value!=0;
    }
    std::uint32_t side{};
    if(!Grip(local,sample.flags[11])||!mem::Read(local+0x4820,side)||!NativeDelta(sample.dt))return false;
    sample.flags[12]=side==0;
    if(mem::Resolve(seat)!=local||mem::Seat(0)!=seat||!IsLocalContext(local))return false;
    std::lock_guard guard(lock);
    if(revision!=generation)return false;
    latest=sample;return true;
}
inline bool ReadLocal(std::uintptr_t local,std::uint64_t frame,Flags& flags,float& deltaSeconds){
    using namespace detail;
    Snapshot saved;
    {std::lock_guard guard(lock);saved=latest;}
    if(!local||saved.actor!=local||frame<saved.frame||frame-saved.frame>1||
       mem::Resolve(saved.handle)!=local||mem::Seat(0)!=saved.handle)return false;
    flags=saved.flags;deltaSeconds=saved.dt;return true;
}
inline bool FrameDelta(float& seconds){
    if(detail::NativeDelta(seconds))return true;
    // A native job can run outside a current entity's time domain. Reuse the
    // actual recent VM sample there; the caller owns its no-sample fallback.
    std::lock_guard guard(detail::lock);
    const auto& sample=detail::latest;
    if(!sample.actor||GetTickCount64()-sample.sampledAt>60)return false;
    seconds=sample.dt;return true;
}
} // namespace standalone::tw_player_inputs

