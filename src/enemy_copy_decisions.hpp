#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <ostream>

namespace standalone::enemy_puppet {
enum class Site : unsigned { Setter, Navigation, Presenter, Recovery, Count };
enum class Decision : unsigned {
    LocalStock, LocalCorrection, Follow, Hold, Spatial, Signed, Controller, Unknown, Binding,
    Life, Parent, Rig, BusyHold, Changed, Delegated, Reaction, Stun, Ragdoll, PhysicsUnreadable, Count
};
inline constexpr const char* Sites[]{"setter","navigation","presenter","recovery"};
inline constexpr const char* Names[]{"local stock","local bounded correction","puppet host stream","puppet hold displayed",
    "signed spatial landing","signed action","native action","unknown owner","binding or route unavailable",
    "dead or unreadable life","parented or unreadable space","missing displayed rig","puppet hold while history busy","changed before write",
    "ordinary root delegated to puppet","native hit reaction","signed host stun","physics-driven ragdoll","unreadable ragdoll state"};
inline bool Driven(Decision d){return d==Decision::Follow||d==Decision::Hold||d==Decision::Spatial||d==Decision::BusyHold;}

class Counts {
    struct Counter {std::uint64_t scope{},frame{};std::atomic<std::uint64_t> total{};};
    std::array<std::array<Counter,static_cast<unsigned>(Decision::Count)>,static_cast<unsigned>(Site::Count)> counters{};
    std::mutex lock;
public:
    void Note(Site site,Decision reason,std::uint64_t scope,std::uint64_t frame){
        if(!scope||!frame)return;
        auto& entry=counters[static_cast<unsigned>(site)][static_cast<unsigned>(reason)];
        std::lock_guard guard(lock);
        if(scope==entry.scope&&frame<=entry.frame)return;
        entry.scope=scope;entry.frame=frame;++entry.total;
    }
    void Write(std::ostream& out)const{
        out<<'{';
        for(unsigned site=0;site<counters.size();++site){
            if(site)out<<',';
            out<<'"'<<Sites[site]<<"\":{";
            for(unsigned reason=0;reason<counters[site].size();++reason){
                if(reason)out<<',';
                out<<'"'<<Names[reason]<<"\":"<<counters[site][reason].total.load();
            }
            out<<'}';
        }
        out<<'}';
    }
};
}
