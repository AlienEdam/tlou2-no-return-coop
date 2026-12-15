#pragma once
#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>

namespace standalone::knowledge_slot {
using Address = std::uintptr_t;

// Read only the heap fields used by the pinned first-free allocator.
struct Pool {
    Address storage, unused08, occupied, bitCount, unused20;
    std::uint32_t wordCount, padding;
    Address capacity, stride;
};
static_assert(offsetof(Pool, occupied) == 0x10 && offsetof(Pool, wordCount) == 0x28);
static_assert(offsetof(Pool, capacity) == 0x30 && offsetof(Pool, stride) == 0x38);

template<class Read>
Address MissingMachine(Address pool, Address entityTable, Read& read) {
    Pool h{};
    if (!read(pool, h) || !h.storage || !h.occupied || !h.capacity ||
        h.capacity > h.bitCount || h.wordCount != 1 + (h.bitCount - 1) / 64 ||
        h.stride < 0x50 || h.stride % 8 || (h.storage | h.occupied) % 8)
        return 0;

    // If the first free slot is outside the inspection budget, leave it to stock.
    constexpr unsigned maxWordsToInspect = 64;
    for (unsigned i = 0; i < std::min(h.wordCount, maxWordsToInspect); ++i) {
        Address occupied{};
        if (i > (UINTPTR_MAX - h.occupied) / sizeof(occupied)) return 0;
        if (!read(h.occupied + i * sizeof(occupied), occupied)) return 0;
        if (occupied == UINTPTR_MAX) continue;
        const Address index = 64ull * i + std::countr_one(occupied);
        if (index >= h.capacity || index > (UINTPTR_MAX - h.storage) / h.stride) return 0;
        const auto slot = h.storage + index * h.stride;
        Address outer{}, machine{};
        if (slot > UINTPTR_MAX - 0x48 || !read(slot, outer) || outer != entityTable ||
            !read(slot + 0x48, machine) || machine != 0) return 0;
        return slot;
    }
    return 0;
}

template<class Read>
bool Decline(Address pool, Address caller, Address stimulusCaller, Address entityTable, Read read) {
    if (caller != stimulusCaller) return false;
    const auto first = MissingMachine(pool, entityTable, read);
    // Only the exceptional case repeats the complete selection. A changed heap
    // or an earlier slot becoming available must get the original allocator.
    return first && first == MissingMachine(pool, entityTable, read);
}
}
