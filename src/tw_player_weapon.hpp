// SPDX-License-Identifier: GPL-3.0-only
// Twelve Weeks net-engine.cpp, applied to the No Return partner's typed player weapon.
#pragma once
#include "equipment_native.hpp"
#include "native-join-run/menu_document.hpp"
#include "tw_player_inputs.hpp"
namespace standalone::tw_player_weapon {
using Pin=tw_player_inputs::detail::Pin;
inline constexpr std::array<Pin,4> Pins{{
    {"get-attachment-point",0x1cd4870,0x99,0xabe32598f004bdf3ULL},
    {"weapon-hand",0x1161390,0xec,0xdf0582c3d1b4a79aULL},
    {"weapon-animation-type",0x1163a40,0x22,0x91a8e9dc6804000aULL},
    {"attach-object-to-point",0x1cd2140,0xc8,0x8b2fecea43ec3eddULL}
}};
inline bool Verify(std::uintptr_t base){
    return std::all_of(Pins.begin(),Pins.end(),[&](const Pin& pin){return tw_player_inputs::detail::Matches(base,pin);});
}
using equipment::Selected;
inline std::uint64_t WantHand(bool right,bool mirrored,unsigned animType){
    if(mirrored&&animType==1)right=!right;
    return right?native_join::menu::Sid("rightHand"):native_join::menu::Sid("leftHand");
}
inline bool Apply(native_join::native::Handle seat,std::uintptr_t actor,std::uint64_t id,bool mirrored){
    namespace mem=native_join::native;
    if(!id||!actor||mem::Seat(1)!=seat)return false;
    const auto item=Selected(seat,actor);
    if(!item.valid||item.switching||!item.object||item.id!=id)return false;
    using Arm=bool(__fastcall*)(std::uint64_t,std::uintptr_t);
    using Type=std::uint32_t(__fastcall*)(std::uintptr_t);
    using Get=std::uint64_t*(__fastcall*)(std::uintptr_t,std::uint64_t*);
    using Attach=char(__fastcall*)(std::uintptr_t,const char*,int,const char*,const mem::Handle*,std::uint64_t,const float*);
    static_assert(sizeof(mem::Handle)==16);
    __try{
        const auto base=mem::game;
        const bool right=reinterpret_cast<Arm>(base+Pins[1].rva)(id,0);
        const auto animType=mirrored?reinterpret_cast<Type>(base+Pins[2].rva)(item.object):0u;
        const auto want=WantHand(right,mirrored,animType);std::uint64_t current{};
        reinterpret_cast<Get>(base+Pins[0].rva)(item.object,&current);
        if(want==current)return true;
        if(mem::Seat(1)!=seat||mem::Resolve(seat)!=actor||Selected(seat,actor)!=item)return false;
        alignas(16) static constexpr std::array<float,8> identity{0,0,0,0,0,0,0,1};
        return reinterpret_cast<Attach>(base+Pins[3].rva)(item.object,"",0,"",&seat,want,identity.data())!=0;
    }__except(NR_FREEZE_FILTER(193, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
}
