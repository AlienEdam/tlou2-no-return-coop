#pragma once
// Private practice capture. Game threads touch only fixed storage. The network
// worker streams numeric records locally, off the render and script threads.
#include <windows.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace standalone::runner_trace {
using U64=std::uint64_t;
enum class Kind : std::uint32_t { Room=1, Actor, Root, Body, Melee, Health, NetworkHit, Segment, Clock, Orientation, Target, ContactReaction, CommandList=13, MeleeEligibility=14, PairSpacing=15, HostMeleeState=16, RunnerHitPlayer=17, GuestRunnerStun=19, GuestDodge=20, GuestAttackStage=21, RunnerMotion=22, VictimDecision=23 };
struct Record {
    U64 tick{},a{},b{},c{};
    std::uint32_t kind{},flags{};
    std::array<float,8> values{};
};
static_assert(sizeof(Record)==72);
struct Counter {std::atomic<std::uint32_t> rva{};std::atomic<U64> calls{};};
inline std::array<Counter,4096> counters;
inline std::atomic<U64> total{},otherModule{},tableFull{},dropped{},saved{},subject{};
// State is serviced by exactly one script thread per frame. Published state
// advances only after the corresponding record has entered the queue.
inline U64 publishedHost{},publishedGuest{},publishedEncounter{},publishedActor{};
inline bool publishedRoom{};
inline std::atomic<bool> configured{},inRoom{},ioFailed{};
inline std::uintptr_t imageBytes{};
inline SRWLOCK eventLock=SRWLOCK_INIT;
inline std::array<Record,8192> pending,draining;
inline unsigned used{};
inline std::filesystem::path folder;
inline std::ofstream events,functions;
inline std::array<U64,4096> reported{};
inline U64 lastFlush{},fileTime{};
inline std::string fileStem;

