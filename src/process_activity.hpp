#pragma once
#include "freeze_telemetry.hpp"
#include <algorithm>
#include <ostream>

// Join rare actor operations to a native compaction pass without changing when either runs.
namespace standalone::process_activity {
using Word=freeze::Word;
inline constexpr Word Magic=0x31534f52504c524eULL;
enum class Event : Word { SpawnEntered, SpawnReturned, SpawnFault, RetireEntered, RetireReturned, RetireFault,
                          LifetimeForgotten, RagdollEntered, RagdollReturned, RagdollFault,
                          BlowEntered, BlowReturned, BlowFault };
inline constexpr std::array Names{"spawn-enter","spawn-return","spawn-fault","retire-enter","retire-return",
    "retire-fault","lifetime-forgotten","ragdoll-enter","ragdoll-return","ragdoll-fault",
    "blow-enter","blow-return","blow-fault"};
using Row=std::array<Word,13>;
struct Journal { Word magic{Magic}; freeze::Ring<13,128> rows; };
static_assert(sizeof(Journal)==(2+128*14)*sizeof(Word));
inline Journal memory;
inline std::atomic<Journal*> mapped{};
inline freeze::Cell ids{}, compactEntered{}, compactExited{};
inline thread_local unsigned compactDepth{};
inline Journal& Current() noexcept {
    auto* p=mapped.load(std::memory_order_acquire);
    return p?*p:memory;
}
using Compact=void (*)(Word);
inline void ObserveCompaction(Compact stock,Word manager) {
    ++compactEntered;
    ++compactDepth;
    __try {stock(manager);}
    __finally {--compactDepth; ++compactExited;}
}
inline Word Note(Event kind,Word op,Word body,Word handle,Word generation,Word detail=0) noexcept {
    if (!op) op=++ids;
    const auto* freezeState=freeze::shared.load(std::memory_order_acquire);
    Current().rows.Put({GetTickCount64(),GetCurrentThreadId(),freezeState?freezeState->frame.load():0,
        freezeState?freezeState->encounter.load():0,op,static_cast<Word>(kind),body,handle,generation,detail,
        compactEntered.load(),compactExited.load(),compactDepth});
    return op;
}
struct Snapshot {
    Word reserved{},entered{},exited{};
    std::array<Row,16> rows{};
    unsigned count{};
};
inline Snapshot Latest() noexcept {
    auto& ring=Current().rows;
    Snapshot out{};
    out.entered=compactEntered.load();
    out.exited=compactExited.load();
    out.reserved=ring.next.load(std::memory_order_acquire);
    const auto first=out.reserved>out.rows.size()?out.reserved-out.rows.size()+1:1;
    for (Word i=first;i<=out.reserved;++i) {
        auto& slot=ring.slots[(i-1)%ring.slots.size()];
        if (slot.tag.load(std::memory_order_acquire)!=2*i) continue;
        Row row{};
        for (size_t n=0;n<row.size();++n) row[n]=slot.values[n].load();
        if (slot.tag.load(std::memory_order_acquire)==2*i) out.rows[out.count++]=row;
    }
    return out;
}
inline void Write(std::ostream& out,const Snapshot& s) {
    out<<"{\"reserved\":"<<s.reserved<<",\"compactEntered\":"<<s.entered<<",\"compactExited\":"<<s.exited<<",\"rows\":[";
    for (unsigned i=0;i<s.count;++i) {
        const auto& r=s.rows[i];
        if (i) out<<',';
        out<<"{\"tick\":"<<r[0]<<",\"threadId\":"<<r[1]<<",\"frameTick\":"<<r[2]<<",\"encounter\":"<<r[3]
           <<",\"operation\":"<<r[4]<<",\"event\":\""<<Names[r[5]]<<"\",\"body\":"<<r[6]<<",\"handle\":"<<r[7]
           <<",\"generation\":"<<r[8]<<",\"detail\":"<<r[9]<<",\"compactEntered\":"<<r[10]<<",\"compactExited\":"<<r[11]
           <<",\"inCompactionOnThisThread\":"<<(r[12]?"true":"false")<<'}';
    }
    out<<"]}";
}
}
