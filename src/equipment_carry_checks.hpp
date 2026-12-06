#pragma once
#include "lib/run-join/encounter-join/pins.hpp"
#include "tw_player_locator.hpp"

namespace standalone::equipment {
using encounter_join_pin::Target;
#include "equipment_carry_pins.inl"
inline bool VerifyCarryRetail(std::uintptr_t base){
    if(!base)return false;
    for(const auto& p:CarryCalls){
        const auto* bytes=reinterpret_cast<const std::uint8_t*>(base+p.rva);
        std::uint64_t hash=0xcbf29ce484222325ULL;
        for(unsigned i=0;i<p.length;++i)hash=(hash^bytes[i])*0x100000001b3ULL;
        if(hash!=p.fingerprint)return false;
    }
    return tw_player_locator::MatchImagePointers(base,[&](auto code){
        std::uintptr_t point{},lookup{};
        return native_join::native::Read(base+0x2cb9600+0x60,point)&&point==code+0xbc7b60&&
               native_join::native::Read(base+0x2cb9600+0xe8,lookup)&&lookup==code+0xbc7ac0;
    });
}
}
