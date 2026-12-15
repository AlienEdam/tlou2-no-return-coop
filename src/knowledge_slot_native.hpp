#pragma once
#include "knowledge_slot.hpp"
#include "lib/join-run/native_memory.hpp"
#include "retail_pins.hpp"
#include <atomic>

extern "C" {
void NrKnowledgeSlotGate();
void* NrKnowledgeReservePath{};
void* NrKnowledgeDeclinePath{};
}

namespace standalone::knowledge_slot {
inline Address image{};
inline std::atomic<std::uint64_t> declined{};
extern "C" bool NrDeclineKnowledgeSlot(Address pool, Address caller) {
    const bool reject = Decline(pool, caller, image + retail::knowledge::StimulusReturn,
        image + retail::knowledge::EntityTable, [](Address at, auto& out) {
            return native_join::native::Read(at, out);
        });
    if (reject) declined.fetch_add(1, std::memory_order_relaxed);
    return reject;
}
inline bool Install(Address base) {
    for (const auto& pin : retail::knowledge::Pins)
        if (!pin_match::Matches(base, pin)) return false;
    image = base;
    NrKnowledgeDeclinePath = reinterpret_cast<void*>(base + retail::knowledge::Finish);
    return MH_CreateHook(reinterpret_cast<void*>(base + retail::knowledge::BeforeReserve),
        reinterpret_cast<void*>(&NrKnowledgeSlotGate), &NrKnowledgeReservePath) == MH_OK;
}
}
