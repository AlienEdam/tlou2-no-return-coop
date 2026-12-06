#pragma once
#include <cstdint>

namespace standalone::enemy_wound_surface {
struct Source {
    std::uintptr_t shooter{},victim{};
    std::uint64_t weapon{},material{};
    std::uint8_t effectClass{},noMesh{};
    bool peer{};
};
inline thread_local const Source* active{};
class OwnerScope {
    Source source_{};
    const Source* previous_{};
public:
    OwnerScope(std::uintptr_t shooter,std::uintptr_t victim,std::uint64_t weapon):
        source_{shooter,victim,weapon},previous_(active){active=shooter&&victim&&weapon?&source_:nullptr;}
    OwnerScope(const OwnerScope&)=delete;
    ~OwnerScope(){active=previous_;}
};
class PeerScope {
    Source source_{};
    const Source* previous_{};
public:
    explicit PeerScope(std::uintptr_t victim):source_{0,victim,0,0,0,0,true},previous_(active){active=victim?&source_:nullptr;}
    PeerScope(const PeerScope&)=delete;
    ~PeerScope(){active=previous_;}
};
} // namespace standalone::enemy_wound_surface
