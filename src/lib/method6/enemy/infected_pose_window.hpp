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
    std::atomic<std::uint64_t> localDraws{};
    std::uint64_t observedLocal{};
};
inline std::array<Entry,32> entries{};
inline std::atomic<std::uint64_t> sourceJobs{}, guestJobs{}, nameRefusals{}, sourceRefusals{}, dataRefusals{}, hierarchyRefusals{};
inline constexpr std::uint64_t LifetimeMs=150;
inline void Observe(unsigned slot,const Job& next){
    if(slot>=entries.size()||!next.actor||!next.binding||!next.at)return;
    auto& entry=entries[slot];
    const auto local=entry.localDraws.load(std::memory_order_acquire);
    if(!TryAcquireSRWLockExclusive(&entry.lock))return;
    if(next.binding>entry.job.binding||(next.binding==entry.job.binding&&next.at>=entry.job.at)){
        entry.job=next;entry.observedLocal=local;
        if(next.issue)++(next.host?sourceJobs:guestJobs);
    }
    ReleaseSRWLockExclusive(&entry.lock);
}
// A locally generated ordinary job supersedes the last replay. A contended
// diagnostic read must not leave that replay's hierarchy correction armed.
inline void LocalDraw(unsigned slot,std::uintptr_t actor,std::uint64_t binding,std::uint64_t stream,std::uint64_t at){
    if(slot>=entries.size()||!actor||!binding||!at)return;
    entries[slot].localDraws.fetch_add(1,std::memory_order_acq_rel);
    Observe(slot,{actor,binding,at,{},false,stream});
}
inline bool Read(unsigned slot,std::uintptr_t actor,std::uint64_t binding,bool host,std::uint64_t stream,std::uint64_t now,Issue& issue){
    if(slot>=entries.size())return false;
    auto& entry=entries[slot];
    if(!TryAcquireSRWLockShared(&entry.lock))return false;
    const auto job=entry.job;
    const bool current=host||entry.observedLocal==entry.localDraws.load(std::memory_order_acquire);
    ReleaseSRWLockShared(&entry.lock);
    if(!current||!job.issue||job.actor!=actor||job.binding!=binding||job.host!=host||job.stream!=stream||
       now<job.at||now-job.at>LifetimeMs)return false;
    issue=job.issue;
    return true;
}
}
