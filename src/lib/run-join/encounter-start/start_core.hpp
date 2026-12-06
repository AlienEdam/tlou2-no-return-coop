#pragma once
// Starts an encounter the way the board does, from code, on one PC. A photo on the
// board runs broadcast-event player-next-task <boxed index> <boxed reroute> from
// its script; ss-encounter-manager's handler then does everything else. This sends
// the same event from a native the manager itself calls first thing every frame
// (task-get-current-symbol), so it runs in the same script update, with the script's
// own context. F9 stands in for "P1 started this encounter".
//
// Native ABI (1c454d0, 1c473b0): out=rcx, argc=edx, argv=r8 (raw 64-bit values),
// context=r9. broadcast-event copies each 16-byte box by value (1c45600), so boxes
// may live on the sender's stack. Tag at +0xc; event-arg-int32 reads the payload.
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include "pins.hpp"

namespace encounter_start {
constexpr std::uint64_t Sid(const char* text) {
    std::uint64_t hash=0xcbf29ce484222325ULL;
    while(*text){hash^=static_cast<unsigned char>(*text++);hash*=0x100000001b3ULL;}
    return hash;
}
inline constexpr std::uint64_t PlayerNextTask=Sid("player-next-task");
// The script VM's native call: the return address logged for broadcast-event and
// the seed native on process 75160.
inline constexpr std::uint64_t VmCallSite=0x161359c;
// The first encounter on the board. The join will send P1's index instead.
inline constexpr std::uint32_t RouteIndex=0;

struct Box {std::uint64_t payload{};std::uint32_t metadata{};std::uint16_t tag{},tail{};};
static_assert(sizeof(Box)==16 && offsetof(Box,tag)==0xc);
inline constexpr std::uint16_t BoolTag=1,IntTag=2;
// The event's arguments. argv points into this object, so it stays where it is.
struct EventArgs {
    Box index{},reroute{};
    std::array<std::uint64_t,3> argv{};
    explicit EventArgs(std::uint32_t routeIndex) {
        index.payload=routeIndex;index.tag=IntTag;reroute.tag=BoolTag;
        argv={PlayerNextTask,reinterpret_cast<std::uint64_t>(&index),reinterpret_cast<std::uint64_t>(&reroute)};
    }
    EventArgs(const EventArgs&)=delete;
    EventArgs& operator=(const EventArgs&)=delete;
};

struct Run {
    std::uint64_t hubNode{},hubSubnode{},structure{};
    std::uint8_t noReturn{},active{};
    bool readable{};
};
// read(address,value) copies sizeof(value) bytes; it never calls the game.
template<class Read> Run CaptureRun(Read& read,std::uint64_t game) {
    Run r;
    r.readable=read(game+0x4162d20,r.hubNode) && read(game+0x4162d28,r.hubSubnode) && read(game+0x4162d38,r.structure)
        && read(game+0x4169f98,r.noReturn) && read(game+0x4162d50,r.active);
    return r;
}

enum class Gate : unsigned {Eligible,NotScriptCall,Unreadable,NotNoReturn,RunNotActive,NoRunStructure,NoHub,Paused,NotInHub,None};
inline const char* GateName(Gate gate) {
    switch(gate) {
    case Gate::Eligible:return "eligible";
    case Gate::NotScriptCall:return "not_script_call";
    case Gate::Unreadable:return "unreadable";
    case Gate::NotNoReturn:return "not_no_return";
    case Gate::RunNotActive:return "run_not_active";
    case Gate::NoRunStructure:return "no_run_structure";
    case Gate::NoHub:return "no_hub";
    case Gate::Paused:return "paused";
    case Gate::NotInHub:return "not_in_hub";
    default:return "none";
    }
}
// The checks that read memory only. Paused and in-hub ask the game's natives after these.
inline Gate RunGate(std::uint64_t caller,const Run& run) {
    if(caller!=VmCallSite)return Gate::NotScriptCall;
    if(!run.readable)return Gate::Unreadable;
    if(run.noReturn!=1)return Gate::NotNoReturn;
    if(run.active!=1)return Gate::RunNotActive;
    if(!run.structure)return Gate::NoRunStructure;
    if(!run.hubNode || !run.hubSubnode)return Gate::NoHub;
    return Gate::Eligible;
}

enum class Phase : unsigned {Idle,Armed,Sending,Sent};
enum class ArmResult : unsigned {Armed,AlreadyArmed,Sending,TooSoon,NoSendsLeft};
inline constexpr std::uint64_t ArmWindowMs=5000; // a press never starts anything later than this
inline constexpr std::uint64_t ResendAfterMs=15000; // the first send may still be loading
inline constexpr unsigned MaxSends=3;
// Arm and Expire run on the worker. Begin and Finish run on whichever script thread
// reached the hook; Begin's exchange lets exactly one of them send.
class Latch {
    std::atomic<Phase> phase{Phase::Idle};
    std::atomic<unsigned> sends{};
    std::atomic<std::uint64_t> sentAt{};
    std::uint64_t armedAt{};
public:
    Phase Now() const {return phase.load(std::memory_order_relaxed);}
    unsigned Sends() const {return sends.load();}
    ArmResult Arm(std::uint64_t now) {
        const auto current=phase.load();
        if(current==Phase::Armed)return ArmResult::AlreadyArmed;
        if(current==Phase::Sending)return ArmResult::Sending;
        if(sends.load()>=MaxSends)return ArmResult::NoSendsLeft;
        if(current==Phase::Sent && now-sentAt.load()<ResendAfterMs)return ArmResult::TooSoon;
        armedAt=now;
        phase.store(Phase::Armed);
        return ArmResult::Armed;
    }
    bool Expire(std::uint64_t now) {
        if(phase.load()!=Phase::Armed || now-armedAt<ArmWindowMs)return false;
        auto expected=Phase::Armed;
        return phase.compare_exchange_strong(expected,Phase::Idle);
    }
    bool Begin() {
        auto expected=Phase::Armed;
        return phase.compare_exchange_strong(expected,Phase::Sending);
    }
    void Finish(std::uint64_t now) {
        sentAt.store(now);
        sends.fetch_add(1);
        phase.store(Phase::Sent);
    }
};

// A rising edge per press: holding the key sends one request.
class Edge {
    bool held{};
public:
    bool Press(bool down) {
        const bool pressed=down && !held;
        held=down;
        return pressed;
    }
};

struct SymbolChange {std::atomic<std::uint64_t> symbol{},tick{};std::atomic<bool> ready{};};
// What the current task became from the moment of sending: the hub, then the
// encounter's task if the event worked. Any script thread may write it.
template<std::size_t Capacity=16> class Trace {
    std::array<SymbolChange,Capacity> entries{};
    std::atomic<std::uint64_t> last{};
    std::atomic<std::size_t> count{};
public:
    std::atomic<bool> on{};
    void Observe(std::uint64_t symbol,std::uint64_t tick) {
        auto seen=last.load();
        if(seen==symbol || !last.compare_exchange_strong(seen,symbol))return;
        const auto at=count.fetch_add(1);
        if(at>=Capacity)return;
        entries[at].symbol.store(symbol);entries[at].tick.store(tick);entries[at].ready.store(true);
    }
    std::size_t Total() const {return count.load();}
    const SymbolChange& At(std::size_t i) const {return entries[i];}
    static constexpr std::size_t Size() {return Capacity;}
};

struct SendRecord {
    std::atomic<std::uint64_t> startTick{},endTick{},caller{},symbol{},hubNode{},hubSubnode{},structure{};
    std::atomic<unsigned> thread{};
};
struct Shared {
    Latch latch;
    Trace<> trace;
    SendRecord first;
    std::atomic<Gate> lastGate{Gate::None};
    std::atomic<std::uint64_t> hookCalls{},otherCallerCalls{},lastOtherCaller{};
    std::atomic<unsigned> hotkeyPresses{},arms{},expiries{},refusedPresses{};
};

// Called after the original native has returned, so its result is untouched. The
// handler runs inside Send and can reach the hook again; Begin has already moved
// the latch on, so AfterNative stops that call before it gets here.
template<class Natives> bool Attempt(Shared& s,Natives& natives,std::uint64_t caller,std::uint64_t symbol) {
    const Run run=natives.Capture();
    auto gate=RunGate(caller,run);
    if(gate==Gate::Eligible) {
        if(natives.Paused())gate=Gate::Paused;
        else if(!natives.InHub())gate=Gate::NotInHub;
    }
    s.lastGate.store(gate);
    if(gate!=Gate::Eligible || !s.latch.Begin())return false;
    const bool firstSend=s.latch.Sends()==0;
    const auto start=natives.Tick();
    s.trace.Observe(symbol,start);
    s.trace.on.store(true);
    if(firstSend) {
        s.first.startTick.store(start);s.first.caller.store(caller);s.first.symbol.store(symbol);
        s.first.hubNode.store(run.hubNode);s.first.hubSubnode.store(run.hubSubnode);s.first.structure.store(run.structure);
        s.first.thread.store(natives.Thread());
    }
    const EventArgs args(RouteIndex);
    natives.Send(args.argv);
    const auto end=natives.Tick();
    if(firstSend)s.first.endTick.store(end);
    s.latch.Finish(end);
    return true;
}
// Everything the hook does after forwarding. Almost every call stops at two loads.
template<class Natives> void AfterNative(Shared& s,Natives& natives,std::uint64_t caller,std::uint64_t symbol) {
    s.hookCalls.fetch_add(1,std::memory_order_relaxed);
    if(s.trace.on.load(std::memory_order_relaxed))s.trace.Observe(symbol,natives.Tick());
    if(s.latch.Now()!=Phase::Armed)return;
    if(caller!=VmCallSite){s.otherCallerCalls.fetch_add(1);s.lastOtherCaller.store(caller);}
    Attempt(s,natives,caller,symbol);
}

inline bool OtherDiagnosticFinishedHooking(std::string_view status,unsigned long pid) {
    const auto id="\"pid\":"+std::to_string(pid)+",";
    return status.find(id)!=std::string_view::npos && status.find("waiting_for_pinned_online_profile")==std::string_view::npos;
}

inline std::string Hex(std::uint64_t value) {
    static constexpr char digits[]="0123456789abcdef";
    std::string out;
    for(int shift=60;shift>=0;shift-=4) {
        const auto digit=(value>>shift)&0xf;
        if(digit || !out.empty() || shift==0)out+=digits[digit];
    }
    return "\"0x"+out+'"';
}
inline const char* PhaseName(Phase phase) {
    switch(phase) {
    case Phase::Idle:return "idle";
    case Phase::Armed:return "armed";
    case Phase::Sending:return "sending";
    default:return "sent";
    }
}
inline std::string StatusJson(const Shared& s,std::string_view state,unsigned long pid) {
    std::string out="{\"kind\":\"encounter-start-diagnostic-v1\",\"state\":\"";out+=state;
    out+="\",\"pid\":"+std::to_string(pid)+",\"joinReady\":false,\"routeIndex\":"+std::to_string(RouteIndex);
    out+=",\"phase\":\"";out+=PhaseName(s.latch.Now());
    out+="\",\"sends\":"+std::to_string(s.latch.Sends())+",\"hotkeyPresses\":"+std::to_string(s.hotkeyPresses.load())
        +",\"arms\":"+std::to_string(s.arms.load())+",\"expiries\":"+std::to_string(s.expiries.load())
        +",\"refusedPresses\":"+std::to_string(s.refusedPresses.load())+",\"lastGate\":\""+GateName(s.lastGate.load())
        +"\",\"hookCalls\":"+std::to_string(s.hookCalls.load())+",\"otherCallerCalls\":"+std::to_string(s.otherCallerCalls.load())
        +",\"lastOtherCaller\":"+Hex(s.lastOtherCaller.load());
    if(s.latch.Sends() || s.first.startTick.load()) {
        out+=",\"firstSend\":{\"startTick\":"+std::to_string(s.first.startTick.load())+",\"endTick\":"+std::to_string(s.first.endTick.load())
            +",\"thread\":"+std::to_string(s.first.thread.load())+",\"caller\":"+Hex(s.first.caller.load())
            +",\"taskSymbol\":"+Hex(s.first.symbol.load())+",\"hubNode\":"+Hex(s.first.hubNode.load())
            +",\"hubSubnode\":"+Hex(s.first.hubSubnode.load())+",\"structure\":"+Hex(s.first.structure.load())+'}';
    }
    out+=",\"taskChangesTotal\":"+std::to_string(s.trace.Total())+",\"taskChanges\":[";
    bool first=true;
    for(std::size_t i=0;i<s.trace.Total() && i<s.trace.Size();++i) {
        const auto& e=s.trace.At(i);
        if(!e.ready.load())continue;
        out+=(first?"":",");first=false;
        out+="{\"tick\":"+std::to_string(e.tick.load())+",\"symbol\":"+Hex(e.symbol.load())+'}';
    }
    out+="]}";
    return out;
}
}
