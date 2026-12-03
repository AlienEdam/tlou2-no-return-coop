#pragma once
#include <windows.h>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include "run-join/native-encounter-join/pins.hpp"
#include "r15_script_context.hpp"

namespace standalone::script_clock {
struct Wrapper {
    std::uintptr_t entry;
    std::size_t length;
    std::uint64_t fingerprint;
};
// These whole-wrapper fingerprints start at the entry registered with the VM.
// r97 deliberately fingerprints current-time's body 16 bytes after its entry.
inline constexpr Wrapper CurrentTime{0xd3afb0,0xa5,0xbde95a0ca5e66cc5ULL};
inline constexpr Wrapper SetMultiplier{0x423f00,0x13b,0x40277ab60535b0fbULL};
static_assert(CurrentTime.entry+encounter_join_pin::BodySkip==encounter_join_pin::GameClockNow.rva);
static_assert(CurrentTime.length==encounter_join_pin::BodySkip+encounter_join_pin::GameClockNow.length);
static_assert(SetMultiplier.entry==encounter_join_pin::SetClock.rva&&
              SetMultiplier.length==encounter_join_pin::SetClock.length&&
              SetMultiplier.fingerprint==encounter_join_pin::SetClock.fingerprint);

using Function=std::uint64_t*(__fastcall*)(std::uint64_t*,std::uint64_t,const std::uint64_t*,void*);
inline int ClockException(const EXCEPTION_POINTERS* info,Function target){
    if(!info||!info->ExceptionRecord||!target)return EXCEPTION_CONTINUE_SEARCH;
    const auto* record=info->ExceptionRecord;
    if(record->ExceptionCode!=EXCEPTION_ILLEGAL_INSTRUCTION)return r15_context::NativeException(record->ExceptionCode);
    // A refused instruction at this clock entry cannot have established SsArgs.
    // Faults in a callee, a live retail frame, or another fiber retain their origin.
    return record->ExceptionAddress==reinterpret_cast<void*>(target)&&r15_context::OwnsIdleFrame()?
        EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH;
}
// Keep SEH in a separate frame so an exception in a correctly entered native
// returns a refusal to the script callback. Binding verifies the entire prologue
// before any call; normal unwind recovery relies on entering through that prologue.
__declspec(noinline) inline bool Invoke(Function fn,void* vm,std::uint64_t arg,std::uint64_t& value){
    if(!fn||!vm)return false;
    alignas(16) std::uint64_t out[2]{UINT64_MAX,0};
    __try{
        if(fn(out,1,&arg,vm)!=out)return false;
        value=out[0];return true;
    }__except(NR_FREEZE_FILTER(173, ClockException(GetExceptionInformation(),fn))){return false;}
}
struct Dispatch {
    Function current{},multiplier{};
    template<class Matches> bool Bind(std::uintptr_t image,Matches&& matches){
        current=multiplier=nullptr;
        if(!image||!matches(CurrentTime)||!matches(SetMultiplier))return false;
        current=reinterpret_cast<Function>(image+CurrentTime.entry);
        multiplier=reinterpret_cast<Function>(image+SetMultiplier.entry);return true;
    }
    bool Read(void* vm,float& seconds) const {
        std::uint64_t value{};
        if(!Invoke(current,vm,1,value))return false;
        const float result=std::bit_cast<float>(static_cast<std::uint32_t>(value));
        if(!std::isfinite(result)||result<0||result>=1.0e13f)return false;
        seconds=result;return true;
    }
    bool Set(void* vm,float rate) const {
        if(!(rate>0.f&&rate<=1.f))return false;
        std::uint64_t value{};
        return Invoke(multiplier,vm,std::bit_cast<std::uint32_t>(rate),value)&&value==1;
    }
};
inline Dispatch native;
}
