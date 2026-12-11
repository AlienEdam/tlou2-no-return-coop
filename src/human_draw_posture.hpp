#pragma once
#include "lib/enemy/native.hpp"
#include "lib/enemy/pose_wire.hpp"
#include "lib/method6/enemy/contact_audio.hpp"
#include "third_party/twelve_weeks_anim/anim-effect-rows.hpp"
#include <optional>

namespace standalone::human_posture {
using Point = std::array<float, 3>;
using Torso = std::array<Point, 2>;
constexpr std::array jointNames{nr_contact_audio::Cue("pelvis"), nr_contact_audio::Cue("neck")};

struct Tables {
    std::uintptr_t art{}, names{}, world{}, bits{};
    unsigned named{}, total{};
    bool operator==(const Tables&) const = default;
};
inline bool ReadTables(std::uintptr_t rig, Tables& t) {
    return rig && nr_enemy::Read(rig + 0x28, t.art) && t.art &&
        nr_enemy::Read(t.art + 0x68, t.names) && t.names &&
        nr_enemy::Read(t.art + 0x44, t.named) && t.named && t.named <= 4096 &&
        nr_enemy::Read(t.art + 0x48, t.total) && t.total && t.total <= 4096 &&
        nr_enemy::Read(rig + 0xe8, t.world) && t.world &&
        nr_enemy::Read(rig + 0xa0, t.bits) && t.bits;
}
// Read only active world rows, the same representation used by FootReader.
inline std::optional<Torso> Read(std::uintptr_t rig, std::uint64_t now) {
    Tables t{};
    if (!ReadTables(rig, t)) return {};
    struct Cached {
        std::uintptr_t art{}, names{};
        unsigned count{};
        std::array<unsigned, 2> indices{};
        std::uint64_t retry{};
        bool valid{};
    };
    thread_local std::array<Cached, 16> cache{};
    thread_local unsigned next{};
    auto entry = std::find_if(cache.begin(), cache.end(), [&](const Cached& v) {
        return v.art == t.art && v.names == t.names && v.count == t.named;
    });
    const bool inserted = entry == cache.end();
    auto& c = inserted ? cache[next++ % cache.size()] : *entry;
    if (inserted || (!c.valid && now >= c.retry)) {
        c = {t.art, t.names, t.named, {}, now + 500, true};
        for (size_t i = 0; i < jointNames.size(); ++i)
            if (!effect_row_detail::JointIndex(t.names, t.named, jointNames[i], c.indices[i])) c.valid = false;
    }
    if (!c.valid) return {};
    Torso points{};
    for (size_t i = 0; i < points.size(); ++i) {
        const unsigned j = c.indices[i];
        std::uint64_t name{}, mask{};
        nr_enemy::pose::NativePose pose{};
        if (j >= t.total || !nr_enemy::Read(t.names + 16ull*j, name) || name != jointNames[i]) {
            c.valid = false;
            return {};
        }
        if (!nr_enemy::Read(t.bits + 8ull*(j/64), mask) || !(mask & (1ull << (j%64))) ||
            !nr_enemy::Read(t.world + j*sizeof(pose), pose)) return {};
        for (size_t axis = 0; axis < 3; ++axis) {
            const float v = pose.position[axis];
            if (!std::isfinite(v) || std::abs(v) >= 100000.f) return {};
            points[i][axis] = v;
        }
    }
    Tables current{};
    if (!ReadTables(rig, current) || current != t) return {};
    return points;
}
}
