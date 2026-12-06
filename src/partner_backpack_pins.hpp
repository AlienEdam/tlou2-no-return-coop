#pragma once
#include "tw_player_inputs.hpp"
namespace standalone::partner_backpack {
using Pin=tw_player_inputs::detail::Pin;
#include "partner_backpack_pins.inl"
// Unrelocated image maps keep the retail image base in their vtable slots.
inline bool Verify(std::uintptr_t base,std::uintptr_t preferred=0){
    if(!base||!std::all_of(Pins.begin(),Pins.end(),[&](const Pin& value){return tw_player_inputs::detail::Matches(base,value);}))return false;
    if(!preferred){
        IMAGE_DOS_HEADER dos{};IMAGE_NT_HEADERS64 nt{};
        if(!native_join::native::Read(base,dos)||dos.e_magic!=IMAGE_DOS_SIGNATURE||dos.e_lfanew<=0||dos.e_lfanew>65536||
           !native_join::native::Read(base+dos.e_lfanew,nt)||nt.Signature!=IMAGE_NT_SIGNATURE||
           nt.OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC)return false;
        preferred=static_cast<std::uintptr_t>(nt.OptionalHeader.ImageBase);
    }
    const auto slot=[&](std::uintptr_t at,std::uintptr_t expected){
        std::uintptr_t value{};
        return native_join::native::Read(base+at,value)&&(value==base+expected||(preferred&&value==preferred+expected));
    };
    return slot(0x2c99d98+0xb8,0xaff010)&&slot(0x2c99d98+0xc0,0xaff400)&&slot(0x2da2f90+0x1f0,0x3582e0);
}
}
