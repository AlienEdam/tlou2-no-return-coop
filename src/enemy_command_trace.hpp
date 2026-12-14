#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <ostream>
#include <vector>

namespace standalone::enemy_command_trace {
using Id=std::uint64_t;
enum class Stage : unsigned { Sent, Received, SendFailed, Poll, Retired };
enum class Gate : unsigned { Ready, Ownership, PairPending, PhaseChanged, BankWriting, NoPublication, Payload, Oversize };
enum class Retirement : unsigned { MissingActor, ExpiredRoster, RoomChanged, SeatChanged, IdentityChanged, Death, Phase };
struct Stamp {
    Id hostBoot{},guestBoot{};
    unsigned run{},encounter{};
    Id spawner{};
    unsigned occurrence{};
    Stage stage{};
    Id localUs{};
    unsigned sequence{},captureUs{},bytes{};
    Id binding{};
    unsigned generation{},consumed{};
    Gate gate{};
    Id observedJobs{},lastCaptureDecision{};
    unsigned slot{},previousBank{};
    Retirement retirement{};
    unsigned changedFields{};
    bool socketAttempted{};
    int socketError{};
};
struct Batch {
    std::vector<Stamp> rows;
    Id drops{};
    bool Empty()const{return rows.empty()&&!drops;}
    void Clear(){rows.clear();drops=0;}
    void Write(std::ostream& out)const{
        if(Empty())return;
        out<<",\"animationCommandDrops\":"<<drops<<",\"animationCommands\":[";
        bool comma=false;
        for(const auto& r:rows){
            if(comma)out<<',';comma=true;
            out<<'['<<r.hostBoot<<','<<r.guestBoot<<','<<r.run<<','<<r.encounter<<','<<r.spawner<<','<<r.occurrence
               <<','<<static_cast<unsigned>(r.stage)<<','<<r.localUs<<','<<r.sequence<<','<<r.captureUs<<','<<r.bytes;
            if(r.stage==Stage::SendFailed)out<<','<<unsigned(r.socketAttempted)<<','<<r.socketError;
            if(r.stage==Stage::Poll)out<<','<<r.binding<<','<<r.generation<<','<<r.consumed<<','<<static_cast<unsigned>(r.gate)
                                       <<','<<r.observedJobs<<','<<r.lastCaptureDecision<<','<<r.slot<<','<<r.previousBank;
            if(r.stage==Stage::Retired)out<<','<<r.binding<<','<<r.slot<<','<<static_cast<unsigned>(r.retirement)
                                          <<','<<r.changedFields;
            out<<']';
        }
        out<<']';
    }
};
// One room socket worker produces both directions. Only the motion file writer drains.
// Publish the row before its index, and release space only after copying it.
template<unsigned Capacity> class Journal {
    std::array<Stamp,Capacity> rows_{};
    std::atomic<Id> head_{},tail_{},drops_{};
public:
    void Record(const Stamp& value){
        const auto head=head_.load(std::memory_order_relaxed);
        if(head-tail_.load(std::memory_order_acquire)>=Capacity){++drops_;return;}
        rows_[head%Capacity]=value;
        head_.store(head+1,std::memory_order_release);
    }
    bool Pending()const{return head_.load()!=tail_.load()||drops_.load();}
    void Take(Batch& batch){
        auto tail=tail_.load(std::memory_order_relaxed);
        const auto head=head_.load(std::memory_order_acquire);
        for(;tail!=head;++tail)batch.rows.push_back(rows_[tail%Capacity]);
        tail_.store(tail,std::memory_order_release);
        batch.drops+=drops_.exchange(0);
    }
};
inline Journal<16384> journal;
}
