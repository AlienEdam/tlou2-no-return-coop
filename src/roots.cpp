#include "roots.hpp"
#include "rescue_alignment.hpp"
#include "enemy_playback.hpp"
#include <winsock2.h>
#include <windows.h>
// The two generations of wire.hpp define different wire contracts. Keep the
// original stream implementation in its own namespace and copy only value types.
#define nr_enemy r97_motion_enemy
#define nr r97_motion_native
#define nr_appearance r97_motion_appearance
#include "lib/method6/enemy/segmented_wire.hpp"
#undef nr_appearance
#undef nr
#undef nr_enemy

namespace standalone::r97_roots {
namespace original=r97_motion_enemy::segmented;
namespace {
enum class Use { World,ClockOnly };
struct Entry {
    Key key{};original::Stream stream{};original::GapRootBlend gap{};Use use{Use::World};
    enemy_playback::History history{};
    std::uint64_t timeline{};
    mutable SRWLOCK cursorLock=SRWLOCK_INIT;
    mutable enemy_playback::Position cursor{},roster{},beforeCarry{};
    mutable std::uint64_t permit{},carriedStream{};
    mutable std::atomic<std::int64_t> published{};
};
bool ordinaryPlayback{};
float hostFrameMs{13};
std::uint64_t generation{};
std::atomic<std::uint64_t> decisions{},newestHolds{},heldInfectedAdvances{};
std::array<Entry,129> entries{};
SRWLOCK table=SRWLOCK_INIT;
std::uint64_t scope{};
struct Shared {
    bool held{TryAcquireSRWLockShared(&table)!=0};
    ~Shared(){if(held)ReleaseSRWLockShared(&table);}
};
const Entry* Find(Key key){
    if(!key.scope||!key.spawner||key.scope!=scope)return nullptr;
    for(const auto& entry:entries)if(entry.key==key)return &entry;
    return nullptr;
}
void ResetPlayback(Entry& entry){
    entry.history={};entry.cursor=entry.roster={};entry.permit=entry.carriedStream=0;entry.published.store(0,std::memory_order_relaxed);
    const auto slot=static_cast<std::uint64_t>(&entry-entries.data());
    entry.timeline=ordinaryPlayback&&!entry.key.episode&&entry.use==Use::World?((++generation<<8)|(slot+1)):0;
}
Clock Export(const Entry& entry){
    if(entry.timeline&&entry.history.Count())
        return {entry.history.First().sourceUs,entry.history.Last().sourceUs,entry.history.TargetOffset(),entry.timeline};
    const auto c=entry.stream.PlaybackClock();return {c.first,c.last,c.offset};
}
// The table read lock protects the capture ring. Only draws of this same
// actor compete to advance its cursor. A concurrent draw can reuse its last result.
std::int64_t DisplayTime(const Entry& entry,std::uint64_t nowUs,ClockRead job={}){
    if(!entry.timeline)return entry.stream.PlaybackClock().Presented(nowUs);
    if(!TryAcquireSRWLockExclusive(&entry.cursorLock))return entry.published.load(std::memory_order_acquire);
    if(job.permit&&job.permit!=entry.permit){entry.cursor=entry.roster;entry.permit=job.permit;entry.carriedStream=0;}
    // Handback discards only the time advanced by the released stream after its move.
    if(entry.carriedStream&&entry.carriedStream==job.releasedStream){
        entry.cursor=entry.beforeCarry;entry.carriedStream=0;entry.published=entry.cursor.sourceUs;
    }
    if(job.step!=ClockRead::Preview)entry.roster.Select(entry.history,hostFrameMs,nowUs);
    if(job.step!=ClockRead::Advance){
        auto preview=entry.cursor;ReleaseSRWLockExclusive(&entry.cursorLock);
        return preview.Select(entry.history,hostFrameMs,nowUs);
    }
    if(job.carriedStream&&job.carriedStream!=entry.carriedStream){
        entry.beforeCarry=entry.cursor;entry.carriedStream=job.carriedStream;
    }
    const auto old=entry.cursor.drawnUs;
    const auto t=entry.cursor.Select(entry.history,hostFrameMs,nowUs);
    if(entry.cursor.drawnUs!=old){
        decisions.fetch_add(1,std::memory_order_relaxed);
        if(entry.cursor.atNewest)newestHolds.fetch_add(1,std::memory_order_relaxed);
    }
    entry.published.store(t,std::memory_order_release);
    ReleaseSRWLockExclusive(&entry.cursorLock);
    return t;
}
}
void* FrameEvent(){
    static const auto event=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    return event;
}
std::int64_t Presented(std::uint64_t timeline,std::uint64_t nowUs,ClockRead job){
    const auto index=static_cast<unsigned>(timeline&255);
    if(!index||index>=entries.size())return 0;
    const Shared lock;if(!lock.held)return 0;
    const auto& entry=entries[index-1];
    if(!entry.key.spawner||entry.key.scope!=scope||entry.timeline!=timeline)return 0;
    return DisplayTime(entry,nowUs,job);
}
std::array<std::uint64_t,2> PlaybackCounts(){
    return {decisions.load(std::memory_order_relaxed),newestHolds.load(std::memory_order_relaxed)};
}
void EnableFrameClock(bool ordinary){
    AcquireSRWLockExclusive(&table);
    if(ordinaryPlayback!=ordinary){
        ordinaryPlayback=ordinary;
        for(auto& entry:entries)entry.key={};
        hostFrameMs=13;
    }
    ReleaseSRWLockExclusive(&table);
    original::Stream::everyFrame.store(true,std::memory_order_release);
    (void)FrameEvent();
}
void Wake(){if(const auto event=FrameEvent())SetEvent(event);}
static bool PushSample(Key key,std::uint32_t sequence,std::uint32_t capturedUs,const Pose& root,std::uint64_t nowMs,std::uint64_t nowUs,Use use){
    if(!key.scope||!key.spawner||!sequence||!nowMs||!nowUs)return false;
    original::StateRecord record{};
    record.spawner=key.spawner;record.occurrence=key.occurrence;record.sequence=sequence;record.capturedUs=capturedUs;
    record.root.position=root.position;record.root.rotation=root.rotation;
    if(!r97_motion_enemy::pose::Finite(record.root))return false;
    AcquireSRWLockExclusive(&table);
    if(key.scope!=scope){
        if(key.scope<scope){ReleaseSRWLockExclusive(&table);return false;}
        for(auto& entry:entries)entry.key={};
        scope=key.scope;hostFrameMs=13;
    }
    Entry* selected=nullptr;
    if(key.episode){
        // One signed P2 victim may be active. Preserve its slot when the host's ordinary
        // per-encounter roster is full, and never displace a normal root stream.
        auto& victim=entries.back();
        if(!victim.key.spawner||victim.key==key)selected=&victim;
    }else for(std::size_t i=0;i+1<entries.size();++i){
        auto& entry=entries[i];
        if(entry.key==key){selected=&entry;break;}
        if(!selected&&!entry.key.spawner)selected=&entry;
    }
    bool accepted=false;
    if(selected){
        if(selected->key!=key){
            selected->stream=original::Stream{};selected->gap={};selected->key=key;selected->use=use;
            ResetPlayback(*selected);
        }
        const auto previous=selected->stream.resets;
        if(selected->use==use)accepted=selected->stream.Push(record,nowMs,nowUs);
        if(accepted&&selected->timeline){
            if(selected->stream.resets!=previous){selected->gap={};ResetPlayback(*selected);}
            std::int64_t source{};
            if(selected->stream.Unwrap(capturedUs,source))selected->history.Append(source,nowUs,hostFrameMs);
        }
    }
    ReleaseSRWLockExclusive(&table);
    if(accepted&&use==Use::World&&rescue_alignment::Watching()){
        rescue_alignment::Row row("infected packet",2);row.sequence=sequence;row.detail=capturedUs;
        row.Pose(root);rescue_alignment::journal.Target(key.scope,0,key.occurrence,key.spawner,row);
    }
    return accepted;
}
bool Push(Key key,std::uint32_t sequence,std::uint32_t capturedUs,const Pose& root,std::uint64_t nowMs,std::uint64_t nowUs){
    return PushSample(key,sequence,capturedUs,root,nowMs,nowUs,Use::World);
}
bool PushClock(Key key,std::uint32_t sequence,std::uint32_t capturedUs,std::uint64_t nowMs,std::uint64_t nowUs){
    // Relative samples belong to the signed formation. This stream carries only their source clock.
    return key.episode&&PushSample(key,sequence,capturedUs,{},nowMs,nowUs,Use::ClockOnly);
}
void Retire(Key key){
    if(!key.episode)return;
    AcquireSRWLockExclusive(&table);
    for(auto& entry:entries)if(entry.key==key){entry.key={};break;}
    ReleaseSRWLockExclusive(&table);
}
bool Sample(Key key,std::uint64_t nowUs,Display& out){
    const Shared lock;if(!lock.held)return false;
    const auto* entry=Find(key);if(!entry||entry->use!=Use::World)return false;
    r97_motion_enemy::pose::NativePose root{};
    r97_motion_native::fullpose::motion::State motion{};bool locomotion{};
    const auto source=DisplayTime(*entry,nowUs);
    if(!entry->stream.EvaluateAt(source,root,motion,locomotion))return false;
    out={{root.position,root.rotation},Export(*entry),source};return true;
}
std::uint64_t HeldInfectedAdvances(){return heldInfectedAdvances.load(std::memory_order_relaxed);}
bool AtDraw(Key key,const Draw& draw,std::uint64_t nowMs,Display& out,std::uint64_t infectedNowUs){
    if(!draw.actor||!draw.binding||!draw.time||!TryAcquireSRWLockExclusive(&table))return false;
    bool present=false;
    if(scope==key.scope)for(auto& e:entries){
        if(e.key!=key||e.use!=Use::World||e.timeline!=draw.timeline)continue;
        r97_motion_enemy::pose::NativePose root{};r97_motion_native::fullpose::motion::State motion{};bool loco{};
        // Repeating a limb pose does not stop fresh host movement for this infected.
        // Keep both clocks tied to the same binding and timeline.
        if(infectedNowUs&&draw.heldPose&&!key.episode&&e.timeline){
            const auto source=DisplayTime(e,infectedNowUs);
            if(source>draw.time&&e.stream.EvaluateAt(source,root,motion,loco)){
                e.gap.Apply(draw.actor,draw.binding,draw.stream,nowMs,1.f,root);
                out={{root.position,root.rotation},Export(e),source};
                heldInfectedAdvances.fetch_add(1,std::memory_order_relaxed);present=true;break;
            }
        }
        present=draw.gap&&!e.timeline?e.stream.EvaluateVisualAt(draw.time,root,motion,loco,nullptr,false):
                         e.stream.EvaluateAt(draw.time,root,motion,loco);
        if(present){e.gap.Apply(draw.actor,draw.binding,draw.stream,nowMs,draw.recovery,root);
            out={{root.position,root.rotation},Export(e),draw.time};}
        break;
    }
    ReleaseSRWLockExclusive(&table);return present;
}
bool Timing(Key key,Clock& clock){
    const Shared lock;if(!lock.held)return false;
    const auto* entry=Find(key);if(!entry)return false;
    clock=Export(*entry);return clock.first!=0;
}
bool Unwrap(Key key,std::uint32_t us,std::int64_t& hostTime){
    const Shared lock;if(!lock.held)return false;
    const auto* entry=Find(key);return entry&&entry->stream.Unwrap(us,hostTime);
}
}
