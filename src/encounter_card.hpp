#pragma once
#include <mutex>

namespace standalone::encounter_buddy {
struct Card {
    std::mutex mutex;
    bool suppress{}, receivers{}, defense{};

    // A new departure changes the policy, never the scripts left in memory.
    void Start(bool sharedDeparture){
        std::lock_guard lock(mutex);
        suppress=sharedDeparture;
    }
};
inline Card card;
}
