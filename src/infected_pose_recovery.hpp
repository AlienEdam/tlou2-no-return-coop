// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdint>

namespace standalone::infected_pose_recovery {
using Id = std::uint64_t;
using Stamp = std::int64_t;

inline constexpr Stamp DiscontinuityUs = 250000;

// Local recorder fields. The target is the low 32 bits of the host clock, like NRAC.
enum class HoldReason : unsigned {
    None, Admission, Permit, Clock, ReceiveBusy, RigWaiting, QueueReset, Empty,
    NoEarlier, Stale, Torn, Submit, Commit, GapPose
};
enum class BracketPath : unsigned { None, Snapshots, Commands, LocalPoses, SingleSnapshot, EarlierShape };
struct HoldEvidence {
    HoldReason reason{};
    unsigned target{}, before{}, after{};
    BracketPath bracket{};
    float upperWeight{};
};

struct Scope {
    Id stream{}, revision{}, timeline{}, admission{};
    bool operator==(const Scope&) const = default;
};
struct Sample {
    Scope scope{};
    Id frame{}, us{};
    Stamp source{}, shown{};
    bool saved{};
};

// The ordinary animation job can hold a sampled pose for several draws. Ease
// its release using the last submitted pose and the new, already evaluated pose.
// TW permits 30% catch-up and reseeds on a discontinuity over 250 ms.
inline Sample Select(const Sample& last, Scope scope, Id frame, Id us, Stamp source) {
    Sample next{scope, frame, us, source, source, false};
    if (!frame || !source || !last.frame || last.scope != scope ||
        frame != last.frame + 1 || us <= last.us || us - last.us > 125000 ||
        source < last.source || source - last.shown > DiscontinuityUs) return next;
    const auto elapsed = static_cast<Stamp>(us - last.us);
    const auto advance = source - last.shown;
    if (last.saved && (last.shown < last.source || advance > elapsed + 20000)) {
        const auto limit = elapsed + 3 * elapsed / 10;
        if (advance > limit) {
            next.shown = last.shown + limit;
            next.saved = true;
        }
    }
    if (source == last.source) next.saved = true;
    return next;
}
inline float Weight(const Sample& last, const Sample& next) {
    return next.shown == next.source ? 1.f :
        static_cast<float>(next.shown - last.shown) / static_cast<float>(next.source - last.shown);
}
}
