// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/partner_backpack_vm.hpp"
#include "../src/partner_backpack_measure.hpp"

namespace backpack_palette_route {
// From the independently decoded retail scheduler. The adjacent null-source call and
// the stock copy entry must still contain retail bytes in both startup profiles.
using namespace standalone::partner_backpack;
inline unsigned forwarded{};
inline std::uint64_t __fastcall Stock(void* a,void* b,void* src,unsigned segment,unsigned flags){
    if(a||b||src||segment!=31||flags!=4||GetLastError()!=514)return 0;
    ++forwarded;SetLastError(915);return 712;
}
inline bool Check(std::uintptr_t base,bool installed){
    constexpr std::array<std::uint8_t,5> original{0xe8,0xd8,0xeb,0xff,0xff},empty{0xe8,0x43,0xee,0xff,0xff};
    constexpr std::array<std::uint8_t,5> entry{0x40,0x55,0x53,0x56,0x57};
    const auto* call=reinterpret_cast<const std::uint8_t*>(base+0x169aff3);
    if(std::memcmp(reinterpret_cast<const void*>(base+0x169ad88),empty.data(),empty.size())||
       std::memcmp(reinterpret_cast<const void*>(base+0x1699bd0),entry.data(),entry.size()))return false;
    if(!installed)return !std::memcmp(call,original.data(),original.size());
    if(!std::memcmp(call,original.data(),original.size())||call[0]!=0xe8)return false;
    std::int32_t offset{};std::memcpy(&offset,call+1,sizeof(offset));
    const auto* relay=reinterpret_cast<const std::uint8_t*>(base+0x169aff8+offset);
    constexpr std::array<std::uint8_t,6> jump{0xff,0x25,0,0,0,0};
    if(std::memcmp(relay,jump.data(),jump.size()))return false;
    CopyPalette callback{};std::memcpy(&callback,relay+jump.size(),sizeof(callback));
    HMODULE module{};
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(callback),&module)||module!=GetModuleHandleW(nullptr))return false;
    // Invoke the resolved plugin callback with a test stock function. The mapped retail image is data only.
    const auto previous=stockSkinCopy;stockSkinCopy=Stock;
    const bool supported=standalone::backpack_track::negotiated.exchange(true);
    const auto count=measure::paletteDispatches.load();const auto calls=forwarded;SetLastError(514);
    const auto result=callback(nullptr,nullptr,nullptr,31,4);const auto error=GetLastError();
    standalone::backpack_track::negotiated=supported;stockSkinCopy=previous;
    return result==712&&error==915&&forwarded==calls+1&&measure::paletteDispatches.load()==count+1;
}
}
