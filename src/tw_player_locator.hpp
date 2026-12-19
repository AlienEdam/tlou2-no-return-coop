// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "rescue_alignment.hpp"
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include "lib/join-run/body.hpp"
#include "tw_player_inputs.hpp"
#include "host_hang_markers.hpp"
#include "root_write.hpp"

namespace standalone::tw_player_locator {
namespace mem=native_join::native;
using native_join::Body;
using Pin=tw_player_inputs::detail::Pin;

inline constexpr std::uintptr_t PlayerVtable=0x2cfc988;
inline constexpr Pin ParentConstructor{"unparented frame context",0x133d780,0x3e,0x8caa5c3130526fc7ULL};
inline constexpr Pin FrameConstructor{"construct BoundFrame from world pose",0x133d870,0x6a,0x1395c3ae1fde333cULL};
inline constexpr Pin ObjectSetter{"set complete object BoundFrame",0x1dc9320,0x9b,0x010fe80890c9bc36ULL};
inline constexpr Pin Completion{"playable locator completion",0x3582e0,3,0x69bc481c23de2d4dULL};
inline constexpr std::array Pins{
    Pin{"alloc-bound-frame registration and SID",0x153db0,0x35,0x42d68ebe635f28a2ULL},
    Pin{"alloc-bound-frame wrapper",0xd51240,0x21d,0x1da5fb7ec7abd8aaULL},
    Pin{"set-object-locator registration and SID",0x156ec0,0x35,0x27e009aa8f0f5396ULL},
    Pin{"set-object-locator wrapper",0xd5b8c0,0xb9,0x08cae5be39476454ULL},
    Pin{"get-object-locator registration and SID",0x150620,0x35,0xc7d120a10cb58c8cULL},
    Pin{"get-object-locator wrapper",0xd45510,0x189,0xa2321c300357ff3cULL},
    Pin{"get-locator-position wrapper",0xd44c80,0x101,0x1e31373c98975700ULL},
    Pin{"get-locator-rotation wrapper",0xd44d90,0x102,0xe1a25e6adeea7c87ULL},
    ParentConstructor,FrameConstructor,ObjectSetter,Completion,
    Pin{"empty parent handle",0x15f8e90,0x24,0x08c52daefff60103ULL},
    Pin{"identity parent rotation",0x2dff430,0x10,0x866d50b95f8e2328ULL},
    Pin{"compare locator bindings",0x133e220,0x9e,0x4ebdbfc70f6f9ccdULL},
    Pin{"copy complete BoundFrame",0x133da80,0x23,0x47bd957bd9faa244ULL},
    Pin{"read world pose",0x133db30,0x112,0xa7fb8a0de78cd044ULL},
    Pin{"write pose relative to selected parent",0x133e810,0x117,0x1da0286fe2d30ba7ULL},
    Pin{"select new parent",0x1dc92f0,0x27,0x8aa635342597fa6dULL},
    Pin{"update playable parent",0xd9b410,0xf3,0x2089950e8300af55ULL},
    Pin{"playable parent update unwind region 2",0xd9b503,0x244,0xcb2e3acabf9dddccULL},
    Pin{"playable parent update unwind region 3",0xd9b747,0x251,0xf6753a62e8b52641ULL},
    Pin{"playable parent update unwind region 4",0xd9b998,0x148,0x7e1ed33d7e00f7e0ULL},
    Pin{"playable parent update epilogue",0xd9bae0,0x24,0xdd181a16087f6794ULL},
    Pin{"refresh playable per-seat locator cache",0xdb7fa0,0x77,0x3a42e2cd73dd2d80ULL}
};
struct Slot {std::uintptr_t offset,rva;};
inline constexpr std::array Slots{
    Slot{0x1f0,Completion.rva},Slot{0x208,0xd9b410},Slot{0x210,0x1dc92f0},Slot{0x240,0xdb7fa0}
};

inline bool SlotsMatch(std::uintptr_t table,std::uintptr_t codeBase){
    for(const auto& slot:Slots){
        std::uintptr_t target{};
        if(!mem::Read(table+slot.offset,target)||target!=codeBase+slot.rva)return false;
    }
    return true;
}
template<class Match> inline bool MatchImagePointers(std::uintptr_t base,Match matches){
    if(!base)return false;
    if(matches(base))return true;
    // The live game must have callable targets in its actual image. A second,
    // read-only SEC_IMAGE view can keep Windows' image-section address in its table.
    if(base==reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr)))return false;
    IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS64 nt{};
    if(!mem::Read(base,dos)||dos.e_magic!=IMAGE_DOS_SIGNATURE||
       dos.e_lfanew<static_cast<LONG>(sizeof dos)||dos.e_lfanew>0x100000||
       !mem::Read(base+static_cast<std::uintptr_t>(dos.e_lfanew),nt)||nt.Signature!=IMAGE_NT_SIGNATURE||
       nt.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC)return false;
    const auto imageBase=nt.OptionalHeader.ImageBase;
    return imageBase&&imageBase!=base&&matches(imageBase);
}
inline bool Verify(std::uintptr_t base){
    if(!base)return false;
    for(const auto& pin:Pins)if(!tw_player_inputs::detail::Matches(base,pin))return false;
    return MatchImagePointers(base,[base](auto pointers){return SlotsMatch(base+PlayerVtable,pointers);});
}
inline std::atomic<std::uintptr_t> preparedBase{};
inline bool Prepare(std::uintptr_t base){
    const bool ready=Verify(base);
    preparedBase.store(ready?base:0,std::memory_order_release);
    return ready;
}

