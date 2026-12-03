#pragma once
// r61 player copy frame recorder (diagnostics only; nothing here changes what is drawn or sent).
// r60 play 1 (2026-11-21): P1's character on P2's screen repeated a ~0.35 s stretch (feet creep and snap back, head jerks)
// while every status counter looked healthy. The counters cannot say which step of the copy's draw did it, so r61 records
// every frame of the other player's character (anim_census.hpp PlayerHook -> nr_replay::TryReplay), every player-stream
// packet sent and received, permission changes and session/bind events, as fixed 64-byte records:
//   NoReturnPlayerFrames-<pid>.bin, read by online-multiplayer/tools/method6/player_frames.py.
// Writers: the copy's animation job (one character is claimed by one worker at a time) and the Join network thread. A writer
// reserves a slot with one atomic add, fills it and publishes it by writing stamp = index + 1 last. The Join status block
// drains published records about once a second (a record whose stamp is not yet published waits for the next drain).
// PlayerFrameRecorder=0 in NoReturnEncounterJoin.ini turns it off.
// r67 enemies (infected first): every animation job of an enemy copy (EnemyDraw: the Draw layout, b = EnemyId), each state
// stream sample (EnemyState) and animation list (EnemyRx) stored for it, each root rejoin of its follow (EnemyRoot) and each
// replay permission change (EnemyPermit). EnemyFrameRecorder=0 in NoReturnEncounterJoin.ini leaves enemies out.
#include <Windows.h>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

