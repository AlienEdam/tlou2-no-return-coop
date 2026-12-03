#pragma once
#include <windows.h>
#include <array>
#include <cstdint>
#include <limits>

// All three high-volume guarded readers keep their SEH fallback. Cache only a
// page that was readable. If protection changes, forget it on the caught read.
namespace standalone::readable_pages {
inline constexpr std::uintptr_t PageSize=4096;
inline thread_local std::array<std::uintptr_t,64> pages{};
inline auto& Slot(std::uintptr_t page){return pages[(page/PageSize)%pages.size()];}
inline bool AddressRange(std::uintptr_t at,std::size_t size){
    return at>=0x10000&&size&&size-1<=(std::numeric_limits<std::uintptr_t>::max)()-at;
}
inline bool Check(std::uintptr_t at,std::size_t size){
    if(!AddressRange(at,size))return false;
    const auto last=(at+size-1)&~(PageSize-1);
    for(auto page=at&~(PageSize-1);;page+=PageSize){
        if(Slot(page)!=page){
            MEMORY_BASIC_INFORMATION info{};
            const auto error=GetLastError();
            const auto queried=VirtualQuery(reinterpret_cast<const void*>(page),&info,sizeof info);
            SetLastError(error);
            constexpr DWORD readable=PAGE_READONLY|PAGE_READWRITE|PAGE_WRITECOPY|PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY;
            if(!queried||info.State!=MEM_COMMIT||(info.Protect&PAGE_GUARD)||!(info.Protect&readable))return false;
            Slot(page)=page;
        }
        if(page==last)return true;
    }
}
inline void Forget(std::uintptr_t at,std::size_t size){
    if(!AddressRange(at,size))return;
    const auto last=(at+size-1)&~(PageSize-1);
    for(auto page=at&~(PageSize-1);;page+=PageSize){
        if(Slot(page)==page)Slot(page)=0;
        if(page==last)return;
    }
}
}
