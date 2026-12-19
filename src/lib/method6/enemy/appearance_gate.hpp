#pragma once
#include "appearance_native.hpp"
#include "appearance_gate_pins.hpp"
#include "practice.hpp"

// The pinned Eval interpreter increments frame->pc before CallFf, copies its
// persistent argument registers to a native-call scratch area, and returns the
// SAME frame on status 1. Yield before c-spawn-npc, restore pc to that opcode,
// and leave its destination and argument registers untouched. The real native
// runs normally on a later Eval. Nothing retains scratch pointers across calls.
namespace nr_appearance::gate {
using Adapter = bool(__fastcall*)(void*, const std::uint64_t*, std::uint32_t, std::uint64_t*, void*);
using HasTls = bool(__fastcall*)(unsigned);
using GetTls = void(__fastcall*)(unsigned, std::uintptr_t*);
using Query = bool(*)(std::uint64_t,std::uint64_t);
inline Adapter original{};
inline HasTls hasTls{};
inline GetTls getTls{};
inline Query waiting{};
inline std::atomic<bool> ready{};
inline std::atomic<std::uint64_t> yielded{}, refused{}, waitFailed{};
inline thread_local bool inside{};
struct Function { std::uintptr_t vtable{}, native{}; };
struct FrameCall {
    std::uintptr_t frame{}, lambda{}, code{};
    std::uint32_t pc{};
    std::uint64_t instruction{};
};
inline bool Writable(std::uintptr_t at, std::size_t size) {
    MEMORY_BASIC_INFORMATION info{};
    if (at < 0x10000 || at > UINTPTR_MAX - size || !VirtualQuery(reinterpret_cast<void*>(at), &info, sizeof(info))) return false;
    const auto protection = info.Protect & 0xff;
    const auto end = reinterpret_cast<std::uintptr_t>(info.BaseAddress) + info.RegionSize;
    return info.State == MEM_COMMIT && !(info.Protect & (PAGE_GUARD | PAGE_NOACCESS)) &&
        (protection == PAGE_READWRITE || protection == PAGE_WRITECOPY) && end >= at + size;
}
inline bool Inspect(void* object, const std::uint64_t* argv, std::uint32_t argc, std::uint64_t* result, void* context, FrameCall& call) {
    using native::Read;
    Function fn{};
    if (argc != 5 || object != context || !Read(reinterpret_cast<std::uintptr_t>(object), fn) ||
        fn.vtable != native::game + 0x2e5c490 || fn.native != native::game + 0x6295a0 || !hasTls || !getTls || !hasTls(6)) return false;
    getTls(6, &call.frame);
    std::uint64_t kind{}, marker{}, nativeObject{}, status{}; std::uint32_t count{};
    const auto args = reinterpret_cast<std::uintptr_t>(argv);
    if (!Read(call.frame, call.pc) || !call.pc || !Read(call.frame + 8, call.lambda) ||
        !Read(call.lambda, call.code) || !Read(call.lambda + 0x10, kind) || kind != 0x02284cbb38b9cf89ULL ||
        !Read(call.lambda + 0x28, marker) || marker != 0xdeadbeef1337f00dULL ||
        !Read(call.lambda + 0x34, count) || !count || count > 65536 || call.pc > count ||
        !Read(call.code + 8ULL * (call.pc - 1), call.instruction) || (call.instruction >> 32)) return false;
    const auto op = static_cast<unsigned>(call.instruction & 255);
    const auto dest = static_cast<unsigned>((call.instruction >> 8) & 255);
    const auto callee = static_cast<unsigned>((call.instruction >> 16) & 255);
    const auto arguments = static_cast<unsigned>((call.instruction >> 24) & 255);
    if (op != 28 || dest > 64 || callee > 64 || arguments != argc ||
        reinterpret_cast<std::uintptr_t>(result) != call.frame + 0x18 + 8ULL * dest ||
        !Read(call.frame + 0x18 + 8ULL * callee, nativeObject) || nativeObject != reinterpret_cast<std::uintptr_t>(object) ||
        !Read(args - 8, status) || status || !Writable(call.frame, 4) || !Writable(args - 8, 8)) return false;
    // Eval passes a copy of these registers. Check the entire five-argument
    // native contract, not just its spawner, before asking the scheduler to yield.
    for (unsigned i = 0; i < argc; ++i) {
        std::uint64_t a{}, b{};
        if (!Read(args + 8ULL * i, a) || !Read(call.frame + 0x1a0 + 8ULL * i, b) || a != b) return false;
    }
    return true;
}
// This one getter supplies the native wave's input. The script keeps the
// resulting ID, spawn events, reactions and normal scheduling.
using PracticeMapCheck=bool(*)(void*);
inline PracticeMapCheck practiceMapCheck{};
inline bool PracticeRoster(void* object, const std::uint64_t* argv, std::uint32_t argc,
                           std::uint64_t* result, void* context) {
    if(argc!=2 || !argv || !result || object!=context || !practiceMapCheck)return false;
    std::array<std::uint64_t,2> args{};
    if(!native::Read(reinterpret_cast<std::uintptr_t>(argv),args) ||
        args[0]!=boundary_graph::Sid("wave-npcs-ptr") || args[1]!=boundary_graph::Sid("self") ||
        !hasTls || !getTls || !hasTls(6))return false;
    std::uintptr_t frame{},lambda{},code{},symbols{};getTls(6,&frame);
    std::uint32_t pc{},count{};std::uint64_t kind{},marker{},opcode{};
    std::array<std::uint64_t,3> names{};
    if(!native::Read(frame,pc)||pc!=6 || !native::Read(frame+8,lambda) ||
        !native::Read(lambda,code)||!native::Read(lambda+8,symbols)||!native::Read(lambda+0x10,kind)||
        kind!=boundary_graph::Sid("function")||!native::Read(lambda+0x28,marker)||marker!=0xdeadbeef1337f00dull||
        !native::Read(lambda+0x34,count)||count!=0x263 ||!native::Read(code+5*8,opcode)||opcode!=0x200001c ||
        !native::Read(symbols,names)||names!=std::array<std::uint64_t,3>{boundary_graph::Sid("get-symbol"),args[0],args[1]}){
        ++nr_practice::state.waveMismatch;return false;
    }
    if(!practiceMapCheck(context))return false;
    return true;
}
inline bool Call(void* object, const std::uint64_t* argv, std::uint32_t argc, std::uint64_t* result, void* context, std::uintptr_t caller, bool* didYield=nullptr, bool* failed=nullptr, std::uintptr_t* refusedVm=nullptr) {
    if(ready && !inside && nr_practice::state.token && caller==0x14b741d &&
        PracticeRoster(object,argv,argc,result,context)){
        const bool ok=original(object,argv,argc,result,context);
        if(ok)*result=nr_practice::state.Wave();
        return ok;
    }
    Function fn{};
    if (!ready || inside || caller != 0x14b741d || !waiting ||
        !native::Read(reinterpret_cast<std::uintptr_t>(object), fn) || fn.native != native::game + 0x6295a0)
        return original(object, argv, argc, result, context);
    FrameCall frame{};
    if (!Inspect(object, argv, argc, result, context, frame)) {
        // TLS may identify the caller even when its registers cannot be used for a yield.
        if(refusedVm)*refusedVm=frame.frame;
        if(failed)*failed=true;
        ++refused; return original(object, argv, argc, result, context);
    }
    std::uint64_t spawner{};
    if (!native::Read(reinterpret_cast<std::uintptr_t>(argv), spawner) || !waiting(spawner,frame.frame)) return original(object, argv, argc, result, context);
    // Use the native adapter to establish/restore its TLS scope as usual, but
    // direct wait-one-frame's boolean to call-local storage, never the actor slot.
    Function wait{native::game + 0x2e5c490, native::game + 0x2000840};
    std::uint64_t ignored{};
    inside = true;
    __try { original(&wait, argv, 0, &ignored, &wait); }
    __finally { inside = false; }
    std::uint64_t status{};
    if (native::Read(reinterpret_cast<std::uintptr_t>(argv) - 8, status) && status == 1) {
        // Same script thread owns this frame. No game call occurs between the
        // final validation and these writes; cancellation runs through Eval.
        *reinterpret_cast<std::uint32_t*>(frame.frame) = frame.pc - 1;
        if(didYield)*didYield=true;
        ++yielded; return true;
    }
    // wait-one-frame can decline outside a schedulable coroutine. It then sets
    // status 2 (abort); restore the original zero marker and run the real spawn.
    *reinterpret_cast<std::uint64_t*>(reinterpret_cast<std::uintptr_t>(argv) - 8) = 0;
    if(failed)*failed=true;
    ++waitFailed; return original(object, argv, argc, result, context);
}
inline bool __fastcall Hook(void* object, const std::uint64_t* argv, std::uint32_t argc, std::uint64_t* result, void* context) {
    return Call(object, argv, argc, result, context, reinterpret_cast<std::uintptr_t>(_ReturnAddress()) - native::game);
}
inline bool Install(Query query) {
    for (const auto& pin : pins::GatePins) if (!native::Pin(pin)) return false;
    hasTls = reinterpret_cast<HasTls>(native::game + 0x1235360);
    getTls = reinterpret_cast<GetTls>(native::game + 0x1235bb0);
    waiting = query;
    if (MH_CreateHook(reinterpret_cast<void*>(native::game + 0x1613510), reinterpret_cast<void*>(&Hook), reinterpret_cast<void**>(&original)) != MH_OK) return false;
    ready = true; return true;
}
inline std::string Json() {
    return "{\"ready\":" + std::string(ready ? "true" : "false") + ",\"yielded\":" + std::to_string(yielded.load()) +
        ",\"refused\":" + std::to_string(refused.load()) + ",\"waitFailed\":" + std::to_string(waitFailed.load()) + "}";
}
}
