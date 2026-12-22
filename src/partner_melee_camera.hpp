#pragma once
#include "melee_camera.hpp"

namespace standalone::partner_melee_camera {
namespace mem = native_join::native;
namespace seats = r21_enemy_evaluation;
using Id = std::uint64_t;
using Pin = encounter_start_pin::Target;

// The existing script adapter is hooked in ordinary and practice profiles.
// These additional pins establish the melee event arguments, the active VM frame,
// the exact native object, and the stock command's result.
inline constexpr std::array Pins{
    Pin{"melee event passes its row and callback",0xef7fde,0x39,0x981e367505a9246cULL},
    Pin{"melee event selects attacker and defender",0xef7749,0xa9,0x40754e5fca8893d6ULL},
    Pin{"native role IDs passed in slots one to three",0xef78f1,0x72,0x98ecd7636229e0d0ULL},
    Pin{"event action, row and twelve-argument VM invocation",0xef79c0,0x53,0xf7d52f552a5fb61dULL},
    Pin{"fast VM frame and function header",0x1355e98,0x1c,0x81980ca6b45f669fULL},
    Pin{"fast VM copies arguments to register 49",0x1356039,0x2c,0xdaa2c56fa7a2be49ULL},
    Pin{"VM advances PC before dispatch",0x13560a0,0x71,0x95493a78fbebfbe6ULL},
    Pin{"VM CallFf frame arguments and result",0x13568f8,0x45,0xf151bb2777c9eed6ULL},
    Pin{"script adapter entry",0x1613510,0x40,0xd0dc690ea4943bc8ULL},
    Pin{"adapter calls the bound native and writes its result",0x1613589,0x2c,0x42c92b1ca08604d2ULL},
    Pin{"joypad disable native binding and symbol",0x152e60,0x50,0x0e8b44948b363d85ULL},
    Pin{"joypad disable camera worker and zero return",0xd4cec0,0x3e,0x8e878702c33312b7ULL},
};

inline constexpr std::uintptr_t CallFfReturn = 0x135693d;
inline constexpr std::uintptr_t DisableObject = 0x411e0a8, DisableNative = 0xd4cec0;
inline constexpr Id Camera = nr_runner::Sid("camera");
inline std::atomic<Id> skippedLocks{}, keptLocks{};

enum class Role { Attacker, Defender, Either };
struct Template {
    unsigned instructions, symbols, nextPc;
    Id fingerprint;
    Role role;
};
// FNV-1a over the entire unrelocated instruction and symbol tables, in order.
// All six callbacks save the original twelve arguments before reusing VM call slots.
inline constexpr std::array Templates{
    Template{37, 6, 34, 0xbfba7f0d86a51d15ULL, Role::Defender},
    Template{24, 3, 21, 0x07858c497a22bf0eULL, Role::Defender},
    Template{54, 6, 51, 0x3c8fde6cc77c38c8ULL, Role::Attacker},
    Template{24, 3, 21, 0x5fa61cb86b7e9685ULL, Role::Attacker},
    Template{17, 2, 16, 0x0e824887318aa106ULL, Role::Either},
    Template{29, 3, 26, 0xc675cdac4b39a89bULL, Role::Either},
};

struct Function {
    std::uintptr_t code, constants;
    Id kind, size, name, marker;
    unsigned reserved, count;
};
struct Frame {
    unsigned nextPc, argc;
    std::uintptr_t function, parent;
    std::array<Id, 13> registers;
};
static_assert(offsetof(Function, count) == 0x34 && offsetof(Frame, registers) == 0x18);
inline constexpr unsigned ArgOffset = offsetof(Frame, registers) + 49 * sizeof(Id);
inline constexpr unsigned ResultOffset = offsetof(Frame, registers) + 12 * sizeof(Id);

inline const Template* AtCameraCommand(const Frame& frame) {
    Function fn{};
    if (frame.argc != 12 || !mem::Read(frame.function, fn) || fn.kind != nr_runner::Sid("function") ||
        fn.name != nr_runner::Sid("melee-event-script-func") || fn.marker != 0xdeadbeef1337f00dULL)
        return nullptr;
    // Two of the templates share the same layout and instruction index.
    // Compute the bounded fingerprint once; a changed opcode or symbol goes to stock.
    std::array<std::uint8_t, (54 + 6) * sizeof(Id)> bytes{};
    const auto shape = [&](const Template& t) {
        return fn.count == t.instructions && frame.nextPc == t.nextPc &&
               fn.size == 12 + 4 * (t.instructions + t.symbols);
    };
    const auto first = std::find_if(Templates.begin(), Templates.end(), shape);
    if (first == Templates.end()) return nullptr;
    const auto codeBytes = first->instructions * sizeof(Id), symbolBytes = first->symbols * sizeof(Id);
    if (!mem::ReadBytes(fn.code, bytes.data(), codeBytes) ||
        !mem::ReadBytes(fn.constants, bytes.data() + codeBytes, symbolBytes)) return nullptr;
    Id hash = 0xcbf29ce484222325ULL;
    for (std::size_t i = 0; i < codeBytes + symbolBytes; ++i) hash = (hash ^ bytes[i]) * 0x100000001b3ULL;
    for (const auto& t : Templates) if (shape(t) && t.fingerprint == hash) return &t;
    return nullptr;
}

inline bool CurrentEvent(const Frame& frame) {
    const auto& reg = frame.registers;
    const auto definition = reg[0], action = reg[10], row = reg[11];
    std::uintptr_t current{}, list{}, rows{}, callback{};
    unsigned count{};
    std::uint8_t kind{};
    if (!action || !definition || !mem::Read(action + 0xe90, current) || current != definition ||
        !mem::Read(definition + 0xb0, list) || !list || !mem::Read(list, count) ||
        !mem::Read(list + 8, rows) || !rows || row < rows) return false;
    const auto offset = row - rows;
    return offset % 0x38 == 0 && offset / 0x38 < count && mem::Read(row, callback) &&
           callback == frame.function && mem::Read(row + 0x10, kind) && kind == 0x3c;
}

using Handles = std::array<mem::Handle, 4>;
inline bool PartnerOwns(const Frame& frame, Role role) {
    const auto& reg = frame.registers;
    const auto local = mem::Player(0), partner = mem::Player(1);
    if (!local || !partner || local == partner || reg[1] == seats::PlayerId ||
        reg[2] == seats::PlayerId || reg[3] == seats::PlayerId) return false;
    const bool attacker = reg[1] == seats::PartnerId && role != Role::Defender;
    const bool defender = reg[2] == seats::PartnerId && role != Role::Attacker;
    if ((!attacker && !defender) || !CurrentEvent(frame)) return false;

    const auto action = reg[10];
    unsigned generation{}, currentGeneration{};
    Handles handles{}, currentHandles{};
    if (!mem::Read(action + 0x94, generation) || !generation || !mem::Read(action + 0x1108, handles)) return false;
    std::array<std::uintptr_t, 4> bodies{};
    for (std::size_t i = 0; i < handles.size(); ++i) {
        Id actorId{};
        if (handles[i].slot || handles[i].generation) {
            bodies[i] = mem::Resolve(handles[i]);
            if (!bodies[i] || bodies[i] == local || !mem::Read(bodies[i] + 0xc0, actorId) ||
                !actorId || actorId == seats::PlayerId) return false;
        }
        if (i < 2 && actorId != reg[i + 1]) return false;
    }
    if (!((attacker && bodies[0] == partner) || (defender && bodies[1] == partner)) ||
        !r26_melee_camera::IsRemoteRequester(partner)) return false;
    if (!mem::Read(action + 0x94, currentGeneration) || currentGeneration != generation ||
        !mem::Read(action + 0x1108, currentHandles) || currentHandles != handles) return false;
    for (std::size_t i = 0; i < handles.size(); ++i) if (mem::Resolve(handles[i]) != bodies[i]) return false;
    return mem::Player(0) == local && mem::Player(1) == partner && CurrentEvent(frame);
}

template<auto Stock>
bool Dispatch(void* object, const Id* args, unsigned count, Id* result, void* context, Id caller) {
    const auto native = reinterpret_cast<std::uintptr_t>(object);
    if (native == mem::game + DisableObject && context == object && caller == CallFfReturn &&
        count == 1 && args && result) {
        const auto error = GetLastError();
        const auto argv = reinterpret_cast<std::uintptr_t>(args);
        // The retail melee evaluator supplies register 49 as argv and register 12 as
        // both callee and destination. The pointers identify this invocation even when nested.
        Frame frame{};
        Id command{};
        std::uintptr_t entry{};
        if (argv >= ArgOffset && reinterpret_cast<std::uintptr_t>(result) == argv - ArgOffset + ResultOffset &&
            mem::Read(argv, command) && command == Camera && mem::Read(native + 8, entry) &&
            entry == mem::game + DisableNative && mem::Read(argv - ArgOffset, frame) &&
            frame.registers[12] == native) {
            if (const auto* form = AtCameraCommand(frame)) {
                const bool owns=PartnerOwns(frame,form->role);
                const auto attacker=frame.registers[1],defender=frame.registers[2];
                Id owner=0;
                switch(form->role){
                case Role::Attacker:owner=attacker;break;
                case Role::Defender:owner=defender;break;
                case Role::Either:
                    if(attacker==seats::PlayerId||defender==seats::PlayerId)owner=seats::PlayerId;
                    else if(attacker==seats::PartnerId||defender==seats::PartnerId)owner=seats::PartnerId;
                    break;
                }
                auto decision=melee_camera_events::Script(owner,{attacker,defender});
                decision.action=frame.registers[10];decision.eventRow=frame.registers[11];
                decision.definition=frame.registers[0];decision.callback=frame.function;
                decision.third=frame.registers[3];decision.tested=1+unsigned(form->role);
                if (owns && mem::Write(reinterpret_cast<std::uintptr_t>(result), Id{})) {
                    skippedLocks.fetch_add(1, std::memory_order_relaxed);
                    melee_camera_events::Finish(decision,true);
                    SetLastError(error);
                    return true; // The bound native returns zero and the adapter reports success.
                }
                keptLocks.fetch_add(1, std::memory_order_relaxed);
                SetLastError(error);
                const bool answer=Stock(object,args,count,result,context,caller);
                decision.detail.returned=answer;
                melee_camera_events::Finish(decision,false);
                if(decision.event.seat==melee_camera_events::Seat::Physical)
                    victim_camera::Request(victim_camera::Kind::Lock,decision.event.physicalActor,
                        decision.physical.generation,caller,0,frame.nextPc,nullptr,nullptr,nullptr,answer,true,decision.event.tick);
                return answer;
            }
        }
        SetLastError(error);
    }
    const auto answer=Stock(object, args, count, result, context, caller);
    if(native==mem::game+DisableObject&&camera_history::On()){
        camera_history::Event event{};event.kind=camera_history::Kind::Setter;
        event.row.site=impact::Site::Lock;event.row.caller=caller;event.row.function=native;
        event.row.known=true;event.row.result=answer;event.row.context=reinterpret_cast<Id>(context);
        camera_history::Publish(event);
    }
    return answer;
}

inline std::string Stats() {
    std::ostringstream out;
    out << "{\"skippedLocks\":" << skippedLocks.load() << ",\"keptLocks\":" << keptLocks.load() << '}';
    return out.str();
}
}
