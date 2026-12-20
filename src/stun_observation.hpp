#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include "retail_pins.hpp"

namespace standalone::r22_stun {
using Id=std::uint64_t;
enum class Predicate:unsigned {None,Stunned,Knee};
// Verified in the r21 Gas Station capture's registration catalog. These are
// labels on existing VM dispatches; this observer does not call the getters.
constexpr Predicate Getter(std::uintptr_t rva){
    return rva==0x640210?Predicate::Stunned:rva==retail::KneeQuery?Predicate::Knee:Predicate::None;
}
struct Counts {std::atomic<Id> dispatched{},oneArgument{},withFirstArgument{},runnerArgument{},booleanResult{},recorded{},sampleUnavailable{};};
inline std::array<Counts,2> counts{};
inline unsigned Index(Predicate p){return static_cast<unsigned>(p)-1;}
struct Binding {
    Id scope{},token{},runner{},player{};
    std::uintptr_t runnerBody{},playerBody{};
    unsigned runnerGeneration{},playerGeneration{},slot{};
    bool operator==(const Binding&)const=default;
};
struct Ticket {
    Id word{};unsigned index{};bool afterGap{};
    explicit operator bool()const{return word!=0;}
};
// The serialized roster writer assigns a new epoch only for a different live
// binding. All VM workers share one lock-free decision per getter and epoch.
class Samples {
    Binding published_{};
    std::uint32_t serial_{};
    std::atomic<std::uint32_t> epoch_{};
    std::atomic<Id> scope_{},token_{},runner_{};
    std::array<std::atomic<Id>,2> last_{};
    static constexpr std::uint32_t ClockMask=0x3fffffff;
    static constexpr Id Gap=2;
public:
    static constexpr unsigned Interval=125;
    void Bind(const Binding& b){
        if(b==published_)return;
        epoch_.store(0,std::memory_order_release);published_=b;
        scope_=b.scope;token_=b.token;runner_=b.runner;
        if(b.scope&&b.token&&b.runner&&b.player&&b.runnerBody&&b.playerBody&&b.runnerGeneration&&b.playerGeneration){
            if(!++serial_)++serial_;
            epoch_.store(serial_,std::memory_order_release);
        }
    }
    void Forget(unsigned slot){if(published_.scope&&published_.slot==slot)Bind({});}
    Ticket Reserve(Predicate p,Id scope,Id token,Id runner,bool value,Id now){
        if(p!=Predicate::Stunned&&p!=Predicate::Knee)return {};
        const auto epoch=epoch_.load(std::memory_order_acquire);
        if(!epoch||scope_.load()!=scope||token_.load()!=token||runner_.load()!=runner)return {};
        const auto tick=static_cast<std::uint32_t>(now)&ClockMask;
        const Id word=(Id(epoch)<<32)|(Id(tick)<<2)|Id(value);
        const auto index=Index(p);auto& state=last_[index];auto previous=state.load();
        for(;;){
            if(epoch_.load(std::memory_order_acquire)!=epoch)return {};
            const bool same=static_cast<std::uint32_t>(previous>>32)==epoch;
            const bool gap=same&&(previous&Gap);
            if(same&&bool(previous&1)==value){
                const auto age=(tick-(static_cast<std::uint32_t>(previous)>>2))&ClockMask;
                // A worker preempted after reading the clock cannot renew an unchanged sample.
                if(age<(gap?1u:Interval)||age>ClockMask/2)return {};
            }
            if(state.compare_exchange_weak(previous,word))return {word,index,gap};
        }
    }
    bool Current(Ticket t)const{return t&&static_cast<std::uint32_t>(t.word>>32)==epoch_.load(std::memory_order_acquire);}
    void Miss(Ticket t){
        if(!t)return;
        auto& state=last_[t.index];auto previous=state.load();
        while((previous>>32)==(t.word>>32)&&!(previous&Gap)&&!state.compare_exchange_weak(previous,previous|Gap)){}
    }
};
static_assert(std::atomic<Id>::is_always_lock_free&&std::atomic<std::uint32_t>::is_always_lock_free);
inline Samples samples;
}
