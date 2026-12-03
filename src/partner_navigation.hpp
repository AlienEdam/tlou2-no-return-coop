#pragma once
#include "native-join-run/native_memory.hpp"
#include <atomic>
#include <mutex>

namespace standalone::navigation {
namespace mem=native_join::native;
using Handle=mem::Handle;
using Update=void(__fastcall*)(std::uintptr_t);
inline Update originalBuddy{},originalPlayer{};
inline std::atomic<std::uint64_t> buddySkipped{},playerSkipped{},partnerMoves{},cachesDropped{};
// Retail player fields. The constructor zeroes both. Each post-path update
// releases its previous cache and stores a new one. Actor teardown releases
// and clears both.
inline constexpr std::uintptr_t buddyCache=0x1f40,playerCache=0x1f20;

struct Lifetime {
    std::uintptr_t actor{};
    Handle handle{};
    bool operator==(const Lifetime&) const = default;
};
inline std::mutex lock;
inline Lifetime constructing{};
// A level can start the next actor while a worker finishes the previous actor.
inline Lifetime current{},previous{};
inline Handle Self(std::uintptr_t actor) {
    Handle h{};
    if(!mem::Read(actor+0x80,h.slot)||!mem::Read(actor+0x94,h.generation))return {};
    return h;
}
inline void RememberLocked(Lifetime life) {
    if(life.actor&&life.handle.slot&&life.handle.generation&&current.handle!=life.handle&&previous.handle!=life.handle){
        previous=current;current=life;
    }
}
inline void BeginConstruction(std::uintptr_t actor) {
    std::lock_guard guard(lock);
    constructing={actor,{}};
}
inline void ConfirmName(std::uintptr_t actor) {
    std::lock_guard guard(lock);
    if(constructing.actor==actor){
        constructing.handle=Self(actor);
        RememberLocked(constructing);
    }
}
inline void EndConstruction(std::uintptr_t actor,Handle h) {
    std::lock_guard guard(lock);
    RememberLocked({actor,h});
    constructing={};
}
inline bool IsPartner(std::uintptr_t actor) {
    if(!actor)return false;
    const auto self=Self(actor);
    std::lock_guard guard(lock);
    const bool building=actor==constructing.actor;
    // The engine moves live processes in memory and keeps their handle.
    // R4 compared addresses here and missed the moved partner in the encounter.
    const bool recorded=self.slot&&self.generation&&(self==current.handle||self==previous.handle);
    if(!building&&!recorded)return false;
    Handle primary{};
    if(!mem::Read(mem::game+0x41227b0,primary))return false;
    primary.reserved=0;
    if(primary.slot&&(self==primary||mem::Resolve(primary)==actor))return false;
    // Only our seat-one constructor can publish this address. It may be
    // scheduled before the spawn call returns the completed process handle.
    if(building && (!constructing.handle.generation||self==constructing.handle))return true;
    // Seat one was verified when this lifetime was recorded. Its seat index
    // and registry entry can disappear before the last worker finishes.
    if(!recorded)return false;
    auto& life=self==current.handle?current:previous;
    if(life.actor!=actor){life.actor=actor;partnerMoves.fetch_add(1,std::memory_order_relaxed);}
    return true;
}
// A skipped partner must not keep a cache pointer. Neither its next update
// nor retail teardown may free one from an earlier level heap.
inline void DropCache(std::uintptr_t actor,std::uintptr_t field) {
    std::uintptr_t cache{};
    if(mem::Read(actor+field,cache)&&cache&&mem::Write(actor+field,std::uintptr_t{}))
        cachesDropped.fetch_add(1,std::memory_order_relaxed);
}
inline void Dispatch(std::uintptr_t actor,Update original,std::atomic<std::uint64_t>& skipped,std::uintptr_t field) {
    const auto error=GetLastError();
    const bool skip=IsPartner(actor);
    if(skip)DropCache(actor,field);
    SetLastError(error);
    if(skip)skipped.fetch_add(1,std::memory_order_relaxed);
    else original(actor);
}
inline void __fastcall UpdateBuddy(std::uintptr_t actor) {
    Dispatch(actor,originalBuddy,buddySkipped,buddyCache);
}
inline void __fastcall UpdatePlayer(std::uintptr_t actor) {
    Dispatch(actor,originalPlayer,playerSkipped,playerCache);
}
}