inline void Configure(const std::filesystem::path& where,std::size_t bytes,bool enabled){
    imageBytes=bytes;folder=where;configured=enabled;
}
inline bool Enabled(){return configured.load(std::memory_order_relaxed);}
inline bool Hot(){return Enabled()&&inRoom.load(std::memory_order_relaxed);}
inline bool Runner(U64 id){return id&&Hot()&&subject.load(std::memory_order_relaxed)==id;}
inline bool Push(Kind kind,unsigned flags=0,U64 a=0,U64 b=0,U64 c=0,const std::array<float,8>& values={},U64 observedQpc=0){
    if(!Enabled())return false;
    LARGE_INTEGER clock{};if(!observedQpc){QueryPerformanceCounter(&clock);observedQpc=static_cast<U64>(clock.QuadPart);}
    if(!TryAcquireSRWLockExclusive(&eventLock)){++dropped;return false;}
    const bool control=kind==Kind::Clock||kind==Kind::Room||kind==Kind::Actor;
    const bool queued=used<pending.size()-(control?0u:16u);
    if(queued)pending[used++]={observedQpc,a,b,c,static_cast<unsigned>(kind),flags,values};
    else ++dropped;
    ReleaseSRWLockExclusive(&eventLock);
    return queued;
}
inline void State(bool active,U64 actor,bool host,U64 hostSession=0,U64 guestSession=0,unsigned run=0,unsigned encounter=0){
    if(!Enabled())return;
    subject.store(active?actor:0);inRoom.store(active);
    const U64 key=(static_cast<U64>(run)<<32)|encounter;
    if(active&&hostSession&&guestSession&&run&&encounter&&
       (publishedHost!=hostSession||publishedGuest!=guestSession||publishedEncounter!=key)){
        if(!Push(Kind::Clock,host?1u:0u,hostSession,guestSession,key))return;
        publishedHost=hostSession;publishedGuest=guestSession;publishedEncounter=key;
    }
    if(publishedRoom!=active){
        if(!Push(Kind::Room,(host?2u:0u)|(active?1u:0u),actor))return;
        publishedRoom=active;
    }
    if(!active){publishedHost=publishedGuest=publishedEncounter=publishedActor=0;return;}
    if(actor!=publishedActor&&(!actor||Push(Kind::Actor,host?1u:0u,actor)))publishedActor=actor;
}
// Called by the game's script/native adapter. No absolute addresses, raw
// arguments, process memory or player inputs go into this table.
inline void Vm(std::uintptr_t targetRva){
    // The adapter validates ActiveRoom() at dispatch, including the interval
    // before the next script frame publishes actor and room metadata.
    if(!Enabled())return;
    ++total;
    if(!targetRva||targetRva>=imageBytes||targetRva>UINT32_MAX){++otherModule;return;}
    const auto rva=static_cast<std::uint32_t>(targetRva);
    const auto start=((rva>>4)*2654435761u)&(counters.size()-1);
    for(std::size_t i=0;i<counters.size();++i){
        auto& slot=counters[(start+i)&(counters.size()-1)];
        auto stored=slot.rva.load(std::memory_order_relaxed);
        if(!stored&&slot.rva.compare_exchange_strong(stored,rva,std::memory_order_relaxed))stored=rva;
        if(stored==rva){slot.calls.fetch_add(1,std::memory_order_relaxed);return;}
    }
    ++tableFull;
}
inline void PlayerContact(unsigned side,U64 runner,U64 spawner,U64 serial,float amount,
                          std::uint16_t ordinal,bool grab,bool ranged,int before,int after){
    if(Runner(runner))Push(Kind::RunnerHitPlayer,side,runner,spawner,serial,
        {amount,static_cast<float>(before),static_cast<float>(after),static_cast<float>(ordinal),grab?1.f:0.f,ranged?1.f:0.f});
}
inline bool StartFiles(){
    if(events.is_open())return true;
    std::error_code ec;std::filesystem::create_directories(folder,ec);if(ec)return false;
    FILETIME ft{};GetSystemTimePreciseAsFileTime(&ft);
    fileTime=(static_cast<U64>(ft.dwHighDateTime)<<32)|ft.dwLowDateTime;
    fileStem="runner-"+std::to_string(fileTime)+"-"+std::to_string(GetCurrentProcessId());
    events.open(folder/(fileStem+".bin"),std::ios::binary|std::ios::out);
    functions.open(folder/(fileStem+"-functions.csv"));
    if(!events||!functions)return false;
    LARGE_INTEGER hz{},qpc{};QueryPerformanceFrequency(&hz);
    GetSystemTimePreciseAsFileTime(&ft);QueryPerformanceCounter(&qpc);
    fileTime=(static_cast<U64>(ft.dwHighDateTime)<<32)|ft.dwLowDateTime;
    const std::array<U64,5> header{0x0033315254524eULL,sizeof(Record),static_cast<U64>(hz.QuadPart),static_cast<U64>(qpc.QuadPart),fileTime};
    events.write(reinterpret_cast<const char*>(header.data()),sizeof(header));
    functions<<"uptime_ms,rva_hex,calls_since_previous_flush\n";
    return events.good()&&functions.good();
}
inline void Flush(U64 now){
    if(!Enabled()||ioFailed||(lastFlush&&now>=lastFlush&&now-lastFlush<1000))return;
    lastFlush=now;
    if(!Hot()&&!total.load()&&!events.is_open())return;
    if(!StartFiles()){ioFailed=true;return;}
    AcquireSRWLockExclusive(&eventLock);
    const auto n=used;std::copy_n(pending.begin(),n,draining.begin());used=0;
    ReleaseSRWLockExclusive(&eventLock);
    if(n)events.write(reinterpret_cast<const char*>(draining.data()),static_cast<std::streamsize>(n*sizeof(Record)));
    for(std::size_t i=0;i<counters.size();++i){
        const auto rva=counters[i].rva.load();const auto value=counters[i].calls.load();
        if(rva&&value!=reported[i]){functions<<now<<','<<std::hex<<rva<<std::dec<<','<<value-reported[i]<<'\n';reported[i]=value;}
    }
    events.flush();functions.flush();
    if(!events||!functions)ioFailed=true;else saved+=n;
}
inline std::string Status(){
    std::ostringstream o;
    o<<"{\"enabled\":"<<(Enabled()?"true":"false")<<",\"inRoom\":"<<(Hot()?"true":"false")
     <<",\"runnerId\":\""<<std::hex<<subject.load()<<std::dec<<"\",\"vmDispatches\":"<<total
     <<",\"outsideGameImage\":"<<otherModule<<",\"unindexedDispatches\":"<<tableFull
     <<",\"eventsSaved\":"<<saved<<",\"eventsDropped\":"<<dropped<<",\"outputError\":"<<(ioFailed?"true":"false")
     <<",\"trace\":\""<<fileStem<<"\"}";
    return o.str();
}
}
