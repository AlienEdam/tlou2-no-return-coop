#pragma once
// r47 replay puppet guards, ported from Twelve Weeks (GPL-3.0) winmm/src/net/game/net-hooks.cpp "PUPPET GUARDS"
// (hk_NpcLegIkMode, hk_NpcFootPlantParams, hk_TeleportToBoundFrame) and adapted to P1-owned enemy copies:
// - While a P2 copy draws P1's AnimCmdList (nr_replay::Drawing: a list drawn in the last 150 ms), its leg-IK mode is 0 and
//   its foot-plant weight 0, so P2's own IK does not fight the replayed pose (the copy's root comes from P1's stream, not
//   from its own root motion). Frames where the copy runs its own Method6 animation keep native IK. ReplayPuppetGuards=0
//   in NoReturnEncounterJoin.ini leaves both hooks out.
// - Engine teleports (TeleportToBoundFrame) of mapped enemies are counted with their caller and always forwarded (Twelve
//   Weeks blocks them on its puppets; the r44 planning finding says observe first on Method6 copies).
// Not ported: the UpdateRootLocator skip (0x1d59650): a Method6 copy's own animator reads the inputs it computes.
// Exe 1.6.10721 (the build Twelve Weeks targets): 0x6a3170 resolves its owner as [[legMod+0x38]+8] with generation
// +0x94 == [legMod+0x40] and writes the blend time 0.2 (0x6a31c0); 0x4fc3a0 (out, npc) has its own "no foot plant" answer
// at 0x4fc3e3 (weight 0, blend 0.2, 0, 0, exit 0.05), which is what the guard writes.
// Hook threads: animation / IK jobs and the game thread: no locks, no allocation, guarded reads and writes only.
#include "anim_census.hpp"
#include "../../../third_party/minhook/include/MinHook.h"
#include <Windows.h>
#include <intrin.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <string>

