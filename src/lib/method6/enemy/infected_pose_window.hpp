#pragma once
#include <Windows.h>
#include <array>
#include <atomic>
#include <cstdint>

namespace nr_infected_pose {
// A native animation job and its post-animation callback can run on different workers.
// Keep only local identity and authored IDs. Clip asset addresses never leave a job.
struct Issue {
    std::uint32_t skeleton{}, jobHierarchy{}, authoredHierarchy{};
    std::uint64_t clip{};
    std::uint32_t sourceUs{};
    explicit operator bool() const { return clip && skeleton && jobHierarchy && authoredHierarchy && jobHierarchy != authoredHierarchy; }
};
struct Job {
    std::uintptr_t actor{};
    std::uint64_t binding{}, at{};
    Issue issue{};
    bool host{};
    std::uint64_t stream{};
};
struct Entry {
    SRWLOCK lock=SRWLOCK_INIT;
    Job job{};
};
inline std::array<Entry,32> entries{};
inline std::atomic<std::uint64_t> sourceJobs{}, guestJobs{}, nameRefusals{}, sourceRefusals{}, dataRefusals{}, hierarchyRefusals{};
inline constexpr std::uint64_t LifetimeMs=150;
inline void Observe(unsigned slot,const Job& next){
    if(slot>=entries.size()||!next.actor||!next.binding||!next.at)return;
    auto& entry=entries[slot];
    if(!TryAcquireSRWLockExclusive(&entry.lock))return;
    if(next.binding>entry.job.binding||(next.binding==entry.job.binding&&next.at>=entry.job.at)){
        entry.job=next;
        if(next.issue)++(next.host?sourceJobs:guestJobs);
    }
    ReleaseSRWLockExclusive(&entry.lock);
}
inline bool Read(unsigned slot,std::uintptr_t actor,std::uint64_t binding,bool host,std::uint64_t stream,std::uint64_t now,Issue& issue){
    if(slot>=entries.size())return false;
    auto& entry=entries[slot];
    if(!TryAcquireSRWLockShared(&entry.lock))return false;
    const auto job=entry.job;
    ReleaseSRWLockShared(&entry.lock);
    if(!job.issue||job.actor!=actor||job.binding!=binding||job.host!=host||job.stream!=stream||
       now<job.at||now-job.at>LifetimeMs)return false;
    issue=job.issue;
    return true;
}
}
