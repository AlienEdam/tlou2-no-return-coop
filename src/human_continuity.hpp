#pragma once
#include <atomic>
#include <array>
#include <cstdint>

namespace standalone::continuity {
using Id=std::uint64_t;
inline std::atomic<bool> enabled{true};
inline std::atomic<Id> drops{};
inline std::atomic<Id> playbackBytes{},playbackDrops{};
enum Reset : unsigned { Clear=1, Identity, NativeMarker, RigChange, Handback, Denied };
enum Check : unsigned char {
    Unknown, Unmatched, Registration, Cursor, Route, Controller, Death, Movement, Admission,
    Participant, Permit, Hierarchy, ClockOwner, ClockBusy, ClockTime, ReceiveBusy, Rig,
    QueueEpoch, Scratch, Life, Revoked, NoHold, CacheBusy, NoCache, CacheStream,
    CacheBody, CacheEpoch, ClockOrder, Timeline, Expired, HeldSubmit, HeldResolve, Required, HostProgram, EmptyQueue
};
// One atomic stamp per receiver. An old epoch is evidence only if the reader
// saw that exact epoch on this same life. Empty queue initialization is not loss.
inline std::array<std::atomic<Id>,32> resets{};
// Bit 3 marks a raced publication. Never spin or let the surviving stamp prove a loss.
inline void PublishReset(std::atomic<Id>& cell,Id previous,Id stamp){
    if(!cell.compare_exchange_strong(previous,stamp)){cell.fetch_or(8);++drops;}
}
inline void Lost(unsigned slot,Id epoch,Id revision,Reset reason){
    if(slot>=resets.size()||!epoch||!enabled.load(std::memory_order_relaxed))return;
    if(epoch>UINT32_MAX||revision>0xfffffff){resets[slot].fetch_or(8);++drops;return;}
    Id stamp=(epoch<<32)|(revision<<4)|reason;
    auto& cell=resets[slot];auto previous=cell.load();
    if(((previous>>4)&0xfffffff)<revision)PublishReset(cell,previous,stamp);
}
// Zero also covers legacy records and jobs without a new command submission.
enum class Commands : unsigned char { Unknown, Direct, Interpolated, Advanced };
struct Decision {
    Id control{},reset{};
    unsigned epoch{};
    Check check{};
    unsigned char gap{};
    unsigned char receiver{};
    Commands commands{};
    unsigned stream{};
    void Retry(bool resolved,bool submitted){
        if(!submitted)check=resolved?HeldSubmit:HeldResolve;
    }
    void Sample(unsigned slot,Id binding){
        if(slot<resets.size()&&binding&&binding<=UINT32_MAX){
            receiver=static_cast<unsigned char>(slot+1);
            epoch=static_cast<unsigned>(binding);reset=resets[slot].load();
        }
    }
};
static_assert(sizeof(Decision)==32);
// A moved controller may reach the builder before its first draw registers
// an interpreter lane. Keep this weaker candidate separate from completion.
struct Candidate {
    std::atomic_flag busy{};
    std::atomic<Id> ambiguous{};
    Id scope{},frame{};
    Decision value{};
    void Publish(Id room,Id at,Decision d){
        if(busy.test_and_set()){ambiguous.store(at);++drops;return;}
        if(scope==room&&frame==at){value={};++drops;} // ambiguous or hash collision
        else{scope=room;frame=at;value=d;}
        busy.clear();
    }
    void Read(Id room,Id at,Decision& d){
        if(busy.test_and_set()){++drops;return;}
        if(room==scope&&at==frame&&value.control==d.control&&ambiguous.load()!=at)d=value;
        busy.clear();
    }
};
inline Candidate& ForControl(Id ac){
    static constinit std::array<Candidate,1024> slots{};
    return slots[((ac>>4)^(ac>>14))%slots.size()];
}
}