namespace nr_player_frames {
struct Rec {                 // 64 bytes, little endian, read by player_frames.py
    std::uint8_t type{},path{};std::uint16_t flags{};
    std::uint32_t stamp{};   // index + 1 (low 32 bits), written last
    std::uint64_t us{};      // NowUs (QPC microseconds) when recorded
    std::int64_t a{};        // draw: playback time T used for selection | rx: list time t | tx: capture us | permit: store age ms | session: tag | anchor: UTC FILETIME
    std::uint64_t b{};       // draw: owner body clock as returned (us, 0 = none) | rx: play offset us (int64 bits) | permit: play offset | session: epoch | anchor: GetTickCount64
    std::int32_t c[4]{};     // draw: newest/before/after/oldest list time minus T (us, clamped) | rx: seq, us, bufferMs, bytes | tx: seq, bytes, withTable, native
    std::uint32_t d[2]{};    // draw: before / after sequence | rx: action, lastSeq | anchor: pid, dropped
    float alpha{};           // draw: blend fraction between before and after
    std::uint8_t e[4]{};     // draw: ring entries, snapshot store mask (missing0|missing1<<1|ready0<<2|ready1<<3|reset<<4), captured, last-good age /10 ms
};
static_assert(sizeof(Rec)==64,"player frame records are 64 bytes");
enum Type : std::uint8_t {Draw=1,Rx=2,Tx=3,Permit=4,Session=5,Anchor=6,EnemyDraw=7,EnemyState=8,EnemyRx=9,EnemyRoot=10,EnemyPermit=11,
    EnemyRig=12}; // r77: a refused human list's rig (path = differing fields: 1 skeleton, 2 hierarchy, 4 joints)
// Draw paths (Rec::path for Type::Draw); 0 = the copy ran its own CreateAnimCmds without trying (not current / replace off).
enum Path : std::uint8_t {
    NotTried=0,NotPermitted=1,RigMismatch=2,NoOwnerClock=3,ReceiveBusy=4,QueueReset=5,RigRefused=6,ScratchBusy=7,HoldDraw=8,
    Empty=9,Stale=10,SnapBlend=11,SnapSingle=12,SnapSubmitFailed=13,SnapIncomplete=14,Interpolated=15,ShapeSwitch=16,
    Extrapolated=17,Held=18,Early=19,Torn=20,StaleHoldUs=21,CommitFailed=22,Committed=23,Scripted=24, // r66 Scripted: the Join scripts the copy
    EnemyNotCurrent=25,EnemyClockBusy=26}; // r67: the enemy copy's permission changed under the clock read / its clock lock was busy
// Draw flags (Rec::flags for Type::Draw).
enum Flag : std::uint16_t {
    Permitted=1u<<0,Hold=1u<<1,HoldLapsedPermit=1u<<2,OwnerClockZero=1u<<3,OwnerClockCarried=1u<<4,HoldOwnerClock=1u<<5,
    HoldReceiveBusy=1u<<6,HoldQueueReset=1u<<7,FailCalled=1u<<8,FailDrewLastGood=1u<<9,FailExpired=1u<<10,Revoked=1u<<11,
    Drawn=1u<<12,SnapshotOpened=1u<<13,SnapshotUnavailable=1u<<14,OwnerTimeUsed=1u<<15};

inline constexpr std::size_t Capacity=16384;   // ~140 s at 120 records per second; the status block drains every ~1 s
inline constexpr std::uint64_t FileCap=256ull*1024*1024; // r67: enemies add ~25 records per copy per second
inline std::atomic<bool> on{},enemies{};
// r67: an enemy copy in b: slot (top byte), human (bit 55), spawner (low 55 bits).
inline std::uint64_t EnemyId(unsigned slot,bool human,std::uint64_t spawner){
    return (static_cast<std::uint64_t>(slot&0xff)<<56)|(human?(1ull<<55):0)|(spawner&((1ull<<55)-1));}
inline bool EnemiesOn(){return on.load(std::memory_order_relaxed)&&enemies.load(std::memory_order_relaxed);}
inline std::array<Rec,Capacity> ring{};
inline std::atomic<std::uint64_t> head{},dropped{},drained{};
inline std::uint64_t tail{};                     // status thread only
inline thread_local Rec* draw=nullptr;          // the copy's animation job, set by DrawScope around TryReplay

inline std::uint64_t NowUs(){
    static const auto frequency=[](){LARGE_INTEGER f{};QueryPerformanceFrequency(&f);return static_cast<std::uint64_t>(f.QuadPart);}();
    LARGE_INTEGER c{};QueryPerformanceCounter(&c);const auto ticks=static_cast<std::uint64_t>(c.QuadPart);
    return (ticks/frequency)*1000000+(ticks%frequency)*1000000/frequency;
}
inline std::int32_t Clamp32(std::int64_t v){return v>INT32_MAX?INT32_MAX:v<-INT32_MAX?-INT32_MAX:static_cast<std::int32_t>(v);}
inline std::atomic_ref<std::uint32_t> Stamp(const Rec& slot){return std::atomic_ref<std::uint32_t>(const_cast<std::uint32_t&>(slot.stamp));}
inline void Commit(const Rec& r){
    if(!on.load(std::memory_order_relaxed))return;
    const auto i=head.fetch_add(1,std::memory_order_acq_rel);auto& slot=ring[i%Capacity];
    Stamp(slot).store(0,std::memory_order_relaxed);std::atomic_thread_fence(std::memory_order_release);
    auto* to=reinterpret_cast<unsigned char*>(&slot);const auto* from=reinterpret_cast<const unsigned char*>(&r);
    std::memcpy(to,from,offsetof(Rec,stamp));std::memcpy(to+offsetof(Rec,us),from+offsetof(Rec,us),sizeof(Rec)-offsetof(Rec,us));
    Stamp(slot).store(static_cast<std::uint32_t>(i+1),std::memory_order_release);
}
inline void Event(Type type,std::uint8_t path,std::uint16_t flags,std::int64_t a,std::uint64_t b,std::int32_t c0=0,std::int32_t c1=0,
                  std::int32_t c2=0,std::int32_t c3=0,std::uint32_t d0=0,std::uint32_t d1=0){
    if(!on.load(std::memory_order_relaxed))return;
    Rec r{};r.type=type;r.path=path;r.flags=flags;r.us=NowUs();r.a=a;r.b=b;r.c[0]=c0;r.c[1]=c1;r.c[2]=c2;r.c[3]=c3;r.d[0]=d0;r.d[1]=d1;Commit(r);
}
// r92 stats panel: running counts of the published draw records (the other player's character and enemy copies), by outcome.
inline std::atomic<std::uint64_t> liveDraws{},liveDrawn{},liveHeld{},liveScripted{},liveEnemyDraws{},liveEnemyDrawn{};
inline void CountLive(const Rec& r){
    if(r.type==Draw){++liveDraws;if(r.flags&Drawn)++liveDrawn;
        if(r.path==HoldDraw||r.path==Held||r.path==Stale||r.path==StaleHoldUs||(r.flags&Hold))++liveHeld;if(r.path==Scripted)++liveScripted;}
    else if(r.type==EnemyDraw){++liveEnemyDraws;if(r.flags&Drawn)++liveEnemyDrawn;}
}
// One animation job of the other player's character: TryReplay fills `draw` between Attach and Detach (never across the
// game's own CreateAnimCmds), the destructor publishes the record.
struct DrawScope {
    Rec rec{};bool active{};
    explicit DrawScope(bool wanted){if(wanted&&on.load(std::memory_order_relaxed)){active=true;rec.type=Draw;rec.us=NowUs();}}
    void AsEnemy(unsigned slot,bool human,std::uint64_t spawner){if(active){rec.type=EnemyDraw;rec.b=EnemyId(slot,human,spawner);}}
    void Attach(){if(active)draw=&rec;}
    void Detach(){if(active)draw=nullptr;}
    void Result(bool drawn){if(active&&drawn)rec.flags|=Flag::Drawn;}
    ~DrawScope(){if(active){draw=nullptr;CountLive(rec);Commit(rec);}}
    DrawScope(const DrawScope&)=delete;DrawScope& operator=(const DrawScope&)=delete;
};
inline void Path(std::uint8_t p){if(auto* d=draw)d->path=p;}
inline void Set(std::uint16_t f){if(auto* d=draw)d->flags|=f;}
// Status thread: published records since the last drain, preceded by a UTC anchor. Torn or lapped records are skipped.
inline std::string Drain(std::uint32_t pid){
    std::string bytes;
    if(!on.load(std::memory_order_relaxed)&&head.load()==tail)return bytes;
    const auto end=head.load(std::memory_order_acquire);
    if(end>tail+Capacity){dropped+=end-tail-Capacity;tail=end-Capacity;}
    Rec anchor{};anchor.type=Anchor;anchor.us=NowUs();FILETIME ft{};GetSystemTimePreciseAsFileTime(&ft);
    anchor.a=static_cast<std::int64_t>((static_cast<std::uint64_t>(ft.dwHighDateTime)<<32)|ft.dwLowDateTime);anchor.b=GetTickCount64();
    anchor.d[0]=pid;anchor.d[1]=static_cast<std::uint32_t>(dropped.load());anchor.stamp=0xffffffffu;
    bytes.append(reinterpret_cast<const char*>(&anchor),sizeof(Rec));
    while(tail<end){
        const auto& slot=ring[tail%Capacity];const auto want=static_cast<std::uint32_t>(tail+1);
        if(Stamp(slot).load(std::memory_order_acquire)!=want){
            if(end-tail>Capacity/2){++dropped;++tail;continue;} // a stalled writer far behind: give its slot up
            break;                                            // still being written: next drain
        }
        Rec copy;std::memcpy(&copy,&slot,sizeof(Rec));std::atomic_thread_fence(std::memory_order_acquire);
        if(Stamp(slot).load(std::memory_order_acquire)!=want){++dropped;++tail;continue;}
        bytes.append(reinterpret_cast<const char*>(&copy),sizeof(Rec));++tail;++drained;
    }
    return bytes;
}
inline std::string Json(){
    return "{\"on\":"+std::string(on.load()?"true":"false")+",\"enemies\":"+std::string(enemies.load()?"true":"false")+",\"records\":"+std::to_string(head.load())+",\"drained\":"+std::to_string(drained.load())
        +",\"dropped\":"+std::to_string(dropped.load())+"}";
}
} // namespace nr_player_frames
