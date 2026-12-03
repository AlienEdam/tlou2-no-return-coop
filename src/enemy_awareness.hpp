#pragma once
#include <array>
#include <cstdint>

namespace standalone::enemy_awareness {
using Time=std::uint64_t;
inline constexpr std::uint8_t Unknown=255;
struct Sight {
    // Host order stays stable on the wire. A player's physical body is seat zero on its own PC.
    std::array<std::uint8_t,2> player{Unknown,Unknown};
    std::uint8_t target{Unknown};
    bool operator==(const Sight&)const=default;
    bool Valid()const{
        return (target<2||target==Unknown)&&(player[0]<=4||player[0]==Unknown)&&(player[1]<=4||player[1]==Unknown);
    }
    bool Known()const{return player[0]!=Unknown||player[1]!=Unknown;}
};
inline unsigned LocalSeat(bool host,unsigned player){return host?player:1-player;}
inline unsigned Strength(unsigned level){
    constexpr std::array<unsigned,5> rank{0,1,4,3,2};
    return level<rank.size()?rank[level]:0;
}
struct Changes {unsigned raises{},calms{};};
class Reconcile {
    Time origin_{},expires_{},last_{},lastRaise_{};
    std::array<Time,2> strongerSince_{};
public:
    Changes Plan(Time origin,Time expires,Time now,const Sight& owner,const Sight& copy){
        Changes action{};
        if(!origin||!now||now>=expires||!owner.Valid()||!copy.Valid()||!owner.Known()){
            *this={};return action;
        }
        if(origin_!=origin||now<last_||now>=expires_){*this={};origin_=origin;}
        expires_=expires;last_=now;
        // The guest's physical player is evaluated first. Both players share
        // this enemy's alert cadence, and each has its own continuous calm timer.
        for(const unsigned player:{1u,0u}){
            const auto desired=owner.player[player],seen=copy.player[player];
            if(desired==Unknown||seen==Unknown){strongerSince_[player]=0;continue;}
            const auto wanted=Strength(desired),actual=Strength(seen);
            if(actual>wanted){
                auto& since=strongerSince_[player];
                if(since&&now-since>1000){action.calms|=1u<<player;since=now;}
                else if(!since)since=now;
            }else{
                strongerSince_[player]=0;
                if(actual<wanted&&desired>=2&&(!lastRaise_||now-lastRaise_>300)){
                    action.raises|=1u<<player;lastRaise_=now;
                }
            }
        }
        return action;
    }
};
}
