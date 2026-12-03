#pragma once
// r39: human enemies on the Method6 state stream (root + motion-match input + mode), the stage-A path infected use since r9.
// Before r39 every Method6 gate tested the infected actor vtable only, so humans never had a stream mapping: P2's copies
// were walked after P1's position with npc-move-to (the rejected walk-follow) and overwritten with P1's full skeleton frames
// (pose_sync, dev10), the path the user wants removed. r39 maps humans by the enemy book (spawner, occurrence, local id)
// without an appearance match, sends their root and producer input in the same NEST datagrams, drives the copy's root on
// its own native moves and feeds its own motion matcher (no bone writes). Their state-layer requests are only counted
// (observe-only, for a later action stage); nothing a human copy asks for is refused or replayed.
//
// Static research 2026-11-19 (tlou-ii.exe, offline): the type registry names "Human" (SID 0x94e6e728cc40f9ba, parent "Npc",
// creator 0x596510 -> ctor 0x595bd0, object 0x7780 bytes) and "Infected" (SID 0x9ac5fba6ad7337b9, creator 0x59e9c0 -> ctor
// 0x59a2a0, 0x8b00 bytes) as separate Npc subclasses. 0x595bd0 writes vtable 0x2b9c020 (811 slots), 0x59a2a0 writes
// 0x2b9e658 (845 slots, the project's "RunnerVtable"). 81 of the first 811 slots differ; both share the mover stub
// (+0x240 = 0x309810, the r7 location hook), the off-guard test (+0x1740 = 0x4d27c0) and the melee getter (+0xe90 =
// 0x4d1c90). The producer the stream hooks (0x615e10) belongs to the data-selected type "AiLocomotionInterface" (SID
// 0xec9ee8ef7ecc9c65, creator 0x6129d0 -> vtable 0x2bc1860); that humans use it is inferred, the r39 counters prove it.
#include <array>
#include <atomic>
#include <cstdint>
#include <string>
#include <windows.h>

