// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <atomic>
#include <memory>
#include <cstdint>
#include <array>
#include <cmath>
#include "native_melee_action.hpp"

namespace standalone::paired_down {
using U=std::uint64_t;
inline bool enabled{}; // Set before enabling any hooks.
inline constexpr unsigned Capability=0xbf;
inline std::atomic<U> peerScope{};
inline bool Shared(U scope){return enabled&&scope&&peerScope.load()==scope;}
enum class Signal {Die,Quiet,Set,Debit};
// Only value arguments survive dispatch. Never retain a borrowed event.
struct Death {
    Signal why{};
    U caller{};
    float amount{};
    std::array<std::uint8_t,4> flags{};
};
inline bool (*intercept)(Death,U,U){};
inline bool (*holding)(U){};
inline bool (*measure)(U,std::array<float,2>&){};
// The owner bounds the wait from acceptance. The receiver follows fresh
// signed samples, including those after a long pre-kill struggle.
inline bool FollowOwner(bool same,U now,U received,U age){
    return same&&received&&now>=received&&age<=500&&now-received<=500-age;
}
inline bool Request(Death death,U pool,U now){
    return enabled&&intercept&&intercept(death,pool,now);
}
inline bool Related(Signal why,bool witnessed,bool response,bool exactDebit){
    return witnessed&&response&&(why==Signal::Set||(why==Signal::Debit&&exactDebit));
}
using Action=victim_roots::Action;
inline bool Linked(const Action& v,const Action& a){
    return v.instance&&a.instance&&v.generation&&a.generation&&
        (v.instance==a.instance?v.generation==a.generation:
          v.lineage.Valid()&&v.lineage==a.lineage);
}
enum class State {Missing,Playing,Ended,Abort};
enum class Result {Wait,Release,Finish,Interrupted,Expired,LostReceipt};
struct Track {
    U layer{},sampler{};
    float phase{-1};
    State Read(U next,U clock,float value){
        if(!next||!clock||!std::isfinite(value)||value<0||value>1)
            return phase==1?State::Ended:State::Missing;
        if(layer&&(layer!=next||sampler!=clock||value<phase))return State::Abort;
        layer=next;sampler=clock;phase=value;
        return phase==1?State::Ended:State::Playing;
    }
};
// Captured on this fiber at hit entry, compared again at the lethal write.
struct Witness {
    U victim{},npc{},scope{};
    std::array<Action,2> actions{};
    std::array<U,2> clips{};
    std::array<Track,2> clocks{};
    float raw{};
    std::array<U,4> handles{};
};
inline void (*capture)(U,U,Witness&){};
// Each half owns its own clock. No nominal duration or wall time can prove
// a final pose. A stalled clock and a lost handback have distinct outcomes.
struct Wait {
    static constexpr U Limit=32000,ReceiptLimit=500;
    U since{},releaseAt{};
    bool released{};
    Result Step(U now,State victim,State attacker,bool receipt){
        if(!released&&(victim==State::Abort||attacker==State::Abort))return Result::Interrupted;
        if(now<since||now-since>=Limit)return Result::Expired;
        if(released){
            if(receipt)return Result::Finish;
            return now>=releaseAt&&now-releaseAt>=ReceiptLimit?Result::LostReceipt:Result::Wait;
        }
        if(victim!=State::Ended||attacker!=State::Ended)return Result::Wait;
        released=true;releaseAt=now;return Result::Release;
    }
};
template<class Channel,class Floor>
bool Down(Channel& channel,U now,U binding,Floor floor){
    const auto view=channel.Inspect(now);
    return binding&&view.binding==binding&&view.armed&&!view.localDown&&!view.terminal&&
        channel.CoverNativeDeath(now,binding,floor);
}
inline std::atomic<U> accepted{},repeated{},aborted{},expired{},handbacks{},unconfirmed{},cancelled{},downs{};
inline std::atomic<U> replays{},unreadable{},floorFailures{},retried{},restored{},abandoned{},skipped{},receipts{};
inline std::atomic<U> lastSignal{},lastMove{},lastWait{},lastBinding{};
}