namespace nr_guard {

inline constexpr std::uintptr_t LegIkModeRva=0x6a3170,FootPlantRva=0x4fc3a0,TeleportRva=0x1d58840;
inline constexpr std::uint64_t LegIkModeFnv40=0x360955ccbaee7258ULL,FootPlantFnv40=0x6cdaa6ee6631e16cULL,TeleportFnv40=0xc399c883371cbf82ULL;
inline constexpr std::uintptr_t LegModHandle=0x38,LegModId=0x40,HandleObject=8,ObjectGeneration=0x94;
inline constexpr float DefaultBlend=0.2f;
inline constexpr std::uint32_t OutsideGame=1; // caller table: a caller outside the exe (0 marks an empty row)
using LegIkFn=int(__fastcall*)(std::uintptr_t,float*);
using FootPlantFn=std::uintptr_t(__fastcall*)(std::uintptr_t,std::uintptr_t);
using TeleportFn=std::uint64_t(__fastcall*)(std::uintptr_t,std::uintptr_t,std::uint64_t,std::uint64_t,std::uint64_t);
inline LegIkFn legOriginal{};inline FootPlantFn footOriginal{};inline TeleportFn teleportOriginal{};
inline std::atomic<bool> ik{},legArmed{},footArmed{},teleportArmed{};inline const char* reason="not_installed";
inline std::uintptr_t game{};

struct Counters {
    std::atomic<std::uint64_t> legCalls{},legForced{},legNative{},footCalls{},footForced{},footNative{},footWriteFailed{},
        teleports{},teleportCopies{},teleportCopiesDrawing{},teleportOriginals{},callerOverflow{};
};
inline Counters counters;
struct Caller {std::atomic<std::uint32_t> rva{};std::atomic<std::uint64_t> copies{},originals{};};
inline std::array<Caller,16> callers{};

// Census slot of a mapped enemy (its AnimControl, noted by the mover hook) and that slot's role (0 = P2 copy, 1 = P1
// original); -1 = not mapped.
inline int SlotOf(std::uintptr_t npc,std::uint64_t now,int& role){
    role=-1;std::uintptr_t ac{};if(!nr_census::ReadPtr(npc+nr_census::AnimControlOffset,ac)||ac<0x10000)return -1;
    const int s=nr_census::Match(ac,now);if(s>=0)role=nr_census::slots[static_cast<unsigned>(s)].role.load(std::memory_order_relaxed);
    return s;
}
// A P2 copy that draws P1's list now; copy = it is a mapped copy at all.
inline bool Replayed(std::uintptr_t npc,std::uint64_t now,bool& copy){
    int role{};const int s=SlotOf(npc,now,role);copy=s>=0&&role==0;
    if(!copy)return false;
    const auto i=static_cast<unsigned>(s);
    if(nr_census::slots[i].human.load(std::memory_order_relaxed))
        return nr_replay::DrawingHuman(i,nr_census::slots[i].epoch.load(std::memory_order_acquire),now);
    return nr_replay::Drawing(i,now);
}
// 0x6a3170's own owner resolve; 0 when the handle is stale (generation differs) or unreadable.
inline std::uintptr_t LegOwner(std::uintptr_t legMod){
    std::uintptr_t handle{},owner{};std::uint32_t id{},generation{};
    if(!nr_census::ReadPtr(legMod+LegModHandle,handle)||!nr_census::ReadU32(legMod+LegModId,id)||!id||!nr_census::ReadPtr(handle+HandleObject,owner)||
       !nr_census::ReadU32(owner+ObjectGeneration,generation)||generation!=id)return 0;
    return owner;
}
inline int __fastcall LegIkHook(std::uintptr_t legMod,float* blend){
    ++counters.legCalls;
    if(ik.load(std::memory_order_relaxed)){
        const auto npc=LegOwner(legMod);bool copy{};
        if(npc&&Replayed(npc,GetTickCount64(),copy)&&blend&&nr_replay::WriteBytes(reinterpret_cast<std::uintptr_t>(blend),&DefaultBlend,sizeof DefaultBlend)){
            ++counters.legForced;return 0;}
        if(copy)++counters.legNative;}
    return legOriginal(legMod,blend);
}
inline std::uintptr_t __fastcall FootPlantHook(std::uintptr_t out,std::uintptr_t npc){
    ++counters.footCalls;
    if(ik.load(std::memory_order_relaxed)&&out){
        bool copy{};
        if(npc&&Replayed(npc,GetTickCount64(),copy)){
            static constexpr std::uint32_t none[5]{0u,0x3e4ccccdu,0u,0u,0x3d4ccccdu}; // weight 0, blend 0.2, 0, 0, exit 0.05
            if(nr_replay::WriteBytes(out,none,sizeof none)){++counters.footForced;return out;}
            ++counters.footWriteFailed;}
        else if(copy)++counters.footNative;}
    return footOriginal(out,npc);
}
inline void NoteCaller(std::uint32_t rva,bool copy){
    for(auto& c:callers){
        auto current=c.rva.load(std::memory_order_acquire);
        if(!current){std::uint32_t empty=0;current=c.rva.compare_exchange_strong(empty,rva,std::memory_order_acq_rel)?rva:empty;}
        if(current==rva){if(copy)++c.copies;else ++c.originals;return;}}
    ++counters.callerOverflow;
}
inline std::uint64_t __fastcall TeleportHook(std::uintptr_t npc,std::uintptr_t frame,std::uint64_t a3,std::uint64_t a4,std::uint64_t a5){
    ++counters.teleports;
    if(npc){
        const auto now=GetTickCount64();int role{};const int s=SlotOf(npc,now,role);
        if(s>=0&&(role==0||role==1)){
            const auto ret=reinterpret_cast<std::uintptr_t>(_ReturnAddress());
            const auto rva=game&&ret>=game&&ret-game<0x10000000?static_cast<std::uint32_t>(ret-game):OutsideGame;
            if(role==0){++counters.teleportCopies;if(nr_replay::Drawing(static_cast<unsigned>(s),now))++counters.teleportCopiesDrawing;}
            else ++counters.teleportOriginals;
            NoteCaller(rva,role==0);}}
    return teleportOriginal(npc,frame,a3,a4,a5);
}

inline bool Detour(std::uintptr_t at,std::uint64_t pin,void* detour,void** original){
    unsigned char head[40]{};
    return nr_census::CodeHead(at,head)&&nr_census::Fnv40(head)==pin&&MH_CreateHook(reinterpret_cast<void*>(at),detour,original)==MH_OK;
}
// Before MH_EnableHook(MH_ALL_HOOKS), after nr_replay::Configure. Replay off (or no census hook): nothing is installed.
// A pin mismatch (another build, or another mod got there first) only leaves that hook out.
inline void Install(std::uintptr_t gameBase,bool replayOn,bool guards){
    game=gameBase;
    if(!replayOn){reason="replay_off";return;}
    teleportArmed.store(Detour(game+TeleportRva,TeleportFnv40,reinterpret_cast<void*>(&TeleportHook),reinterpret_cast<void**>(&teleportOriginal)));
    if(guards){
        legArmed.store(Detour(game+LegIkModeRva,LegIkModeFnv40,reinterpret_cast<void*>(&LegIkHook),reinterpret_cast<void**>(&legOriginal)));
        footArmed.store(Detour(game+FootPlantRva,FootPlantFnv40,reinterpret_cast<void*>(&FootPlantHook),reinterpret_cast<void**>(&footOriginal)));
        ik.store(legArmed.load()||footArmed.load(),std::memory_order_release);}
    reason=!guards?"guards_off":legArmed.load()&&footArmed.load()?"installed":"partial";
}
inline std::string Json(){
    const auto n=[](const std::atomic<std::uint64_t>& v){return std::to_string(v.load(std::memory_order_relaxed));};
    const auto b=[](const std::atomic<bool>& v){return std::string(v.load()?"true":"false");};
    std::string out=std::string("{\"build\":\"r47\",\"reason\":\"")+reason+"\",\"ik\":"+b(ik)+",\"legHooked\":"+b(legArmed)+",\"footHooked\":"+b(footArmed)
        +",\"teleportHooked\":"+b(teleportArmed)
        +",\"legCalls\":"+n(counters.legCalls)+",\"legForced\":"+n(counters.legForced)+",\"legNative\":"+n(counters.legNative)
        +",\"footCalls\":"+n(counters.footCalls)+",\"footForced\":"+n(counters.footForced)+",\"footNative\":"+n(counters.footNative)
        +",\"footWriteFailed\":"+n(counters.footWriteFailed)
        +",\"teleports\":"+n(counters.teleports)+",\"teleportCopies\":"+n(counters.teleportCopies)+",\"teleportCopiesDrawing\":"+n(counters.teleportCopiesDrawing)
        +",\"teleportOriginals\":"+n(counters.teleportOriginals)+",\"callerOverflow\":"+n(counters.callerOverflow)+",\"callers\":[";
    bool first=true;
    for(const auto& c:callers){const auto rva=c.rva.load(std::memory_order_acquire);if(!rva)continue;
        char at[16]{};if(rva==OutsideGame)std::snprintf(at,sizeof at,"outside");else std::snprintf(at,sizeof at,"0x%x",rva);
        out+=std::string(first?"":",")+"{\"caller\":\""+at+"\",\"copies\":"+n(c.copies)+",\"originals\":"+n(c.originals)+"}";first=false;}
    return out+"]}";
}

} // namespace nr_guard
