#pragma once
#include "../src/host_hang_watchdog.hpp"
#include "../src/tw_player_locator.hpp"

namespace r198_tests {
namespace wh = standalone::host_hang;
namespace locator = standalone::tw_player_locator::detail;

inline void Run() {
    wh::Journal trace;
    trace.eligibleEncounter = 9;
    ::Check(!trace.Stale(20000), "startup before first eligible callback");
    trace.Begin(9, 70, 123, 100);
    trace.Complete(115);
    trace.Begin(9, 71, 456, 120);
    const auto parent = trace.Enter(wh::Scope::Placement, 121);
    const auto placing = trace.Enter(wh::Scope::LocatorSetter, 125);
    ::Check(!trace.Stale(5124) && trace.Stale(5125).value().scope == wh::Scope::LocatorSetter, "exact 5 s threshold");
    trace.Leave(placing, 5126);
    const auto finishing = trace.Enter(wh::Scope::LocatorFinish, 5127);
    auto m = trace.Stale(10127);
    ::Check(m && m->lastExited == wh::Scope::LocatorSetter && m->exited == 5126 && m->exitEntered == 125 &&
            m->scope == wh::Scope::LocatorFinish && m->completed == 70 && m->thread == 456, "setter returned before finish");
    trace.Leave(finishing, 10128);
    trace.Leave(parent, 10129);
    const auto checking = trace.Enter(wh::Scope::Reach, 10130);
    ::Check(trace.Stale(15130).value().scope == wh::Scope::Reach, "reach in progress");
    trace.Leave(checking, 15131);
    m = trace.Read();
    ::Check(m && m->scope == wh::Scope::Callback && m->entered == 120 && !trace.Stale(15132),
            "nested progress retains the outer enter tick and resets the stale interval");
    trace.Complete(15135);
    m = trace.Stale(20135);
    ::Check(m && m->scope == wh::Scope::Between && m->completed == 71 && m->lastExited == wh::Scope::Callback,
            "completed callback can be distinguished from an unreturned call");
    trace.eligibleEncounter = 0;
    ::Check(!trace.Stale(30000), "off outside a host encounter");
    trace.eligibleEncounter = 10;
    ::Check(!trace.Stale(30000), "prior encounter cannot trigger a new encounter");
    trace.Begin(10, 1, 753, 30100);
    ::Check(!trace.Stale(30099) && trace.Stale(35100).value().completed == 0, "new encounter and clock boundary");
    trace.SetEncounter(0, 35101);
    trace.SetEncounter(10, 35102);
    ::Check(!trace.Stale(40102), "rearming the same encounter waits for fresh work");
    std::puts("PASS r198 host hang scopes, five-second threshold and first-stale thread-stack capture");
}

inline bool timedOut{}, sawFinish{};
inline void WaitForCapture() {
    const auto deadline = GetTickCount64() + 45000;
    for (;;) {
        const auto state = wh::watchdog.State();
        if (state == wh::DumpState::Written || state == wh::DumpState::Failed) return;
        if (GetTickCount64() >= deadline) { timedOut = true; return; }
        Sleep(10);
    }
}
inline locator::Parent* __fastcall Parent(locator::Parent* p, const void*) { return p; }
inline locator::BoundFrame* __fastcall Frame(locator::BoundFrame* p, const native_join::Body* world, const locator::Parent*) {
    const native_join::Body identity{{0,0,0,0,0,0,0,1}};
    std::memcpy(p->storage.data()+0x10,&identity,sizeof identity);
    std::memcpy(p->storage.data()+0x30,world,sizeof *world);
    return p;
}
inline void __fastcall Set(std::uintptr_t, const locator::BoundFrame*) { WaitForCapture(); }
inline void __fastcall Finish(std::uintptr_t) {
    const auto m = wh::journal.Read();
    sawFinish = m && m->scope == wh::Scope::LocatorFinish && m->lastExited == wh::Scope::LocatorSetter;
}
inline void __fastcall Fault(std::uintptr_t, const locator::BoundFrame*) {
    RaiseException(EXCEPTION_ACCESS_VIOLATION, 0, 0, nullptr);
}
struct CountWrites {
    unsigned& attempts;
    DWORD Write(const std::filesystem::path&) const { ++attempts; return ERROR_ACCESS_DENIED; }
};

// Each case runs in a fresh disposable process so the real once-per-process latch is exercised.
inline void Stall(std::string_view kind, const std::filesystem::path& folder) {
    auto& trace = wh::journal;
    trace.eligibleEncounter = 9;
    trace.frameBeat = GetTickCount64();
    trace.statusEnd = GetTickCount64() - 50;
    {
        wh::Callback previous(70);
    }
    if (kind == "write-failure") {
        const auto original = trace.Read();
        ::Check(original.has_value(), "completed marker for dump failure control");
        unsigned attempts{};
        const auto at = original->progress + wh::StaleMs;
        wh::watchdog.Poll(folder, at, []{return -1;}, CountWrites{attempts});
        trace.eligibleEncounter = 10;
        { wh::Callback other(1); }
        wh::watchdog.Poll(folder, at + wh::StaleMs, []{return 0;}, CountWrites{attempts});
        ::Check(attempts == 1 && wh::watchdog.State() == wh::DumpState::Failed, "failed dump is attempted only once");
        return;
    }

    const bool paused=kind=="paused",frames=kind=="frames-continue";
    const bool placing = kind == "placement", enemy = kind == "enemy"||paused;
    ::Check(placing || enemy || kind == "between" || frames, "known watchdog fixture");
    if(paused||frames){
        const auto at=GetTickCount64();
        unsigned writes{};
        for(unsigned i=0;i<4;++i){
            const auto began=at-wh::StaleMs-100+i;
            trace.Begin(9,68+i,GetCurrentThreadId(),began);
            trace.frameBeat=at;
            if(paused)wh::watchdog.Poll(folder,at,[]{return 1;},CountWrites{writes});
            trace.Complete(began+1);
            for(unsigned poll=0;poll<5;++poll)
                wh::watchdog.Poll(folder,at,[&]{return paused?1:0;},CountWrites{writes});
        }
        ::Check(!writes&&wh::watchdog.State()==wh::DumpState::Watching,"healthy stops preserve the process dump");
        unsigned receipts{};
        for(const auto& file:std::filesystem::directory_iterator(folder))if(file.path().extension()==".json")++receipts;
        ::Check(receipts==(frames?3u:0u),"one receipt per quiet interval up to three, none during pause");
        if(paused){wh::Callback previous(70);}
    }
    std::jthread beats([&](std::stop_token stop) {
        while (!stop.stop_requested()) {
            trace.networkBeat.store(GetTickCount64());
            if (enemy) trace.frameBeat.store(GetTickCount64());
            Sleep(20);
        }
    });
    std::jthread diagnostic([&](std::stop_token stop) {
        wh::watchdog.Run(stop, folder, []{return 0;});
    });
    if(!frames){
        wh::Callback callback(71);
        if (placing) {
            wh::Step stages(wh::Scope::SignedStages), placement(wh::Scope::Placement);
            const locator::Calls calls{Parent, Frame, Set, Finish};
            const auto yes = []{return true;};
            auto faulting = calls;
            faulting.set = Fault;
            ::Check(!locator::ApplyTo(12, ::Sample(1), faulting, yes), "native exception is still handled");
            const auto restored = trace.Read();
            ::Check(restored && restored->scope == wh::Scope::Placement && restored->lastExited == wh::Scope::LocatorSetter,
                    "faulting native call restored placement marker");
            ::Check(locator::ApplyTo(12, ::Sample(1), calls, yes) && sawFinish, "production locator setter and finish");
        } else if (enemy) {
            wh::Step service(wh::Scope::EnemyService);
            trace.statusBegin = GetTickCount64();
            WaitForCapture();
        }
    }
    if (!placing && !enemy) WaitForCapture();
    diagnostic.request_stop();
    diagnostic.join();
    ::Check(!timedOut && wh::watchdog.State() == wh::DumpState::Written, "one real process stack dump completed");
    unsigned extraWrites{};
    wh::watchdog.Poll(folder, GetTickCount64() + 20000, []{return 0;}, CountWrites{extraWrites});
    ::Check(!extraWrites, "worker polling after recovery cannot produce a second dump");
    std::ostringstream status;
    status << "{\"build\":\"standalone-r199\",\"role\":\"host\",\"hostHangWatchdog\":";
    wh::watchdog.WriteStatus(status);
    status << '}';
    ::Check(standalone::SaveFile(folder / "NoReturnStandalone.status.json", status.str()), "fixture status written");
}
}
