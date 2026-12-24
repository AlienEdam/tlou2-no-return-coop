#pragma once
#include <cmath>
#include <cstdint>

// NavCharacter::UpdateRootLocator counts airborne seconds on the actor. Past
// 1.5 s it may put the body back on its navigation mesh. Past 3 s, when that
// recovery is refused, it kills the body with no attacker. A guest copy can
// hang in the air while its host is climbing or dropping, so only the host's
// own body may die this way. Allow the recovery and hold the count below the kill.
namespace standalone::fall_guard {
inline constexpr std::uintptr_t UpdateSlot=0x1320,Update=0x1d59650,Timer=0x1df4;
inline constexpr float Recover=1.5f,Kill=3.f,Hold=2.f;
static_assert(Recover<Hold&&Hold<Kill);
template<class Read,class Write>
bool Keep(std::uintptr_t base,std::uintptr_t actor,Read read,Write write){
    std::uintptr_t table{},update{};float airborne{};
    // Classes without this exact update keep no such count at this offset.
    if(!base||!actor||!read(actor,table)||!table||!read(table+UpdateSlot,update)||update!=base+Update||
       !read(actor+Timer,airborne)||!std::isfinite(airborne)||airborne<=Hold)return false;
    return write(actor+Timer,Hold);
}
}