namespace nr_enemy::segmented::human {
inline constexpr std::uintptr_t VtableRva=0x2b9c020,InfectedVtableRva=0x2b9e658;
inline constexpr std::uintptr_t MoverSlot=0x240,MoverStubRva=0x309810,OffGuardSlot=0x1740,OffGuardRva=0x4d27c0;
// The game's Pirate class derives from Human. Both militia and Seraphite NPCs in the
// archived solo encounters used this concrete class. The layout is verified once at startup.
inline constexpr std::uintptr_t PirateVtableRva=0x2badd30, PirateFirstSlotRva=0x5a9db0;
template<class Read> bool PirateLayout(std::uintptr_t game,Read&& read){
    std::uintptr_t first{},mover{},offGuard{};
    return game && read(game+PirateVtableRva,first) && first==game+PirateFirstSlotRva
        && read(game+PirateVtableRva+MoverSlot,mover) && mover==game+MoverStubRva
        && read(game+PirateVtableRva+OffGuardSlot,offGuard) && offGuard==game+OffGuardRva;
}
// npc-get-ground-projected-locator resolves its NPC and copies vtable+0x5b8's
// world point into the locator. Both human classes use this read-only getter.
inline constexpr std::uintptr_t GroundSlot=0x5b8,GroundGetter=0x47eaa0,GroundPointOffset=0x1c80;
template<class Read> bool GroundAccessor(std::uintptr_t game,std::uintptr_t vtableRva,Read&& read){
    constexpr std::array<std::uint8_t,16> getter{0xc5,0xf8,0x10,0x81,0x80,0x1c,0,0,0xc5,0xf8,0x11,0x02,0x48,0x8b,0xc2,0xc3};
    std::uintptr_t fn{};std::array<std::uint8_t,16> code{};
    return game&&read(game+vtableRva+GroundSlot,fn)&&fn==game+GroundGetter&&read(fn,code)&&code==getter;
}
template<class Read> bool GroundLayout(std::uintptr_t game,Read&& read){
    std::uintptr_t pirate{};
    return GroundAccessor(game,VtableRva,read)&&read(game+PirateVtableRva+GroundSlot,pirate)&&pirate==game+GroundGetter;
}
struct Identity {
    std::uint64_t id{};
    std::uintptr_t actor{};
    std::uint32_t generation{};
    explicit operator bool()const{return id && actor && generation;}
    bool operator==(const Identity&)const=default;
};
template<class Read> Identity Identify(std::uintptr_t game,std::uintptr_t actor,bool pirates,Read&& read){
    std::uintptr_t vt{}; unsigned char flags{}; Identity result{};
    if(!game || !actor || !read(actor,vt) || (vt!=game+VtableRva && (!pirates || vt!=game+PirateVtableRva)))return {};
    if(!read(actor+0xc,flags) || (flags&1) || !read(actor+0x94,result.generation) || !result.generation
        || !read(actor+0xc0,result.id) || !result.id)return {};
    result.actor=actor;
    return result;
}
// The human vtable is only trusted when it still has the layout the static research found (a different game build fails
// here and humans stay on the r38 path). read(address, value&) -> bool.
template<class Read> bool VtableLooksRight(std::uintptr_t game,Read&& read){
    std::uintptr_t human0{},infected0{},mover{},offGuard{};
    return game&&read(game+VtableRva,human0)&&read(game+InfectedVtableRva,infected0)&&human0&&infected0&&human0!=infected0
        &&read(game+VtableRva+MoverSlot,mover)&&mover==game+MoverStubRva
        &&read(game+VtableRva+OffGuardSlot,offGuard)&&offGuard==game+OffGuardRva;
}
// Evidence from the book, mover and producer. Only a current enemy-book pair can consume it.
class Registry {
    struct Seen {Identity who{};std::uint64_t at{};};
    std::array<Seen,48> seen_{};SRWLOCK lock_=SRWLOCK_INIT;
public:
    static constexpr std::uint64_t KeepMs=10000;
    std::atomic<std::uint64_t> notes{},inserted{},busy{};
    void Note(Identity who,std::uint64_t now){
        if(!who)return;++notes;
        if(!TryAcquireSRWLockExclusive(&lock_)){++busy;return;}
        Seen* slot=nullptr;Seen* empty=nullptr;Seen* oldest=&seen_[0];
        for(auto& s:seen_){if(s.who.id==who.id){slot=&s;break;}if(!s.who&&!empty)empty=&s;if(s.at<oldest->at)oldest=&s;}
        if(!slot)slot=empty?empty:oldest;
        if(!slot->who || now>=slot->at){if(slot->who!=who)++inserted;*slot={who,now};}
        ReleaseSRWLockExclusive(&lock_);
    }
    Identity Known(std::uint64_t id,std::uint64_t now){
        Identity who{};if(!id)return who;AcquireSRWLockShared(&lock_);
        for(const auto& s:seen_)if(s.who.id==id){if(now>=s.at&&now-s.at<=KeepMs)who=s.who;break;}
        ReleaseSRWLockShared(&lock_);return who;
    }
};
// Counters for the status JSON (method6.humans). Host: roots/inputs sampled. Client: what drove each copy.
struct Counters {
    std::atomic<std::uint64_t> mappings{},hostRoots{},hostInputs{},injected{},injectNoState{},injectStale{},unmapped{},
        overrides{},overrideFailed{},stale{},synth{},requests{},requestsBusy{},ensured{};
    std::atomic<unsigned> mapped{};
    std::string Json()const{
        const auto n=[](const std::atomic<std::uint64_t>& v){return std::to_string(v.load());};
        return "\"mapped\":"+std::to_string(mapped.load())+",\"mappings\":"+n(mappings)+",\"hostRoots\":"+n(hostRoots)+",\"hostInputs\":"+n(hostInputs)
            +",\"injected\":"+n(injected)+",\"injectNoState\":"+n(injectNoState)+",\"injectStale\":"+n(injectStale)+",\"unmapped\":"+n(unmapped)
            +",\"overrides\":"+n(overrides)+",\"overrideFailed\":"+n(overrideFailed)+",\"stale\":"+n(stale)+",\"synth\":"+n(synth)
            +",\"requests\":"+n(requests)+",\"requestsBusy\":"+n(requestsBusy)+",\"ensured\":"+n(ensured);
    }
};
}
