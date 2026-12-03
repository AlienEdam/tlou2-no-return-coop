#pragma once
#include "src/partner_melee_camera.hpp"
#include "tests_r21_enemy_evaluation.hpp"
#include <fstream>

namespace partner_melee_camera_tests {
namespace cam = standalone::partner_melee_camera;
namespace fixture = r21_enemy_evaluation_fixture;
using cam::Id;
using fixture::Store;

struct VmFrame {
    unsigned pc{}, argc{12};
    std::uintptr_t fn{}, parent{};
    std::array<Id, 64> reg{};
};

struct Event {
    cam::Function function{};
    alignas(8) std::array<std::uint8_t, 0x1150> action{};
    alignas(8) std::array<std::uint8_t, 0xb8> definition{};
    std::array<Id, 7> row{};
    std::array<Id, 2> list{};
    VmFrame vm{};
    cam::Handles handles{};

    Event() {
        vm.fn = reinterpret_cast<Id>(&function);
        vm.reg[0] = reinterpret_cast<Id>(definition.data());
        vm.reg[10] = reinterpret_cast<Id>(action.data());
        vm.reg[11] = reinterpret_cast<Id>(row.data());
        row[0] = vm.fn;
        row[2] = 0x3c;
        list = {1, vm.reg[11]};
        Store(vm.reg[0] + 0xb0, reinterpret_cast<Id>(list.data()));
        Store(vm.reg[10] + 0xe90, vm.reg[0]);
        Store(vm.reg[10] + 0x94, 37u);
        vm.reg[49] = cam::Camera;
    }
    Event(const Event&) = delete;
    void Pair(const fixture::Body* a, const fixture::Body* d) {
        handles = {};
        if (a) handles[0] = a->Target();
        if (d) handles[1] = d->Target();
        Store(vm.reg[10] + 0x1108, handles);
        vm.reg[1] = a ? a->id : 0;
        vm.reg[2] = d ? d->id : 0;
        vm.reg[3] = 0;
    }
    cam::Frame Current() const {
        cam::Frame frame{};
        std::memcpy(&frame, &vm, sizeof(frame));
        return frame;
    }
};

inline void Ownership(fixture::State& actors) {
    Event event;
    const auto host = standalone::guest_combat::activeHost.load();
    for (bool hosting : {false, true}) {
        standalone::guest_combat::activeHost = hosting;
        const auto owns = [&](cam::Role role) { return cam::PartnerOwns(event.Current(), role); };
        event.Pair(&actors.partner, &actors.npc);
        Check(owns(cam::Role::Attacker) && owns(cam::Role::Either) && !owns(cam::Role::Defender), "partner attacker role");
        event.Pair(nullptr, &actors.partner);
        Check(owns(cam::Role::Defender) && owns(cam::Role::Either) && !owns(cam::Role::Attacker), "partner defender with absent attacker");
        event.Pair(&actors.host, &actors.partner);
        Check(!owns(cam::Role::Defender), "physical attacker preserves its camera");
        event.Pair(&actors.partner, &actors.host);
        Check(!owns(cam::Role::Attacker), "physical defender preserves its camera");
        event.Pair(&actors.partner, &actors.npc);
        for (unsigned slot : {2u, 3u}) {
            auto extra = event.handles;
            extra[slot] = actors.host.Target();
            Store(event.vm.reg[10] + 0x1108, extra);
            Check(!owns(cam::Role::Either), "physical player in an auxiliary role");
        }
        event.Pair(&actors.partner, &actors.npc);
        event.vm.reg[3] = actors.host.id;
        Check(!owns(cam::Role::Either), "callback still names the physical player");
        event.vm.reg[3] = 0;
        event.handles[0] = actors.other.Target();
        Store(event.vm.reg[10] + 0x1108, event.handles);
        Check(!owns(cam::Role::Either), "callback ID without the matching live partner body");
        event.Pair(&actors.partner, &actors.npc);
        Store(actors.partner.address + 0x94, actors.partner.gen + 1);
        Check(!owns(cam::Role::Either), "recycled partner generation");
        Store(actors.partner.address + 0x94, actors.partner.gen);
        event.handles[1].generation++;
        Store(event.vm.reg[10] + 0x1108, event.handles);
        Check(!owns(cam::Role::Either), "unresolved other actor cannot establish physical absence");
        event.Pair(&actors.partner, &actors.npc);
        event.list[0] = 0;
        Check(!owns(cam::Role::Either), "event no longer belongs to this move");
        event.list[0] = 1;
        event.row[0]++;
        Check(!owns(cam::Role::Either), "event invokes a different callback");
        event.row[0]--;
        event.row[2] = 0x3d;
        Check(!owns(cam::Role::Either), "different authored event kind");
        event.row[2] = 0x3c;
        native_join::shared.actorAllowed = false;
        Check(!owns(cam::Role::Either), "revoked co-op seats preserve stock");
        native_join::shared.actorAllowed = true;
    }
    standalone::guest_combat::activeHost = host;
}
inline void Run() {
    fixture::NativeBoundary(&Ownership);
    std::puts("PASS r184 partner melee camera locks follow the verified callback roles on both PCs");
}

// The private checker extracts the six retail templates and evaluates all 78 callbacks.
// Only synthetic action allocations and VM frames are constructed by this executable.
struct Record {
    std::array<unsigned, 3> shape{};
    std::vector<Id> payload;
    std::array<unsigned char, 800> outcomes{};
};
inline std::vector<Record> records;
inline unsigned calls{};
inline bool Stock(void*, const Id*, unsigned, Id* result, void*, Id) {
    Check(GetLastError() == 47, "stock inherits the command's incoming last error");
    ++calls;
    if (result) *result = 73;
    SetLastError(91);
    return false; // Sentinel values distinguish every forwarded stock result.
}
inline void Issue(Event& e, bool skip, bool counted = true, Id caller = cam::CallFfReturn,
                  unsigned argc = 1, const Id* otherArgs = nullptr, void* otherContext = nullptr) {
    auto object = reinterpret_cast<void*>(cam::mem::game + cam::DisableObject);
    e.vm.reg[12] = reinterpret_cast<Id>(object);
    const auto before = calls;
    const auto kept = cam::keptLocks.load(), dropped = cam::skippedLocks.load();
    SetLastError(47);
    const bool ok = cam::Dispatch<&Stock>(object, otherArgs ? otherArgs : &e.vm.reg[49], argc,
        &e.vm.reg[12], otherContext ? otherContext : object, caller);
    const auto error = GetLastError();
    Check(skip ? (ok && calls == before && e.vm.reg[12] == 0 && error == 47) :
                 (!ok && calls == before + 1 && e.vm.reg[12] == 73 && error == 91), "camera command return and exact stock count");
    Check(cam::keptLocks.load() == kept + (counted && !skip) &&
          cam::skippedLocks.load() == dropped + (counted && skip), "count only issued template locks");
}
inline void Load(Event& e, const Record& rec) {
    const auto [code, symbols, pc] = rec.shape;
    e.vm.pc = pc;
    e.function = {reinterpret_cast<Id>(rec.payload.data()), reinterpret_cast<Id>(rec.payload.data() + code),
                  nr_runner::Sid("function"), 12 + 4ULL * (code + symbols), nr_runner::Sid("melee-event-script-func"),
                  0xdeadbeef1337f00dULL, 0, code};
}

inline void Archived(fixture::State& actors) {
    const auto base = cam::mem::game;
    Check(VirtualAlloc(reinterpret_cast<void*>((base + cam::DisableObject) & ~Id{4095}),
                       4096, MEM_COMMIT, PAGE_READWRITE) != nullptr, "owned command binding page");
    Store(base + cam::DisableObject + 8, base + cam::DisableNative);
    fixture::Body lookalike{cam::seats::PartnerId ^ (Id{1} << 40), 19};
    const std::array<const fixture::Body*, 5> bodies{&actors.host, &actors.partner, &actors.npc, nullptr, &lookalike};
    const auto host = standalone::guest_combat::activeHost.load();
    for (bool hosting : {false, true}) {
        standalone::guest_combat::activeHost = hosting;
        unsigned absent = 0, skipped = 0, kept = 0;
        for (const auto& rec : records) {
            Event e;
            Load(e, rec);
            std::size_t index = 0;
            for (const auto* a : bodies) for (const auto* d : bodies) {
                e.Pair(a, d);
                for (unsigned scenario = 0; scenario < 32; ++scenario) {
                    const auto outcome = rec.outcomes[index++];
                    if (!outcome) { ++absent; continue; } // The stock predicates issued no command.
                    Check(outcome <= 2, "valid archived decision");
                    Issue(e, outcome == 2);
                    if (outcome == 2) ++skipped; else ++kept;
                }
            }
        }
        Check(skipped == 9424 && kept == 25208 && absent == 27768, "all 62400 oracle cases on this PC");

        // The last two records are the exact recorded Abby and Ellie blunt-hit callbacks.
        Event events[2];
        for (unsigned i = 0; i < 2; ++i) {
            Load(events[i], records.at(records.size() - 2 + i));
            events[i].Pair(i == unsigned(hosting) ? &actors.host : &actors.partner, &actors.npc);
        }
        for (bool reverse : {false, true}) for (unsigned turn = 0; turn < 2; ++turn) {
            const auto i = reverse ? 1 - turn : turn;
            Issue(events[i], i != unsigned(hosting));
        }
    }
    standalone::guest_combat::activeHost = host;

    Event e;
    auto rec = records.back();
    Load(e, rec);
    e.Pair(&actors.partner, &actors.npc);
    Issue(e, true);
    e.vm.pc--;
    Issue(e, false, false);
    e.vm.pc++;
    rec.payload.front() ^= 1;
    Issue(e, false, false);
    rec.payload.front() ^= 1;
    rec.payload.back() ^= 1;
    Issue(e, false, false);
    rec.payload.back() ^= 1;
    e.function.name ^= 1;
    Issue(e, false, false);
    e.function.name ^= 1;
    e.vm.reg[49] ^= 1;
    Issue(e, false, false);
    e.vm.reg[49] ^= 1;
    Issue(e, false, false, cam::CallFfReturn - 1);
    Issue(e, false, false, cam::CallFfReturn, 2);
    Id detached = cam::Camera;
    Issue(e, false, false, cam::CallFfReturn, 1, &detached);
    Issue(e, false, false, cam::CallFfReturn, 1, nullptr, &detached);
    Store(base + cam::DisableObject + 8, base + cam::DisableNative + 1);
    Issue(e, false, false);
}

inline void Archive(const char* path) {
    std::ifstream stream(path, std::ios::binary);
    std::array<unsigned, 2> header{};
    const auto read = [&](void* p, std::size_t size) {
        Check(static_cast<bool>(stream.read(static_cast<char*>(p), static_cast<std::streamsize>(size))), "complete camera fixture");
    };
    read(header.data(), sizeof(header));
    Check(header[0] == 184 && header[1] == 78, "r184 retail callback census");
    records.resize(header[1]);
    for (auto& rec : records) {
        read(rec.shape.data(), sizeof(rec.shape));
        Check(rec.shape[0] <= 54 && rec.shape[1] <= 6 && rec.shape[2] <= rec.shape[0], "bounded template shape");
        rec.payload.resize(rec.shape[0] + rec.shape[1]);
        read(rec.payload.data(), rec.payload.size() * sizeof(Id));
        read(rec.outcomes.data(), rec.outcomes.size());
    }
    Check(stream.peek() == std::char_traits<char>::eof(), "complete archived callback coverage");
    fixture::NativeBoundary(&Archived);
    std::puts("Verified 78 retail callback images, 62400 cases on each PC and both simultaneous command orders.");
}
}
