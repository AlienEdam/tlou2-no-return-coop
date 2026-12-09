#pragma once
#include <cstdint>
#include "enemy_wound_fiber.hpp"
#include "gunshot_trace.hpp"

namespace standalone::enemy_wound_surface {
struct Source {
    std::uintptr_t shooter{},victim{};
    std::uint64_t weapon{},material{};
    std::uint8_t effectClass{},noMesh{};
    bool peer{};
    std::uint64_t trace{},pellet{};
    unsigned parentOrdinal{};
};
// Retail can run another attack on a second fiber of the same thread.
inline enemy_wound_fiber::Slot<const Source> sourceSlot;
inline const Source* Current(){return sourceSlot.Get();}
inline const Source* Exchange(const Source* p){return sourceSlot.Set(p);}
class OwnerScope {
    Source source_{};
    const Source* previous_{};
public:
    OwnerScope(std::uintptr_t shooter,std::uintptr_t victim,std::uint64_t weapon,bool remote=false,std::uint64_t trace=0):
        source_{shooter,victim,weapon,0,0,0,remote,remote?0:(trace?trace:gunshot_trace::Token(shooter,victim,weapon))},
        previous_(Exchange(shooter&&victim&&weapon?&source_:nullptr)){}
    OwnerScope(const OwnerScope&)=delete;
    ~OwnerScope(){Exchange(previous_);}
};
class PeerScope {
    Source source_{};
    const Source* previous_{};
public:
    explicit PeerScope(std::uintptr_t victim):source_{0,victim,0,0,0,0,true},previous_(Exchange(victim?&source_:nullptr)){}
    PeerScope(const PeerScope&)=delete;
    ~PeerScope(){Exchange(previous_);}
};
} // namespace standalone::enemy_wound_surface
