#pragma once
#include "hit_types.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <Windows.h>

// Which player is fighting an enemy with melee. The first player in keeps the
// fight even after the other one opens a pair of their own on their screen.
// Each PC can only estimate the other's start, so while both players swing the
// host decides and tells the guest. Until then the guest leaves it to the host.
namespace standalone::fight_owner {
using Id=std::uint64_t;
enum class Player : unsigned char { None, Host, Guest };
struct Fight {
    Player owner{};
    bool finishing{};
    Id move{};
    bool operator==(const Fight&)const=default;
};
struct Decision {hits::Target target{};bool ownerHost{};Id through{};};
using Decisions=std::array<Decision,8>;
inline constexpr Id LinkMs=500;     // The gap between two moves of one combo.
inline constexpr Id SilenceMs=3000,FinishMs=5000; // A lost END cannot protect forever.
inline constexpr Id DecisionMs=500; // The host repeats a decision every 40 ms.
class Book {
    struct Seat {
        Id episode{},started{},seen{},ended{},move{};
        bool finishing{};
        bool Live(Id now)const{
            return episode&&(ended?now<ended||now-ended<LinkMs:now<seen||now-seen<(finishing?FinishMs:SilenceMs));
        }
    };
    struct Row {hits::Target target{};std::array<Seat,2> seats{};Id generation{},decided{};bool decidedHost{};};
    SRWLOCK lock_=SRWLOCK_INIT;
    std::array<Row,32> rows_{};
    Id scope_{},wire_{};
    struct Guard {
        SRWLOCK& lock;
        explicit Guard(SRWLOCK& l)noexcept:lock(l){AcquireSRWLockExclusive(&lock);}
        ~Guard(){ReleaseSRWLockExclusive(&lock);}
        Guard(const Guard&)=delete;Guard& operator=(const Guard&)=delete;
    };
    void Enter(Id scope){if(scope_!=scope){rows_={};scope_=scope;wire_=0;}}
    static bool Live(const Row& r,Id now){return r.seats[0].Live(now)||r.seats[1].Live(now);}
public:
    // at is the start on this PC's clock. now decides which rows are still live.
    void Stage(Id scope,const hits::Target& target,bool host,Id episode,bool finishing,bool ended,Id at,Id now,Id move=0){
        if(!scope||!target||!episode)return;
        const Guard guard(lock_);
        Enter(scope);
        Row* row=nullptr;Row* spare=nullptr;
        for(auto& r:rows_){
            if(r.target==target){row=&r;break;}
            if(!spare&&(!r.target||!Live(r,now)))spare=&r;
        }
        if(row&&!Live(*row,at)&&!Live(*row,now)){*row={};row->target=target;}
        if(!row&&!ended&&spare){*spare={};spare->target=target;row=spare;}
        if(!row)return;
        auto& s=row->seats[host?0:1];
        if(ended){
            if(s.episode==episode&&!s.ended)s.ended=(std::max)(at,s.started);
        }else if(episode>=s.episode||!s.Live(now)){
            if(!s.Live(at)){
                s={0,at};
                // The guest came back after a pause. The host's own move can
                // still arrive after the decision that already counts it.
                if(!host)row->decided=0;
            }
            if(s.episode!=episode){s.episode=episode;s.finishing=false;}
            s.seen=(std::max)(s.seen,at);s.ended=0;s.finishing=s.finishing||finishing;s.move=move;
        }
    }
    // A game can reuse an enemy number. The first query binds the living body.
    Fight Find(Id scope,bool host,Id local,Id now,Id generation=0){
        if(!scope||!local)return {};
        const Guard guard(lock_);
        if(scope_!=scope)return {};
        for(auto& r:rows_)if(r.target&&(host?r.target.hostId:r.target.guestId)==local&&Live(r,now)){
            if(generation){
                if(!r.generation)r.generation=generation;
                if(r.generation!=generation){r={};return {};}
            }
            const auto& a=r.seats[0];const auto& b=r.seats[1];
            bool first=a.Live(now);
            if(first&&b.Live(now))first=host?a.started<=b.started:now>=r.decided||r.decidedHost;
            const auto& s=first?a:b;
            return {first?Player::Host:Player::Guest,s.finishing&&!s.ended,s.ended?0:s.move};
        }
        return {};
    }
    // Host only. A fight with one player needs no decision.
    Decisions Contested(Id scope,Id now){
        Decisions result{};
        const Guard guard(lock_);
        if(scope&&scope_==scope){
            unsigned n=0;
            for(const auto& r:rows_)if(n<result.size()&&r.target&&r.seats[0].Live(now)&&r.seats[1].Live(now))
                result[n++]={r.target,r.seats[0].started<=r.seats[1].started,now+DecisionMs};
        }
        return result;
    }
    void Receive(Id scope,Id sequence,const Decisions& rows){
        if(!scope||!sequence)return;
        const Guard guard(lock_);
        if(scope_!=scope||sequence<=wire_)return;
        wire_=sequence;
        // Each packet lists every open decision. A missing one is over.
        for(auto& r:rows_){
            r.decided=0;
            for(const auto& d:rows)if(d.target&&d.target==r.target){r.decided=d.through;r.decidedHost=d.ownerHost;}
        }
    }
};
inline Book book;
inline std::atomic<bool> localHost{};
}
