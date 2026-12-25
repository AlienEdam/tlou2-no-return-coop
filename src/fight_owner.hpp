#pragma once
#include "hit_types.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <Windows.h>

// Which player is fighting an enemy with melee. Both PCs feed the same signed
// stages with their start times, so the first player in keeps the fight even
// after the other one opens a pair of their own on their screen.
namespace standalone::fight_owner {
using Id=std::uint64_t;
enum class Player : unsigned char { None, Host, Guest };
struct Fight {
    Player owner{};
    bool finishing{};
    bool operator==(const Fight&)const=default;
};
inline constexpr Id LinkMs=500;     // The gap between two moves of one combo.
inline constexpr Id SilenceMs=3000; // A lost END cannot keep an enemy protected.
class Book {
    struct Seat {
        Id episode{},started{},seen{},ended{};
        bool finishing{};
        bool Live(Id now)const{
            return episode&&(ended?now<ended||now-ended<LinkMs:now<seen||now-seen<SilenceMs);
        }
    };
    struct Row {hits::Target target{};std::array<Seat,2> seats{};};
    mutable SRWLOCK lock_=SRWLOCK_INIT;
    std::array<Row,32> rows_{};
    Id scope_{};
    static bool Live(const Row& r,Id now){return r.seats[0].Live(now)||r.seats[1].Live(now);}
public:
    // at is the start on this PC's clock. now decides which rows are still live.
    void Stage(Id scope,const hits::Target& target,bool host,Id episode,bool finishing,bool ended,Id at,Id now){
        if(!scope||!target||!episode)return;
        AcquireSRWLockExclusive(&lock_);
        if(scope_!=scope){rows_={};scope_=scope;}
        Row* row=nullptr;Row* spare=nullptr;
        for(auto& r:rows_){
            if(r.target==target){row=&r;break;}
            if(!spare&&(!r.target||!Live(r,now)))spare=&r;
        }
        if(!row&&!ended&&spare){*spare={};spare->target=target;row=spare;}
        if(row){
            auto& s=row->seats[host?0:1];
            if(ended){
                if(s.episode==episode&&!s.ended)s.ended=(std::max)(at,s.started);
            }else if(episode>=s.episode||!s.Live(now)){
                const bool linked=s.Live(at);
                if(!linked)s={0,at};
                if(s.episode!=episode){s.episode=episode;s.finishing=false;}
                s.seen=(std::max)(s.seen,at);s.ended=0;s.finishing=s.finishing||finishing;
            }
        }
        ReleaseSRWLockExclusive(&lock_);
    }
    // Health callbacks run on several threads. Hold the lock for the scan only.
    Fight Find(Id scope,bool host,Id local,Id now)const{
        Fight result{};
        if(!scope||!local)return result;
        AcquireSRWLockShared(&lock_);
        if(scope_==scope)for(const auto& r:rows_)if((host?r.target.hostId:r.target.guestId)==local&&Live(r,now)){
            const auto& a=r.seats[0];const auto& b=r.seats[1];
            const bool first=a.Live(now)&&(!b.Live(now)||a.started<=b.started);
            const auto& s=first?a:b;
            result={first?Player::Host:Player::Guest,s.finishing&&!s.ended};
            break;
        }
        ReleaseSRWLockShared(&lock_);
        return result;
    }
};
inline Book book;
inline std::atomic<bool> localHost{};
}
