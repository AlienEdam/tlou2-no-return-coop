#pragma once
#include <Windows.h>
#include <array>
#include <cstdint>
#include <cstddef>
#include "../../pose_permissions.hpp"

namespace nr_enemy::segmented {
// Permission cache, not a lifetime cache. Plan/Live still validate this exact
// actor, generation, job, geometry and buffers on EVERY call. Native scratch
// moves inside large committed regions; VirtualQuery on those regions is costly.
// A cached region never authorizes an address which Plan has not just checked.
struct PermissionCache {
    static constexpr std::uint64_t RecheckMs=5000;
    using Region=nr_pose_permissions::Region;
    std::array<Region,8> regions{};unsigned cursor{};
    void Reset(){regions={};cursor=0;}
    static bool Query(std::uintptr_t at,Region& out){
        MEMORY_BASIC_INFORMATION info{};
        if(!VirtualQuery(reinterpret_cast<void*>(at),&info,sizeof(info)))return false;
        const auto p=info.Protect&0xff;const auto begin=reinterpret_cast<std::uintptr_t>(info.BaseAddress);
        if(info.State!=MEM_COMMIT||(info.Protect&(PAGE_GUARD|PAGE_NOACCESS))||(p!=PAGE_READWRITE&&p!=PAGE_WRITECOPY)
            ||!info.RegionSize||begin>UINTPTR_MAX-info.RegionSize)return false;
        out.begin=begin;out.end=begin+info.RegionSize;return out.begin<=at&&out.end>at;
    }
    template<class QueryFn> bool Check(std::uintptr_t at,std::size_t size,std::uint64_t now,QueryFn&& query,std::uint64_t& hits){
        if(at<0x10000||!size||size>65536||at>UINTPTR_MAX-size)return false;
        const auto end=at+size;
        while(at<end){
            const Region* found=nullptr;
            for(const auto& r:regions)if(r.begin<=at&&at<r.end&&now>=r.at&&now-r.at<RecheckMs){found=&r;break;}
            if(found){at=found->end;++hits;continue;}
            Region r{};
            if(!query(at,r)||r.begin>at||r.end<=at){Reset();return false;}
            if(!r.at)r.at=now;regions[cursor++%regions.size()]=r;at=r.end;
        }
        return true;
    }
};
}
