#pragma once
#include "tests_r211_native_reads.hpp"

// r212: the pose-getter precheck reads the BoundFrame and the parent's first
// bytes through the SEH-guarded reader. It never asks Windows about pages, so
// a cache collision between actors cannot turn into a VirtualQuery per call.
namespace r212_tests {
inline constexpr char Marker[]="PASS r212 root parent precheck uses guarded reads without page queries";
inline void Run(){
    auto* a=static_cast<unsigned char*>(VirtualAlloc(nullptr,8192,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
    Check(a!=nullptr,"r212 fixture pages");
    const auto page=reinterpret_cast<std::uintptr_t>(a);
    DWORD old{};Check(bool(VirtualProtect(a+4096,4096,PAGE_NOACCESS,&old)),"r212 inaccessible fixture page");
    standalone::readable_pages::Forget(page,8192);
    std::array<std::uintptr_t,3> table{};
    // A valid frame with a null parent is readable, and no page is cached.
    *reinterpret_cast<std::uint32_t*>(a+0x108)=1;
    Check(standalone::enemy_animation::RootParentReadable(page,reinterpret_cast<std::uintptr_t>(table.data())),"r212 null parent frame");
    Check(standalone::readable_pages::Slot(page)!=page,"r212 precheck makes no page query");
    // A frame whose 0x50-byte span crosses into an inaccessible page is refused.
    const auto edge=page+4096-0x100-0x20;
    *reinterpret_cast<std::uint32_t*>(edge+0x108)=1;
    Check(!standalone::enemy_animation::RootParentReadable(edge,reinterpret_cast<std::uintptr_t>(table.data())),"r212 frame crossing an inaccessible page");
    // A parent on an inaccessible page is refused before the stock getter.
    table[1]=page+4096;
    Check(!standalone::enemy_animation::RootParentReadable(page,reinterpret_cast<std::uintptr_t>(table.data())),"r212 inaccessible parent");
    // A readable parent whose generation matches is accepted.
    table[1]=page+0x400;*reinterpret_cast<std::uint32_t*>(a+0x10c)=7;*reinterpret_cast<std::uint32_t*>(a+0x440)=7;
    Check(standalone::enemy_animation::RootParentReadable(page,reinterpret_cast<std::uintptr_t>(table.data())),"r212 readable matching parent");
    *reinterpret_cast<std::uint32_t*>(a+0x108)=0xffffffffu;
    Check(!standalone::enemy_animation::RootParentReadable(page,reinterpret_cast<std::uintptr_t>(table.data())),"r212 malformed parent index");
    Check(standalone::readable_pages::Slot(page)!=page&&standalone::readable_pages::Slot(page+4096)!=page+4096,"r212 no page cached by the precheck");
    VirtualFree(a,0,MEM_RELEASE);
    std::cout<<Marker<<'\n';
}
}
