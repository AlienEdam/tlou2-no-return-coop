#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace standalone::tw_idle_face {
inline constexpr std::uint64_t AdultEyes=0x1c4a1709cb88096eULL, YoungEyes=0x7cef8d52c11f59e0ULL;
enum class Layer : unsigned { Stream, Blink, Gaze, Other };

struct Sample {std::uint64_t sid{};float phase{};unsigned occurrences{};};
using Marks=std::array<Sample,3>;
struct Binding {
    std::uintptr_t actor{};
    std::uint32_t generation{};
    std::uint64_t session{};
    bool operator==(const Binding&) const = default;
};
struct Count {
    std::atomic<std::uint64_t> frames{}, multiple{}, phaseAdvances{}, changedClip{};
};
struct History {
    std::array<Count,3> counts{};
    std::atomic<std::uint64_t> mappedGazeFrames{};
    std::atomic_flag writing{};
    Binding priorBinding{};
    Marks prior{};
    std::uint32_t priorTime{},priorSerial{};
    bool initialized{};

    void Record(Binding actor,std::uint32_t stamp,const Marks& now,bool mapped,std::uint32_t serial=0) noexcept {
        // Jobs may move between workers. Recording never stalls an animation job.
        if(writing.test_and_set(std::memory_order_acquire))return;
        const bool same=initialized&&actor==priorBinding;
        const auto gap=static_cast<std::int32_t>(stamp-priorTime);
        const auto publicationStep=static_cast<std::int32_t>(serial-priorSerial);
        // Distinct successful native publications may share one Windows clock
        // tick. Replaying the same publication and timestamp is a duplicate.
        if(!same||gap!=0||publicationStep!=0){
            for(unsigned i=0;i<now.size();++i){
                const auto& current=now[i];
                if(!current.occurrences)continue;
                auto& total=counts[i];
                total.frames.fetch_add(1,std::memory_order_relaxed);
                if(current.occurrences>1)total.multiple.fetch_add(1,std::memory_order_relaxed);
                const auto& last=prior[i];
                if(!same||gap<0||gap>=1000||publicationStep<0||current.occurrences!=1||last.occurrences!=1)continue;
                if(last.sid!=current.sid)total.changedClip.fetch_add(1,std::memory_order_relaxed);
                else if(current.phase>last.phase)total.phaseAdvances.fetch_add(1,std::memory_order_relaxed);
            }
            if(mapped)mappedGazeFrames.fetch_add(1,std::memory_order_relaxed);
            prior=now;
            priorBinding=actor;
            priorTime=stamp;
            priorSerial=serial;
            initialized=true;
        }
        writing.clear(std::memory_order_release);
    }
};
// These boundaries describe a captured physical-owner template and a fully
// committed observer list. They do not observe renderer output or skinning.
void OwnerTemplate(const std::uint32_t* words,int length,std::uintptr_t skeleton,std::uint32_t serial) noexcept;
void ObserverList(const std::uint32_t* words,int length,std::uintptr_t skeleton,std::uint32_t stamp,std::uint32_t serial) noexcept;
}
