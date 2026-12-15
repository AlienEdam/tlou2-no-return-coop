// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <windows.h>

namespace standalone::post_anim_velocity {
using Controller = std::uintptr_t;
using Vector = std::array<float, 4>;
using Stock = void (__fastcall*)(Controller, const Vector*);
inline Stock adjust{}, assign{};
inline bool (*ownsPartnerController)(Controller){};
inline std::atomic<std::uint64_t> stopped{};

inline void __fastcall Update(Controller controller, const Vector* delta) {
    // Stock measures XYZ. Lane four is carried through but does not decide movement.
    if (delta && (!std::isfinite((*delta)[0]) || !std::isfinite((*delta)[1]) ||
                  !std::isfinite((*delta)[2]))) {
        const auto error = GetLastError();
        const bool owned = ownsPartnerController(controller);
        SetLastError(error);
        if (owned) {
            // Use the same stock assignment as partner root placement. Preserve the
            // caller's displacement and let the following collision update run.
            alignas(16) static constexpr Vector zero{};
            stopped.fetch_add(1, std::memory_order_relaxed);
            assign(controller, &zero);
            return;
        }
    }
    adjust(controller, delta);
}
}
