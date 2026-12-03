#pragma once
#include "native-join-run/native_memory.hpp"
#include "retail_pins.hpp"
#include <atomic>
#include <string_view>
#include <windows.h>

namespace standalone::player_dodge::dodge_callback {
inline constexpr std::uintptr_t MergeCall=0xeeefbf, MergeCallee=0x1ce5c50;
inline constexpr std::uintptr_t EventCall=0xee5034, EventCallee=0x366ff0;
inline constexpr std::array<unsigned char,25> MergeBytes{
    0x48,0x8b,0xc8,0xe8,0x8c,0x6c,0xdf,0x00,0x48,0x8b,0xf8,0xeb,
    0x03,0x49,0x8b,0xfe,0x48,0x85,0xff,0x48,0x0f,0x44,0x7c,0x24,0x50};
inline constexpr std::array<unsigned char,23> EventBytes{
    0xe8,0xb7,0x1f,0x48,0xff,0xc5,0xf8,0x10,0x84,0x24,0x80,0x00,
    0x00,0x00,0xc4,0xc1,0x78,0x11,0x85,0x18,0x11,0x00,0x00};
template<class Read> bool VerifySites(std::string_view imageHash,Read read){
    auto merge=MergeBytes;auto event=EventBytes;
    return imageHash==retail::gameHash&&read(MergeCall-3,merge)&&merge==MergeBytes&&
        read(EventCall,event)&&event==EventBytes;
}

using TypeCheck=std::uintptr_t(__fastcall*)(std::uintptr_t);
using MakeHandle=std::uintptr_t(__fastcall*)(std::uintptr_t,std::uintptr_t);
inline TypeCheck typeCheck{};
inline MakeHandle makeHandle{};
inline bool ready{};
extern "C" void NrSignedDodgeTypeCheckEntry();
extern "C" void NrObserveDodgeEventEntry();
extern "C" std::uintptr_t NrSignedDodgeTypeCheck(std::uintptr_t,const void*,std::uintptr_t,
    std::uintptr_t,std::uintptr_t);
extern "C" std::uintptr_t NrObserveDodgeEvent(std::uintptr_t,std::uintptr_t,std::uintptr_t);

struct Opening {
    const void* descriptor{};
    std::uintptr_t attacker{},defender{};
    const void* binding{};
    bool(*stillBound)(const void*){};
    std::uintptr_t action{};
    std::uint64_t eventRetargets{};
};
inline thread_local Opening* active{};
inline std::atomic<std::uint64_t> dodgeCallbackTargetsKept{},dodgeCallbackAgreed{},dodgeCallbackNull{},
    dodgeEventRetargetsInScope{},dodgeScopeRefusals{};
inline std::atomic<const char*> lastRefusal{};
inline void Refuse(const char* reason){++dodgeScopeRefusals;lastRefusal=reason;}
inline const char* LastRefusal(){const auto reason=lastRefusal.load();return reason?reason:"";}

enum class Merge { Stock, Null, Agreed, Fallback };
inline Merge Decide(const Opening* scope,const void* descriptor,std::uintptr_t attacker,
                    std::uintptr_t fallback,std::uintptr_t selected){
    if(!scope||!descriptor||scope->descriptor!=descriptor||scope->attacker!=attacker||
       !fallback||scope->defender!=fallback)return Merge::Stock;
    if(!selected)return Merge::Null;
    return selected==fallback?Merge::Agreed:Merge::Fallback;
}

class Scope {
    Opening* const previous_;
public:
    explicit Scope(Opening* next):previous_(active){active=next;}
    Scope(const Scope&)=delete;
    Scope& operator=(const Scope&)=delete;
    ~Scope(){active=previous_;}
    Opening* Previous()const{return previous_;}
};
// An outer native handler can catch a Windows exception even in an /EHsc build.
// Restore the TLS pointer during that unwind as well as during ordinary C++ returns.
template<class Stock> std::uintptr_t InvokeStock(const Stock& stock,Opening* previous){
    __try{return stock();}
    __finally{if(AbnormalTermination())active=previous;}
}
template<class Stock> std::uintptr_t CallStock(Opening* opening,const Stock& stock){
    if(!opening&&!active)return stock();
    const Scope scope(opening);
    return InvokeStock(stock,scope.Previous());
}
}
