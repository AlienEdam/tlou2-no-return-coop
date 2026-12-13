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
// Heights in the hierarchy root joint's coordinate system. Completed locals
// exist even when the renderer did not request either native world row.
using Heights = std::array<float, 2>;
inline std::optional<Heights> RootJointHeights(std::uintptr_t rig, const Tables& t,
                                              const std::array<unsigned, 2>& joints,
                                              const nr_enemy::pose::JointMatrix* rigMatrix,
                                              std::optional<Heights>* rigHeights) {
    using namespace nr_enemy::pose;
    std::uintptr_t hierarchy{}, mirror{}, locals{};
    unsigned block{}, tree{}, nodes{};
    std::uint16_t count{}, core{};
    if (!nr_enemy::Read(t.art + 0x50, hierarchy) || !hierarchy ||
        !nr_enemy::Read(rig + 0xd8, mirror) || mirror != hierarchy ||
        !nr_enemy::Read(rig + 0xe0, locals) || !locals ||
        !nr_enemy::Read(hierarchy + 0x2c, block) || !block || block >= 0x1000000 ||
        !nr_enemy::Read(hierarchy + block + 0x10, count) || count != t.total ||
        !nr_enemy::Read(hierarchy + block + 0x12, core) || !core || core > count ||
        !nr_enemy::Read(hierarchy + 0x3c, tree) || !tree || tree >= 0x1000000 ||
        !nr_enemy::Read(hierarchy + tree + 0x14, nodes) || !nodes || nodes >= 0x1000000)
        return {};
    Heights heights{};
    std::array<Quat, 2> rootPoints{};
    int root = -1;
    for (unsigned i = 0; i < joints.size(); ++i) {
        unsigned joint = joints[i];
        std::uint64_t name{};
        if (joint >= core || !nr_enemy::Read(t.names + joint*16ull, name) || name != jointNames[i])
            return {};
        std::array<float, 4> point{};
        for (unsigned depth = 0; ; ++depth) {
            int parent{};
            if (depth >= 32 || !nr_enemy::Read(hierarchy + tree + nodes + joint*16ull + 4, parent))
                return {};
            if (parent == -1) break;
            if (parent < 0 || static_cast<unsigned>(parent) >= joint) return {};
            LocalJoint local{};
            if (!nr_enemy::Read(locals + joint*sizeof(local), local) || !Unit(local.rotation)) return {};
            for (unsigned axis = 0; axis < 3; ++axis) point[axis] *= local.scale[axis];
            point = Rotate(local.rotation, point);
            for (unsigned axis = 0; axis < 3; ++axis) {
                point[axis] += local.position[axis];
                if (!std::isfinite(point[axis]) || std::abs(point[axis]) > 32.f) return {};
            }
            joint = static_cast<unsigned>(parent);
        }
        if (i && root != static_cast<int>(joint)) return {};
        root = static_cast<int>(joint);
        heights[i] = point[1];
        rootPoints[i] = point;
    }
    std::optional<Heights> projected;
    if (rigHeights && rigMatrix) {
        LocalJoint origin{};
        if (nr_enemy::Read(locals + static_cast<unsigned>(root)*sizeof(origin), origin) && Unit(origin.rotation)) {
            Heights y{};
            for (unsigned i = 0; i < rootPoints.size(); ++i) {
                auto point = rootPoints[i];
                for (unsigned axis = 0; axis < 3; ++axis) point[axis] *= origin.scale[axis];
                point = Rotate(origin.rotation, point);
                for (unsigned axis = 0; axis < 3; ++axis) point[axis] += origin.position[axis];
                // Subtracting the rig origin cancels translation. The Y column
                // retains scale and shear of the same verified draw matrix.
                y[i] = point[0]*(*rigMatrix)[1] + point[1]*(*rigMatrix)[5] + point[2]*(*rigMatrix)[9];
            }
            if (std::all_of(y.begin(), y.end(), [](float v){return std::isfinite(v) && std::abs(v) < 32.f;}))
                projected = y;
        }
    }
    std::uintptr_t check{};
    if (!nr_enemy::Read(rig + 0xe0, check) || check != locals ||
        !nr_enemy::Read(rig + 0xd8, check) || check != hierarchy ||
        !nr_enemy::Read(rig + 0x28, check) || check != t.art ||
        !nr_enemy::Read(t.art + 0x68, check) || check != t.names) return {};
    if (rigHeights) *rigHeights = projected;
    return heights;
}
// World rows retain the active-bit requirement used by FootReader.
inline std::optional<Torso> Read(std::uintptr_t rig, std::uint64_t now, const char*& refusal,
                                 std::optional<Heights>* heights = nullptr,
                                 const nr_enemy::pose::JointMatrix* rigMatrix = nullptr,
                                 std::optional<Heights>* rigHeights = nullptr) {
    if (heights) heights->reset();
    if (rigHeights) rigHeights->reset();
    Tables t{};
    refusal = "rig tables unavailable";
    if (!ReadTables(rig, t)) return {};
    struct Cached {
        std::uintptr_t art{}, names{};
        unsigned count{};
        std::array<unsigned, 2> indices{};
        std::uint64_t retry{};
        std::array<bool, 2> found{};
    };
    thread_local std::array<Cached, 16> cache{};
    thread_local unsigned next{};
    auto entry = std::find_if(cache.begin(), cache.end(), [&](const Cached& v) {
        return v.art == t.art && v.names == t.names && v.count == t.named;
    });
    const bool inserted = entry == cache.end();
    auto& c = inserted ? cache[next++ % cache.size()] : *entry;
    if (inserted || ((!c.found[0] || !c.found[1]) && now >= c.retry)) {
        c = {t.art, t.names, t.named, {}, now + 500, {}};
        for (size_t i = 0; i < jointNames.size(); ++i)
            c.found[i] = effect_row_detail::JointIndex(t.names, t.named, jointNames[i], c.indices[i]);
    }
    if (!c.found[0] || !c.found[1]) {
        refusal = !c.found[0] ? "pelvis lookup" : "neck lookup";
        return {};
    }
    if (heights) *heights = RootJointHeights(rig, t, c.indices, rigMatrix, rigHeights);
    Torso points{};
    for (size_t i = 0; i < points.size(); ++i) {
        const unsigned j = c.indices[i];
        std::uint64_t name{}, mask{};
        nr_enemy::pose::NativePose pose{};
        if (j >= t.total || !nr_enemy::Read(t.names + 16ull*j, name) || name != jointNames[i]) {
            refusal = i ? "neck name changed" : "pelvis name changed";
            c.found[i] = false;
            return {};
        }
        refusal = i ? "neck world row unreadable" : "pelvis world row unreadable";
        if (!nr_enemy::Read(t.bits + 8ull*(j/64), mask)) return {};
        if (!(mask & (1ull << (j%64)))) {
            refusal = i ? "neck world row inactive" : "pelvis world row inactive";
            return {};
        }
        if (!nr_enemy::Read(t.world + j*sizeof(pose), pose)) return {};
        for (size_t axis = 0; axis < 3; ++axis) {
            const float v = pose.position[axis];
            if (!std::isfinite(v) || std::abs(v) >= 100000.f) {
                refusal = i ? "neck position invalid" : "pelvis position invalid";
                return {};
            }
            points[i][axis] = v;
        }
    }
    Tables current{};
    refusal = "rig tables changed";
    if (!ReadTables(rig, current) || current != t) return {};
    refusal = nullptr;
    return points;
}
}
