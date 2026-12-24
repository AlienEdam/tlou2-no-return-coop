#pragma once
#include "lib/run-join/encounter-start/start_core.hpp"
#include <array>
#include <atomic>
#include <mutex>

namespace standalone::infected_archetype {
using Id=std::uint64_t;
using encounter_start::Sid;
// The motion journal reserves 7 for humans. A Super Stalker shares the
// infected root path only. It must never pass the ordinary Stalker tests.
enum class Kind : unsigned {Unknown,Runner,Stalker,Clicker,Shambler,Bloater,SuperStalker,Ambiguous=8};
constexpr Kind FromActor(Id archetype){
    if(archetype==Sid("infected-shambler-wave-manager"))return Kind::Shambler;
    constexpr std::array ids{Sid("infected-runner"),Sid("infected-stalker"),Sid("infected-clicker"),Sid("infected-shambler"),Sid("infected-bloater")};
    for(unsigned i=0;i<ids.size();++i)if(ids[i]==archetype)return static_cast<Kind>(i+1);
    return Kind::Unknown;
}
// Recipes are learned from actual births in this room. A mixed recipe cannot
// provide archetype proof for an old message that carries only the recipe ID.
class Registry {
    struct Entry{std::atomic<Id> epoch{},recipe{};std::atomic<Kind> kind{};};
    std::array<Entry,256> entries{};std::mutex writes;std::atomic<Id> current{};
public:
    void Begin(Id version){std::lock_guard g(writes);current=version;}
    Kind Find(Id recipe)const{
        const Id scope=current.load();if(!recipe||!scope)return Kind::Unknown;
        for(unsigned i=0;i<entries.size();++i){
            const auto& e=entries[(recipe+i)%entries.size()];
            if(e.epoch.load()!=scope)return Kind::Unknown;
            if(e.recipe.load()==recipe){const auto k=e.kind.load();return current.load()==scope?k:Kind::Unknown;}
        }
        return Kind::Unknown;
    }
    void Observe(Id scope,Id recipe,Id archetype,bool namedSuperStalker=false,Kind verified=Kind::Unknown){
        if(!scope||!recipe||!archetype)return;
        const auto kind=verified!=Kind::Unknown?verified:namedSuperStalker?Kind::SuperStalker:FromActor(archetype);
        if(current.load()==scope){const auto known=Find(recipe);if(known==Kind::Ambiguous||(known==kind&&kind!=Kind::Unknown))return;}
        std::lock_guard g(writes);if(current.load()!=scope)return;
        for(unsigned i=0;i<entries.size();++i){
            auto& e=entries[(recipe+i)%entries.size()];
            if(e.epoch.load()!=scope){e.recipe=recipe;e.kind=kind;e.epoch=scope;return;}
            if(e.recipe.load()==recipe){if(e.kind.load()!=kind)e.kind=Kind::Ambiguous;return;}
        }
    }
};
inline Registry registry;
constexpr bool OrdinaryRoot(Kind kind){return kind>=Kind::Runner&&kind<=Kind::SuperStalker;}
inline bool Runner(Id s){return registry.Find(s)==Kind::Runner;}
inline bool Stalker(Id s){return registry.Find(s)==Kind::Stalker;}
inline bool Clicker(Id s){return registry.Find(s)==Kind::Clicker;}
}
