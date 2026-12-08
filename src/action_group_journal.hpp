#pragma once
#include "freeze_telemetry.hpp"
#include "process_activity.hpp"
#include <cstddef>

namespace standalone::action_group {
using Word = freeze::Word;
// The freeze helper maps only the original prefix. Each appended format has its own magic and size.
inline constexpr Word Magic = 0x315052475443414eULL;
enum class Event : Word { EnableBefore, EnableAfter, DisableBefore, DisableAfter, RetailAssertion,
                          PartnerEnableSkipped, PartnerDisableSkipped };
enum class Seat : Word { Unknown, Physical, Partner };
enum class Sample : Word { Unreadable, Absent, Present, Changed };
struct Journal {
    Word magic{Magic};
    freeze::Cell calls{}, overlapping{}, assertions{};
    freeze::Cell partnerEnables{}, partnerDisables{}, physicalEnables{}, physicalDisables{};
    // tick, TID, frame heartbeat, call, operation, caller, actor, seat, stack, group,
    // slot, signed count, observation, in-flight calls, component, actor generation.
    freeze::Ring<16,256> rows{};
};
struct File {
    freeze::Shared prefix;
    Journal actionGroups;
    process_activity::Journal processActivity;
};
static_assert(offsetof(File,actionGroups)==sizeof(freeze::Shared));
static_assert(sizeof(Journal)==(8+1+256*17)*sizeof(Word));
inline std::atomic<Journal*> journal{};
inline Journal memory;
inline Journal* Current() noexcept {
    auto* mapped=journal.load(std::memory_order_acquire);
    return mapped?mapped:&memory;
}
}