namespace detail {
struct alignas(16) Parent {std::array<std::byte,0x30> storage;};
struct alignas(16) BoundFrame {std::array<std::byte,0x50> storage;};
static_assert(sizeof(Body)==0x20&&sizeof(Parent)==0x30&&sizeof(BoundFrame)==0x50);
using InitParent=Parent*(__fastcall*)(Parent*,const void*);
using MakeFrame=BoundFrame*(__fastcall*)(BoundFrame*,const Body*,const Parent*);
using SetFrame=void(__fastcall*)(std::uintptr_t,const BoundFrame*);
using Finish=void(__fastcall*)(std::uintptr_t);
struct Calls {InitParent parent;MakeFrame frame;SetFrame set;Finish finish;void (*onIssue)(){};};

// The reference passes alloc-bound-frame(xyz1, xyzw, 0, 0, 0). Its setter
// consumes the 80-byte frame synchronously. Both native constructors return their destination.
template<class Current,class Admitted>
inline bool ApplyTo(std::uintptr_t actor,const Body& world,const Calls& calls,const Current& current,const Admitted& admitted,bool* issued=nullptr,
                    root_write::Writer writer=root_write::Writer::PartnerLocator){
    if(!root_write::Pose(writer,world.v[3]==1.f&&native_join::ValidBody(world),actor)||!actor||
       !calls.parent||!calls.frame||!calls.set||!calls.finish||!root_write::Current(writer,current(),actor)||!admitted())return false;
    alignas(16) const Body input=world;
    Parent parent{};
    BoundFrame frame{};
    __try{
        if(calls.parent(&parent,nullptr)!=&parent||calls.frame(&frame,&input,&parent)!=&frame)return false;
        Body parentPose{},localPose{};
        std::memcpy(&parentPose,frame.storage.data()+0x10,sizeof parentPose);
        std::memcpy(&localPose,frame.storage.data()+0x30,sizeof localPose);
        if(!root_write::Pose(writer,native_join::ValidBody(parentPose)&&native_join::ValidBody(localPose),actor)||
           !root_write::Current(writer,current(),actor)||!admitted()||!root_write::Current(writer,current(),actor))return false;
        if(issued)*issued=true;
        if(calls.onIssue)calls.onIssue();
        rescue_alignment::LocatorIssue(actor,world.v.data());
        host_hang::LocatorCall(host_hang::Scope::LocatorSetter,calls.set,actor,&frame);
        if(!root_write::Current(writer,current(),actor)||!admitted()||!root_write::Current(writer,current(),actor))return false;
        host_hang::LocatorCall(host_hang::Scope::LocatorFinish,calls.finish,actor);
        return true;
    }__except(NR_FREEZE_FILTER(191, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
template<class Current>
inline bool ApplyTo(std::uintptr_t actor,const Body& world,const Calls& calls,const Current& current){
    return ApplyTo(actor,world,calls,current,[]{return true;});
}

struct Receiver {
    std::uintptr_t base,actor;
    mem::Handle owner,partner;
    bool operator()() const{
        std::uintptr_t table{};
        std::uint32_t seat{};
        const auto local=mem::Resolve(owner);
        return local&&local!=actor&&owner!=partner&&mem::Resolve(partner)==actor&&
               mem::Seat(0)==owner&&mem::Seat(1)==partner&&
               mem::Read(actor,table)&&table==base+PlayerVtable&&
               mem::Read(actor+0x5528,seat)&&seat==1&&SlotsMatch(table,base)&&mem::Resolve(partner)==actor;
    }
};
} // namespace detail

template<class Admitted> inline bool Apply(std::uintptr_t base,std::uintptr_t actor,const Body& world,const Admitted& admitted,bool* issued=nullptr,
                                           void (*onIssue)()=nullptr){
    if(!base||!actor||base!=preparedBase.load(std::memory_order_acquire)||base!=mem::game)return false;
    const detail::Receiver current{base,actor,mem::Seat(0),mem::Seat(1)};
    const detail::Calls calls{
        reinterpret_cast<detail::InitParent>(base+ParentConstructor.rva),
        reinterpret_cast<detail::MakeFrame>(base+FrameConstructor.rva),
        reinterpret_cast<detail::SetFrame>(base+ObjectSetter.rva),
        reinterpret_cast<detail::Finish>(base+Completion.rva),onIssue
    };
    return detail::ApplyTo(actor,world,calls,current,admitted,issued);
}
inline bool Apply(std::uintptr_t base,std::uintptr_t actor,const Body& world){
    return Apply(base,actor,world,[]{return true;});
}
} // namespace standalone::tw_player_locator
