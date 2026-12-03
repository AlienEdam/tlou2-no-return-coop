#pragma once
// Method6 r23: ProcessMgr lock ownership at our script call site.
// Proven on the frozen P1 game of r22 play 1 (2026-11-18, read-only cdb; COOP_ONLINE_MEMORY.md): task-get-current-symbol
// (our hook) is also called by event handlers that ProcessMgr::WalkTree (0x144c710) runs through Event::Send while it holds
// ProcessMgr's lock. start-melee-action -> 0xe41b10 (FindMeleeMove) then parks this job on its helper jobs (0x1238e40), and a
// helper's ProcessMgr::LookupProcessHandleByUserId (0x1449ee0) waits on that lock forever: a deadlock, not a loop.
// The lock (0x124f0e0) is a recursive owner word at ProcessMgr+0x180; the owner is [[gs:0x20]]+8 for a job fiber
// (0x1237ac0 true, 0x1235a20), else GetThreadId(GetCurrentThread()) | 1<<62. ProcessMgr = singleton table[0x13] (0x1270a80).
#include <Windows.h>
#include <array>
#include <cstdint>

namespace nr_enemy::plock {
inline constexpr std::uintptr_t SingletonTableRva=0x4250bb0,ProcessMgrSlot=0x13,LockOffset=0x180,InJobRva=0x1237ac0,JobIdRva=0x1235a20;
inline constexpr std::uint64_t ThreadIdFlag=0x4000000000000000ULL;
enum class State : std::uint8_t {Free,Mine,Other,Unknown};
// owner: the lock word (0 free); self: this job's id as the game's lock routine computes it (0 unknown).
inline State Classify(bool read,std::uint64_t owner,std::uint64_t self){
    if(!read||!self)return State::Unknown;if(!owner)return State::Free;return owner==self?State::Mine:State::Other;}
// A start may run unless this job holds the lock (or it cannot be read). Another job holding it is ordinary contention:
// a helper then waits until that job releases it, exactly as for the game's own calls.
inline bool MayStart(State s){return s==State::Free||s==State::Other;}
// This job's lock id. Script thread only; SEH-guarded game helpers (pinned).
inline std::uint64_t SelfId(std::uintptr_t game){
    std::uint64_t id{};
    __try{
        if(reinterpret_cast<bool(*)()>(game+InJobRva)())id=reinterpret_cast<std::uint64_t(*)()>(game+JobIdRva)();
        else id=static_cast<std::uint64_t>(GetCurrentThreadId())|ThreadIdFlag;
    }__except(NR_FREEZE_FILTER(33, EXCEPTION_EXECUTE_HANDLER)){id=0;}
    return id;
}
// Starts waiting for a call outside the lock: newest 16, each lives LifeMs.
template<class Record> struct StartQueue {
    static constexpr unsigned Capacity=16;static constexpr std::uint64_t LifeMs=400;
    struct Item {Record record{};std::uint64_t at{};};
    std::array<Item,Capacity> items{};unsigned count{};std::uint64_t overflow{};
    void Push(const Record& r,std::uint64_t now){
        if(count==Capacity){for(unsigned i=1;i<Capacity;++i)items[i-1]=items[i];--count;++overflow;}
        items[count++]={r,now};}
    unsigned Expire(std::uint64_t now){unsigned kept{},gone{};
        for(unsigned i=0;i<count;++i){if(now>=items[i].at&&now-items[i].at<=LifeMs)items[kept++]=items[i];else ++gone;}
        count=kept;return gone;}
    template<class F> unsigned Take(std::uint64_t now,F&& f){const unsigned n=count;count=0;
        for(unsigned i=0;i<n;++i)f(items[i].record,now>=items[i].at?now-items[i].at:0);return n;}
};
}
