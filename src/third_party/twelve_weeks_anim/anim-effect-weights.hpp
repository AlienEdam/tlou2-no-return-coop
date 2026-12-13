// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "anim-internal.hpp"
#include "anim-effect-feather.hpp"
#include "anim-effect-rows.hpp"
#include <array>
#include <bitset>

// One committed sample. The borrowed commands and native feather tables are used
// synchronously while RegenEffects handles that sample. No pose pointers escape.
class PoseEffectWeights {
    struct Clip {
        uint64_t name;
        uint16_t offset;
        bool facial : 1;
        bool silentFace : 1;
        uint8_t retained;
        float weight;
    };
    struct Operation {
        uint16_t offset;
        uint8_t feather;
        bool facialOverlay;
    };
    struct Foot {
        uint64_t sid;
        uint32_t exact;
        float weights[kMaxTrackedAnims];
    };
    static constexpr int maxFeathers = kMaxAnimCmdDwords / 12;
    static_assert(maxFeathers <= UINT8_MAX && kMaxTrackedAnims <= 32);
    Clip clips[kMaxAnimCmdDwords / 6];
    Operation operations[kMaxAnimCmdDwords / 2];
    FeatherEffectBounds masks[maxFeathers];
    Foot feet[FootEffectHistory::maxJoints];
    int count = 0, operationCount = 0, retainedCount = 0, feetUsed = 0;
    unsigned laneBudget = 0;
    bool mixed = false;
    const uint32_t* words = nullptr;
    uintptr_t skeleton = 0;
    FootEffectHistory* history = nullptr;

    struct Weight {
        float body, face;
        void Add(Weight from, float bodyScale, float faceScale) {
            body = std::min(1.f, body + from.body * bodyScale);
            face = std::min(1.f, face + from.face * faceScale);
        }
    };
    static unsigned Destination(const uint32_t* cmd) {
        // Retail's nonempty blend writes into B if selected, otherwise A.
        return cmd[3] == cmd[2] ? cmd[2] : cmd[1];
    }
    static float BlendWeight(const uint32_t* cmd) {
        float w;
        memcpy(&w, cmd + 5, sizeof(w));
        return std::isfinite(w) ? std::clamp(w, 0.f, 1.f) : 0.f;
    }
    bool ReadProgram(int length) {
        int clip = 0;
        unsigned feather = 0;
        std::bitset<kMaxPoseSlots> faceOnly;
        for (int i = 0; i < length; i += CmdSize(words[i])) {
            const auto* cmd = words + i;
            Operation step{static_cast<uint16_t>(i), 0, false};
            switch (CmdOp(cmd[0])) {
            case OP_CLIP:
                if (clip == count || clips[clip].offset != i) return false;
                faceOnly[cmd[4]] = clips[clip++].facial;
                break;
            case OP_BLEND: case OP_FEATHER:
                if (CmdOp(cmd[0]) == OP_FEATHER) step.feather = static_cast<uint8_t>(feather++);
                step.facialOverlay = faceOnly[cmd[2]];
                faceOnly[Destination(cmd)] = faceOnly[cmd[1]] &&
                    (step.facialOverlay || (CmdOp(cmd[0]) == OP_BLEND && BlendWeight(cmd) == 0.f));
                break;
            case OP_0F: faceOnly[cmd[2]] = bool(faceOnly[cmd[1]]); break;
            case OP_MIRROR: case OP_EMPTY: faceOnly.reset(cmd[1]); break;
            default: continue; // In-place IK does not start a clip.
            }
            operations[operationCount++] = step;
        }
        return clip == count;
    }

    // Reverse the same slot writes for the overall clip weight and for an authored
    // foot joint. Lower bounds let an unreadable mask invalidate only affected tracks.
    template<bool measureLower, class Mask, class Leaf>
    void Propagate(Mask&& mask, Leaf&& leaf) const {
        Weight upper[kMaxPoseSlots]{};
        std::array<Weight, measureLower ? kMaxPoseSlots : 0> lower{};
        upper[0] = {1.f, 1.f};
        if constexpr (measureLower) lower[0] = upper[0];
        int clip = count;
        for (int i = operationCount; i > 0;) {
            const auto& step = operations[--i];
            const auto* cmd = words + step.offset;
            const auto op = CmdOp(cmd[0]);
            if (op == OP_CLIP) {
                const int index = --clip;
                const auto slot = cmd[4];
                const auto channel = clips[index].facial ? &Weight::face : &Weight::body;
                const float max = upper[slot].*channel;
                float min = max;
                if constexpr (measureLower) {
                    min = lower[slot].*channel;
                    lower[slot] = {};
                }
                upper[slot] = {};
                leaf(index, min, max);
            } else if (op == OP_BLEND || op == OP_FEATHER) {
                const auto dst = Destination(cmd);
                const Weight out = upper[dst];
                upper[dst] = {}; // Both inputs can alias the destination or each other.
                if (!(out.body > 0.f || out.face > 0.f)) continue;
                const float blend = BlendWeight(cmd);
                const auto range = op == OP_FEATHER ? mask(step, cmd) : FeatherEffectBounds{blend, blend};
                const auto split = [&](Weight* demand, Weight weight, float baseMix, float overlay) {
                    const float base = cmd[4] == 1 ? 1.f - baseMix : 1.f;
                    demand[cmd[1]].Add(weight, step.facialOverlay ? 1.f : base, base);
                    demand[cmd[2]].Add(weight, overlay, overlay);
                };
                split(upper, out, range.min, range.max);
                if constexpr (measureLower) {
                    const Weight low = lower[dst];
                    lower[dst] = {};
                    split(lower.data(), low, range.max, range.min);
                }
            } else if (op == OP_0F) {
                const auto copy = [&](Weight* demand) {
                    const auto out = demand[cmd[2]];
                    demand[cmd[2]] = {};
                    demand[cmd[1]].Add(out, 1.f, 1.f);
                };
                copy(upper);
                if constexpr (measureLower) copy(lower.data());
            } else {
                upper[cmd[1]] = {};
                if constexpr (measureLower) lower[cmd[1]] = {};
            }
        }
    }

