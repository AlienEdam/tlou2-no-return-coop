#pragma once
#include "../src/knowledge_slot.hpp"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace knowledge_slot_tests {
using standalone::knowledge_slot::Address;
using standalone::knowledge_slot::Decline;
using standalone::knowledge_slot::Pool;

inline constexpr Address Entity = 17, Constructed = 19;
struct Slot { Address table; std::array<Address,8> fields; Address machine; };
static_assert(offsetof(Slot,machine)==0x48);
using Slots = std::array<Slot,130>;
using Words = std::array<Address,3>;
struct Owned {
    Slots slots{};
    Words words{};
    Pool header{};
    Owned(unsigned capacity) {
        for (auto& s : slots) { s.table = Entity; s.machine = Constructed; }
        header.storage = reinterpret_cast<Address>(slots.data());
        header.occupied = reinterpret_cast<Address>(words.data());
        header.capacity = header.bitCount = capacity;
        header.wordCount = (capacity + 63) / 64;
        header.stride = sizeof(Slot);
    }
    void SetUsed(unsigned i) { words[i/64] |= Address{1} << (i%64); }
};
inline void Check(bool ok, const char* name) {
    if (!ok) { std::fprintf(stderr,"FAIL %s\n",name); std::exit(1); }
}
inline bool Read(Address at, auto& value) {
    std::memcpy(&value,reinterpret_cast<const void*>(at),sizeof(value));
    return true;
}

inline void Run() {
    constexpr Address expectedCaller=0x1234;
    Owned mixed(130);
    mixed.SetUsed(0);
    mixed.slots[1].machine=0;
    // A concurrent claim or newly constructed member wins the second read.
    const auto slot=reinterpret_cast<Address>(&mixed.slots[1]);
    for (auto changed : {slot,slot+0x48,mixed.header.occupied}) {
        unsigned reads=0;
        auto changingRead=[&](Address at,auto& value) {
            Read(at,value);
            if constexpr(sizeof(value)==sizeof(Address)) {
                if (at==changed && ++reads==2) value^=1;
            }
            return true;
        };
        Check(!Decline(reinterpret_cast<Address>(&mixed.header),expectedCaller,expectedCaller,
            Entity,changingRead),"changed candidate passes through");
    }
    Owned moved(65);
    moved.words[0] = UINTPTR_MAX;
    moved.slots[64].machine = 0;
    unsigned firstWordReads = 0;
    auto earlierSlotFreed = [&](Address at,auto& value) {
        Read(at,value);
        if constexpr(sizeof(value)==sizeof(Address)) {
            if (at==moved.header.occupied && ++firstWordReads==2) value &= ~Address{1};
        }
        return true;
    };
    Check(!Decline(reinterpret_cast<Address>(&moved.header),expectedCaller,expectedCaller,
        Entity,earlierSlotFreed),"new earlier free slot wins");
    for (auto missing : {slot,slot+0x48,mixed.header.occupied,reinterpret_cast<Address>(&mixed.header)}) {
        auto unreadable=[&](Address at,auto& value){return at!=missing && Read(at,value);};
        Check(!Decline(reinterpret_cast<Address>(&mixed.header),expectedCaller,expectedCaller,
            Entity,unreadable),"unknown reads preserve stock");
    }
    std::puts("PASS NPC knowledge slot selection rechecks the pool and the embedded state machine");
}
}
