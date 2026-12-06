#pragma once
#include "appearance_native.hpp"
#include <intrin.h>

namespace nr_enemy::segmented::modifiers {
// The captured rows already include the host's native look-at/IK pass. The
// copy-out must not apply the replica's independent pass to those rows again.
// Scope is per thread and per exact job; no shared engine flags are changed.
inline constexpr std::uintptr_t EntryRva=0x189ef10,CallerRva=0x1699f0d;
using Original=void*(__fastcall*)(void*,void*,void*);
inline Original original{};inline std::uintptr_t game{};inline bool ready{};
struct Scope;
inline thread_local Scope* current{};
struct Scope {
    Scope* previous{current};std::uintptr_t source{};unsigned segment{};
    Scope(){current=this;}
    ~Scope(){current=previous;}
    void Activate(std::uintptr_t job,unsigned part){source=job;segment=part;}
    Scope(const Scope&)=delete;Scope& operator=(const Scope&)=delete;
};
inline std::atomic<std::uint64_t> suppressed{},resultRefused{};
inline std::array<std::atomic<std::uint64_t>,8> segments{};
inline bool Result(void* out){
    // Audited native no-op path writes uint32 zero and returns this pointer.
    __try{*static_cast<std::uint32_t*>(out)=0;return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline void* Invoke(Original function,void* out,void* source,void* input,std::uintptr_t caller){
    const auto error=GetLastError();
    if(current&&current->source&&current->source==reinterpret_cast<std::uintptr_t>(source)&&
        current->segment<segments.size()&&game&&caller==game+CallerRva){
        if(Result(out)){++suppressed;++segments[current->segment];SetLastError(error);return out;}
        ++resultRefused;
    }
    SetLastError(error);return function(out,source,input);
}
inline void* __fastcall Hook(void* out,void* source,void* input){
    return Invoke(original,out,source,input,reinterpret_cast<std::uintptr_t>(_ReturnAddress()));
}
struct Pin {std::uintptr_t rva;unsigned size;std::uint64_t fnv;};
inline constexpr std::array<Pin,3> Pins{{
    {0x189ef10,0x40,0x3a28fe29cf4f9f1fULL},
    {0x1699e3d,0xd0,0x22b274bdf8a3e956ULL},
    {0x189f0b7,0x22,0x90b6628046cde348ULL}
}};
inline bool PinsMatch(std::uintptr_t base){
    for(const auto& p:Pins){std::array<unsigned char,208> bytes{};
        if(!nr_appearance::native::Read(base+p.rva,bytes.data(),p.size)||nr_appearance::native::Hash(bytes.data(),p.size)!=p.fnv)return false;}
    return true;
}
inline bool Install(std::uintptr_t base){
    if(!PinsMatch(base)||MH_CreateHook(reinterpret_cast<void*>(base+EntryRva),reinterpret_cast<void*>(&Hook),reinterpret_cast<void**>(&original))!=MH_OK)return false;
    game=base;ready=true;return true;
}
inline std::string Json(){
    std::string parts;for(const auto& v:segments){if(!parts.empty())parts+=',';parts+=std::to_string(v.load());}
    return "{\"policy\":\"host_resolved_exact_job\",\"ready\":"+std::string(ready?"true":"false")+
        ",\"suppressed\":"+std::to_string(suppressed.load())+",\"segments\":["+parts+
        "],\"resultRefused\":"+std::to_string(resultRefused.load())+"}";
}
}
