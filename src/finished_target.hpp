#pragma once
#include "guest_hit_owners.hpp"
#include "lib/run-join/encounter-join/enemy_core.hpp"
#include <array>
#include <mutex>

namespace standalone::finished_target {
using Id=std::uint64_t;
using guest_combat::Actor;
enum class Seat { None, Physical, Partner };

// A terminal action can outlive both its signed END and the controller that
// started it. Keep its owner until this roster life or native handle changes.
struct Finish {
    Id scope{};
    nr_enemy::Key key{};
    Id peer{},slot{};
    unsigned generation{};
    Seat owner{};
    bool Matches(Id version,const nr_enemy::View& v,const Actor& actor)const{
        return scope&&scope==version&&key==v.key&&key.id==actor.id&&(!v.peerId||peer==v.peerId)&&
            !v.friendly&&slot==actor.handle.slot&&generation==actor.handle.generation;
    }
};
class Ledger {
    std::mutex mutex_;
    std::array<Finish,encounter_join::MaxEnemies> rows_{};
public:
    Seat Observe(Id scope,const nr_enemy::View& v,const Actor& actor,Seat proof=Seat::None){
        if(!scope||!v.key||v.slot>=rows_.size()||v.key.id!=actor.id||!actor.handle.slot||
           !actor.handle.generation||v.friendly)return Seat::None;
        std::lock_guard guard(mutex_);
        auto& row=rows_[v.slot];
        if(row.Matches(scope,v,actor))return row.owner;
        if(proof==Seat::None||!v.paired||!v.peerId)return Seat::None;
        row={scope,v.key,v.peerId,actor.handle.slot,actor.handle.generation,proof};
        return proof;
    }
    Finish Read(unsigned slot){
        std::lock_guard guard(mutex_);
        return slot<rows_.size()?rows_[slot]:Finish{};
    }
};
inline Ledger ledger;
}
