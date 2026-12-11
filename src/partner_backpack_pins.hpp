#pragma once
#include "bystander_clip_pins.hpp"
#include "retail_pins.hpp"
namespace standalone::partner_backpack {
// The inventory layer uses these five VM calls. Human alignment has a separate
// entry that can already be instrumented when the first inventory frame runs.
inline bool VerifyPlaybackScripts(std::uintptr_t base){
    using namespace bystander::clips;
    constexpr std::array calls{Allocate,Animate,Length,GetPhase,Stop};
    return base&&std::all_of(calls.begin(),calls.end(),[&](Call call){
        return tw_player_inputs::detail::Matches(base,bystander::clips::Pins[call]);
    });
}
using Pin=tw_player_inputs::detail::Pin;
#include "partner_backpack_pins.inl"
inline constexpr std::array DrawPins{
    Pin{"ProcessBackpack hides the drawn model before its flag",0x11590d0,0x1d,0x5a77e010c7755011ULL},
    Pin{"ProcessBackpack shows the drawn model before its flag",0x1159e30,0x1d,0x443ff07663fb6249ULL},
    Pin{"ordinary noninventory pose forces controller stow",0xafb800,0x38,0xedcd57ec00eafb57ULL},
    Pin{"private backpack factory site with typed actor and look",0xafda06,0x20,0x0199e378ef8b26f7ULL},
    Pin{"actor stored in backpack initial data and descriptor",0xafd811,0xf0,0x9e62c5d13a6c261cULL},
    Pin{"process factory descriptor keeps typed parent data",0x14cd2a0,0x80,0xa210dee30d2af10dULL},
    Pin{"stock per-character backpack look overrides",0xafd8e6,0x120,0x019ba6c986d9fe0dULL},
    Pin{"local installed backpack override table lookup",0x1357750,0x25,0x0d22b38b3048fd14ULL},
    Pin{"ProcessBackpack base render hide",0x1b056a0,0x21,0xbbb2b9e9aa0a016bULL},
    Pin{"ProcessBackpack base render show",0x1b134e0,0x11,0x14079bd9bb75e3ceULL},
    Pin{"model hide view-channel masks",0x1482ad0,0x34,0x8a5f156b036d1800ULL},
    Pin{"model show view-channel masks",0x1488420,0x30,0xafc7b53c7dae5284ULL},
    Pin{"per-part view visibility gates",0x1486dd0,0x58,0x73e3f07062328406ULL},
    Pin{"actor lookup of worn material",0xda7100,0xa5,0x5f50e79edcadb566ULL},
    Pin{"hide only named worn part in view",0x1482a30,0x9b,0xf262055aa51a42cbULL},
    Pin{"ordinary Inventory tag and close-state reconciliation",0xb00980,0x1f0,0x3bf1603fec6ee4b3ULL},
    Pin{"backpack controller retires its prior private prop handle",0xafc5b0,0x21,0xf6c689c353c79b5aULL},
    Pin{"stock generation-checked private prop retirement",0x1341480,0x34,0xad705d2911b2ba58ULL},
};
// Unrelocated image maps keep the retail image base in their vtable slots.
inline bool Verify(std::uintptr_t base,std::uintptr_t preferred=0){
    if(!base||!std::all_of(Pins.begin(),Pins.end(),[&](const Pin& value){return tw_player_inputs::detail::Matches(base,value);}))return false;
    if(!std::all_of(DrawPins.begin(),DrawPins.end(),[&](const Pin& value){return tw_player_inputs::detail::Matches(base,value);}))return false;
    for(const auto& pin:retail::backpack::inventoryRenderPins)if(!pin_match::Matches(base,pin))return false;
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
    return slot(0x2c99d98+0xb8,0xaff010)&&slot(0x2c99d98+0xc0,0xaff400)&&slot(0x2da2f90+0x1f0,0x3582e0)&&
        slot(0x2c99d98+0x30,0xafc5b0)&&slot(0x2da2f90+0x970,0x1159e30)&&slot(0x2da2f90+0x978,0x11590d0)&&
        slot(0x2da2f90+0x600,retail::backpack::propAttachmentJob)&&slot(0x2da3b88+0x20,retail::backpack::propPoseJob);
}
}
