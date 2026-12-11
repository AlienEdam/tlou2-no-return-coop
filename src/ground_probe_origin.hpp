#pragma once
#include "freeze_telemetry.hpp"
#include <bit>
#include <cstring>

namespace standalone::ground_probe {
using W=freeze::Word;
using Point=std::array<float,3>;
// Arm before the transition out of wave two and retain it across a stalled
// data channel. The authenticated local encounter controls its lifetime.
struct GuestWaveWatch {
    W scope{};
    template<class Ordinal> W Update(W encounter,bool enabled,Ordinal ordinal){
        if(!enabled||!encounter)scope=0;
        else if(encounter!=scope)scope=ordinal()>=2?encounter:0;
        return scope;
    }
};
struct Inputs {
    W actor{},output{},path{};
    Point position{};
    std::array<float,4> rotation{};
};
inline thread_local Inputs inputs{};
inline void Remember(W actor,W output,const float* position,const float* rotation){
    inputs={actor,output,rotation?1u:2u};
    std::memcpy(inputs.position.data(),position,sizeof(inputs.position));
    if(rotation)std::memcpy(inputs.rotation.data(),rotation,sizeof(inputs.rotation));
}
inline bool Outside(const Point& start){
    const auto squared=start[0]*start[0]+start[1]*start[1]+start[2]*start[2];
    return !(squared<1.e20f);
}
// A thread claims one slot once. The reader only consumes rows published after
// their inputs and final query are complete. This journal survives an earlier
// controller-trace latch, even after the link has gone away.
constexpr W Magic=0x314e47524f505247ULL;
struct Row {
    W tick,thread,actor,slot,generation,path;
    std::array<W,3> position;
    std::array<W,4> rotation;
    std::array<W,3> velocity,direction,start;
    W seconds;
};
static_assert(sizeof(Row)==23*sizeof(W));
struct Slot {freeze::Cell ready{};Row row{};};
struct Journal {W magic=Magic;freeze::Cell count{};std::array<Slot,8> slots{};};
inline std::atomic<Journal*> journal{};
template<size_t N> inline std::array<W,N> Bits(const std::array<float,N>& values){
    std::array<W,N> bits{};
    for(size_t i=0;i<N;++i)bits[i]=std::bit_cast<unsigned>(values[i]);
    return bits;
}
inline void Record(W actor,W output,W slot,unsigned generation,const Point& velocity,
                   const Point& direction,const Point& start,float seconds){
    auto* j=journal.load(std::memory_order_acquire);
    if(!j)return;
    const auto index=j->count.fetch_add(1,std::memory_order_relaxed);
    if(index>=j->slots.size())return;
    const auto source=inputs.actor==actor && inputs.output==output?inputs:Inputs{};
    auto& target=j->slots[static_cast<size_t>(index)];
    target.row={GetTickCount64(),GetCurrentThreadId(),actor,slot,generation,source.path,
                Bits(source.position),Bits(source.rotation),Bits(velocity),Bits(direction),
                Bits(start),std::bit_cast<unsigned>(seconds)};
    target.ready.store(index+1,std::memory_order_release);
}
}
