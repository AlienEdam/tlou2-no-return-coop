// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "infected_matcher_pipeline.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
namespace standalone::infected_matcher {
using Id=std::uint64_t;
enum class Gait : unsigned char { Unknown, Idle, Travel, LowIdle, LowTravel, Selected };
struct Intent {
    std::array<float,4> desired{},facing{};
    float scale{};
    Id set{},posture{};
    std::uint32_t captured{};
    bool faceValid{};
    Gait gait{};
    Id selectedClip{};
    float selectedPhase{};
    bool operator==(const Intent&)const=default;
};
inline bool Valid(const Intent& state){
    const auto bounded=[](const auto& v,float maximum){
        return std::all_of(v.begin(),v.end(),[maximum](float x){return std::isfinite(x)&&std::abs(x)<=maximum;});
    };
    return state.set&&state.posture&&bounded(state.desired,64.f)&&bounded(state.facing,4.f)&&
           std::isfinite(state.scale)&&state.scale>=0.f&&state.scale<=8.f;
}
inline bool SameStance(const Intent& host,const Intent& local){
    return Valid(host)&&Valid(local)&&host.set==local.set&&host.posture==local.posture;
}
// A changed set can be selected only after this same body has actually drawn it
// with these local transition, callback and tag settings.
struct ResidentSets {
    struct Key {Id set{},posture{};bool operator==(const Key&)const=default;};
    std::array<Key,8> recorded{};unsigned next{};Id epoch{};
    bool Allows(const Intent& host,const Intent& local,Id life)const{
        if(SameStance(host,local))return true;
        const Key key{host.set,host.posture};
        return epoch==life&&Valid(host)&&Valid(local)&&host.posture==local.posture&&
               std::find(recorded.begin(),recorded.end(),key)!=recorded.end();
    }
    void Confirm(const Intent& host,Id life){
        if(epoch!=life){*this={};epoch=life;}
        const Key key{host.set,host.posture};
        if(std::find(recorded.begin(),recorded.end(),key)==recorded.end()){
            recorded[next]=key;next=(next+1)%recorded.size();
        }
    }
};
inline bool Within(std::uint32_t now,std::uint32_t then,std::uint32_t limit){return now-then<=limit;}
inline constexpr unsigned CaptureAgeUs=60000,InputAgeUs=120000;
struct Endpoint {
    Id sequence{},arrival{};
    std::uint32_t stamp{};
    Intent intent{};
    float speed{};
};
struct History {
    std::array<Endpoint,32> ring{};
    unsigned count{},next{};
    void Push(Endpoint e){
        if(!e.sequence||(count&&e.sequence<=ring[(next+ring.size()-1)%ring.size()].sequence))return;
        ring[next]=e;next=(next+1)%ring.size();count=(std::min)(count+1,static_cast<unsigned>(ring.size()));
    }
    const Endpoint* At(std::uint32_t target,Id now,Step* refused=nullptr)const{
        const auto miss=[&](Step why)->const Endpoint*{if(refused)*refused=why;return nullptr;};
        for(unsigned i=0;i<count;++i){
            const auto& entry=ring[(next+ring.size()-1-i)%ring.size()];
            if(static_cast<std::int32_t>(target-entry.stamp)<0)continue;
            if(!Valid(entry.intent))return miss(Step::GuestInputPlainRoot);
            if(now<entry.arrival||now-entry.arrival>InputAgeUs)return miss(Step::GuestInputArrivalAge);
            if(!Within(target,entry.intent.captured,InputAgeUs))return miss(Step::GuestInputCaptureAge);
            return &entry;
        }
        return miss(Step::GuestInputNoEndpoint);
    }
    // A new root sequence may carry the same steering. A plain root, a changed
    // input or eviction of the old sequence ends the interval of agreement.
    Id StartOf(const Endpoint& last)const{
        Id first=last.sequence;
        for(unsigned i=0;i<count;++i){
            const auto& e=ring[(next+ring.size()-1-i)%ring.size()];
            if(e.sequence>last.sequence)continue;
            if(first>e.sequence&&first-e.sequence!=1)break;
            auto observed=e.intent;
            observed.captured=last.intent.captured;
            // Advancing the same selected clip does not change its steering interval.
            observed.selectedPhase=last.intent.selectedPhase;
            if(observed!=last.intent)break;
            first=e.sequence;
        }
        return first;
    }
};
enum class Reason { Admitted, NoInput, Identity, Protected, Stance, NoProducer, Output, Hook, Count };
inline constexpr std::array names{"matcher","host input unavailable","binding or root unavailable","signed action or reaction",
                                  "posture differs","no feed for this draw","stock output unconfirmed","producer unavailable"};
struct Draw {
    Id frame{},id{},scope{},peer{},spawner{};
    unsigned generation{},occurrence{};
    Reason reason{Reason::NoProducer};
    Step step{Step::Count};
    bool matched{},moving{},measured{},timingUnknown{};
    float error{};
    Gait gait{};
    unsigned long long epoch{},sequence{};
    std::uint32_t captured{};
    Id motionSet{},posture{},expectedClip{};
    float expectedPhase{};
};
}
