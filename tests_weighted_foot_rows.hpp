#pragma once
#include "tests_aim_face_replay.hpp"
#include "src/third_party/twelve_weeks_anim/anim-effect-weights.hpp"
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>

namespace weighted_foot_rows_tests {
namespace fixture = aim_face_replay_tests;
namespace state = standalone::tw_state;
using fixture::Address;
using fixture::Put;
using fixture::Read;
using fixture::Require;
using Id = std::uint64_t;
constexpr Id Foot = 0x418f812b2f84b125ULL, Joint = 0x52e7fc8056bc65d7ULL, Minimum = 0x73cf11bbc97552ddULL;
constexpr Id GearUpper = 0x07cf0d54e310e1b1ULL, GearLower = 0x1415b308f53e0accULL;
constexpr Id Left = 0xd8a2fb5d70cc6241ULL, Right = 0x3fb3d54ac76797afULL, Spine = 0xfb596df31b48c290ULL;
constexpr Id Missing = 0x123450987654ULL, Base = 0x8716de1ULL, Overlay = 0x8716de2ULL, Mask = 0x8716de3ULL;
inline bool Near(float a, float b) { return std::abs(a - b) <= .00003f; }

// Independent binary representations of original package data. The modeled
// native scanner may retain these owner and row identities after its caller's
// temporary batch header expires, matching retail's result-record lifetime.
struct Track { Id owner; std::uintptr_t rows; std::int32_t count; std::uint32_t pad; };
struct Row { Id type; float frame; std::uint32_t count; std::uintptr_t properties; };
struct Property { Id key, value; };
struct Factor { std::uint32_t lane; float weight; };
static_assert(sizeof(Track) == 24 && sizeof(Row) == 24 && sizeof(Property) == 16 && sizeof(Factor) == 8);
constexpr unsigned perMarker = 8, markers = 4;
struct Authored {
    alignas(16) std::array<Row, 156> rows{};
    alignas(16) std::array<std::array<Property, 2>, 156> props{};
    Track track;
    Authored(Id owner, unsigned count, unsigned footRows) : track{owner, Address(rows), static_cast<std::int32_t>(count), 0} {
        // The stairs package contains a ball contact, upper gear and lower
        // gear at the same frame. Give the same right-foot joint two distinct
        // rows with distinct authored thresholds; both point back to this clip.
        constexpr std::array<Id, perMarker> kinds{Foot, GearUpper, Foot, Foot, GearLower, Foot, GearUpper, Foot};
        constexpr std::array<Id, perMarker> joints{Left, Spine, Right, Right, Spine, Missing, Left, 0};
        constexpr std::array<float, perMarker> thresholds{0, .75f, .25f, .75f, .75f, .75f, .75f, .75f};
        for (unsigned i = 0; i < perMarker * markers; ++i) {
            const auto part = i % perMarker;
            props[i][0] = {Minimum, std::bit_cast<std::uint32_t>(thresholds[part])};
            props[i][1] = {Joint, joints[part]};
            rows[i] = {kinds[part], 4.f * (1 + i / perMarker), joints[part] ? 2u : 1u, Address(props[i])};
        }
        // Match the row and foot counts observed in an Ellie run (129/77) and an
        // Abby strafe (156/94). Their other authored frames are outside this run.
        for (unsigned i = perMarker * markers; i < count; ++i) {
            const bool foot = i - perMarker * markers < footRows - 5 * markers;
            props[i][0] = {Minimum, std::bit_cast<std::uint32_t>(.25f)};
            props[i][1] = {Joint, foot ? Right : Spine};
            rows[i] = {foot ? Foot : GearUpper, 40.f + .5f * (i - perMarker * markers), 2, Address(props[i])};
        }
    }
};
struct Emitted { const Row* row; Id owner; float weight; };
struct Expected { unsigned offset; float weight; };
struct Observer {
    Authored base{0x17a3b4c5d6e7f801ULL,129,77}, overlay{0x27a3b4c5d6e7f802ULL,156,94};
    alignas(16) std::array<std::byte, 0x40> control{};
    std::vector<Emitted> emitted;
    unsigned batchCalls{}, batchesThisSample{}, frames{};
    bool good = true;
    std::array<int, 2> last{};
    float from{}, to{};
    void Begin(float previous, float current) {
        from = previous; to = current; last = {-1, -1}; emitted.clear(); batchesThisSample = 0; ++frames;
    }
    void Scan(std::uintptr_t array, float first, float end, float length, unsigned forward, unsigned primary,
              float weight, float overrideMin, Id stateSid, std::uintptr_t sink, std::uintptr_t instance) {
        ++batchCalls; ++batchesThisSample;
        const auto subset = Read<Track>(array);
        const int clip = subset.owner == base.track.owner ? 0 : subset.owner == overlay.track.owner ? 1 : -1;
        if (clip < 0 || !Near(first, from) || !Near(end, to) || !Near(length, 119.f) ||
            !forward || !primary || overrideMin != 0 || stateSid || instance || sink != Address(control) ||
            !(weight > 0 && weight <= 1) || subset.count <= 0) { good = false; return; }
        const auto& source = clip ? overlay : base;
        if (subset.rows < source.track.rows || (subset.rows - source.track.rows) % sizeof(Row)) { good = false; return; }
        const auto index = (subset.rows - source.track.rows) / sizeof(Row);
        if (index + static_cast<unsigned>(subset.count) > static_cast<unsigned>(source.track.count) ||
            static_cast<int>(index) <= last[clip]) {
            good = false; return;
        }
        last[clip] = static_cast<int>(index) + subset.count - 1;
        for (int i = 0; i < subset.count; ++i) {
            const auto* original = &source.rows[index + i];
            const auto* row = reinterpret_cast<const Row*>(subset.rows) + i;
            if (row != original || row->properties != reinterpret_cast<std::uintptr_t>(&source.props[index + i])) {
                good = false; return;
            }
            if (!(first < row->frame && row->frame <= end)) continue;
            const auto* property = reinterpret_cast<const Property*>(row->properties);
            if (property[0].key != Minimum) { good = false; return; }
            const auto min = std::bit_cast<float>(static_cast<std::uint32_t>(property[0].value));
            if (weight >= min) emitted.push_back({row, subset.owner, weight});
        }
    }
    void Check(const Authored& source, unsigned marker, std::initializer_list<Expected> expected,
               const char* message) const {
        if (!good || batchesThisSample > perMarker || emitted.size() != expected.size()) {
            std::fprintf(stderr, "%s (batches=%u, validRows=%d, expected=%zu, received=%zu)\n",
                         message, batchesThisSample, int(good), expected.size(), emitted.size());
            throw std::runtime_error(message);
        }
        unsigned i = 0;
        for (const auto& [offset, weight] : expected) {
            const auto& e = emitted[i++];
            Require(e.row == &source.rows[perMarker * marker + offset] && e.owner == source.track.owner &&
                    Near(e.weight, weight), message);
        }
    }
};
inline Observer* listening{};

struct Rig {
    alignas(16) std::array<std::byte, 0x100> skeleton{}, hierarchy{};
    alignas(16) std::array<std::array<Id, 2>, 64> names{};
    alignas(16) std::array<Factor, 2> factors{};
    std::array<std::uintptr_t, 2> groups{Address(factors), 0};
    std::array<std::uint32_t, 1> counts{2};
    std::uint32_t left, right, space;
    Rig(bool swapped) : left(swapped ? 6u : 43u), right(swapped ? 49u : 42u),
                         space(swapped ? fixture::young.rig : fixture::patrol.rig) {
        for (unsigned i = 0; i < names.size(); ++i) names[i][0] = 0xb000000000000000ULL + i;
        names[left][0] = Left; names[right][0] = Right; names[15][0] = Spine;
        Put(Address(skeleton)+0x34, space); Put(Address(skeleton)+0x44, std::uint32_t{64});
        Put(Address(skeleton)+0x50, Address(hierarchy)); Put(Address(skeleton)+0x68, Address(names));
        Put(Address(hierarchy)+4, swapped ? fixture::young.hierarchy : fixture::patrol.hierarchy);
        Put(Address(hierarchy)+0x10, std::uint16_t{64}); Put(Address(hierarchy)+0x12, std::uint16_t{64});
        Put(Address(hierarchy)+0x16, std::uint8_t{1}); Put(Address(hierarchy)+0x18, std::uint16_t{1});
        Put(Address(hierarchy)+0x2c, std::uint32_t{0x50}); Put(Address(hierarchy)+0x30, std::uint32_t{0x70});
        Put(Address(hierarchy)+0x50+0xe, std::uint8_t{1});
        Put(Address(hierarchy)+0x50+0x10, std::uint16_t{64}); Put(Address(hierarchy)+0x50+0x12, std::uint16_t{64});
        Put(Address(hierarchy)+0x70, std::uint16_t{64});
        Set(0, .5f);
    }
    void Set(float l, float r) { factors = {{{left, l}, {right, r}}}; }
};
struct Resolved {
    Observer observer;
    Rig rig;
    fixture::Art core, motion;
    bool guest, additive, moveBase, sameAsset;
    unsigned sequence{};
    int slot;
    float previous = 0;
    Resolved(bool fromGuest, bool add, bool baseMoving, bool duplicate = false)
        : rig(fromGuest), guest(fromGuest), additive(add), moveBase(baseMoving), sameAsset(duplicate), slot(fromGuest ? 2 : 3) {
        const auto look = guest ? fixture::young : fixture::patrol;
        for (auto* asset : {&core, &motion}) {
            asset->Set(asset == &core ? Base : Overlay, look, 120);
            Put(Address(asset->clip) + 0x2c, 1.f / 30.f);
        }
        Put(core.Pointer() + 0x58, Address(observer.base.track));
        Put(motion.Pointer() + 0x58, Address(observer.overlay.track));
        Put(Address(observer.control) + 8, std::uint32_t{64});
        animcodec::TxDictReset();
        s_replay[slot].ClearDict();
        s_replay[slot].ResetEffectHistory();
        listening = &observer;
    }
    ~Resolved() { listening = nullptr; s_replay[slot].ResetEffectHistory(); }
    void Send(float phase, bool hidden = false) {
        observer.Begin(previous, phase);
        ++sequence;
        // Owner graph uses an in-place feather and COPY to the output slot.
        // Channel factors are deliberately absent from the signed wire format.
        std::vector<std::uint32_t> word{0x20003, 3};
        const auto sample = [&](Id name, unsigned dest, float at) {
            word.insert(word.end(), {0x60007, rig.space, static_cast<std::uint32_t>(name),
                        static_cast<std::uint32_t>(name >> 32), dest, std::bit_cast<std::uint32_t>(at)});
        };
        sample(sameAsset ? Overlay : Base, 1, (moveBase || sameAsset) ? phase : 1.f);
        sample(Overlay, 2, moveBase ? 1.f : phase);
        const auto dest = additive ? 1u : 2u;
        word.insert(word.end(), {0xc0009, 1, 2, dest, additive ? 2u : 1u,
                    std::bit_cast<std::uint32_t>(hidden ? 0.f : 1.f), 0, 0, 0, 0,
                    static_cast<std::uint32_t>(Mask), static_cast<std::uint32_t>(Mask >> 32),
                    0x3000f, dest, 0, 0x20004, 0});
        Require(AnimListValid(word.data(), static_cast<unsigned>(word.size())), "fixture owner builds a valid feather graph");
        AnimCmdPayload packet{};
        packet.skelId = rig.space;
        packet.sendMs = 4500 + 17 * sequence;
        animcodec::TxPendBegin();
        packet.bits = static_cast<std::uint16_t>(NetAnimEncode(word.data(), static_cast<unsigned>(word.size()),
                                                      packet.data, sizeof(packet.data), &packet.dictEpoch));
        Require(packet.bits > 0, "encode owner feather graph");
        const join_flow::Bytes32 key{73, 41, 35};
        const state::Identity owner{{11, 13, 0}, guest ? fixture::young.look : fixture::patrol.look, 29};
        const join_flow::Span raw{reinterpret_cast<const std::uint8_t*>(&packet), NetAnimCmdWireSize(packet.bits)};
        const auto wire = state::Wrap({state::Kind::Animation, owner, sequence, 0}, guest, key, raw);
        state::Header h{};
        join_flow::Span payload;
        Require(!state::Open(wire, guest, key, h, payload) && state::Open(wire, !guest, key, h, payload) &&
                h.kind == state::Kind::Animation && h.seq == sequence && h.owner == owner && state::CommandsValid(payload),
                "only the observing role can open the signed mixed-mask graph");
        AnimCmdPayload accepted{};
        std::memcpy(&accepted, payload.data(), payload.size());
        std::array<std::uint32_t, 48> local{};
        const auto len = NetAnimDecode(slot, accepted.data, accepted.bits, accepted.dictEpoch, local.data(),
                                       static_cast<std::uint32_t>(local.size()));
        Require(len == word.size() && std::equal(word.begin(), word.end(), local.begin()) && AnimListValid(local.data(), len),
                "codec preserves the authored slots, phases, feather and copy");
        PoseEffectWeights effects;
        for (unsigned i = 0; i < len; i += local[i] >> 16) {
            const auto op = local[i] & 0xffff;
            if (op == 7) {
                const auto sid = Read<Id>(Address(local) + 4 * (i + 2));
                Require(sid == Base || sid == Overlay, "resolved body asset identity");
                Put(Address(local) + 4 * (i + 2), sid == Base ? core.Pointer() : motion.Pointer());
                effects.ClipAt(static_cast<int>(i), sid, false, false);
            } else if (op == 9) {
                Require(Read<Id>(Address(local) + 4 * (i + 10)) == Mask, "receiver resolved its own feather name");
                Put(Address(local) + 4 * (i + 6), Address(rig.counts));
                Put(Address(local) + 4 * (i + 8), Address(rig.groups));
            }
        }
        std::array<TrackedAnim, kMaxTrackedAnims> tracks{};
        const auto n = effects.Collect(local.data(), static_cast<int>(len), Address(rig.skeleton), tracks.data());
        Require(n == 2 && tracks[0].sid == (sameAsset ? Overlay : Base) && tracks[1].sid == Overlay,
                "retained local bodies preserve their source order");
        if (sameAsset)
            Require(tracks[0].anim == tracks[1].anim && tracks[0].phase == tracks[1].phase,
                    "both occurrences resolve the same retail asset at the same instant");
        Require(effects.HasMixedFeather() || hidden, "receiver recognizes the mixed, resolved mask");
        RegenEffects(slot, tracks.data(), n, Address(observer.control), &effects);
        Require(observer.good, "each scanner pass retains the original source owner, row span, order and sink");
        if (!hidden) {
            float left{}, right{}, unknown{};
            const int activeTrack = moveBase ? 0 : 1;
            const float wantLeft = moveBase ? (additive ? 1.f : 1.f - rig.factors[0].weight) : rig.factors[0].weight;
            const float wantRight = moveBase ? (additive ? 1.f : 1.f - rig.factors[1].weight) : rig.factors[1].weight;
            Require(effects.FootWeight(activeTrack, Left, left) && effects.FootWeight(activeTrack, Right, right) &&
                    Near(left, wantLeft) && Near(right, wantRight) && !effects.FootWeight(activeTrack, Missing, unknown),
                    "the displayed rig maps both feet through the authored alias and COPY");
            if (sameAsset)
                Require(effects.FootWeight(0, Left, left) && effects.FootWeight(0, Right, right) &&
                        Near(left, 1.f - wantLeft) && Near(right, 1.f - wantRight),
                        "the other duplicate contributes complementary shares at exactly those joint indices");
        }
        previous = phase;
    }
};

inline unsigned Run(bool guest) {
    unsigned frames = 0;
    {
        Resolved run(guest, false, false);
        auto& out = run.observer;
        run.Send(2); Require(out.emitted.empty(), "fresh mixed clip seeds");
        run.Send(5);
        out.Check(out.overlay, 0, {{1,1},{2,.5f},{4,1},{5,1},{6,1},{7,1}},
                  "zero left, half-weight right, same-frame gear and conservative unrecognized rows");
        run.Send(5); Require(out.emitted.empty(), "a held masked phase cannot duplicate a native result record");
        run.rig.Set(.875f, .5f);
        run.Send(9);
        out.Check(out.overlay, 1, {{1,1},{2,.5f},{4,1},{5,1},{6,1},{7,1}},
                  "the left foot's first newly positive sample seeds while continuous gear/right contacts remain audible");
        run.rig.Set(.875f, .875f);
        run.Send(13);
        out.Check(out.overlay, 2, {{0,.875f},{1,1},{2,.875f},{3,.875f},{4,1},{5,1},{6,1},{7,1}},
                  "subsequent left contact sounds and high right weight admits both right-foot thresholds");
        run.rig.Set(0, 0); run.Send(17, true);
        Require(out.emitted.empty(), "a wholly hidden range remains silent for both feet and other sounds");
        frames += out.frames;
    }
    for (const bool additive : {false, true}) {
        Resolved run(guest, additive, true);
        run.Send(2); run.Send(5);
        if (additive)
            run.observer.Check(run.observer.base, 0, {{0,1},{1,1},{2,1},{3,1},{4,1},{5,1},{6,1},{7,1}},
                               "an additive mixed overlay leaves the base's foot, gear and head/contact weights intact");
        else
            run.observer.Check(run.observer.base, 0, {{0,1},{1,1},{2,.5f},{4,1},{5,1},{6,1},{7,1}},
                               "full-pose feather gives base feet their complementary, joint-specific shares");
        frames += run.observer.frames;
    }
    {
        Resolved run(guest, false, false, true);
        run.rig.Set(0, 1);
        run.Send(2); run.Send(5);
        run.observer.Check(run.observer.overlay, 0, {{0,1},{1,1},{2,1},{3,1},{4,1},{5,1},{6,1},{7,1}},
                           "coincident copies supply opposite planted feet and retain exactly one ordered copy of gear");
        run.rig.Set(0, .875f);
        run.Send(9);
        run.observer.Check(run.observer.overlay, 1, {{0,1},{1,1},{2,.875f},{3,.875f},{4,1},{5,1},{6,1},{7,1}},
                           "identical intervals take the strongest eligible joint share without playing any row twice");
        frames += run.observer.frames;
    }
    return frames;
}
} // namespace weighted_foot_rows_tests
