#pragma once
#include "tests_r210_session_evidence.hpp"

// r211: the busiest guarded reader is SEH-only again, as through r209. The page
// query cache stays in front of the one engine call that faulted (site 53).
namespace r211_tests {
inline constexpr char Marker[]="PASS r211 guarded native reads skip the page query cache";
inline void Run(){
    auto* a=static_cast<unsigned char*>(VirtualAlloc(nullptr,8192,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE));
    Check(a!=nullptr,"r211 fixture pages");
    const auto page=reinterpret_cast<std::uintptr_t>(a);
    DWORD old{};Check(bool(VirtualProtect(a+4096,4096,PAGE_NOACCESS,&old)),"r211 inaccessible fixture page");
    standalone::readable_pages::Forget(page,8192);
    *reinterpret_cast<std::uint32_t*>(a+16)=0x1234u;
    std::uint32_t v{};
    Check(native_join::native::Read(page+16,v)&&v==0x1234u,"r211 plain guarded read");
    Check(standalone::readable_pages::Slot(page)!=page,"r211 native read neither queries nor fills the page cache");
    Check(!native_join::native::Read(page+4096,v),"r211 inaccessible page refused by the SEH guard");
    Check(!native_join::native::Read(page+4094,v),"r211 read straddling into an inaccessible page refused");
    Check(!native_join::native::Read(0x100,v),"r211 low address refused");
    Check(standalone::readable_pages::Check(page,16)&&standalone::readable_pages::Slot(page)==page,"r211 explicit precheck still caches");
    standalone::readable_pages::Forget(page,8192);VirtualFree(a,0,MEM_RELEASE);
    std::cout<<Marker<<'\n';
}
}