    bool JointLane(uint64_t sid, unsigned& group, unsigned& lane) {
        if (!history) return ResolveFootEffectLane(skeleton, sid, group, lane);
        if (!history->rig.skeleton) return false;
        auto& cache = history->coordinates;
        for (int i = 0; i < history->coordinateCount; ++i) {
            if (cache[i].sid != sid) continue;
            group = cache[i].group;
            lane = cache[i].lane;
            return cache[i].valid;
        }
        if (history->coordinateCount == FootEffectHistory::maxJoints) return false;
        const bool valid = ResolveFootEffectLane(skeleton, sid, group, lane);
        cache[history->coordinateCount++] = {sid, group, lane, valid};
        return valid;
    }

public:
    void ClipAt(int offset, uint64_t name, bool facial, bool silentFace) {
        // Each resolved clip occupies six words in the validated 1280-word list.
        clips[count++] = {name, static_cast<uint16_t>(offset), facial, silentFace, kMaxTrackedAnims, 0.f};
    }

    int Collect(const uint32_t* committed, int length, uintptr_t displayedSkeleton, TrackedAnim* tracks,
                bool includeSilentBody=false) {
        words = committed;
        skeleton = displayedSkeleton;
        operationCount = retainedCount = feetUsed = 0;
        mixed = false;
        history = nullptr;
        if (!ReadProgram(length)) return 0;
        unsigned featherBudget = 1024;
        laneBudget = 2048; // Shared by all requested joints and all mixed masks this sample.
        int audible = 0;
        Propagate<false>([&](const Operation& step, const uint32_t* cmd) {
            const auto range = FeatherEffectRange(cmd, skeleton, featherBudget);
            masks[step.feather] = range;
            mixed |= range.min != range.max;
            return range;
        }, [&](int index, float, float weight) {
            auto& clip = clips[index];
            clip.weight = weight;
            clip.retained = kMaxTrackedAnims;
            audible += (!clip.silentFace || (includeSilentBody && !clip.facial)) && weight > 0.f;
        });
        int spare = std::max(0, kMaxTrackedAnims - audible);
        for (int i = 0; i < count && retainedCount < kMaxTrackedAnims; ++i) {
            auto& clip = clips[i];
            if (clip.silentFace && (!includeSilentBody || clip.facial)) continue;
            if (clip.weight == 0.f) {
                if (!spare) continue;
                --spare;
            }
            const auto* cmd = words + clip.offset;
            uintptr_t asset;
            float phase;
            memcpy(&asset, cmd + 2, sizeof(asset));
            memcpy(&phase, cmd + 5, sizeof(phase));
            clip.retained = static_cast<uint8_t>(retainedCount);
            tracks[retainedCount++] = {clip.name, asset, phase, clip.weight};
        }
        return retainedCount;
    }

    bool HasMixedFeather() const { return mixed; }

    // A changed bound rig must seed the next effect interval. A first, valid
    // binding can use the existing clip endpoints. Missing rig metadata uses stock.
    bool UseFootHistory(FootEffectHistory& saved) {
        using effect_row_detail::Read;
        FootEffectHistory::Rig current{};
        current.skeleton = skeleton;
        if (!skeleton || (skeleton & 7) || !Read(skeleton, 0x50, current.hierarchy) ||
            !current.hierarchy || (current.hierarchy & 3) || !Read(current.hierarchy, 4, current.id) ||
            !current.id || !Read(skeleton, 0x44, current.named) || !current.named || current.named > 4096 ||
            !Read(skeleton, 0x68, current.names) || !current.names || (current.names & 7))
            current = {};
        history = &saved;
        if (saved.rigChecked && saved.rig == current) return true;
        const bool first = !saved.rigChecked;
        saved.Reset();
        saved.rig = current;
        saved.rigChecked = true;
        return first;
    }

    bool FootWeight(int retainedTrackIndex, uint64_t jointSid, float& out) {
        if (!mixed || retainedTrackIndex < 0 || retainedTrackIndex >= retainedCount ||
            !jointSid || jointSid == UINT64_MAX) return false;
        int index = 0;
        while (index < feetUsed && feet[index].sid != jointSid) ++index;
        if (index == feetUsed) {
            if (feetUsed == FootEffectHistory::maxJoints) return false;
            auto& foot = feet[feetUsed++];
            foot.sid = jointSid;
            foot.exact = 0;
            unsigned group{}, lane{};
            if (!JointLane(jointSid, group, lane)) return false;
            Propagate<true>([&](const Operation& step, const uint32_t* cmd) {
                const auto range = masks[step.feather];
                float value;
                if (range.min != range.max && FootFeatherFactor(cmd, skeleton, group, lane, laneBudget, value))
                    return FeatherEffectBounds{value, value};
                return range;
            }, [&](int leaf, float min, float max) {
                const auto track = clips[leaf].retained;
                if (track < kMaxTrackedAnims && min == max) {
                    foot.exact |= uint32_t{1} << track;
                    foot.weights[track] = max;
                }
            });
        }
        const auto& foot = feet[index];
        if (!(foot.exact & (uint32_t{1} << retainedTrackIndex))) return false;
        out = foot.weights[retainedTrackIndex];
        return true;
    }
};
