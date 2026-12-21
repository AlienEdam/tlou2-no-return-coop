#pragma once
#include "combat_observation.hpp"
#include "wound_decisions.hpp"
#include "lib/run-join/encounter-join/enemy_core.hpp"
#include <array>
#include <atomic>
#include <cstdint>

namespace standalone::thrown_stun {
using Id=std::uint64_t;
struct Life {
    Id scope{},actor{},id{};
    unsigned generation{};
    Id handle{};
    bool operator==(const Life&)const=default;
};

// The script thread publishes the stock reaction it just observed. The animation
// and root workers may straddle that script tick, but never keep an old grant.
class GuestFrames {
    struct Slot {
        std::atomic<Id> version{},scope{},actor{},id{},frame{},previous{},handle{};
        std::atomic<unsigned> generation{};
    };
    std::array<Slot,encounter_join::MaxEnemies> slots_{};
    std::array<std::atomic<Id>,64> recent_{};
    static bool Fresh(Id sample,Id frame){return sample&&frame>=sample&&frame-sample<=1;}
public:
    // The wound ledger serializes writers to its own table. Invalidate both
    // samples together, including a worker reading across the cancellation.
    void Clear(unsigned slot){
        if(slot>=slots_.size())return;
        auto& row=slots_[slot];
        if(!row.frame)return;
        ++row.version;
        row.frame=0;row.previous=0;
        ++row.version;
    }
    void Observe(unsigned slot,Life life,Id frame){
        if(slot>=slots_.size()||!life.scope||!life.actor||!life.id||!life.generation||!frame)return;
        auto& row=slots_[slot];
        if(row.scope!=life.scope||row.actor!=life.actor||row.handle!=life.handle||row.id!=life.id||row.generation!=life.generation){
            ++row.version;
            row.frame=0;row.previous=0;row.scope=life.scope;row.actor=life.actor;row.handle=life.handle;row.id=life.id;row.generation=life.generation;
            ++row.version;
        }
        const auto before=row.frame.load();
        if(before!=frame){row.previous=before;row.frame=frame;}
        recent_[life.id%recent_.size()]=frame;
    }
    bool Holds(Life life,Id frame)const{
        // This hint only skips empty buckets. A collision still needs the exact life.
        const auto latest=recent_[life.id%recent_.size()].load(std::memory_order_relaxed);
        if(!latest||(frame>latest&&frame-latest>1))return false;
        for(const auto& row:slots_){
            if(row.id.load(std::memory_order_relaxed)!=life.id)continue;
            const auto version=row.version.load();
            if(!(version&1)&&(Fresh(row.frame.load(),frame)||Fresh(row.previous.load(),frame))&&row.scope==life.scope&&
               (row.actor==life.actor||(life.handle&&row.handle==life.handle))&&
               row.id==life.id&&row.generation==life.generation&&row.version==version)return true;
        }
        return false;
    }
};
struct GuestReactions : GuestFrames {
    GuestFrames knees;
    bool Holds(Life life,Id frame)const{
        const bool held=GuestFrames::Holds(life,frame)||knees.Holds(life,frame);
        obs::Job(life.scope,life.actor,life.id,life.generation,life.handle,frame,held);
        wd::Job(life.scope,life.actor,life.id,life.generation,life.handle,frame,held);
        return held;
    }
};
inline GuestReactions guest;
}
