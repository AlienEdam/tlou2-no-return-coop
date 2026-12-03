#pragma once
#include "tests_r212_root_precheck.hpp"

// r213: the player animation replay reader (site 9) and the player asset reader
// (site 26) are SEH-only again, exactly as in r209. With P2 joined they run every
// frame; r210's page query in front of them cost the hideout most of its frame rate.
namespace r213_tests {
inline constexpr char Marker[]="PASS r213 player replay and asset readers skip the page query cache";
inline void Run(){
    auto* a=static_cast<unsigned char*>(VirtualAlloc(nullptr,8192,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
    Check(a!=nullptr,"r213 fixture pages");
    const auto page=reinterpret_cast<std::uintptr_t>(a);
    DWORD old{};Check(bool(VirtualProtect(a+4096,4096,PAGE_NOACCESS,&old)),"r213 inaccessible fixture page");
    standalone::readable_pages::Forget(page,8192);
    *reinterpret_cast<std::uintptr_t*>(a+64)=0x1122334455667788ULL;
    std::uintptr_t v{};
    Check(nr_replay::ReadQ(page+64,v)&&v==0x1122334455667788ULL,"r213 replay read");
    Check(!nr_replay::ReadQ(page+4096,v),"r213 replay read of an inaccessible page refused");
    Check(!nr_replay::ReadQ(0x100,v),"r213 replay low address refused");
    Check(standalone::readable_pages::Slot(page)!=page&&standalone::readable_pages::Slot(page+4096)!=page+4096,"r213 replay reads make no page query");
    VirtualFree(a,0,MEM_RELEASE);
    std::cout<<Marker<<'\n';
}
}
