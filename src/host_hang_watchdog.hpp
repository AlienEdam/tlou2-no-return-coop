#pragma once
#include "host_hang_markers.hpp"
#include "scheduler_waits.hpp"
#include "process_activity.hpp"
#include <dbghelp.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>

namespace standalone {
inline bool SaveFile(const std::filesystem::path& path,const std::string& json) {
    auto temp=path;temp+=L".tmp";
    {std::ofstream out(temp,std::ios::binary|std::ios::trunc);out<<json<<'\n';out.close();if(!out)return false;}
    return MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING)!=FALSE;
}
namespace host_hang {
inline constexpr auto DumpType = static_cast<MINIDUMP_TYPE>(MiniDumpNormal | MiniDumpWithThreadInfo);
class StackDump {
    HMODULE library_{LoadLibraryExW(L"dbghelp.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)};
    decltype(&MiniDumpWriteDump) write_{library_ ? std::bit_cast<decltype(&MiniDumpWriteDump)>(
        GetProcAddress(library_, "MiniDumpWriteDump")) : nullptr};
    DWORD loadError_{write_ ? ERROR_SUCCESS : GetLastError()};
public:
    StackDump() = default;
    StackDump(const StackDump&) = delete;
    ~StackDump() { if (library_) FreeLibrary(library_); }
    DWORD Write(const std::filesystem::path& destination) const {
        if (!write_) return loadError_ ? loadError_ : ERROR_PROC_NOT_FOUND;
        auto partial = destination;
        partial += L".partial";
        const auto file = CreateFileW(partial.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return GetLastError();
        const bool ok = write_(GetCurrentProcess(), GetCurrentProcessId(), file, DumpType, nullptr, nullptr, nullptr) != FALSE;
        DWORD error = ok ? ERROR_SUCCESS : GetLastError();
        if (!ok && !error) error = ERROR_WRITE_FAULT;
        if (!CloseHandle(file) && !error) error = GetLastError();
        if (!error && !MoveFileExW(partial.c_str(), destination.c_str(), MOVEFILE_WRITE_THROUGH)) error = GetLastError();
        if (error) DeleteFileW(partial.c_str());
        return error;
    }
};
inline int Foreground() noexcept {
    DWORD pid{};
    const HWND window = GetForegroundWindow();
    if (!window || !GetWindowThreadProcessId(window, &pid)) return -1;
    return pid == GetCurrentProcessId() ? 1 : 0;
}
inline const char* BoolOrNull(int value) { return value < 0 ? "null" : value ? "true" : "false"; }

enum class DumpState { Watching, Writing, Written, Failed, ReceiptOnly };
inline constexpr std::array DumpNames{"watching", "writing", "written", "failed", "receipt-only"};
struct Incident {
    Marker marker{};
    Tick detected{}, frameBeat{}, networkBeat{}, statusBegin{}, statusEnd{};
    DWORD pid{}, workerThread{};
    int paused{-1}, foreground{-1};
    std::string stem;
    scheduler_waits::Sample waitSample{};
    process_activity::Snapshot activity{};
    void Write(std::ostream& out, DumpState state, DWORD error, const scheduler_waits::Sample* later=nullptr) const {
        out << "{\"marker\":";
        WriteMarker(out, marker);
        out << ",\"detectedTick\":" << detected << ",\"staleMs\":" << detected - marker.progress
            << ",\"processId\":" << pid << ",\"watchdogThreadId\":" << workerThread
            << ",\"gameFrameTick\":" << frameBeat << ",\"networkWorkerTick\":" << networkBeat
            << ",\"statusBeginTick\":" << statusBegin << ",\"statusEndTick\":" << statusEnd
            << ",\"paused\":" << BoolOrNull(paused) << ",\"foreground\":" << BoolOrNull(foreground)
            << ",\"dumpState\":\"" << DumpNames[static_cast<size_t>(state)] << "\",\"dumpError\":" << error
            << ",\"dumpFlags\":" << (state==DumpState::ReceiptOnly?0u:static_cast<unsigned>(DumpType)) << ",\"dumpFile\":";
        if(state==DumpState::ReceiptOnly)out<<"null";
        else out<<'\"'<<stem<<".dmp\"";
        out<<",\"schedulerAtStall\":";
        if(waitSample.tick) scheduler_waits::Write(out,waitSample); else out<<"null";
        out<<",\"schedulerFollowup\":";
        if(later) scheduler_waits::Write(out,*later); else out<<"null";
        out<<",\"processActivityAtStall\":";
        if(state!=DumpState::ReceiptOnly) process_activity::Write(out,activity); else out<<"null";
        out<<'}';
    }
};
class Watchdog {
    Journal& journal_;
    std::atomic<Tick> pollTick_{};
    std::atomic<DWORD> workerError_{};
    // Only the diagnostic worker captures. The status worker may read the immutable first record
    // after publication, even if DbgHelp or the much larger ordinary status writer subsequently stalls.
    Incident first_{};
    scheduler_waits::Sample later_{};
    std::atomic<bool> laterReady_{};
    std::atomic_flag polling_ = ATOMIC_FLAG_INIT;
    std::atomic<unsigned> receiptCount_{};
    Tick lastReceiptEncounter_{},lastReceiptFrame_{},lastReceiptProgress_{},lastPaused_{},lastFileStamp_{};
    std::atomic<DumpState> state_{DumpState::Watching};
    DWORD error_{};
public:
    explicit Watchdog(Journal& watched) : journal_(watched) {}
    DumpState State() const noexcept { return state_.load(std::memory_order_acquire); }
    void WorkerError(DWORD code) noexcept {workerError_.store(code,std::memory_order_relaxed);}
    template<class Pause, class Dumper>
    void Poll(const std::filesystem::path& folder, Tick now, Pause pause, const Dumper& dumper) {
        pollTick_.store(now, std::memory_order_relaxed);
        if (polling_.test_and_set(std::memory_order_acquire)) return;
        struct Unlock { std::atomic_flag& flag; ~Unlock(){flag.clear(std::memory_order_release);} } unlock{polling_};
        const auto current=State();
        if (current!=DumpState::Watching) {
            if ((current==DumpState::Written || current==DumpState::Failed) && !laterReady_.load() &&
                first_.waitSample.tick && now>=first_.detected+freeze::SampleGapMs) {
                later_=scheduler_waits::ReadIncident(now,journal_.frameBeat.load());
                laterReady_.store(true,std::memory_order_release);
                std::ostringstream out;
                first_.Write(out,current,error_,&later_);
                SaveFile(folder/(first_.stem+".json"),out.str());
            }
            return;
        }
        const auto stale = journal_.Stale(now);
        if (!stale) return;
        const auto paused=pause();
        if(paused==1){lastPaused_=now;return;}
        if(lastPaused_&&(now<lastPaused_||now-lastPaused_<StaleMs))return;
        const auto frame=journal_.frameBeat.load(std::memory_order_relaxed);
        const bool receiptOnly=stale->scope==Scope::Between && (frame>now||(frame&&now-frame<StaleMs));
        if(receiptOnly && (receiptCount_.load(std::memory_order_relaxed)>=3 ||
           (stale->encounter==lastReceiptEncounter_&&stale->frame==lastReceiptFrame_&&stale->progress==lastReceiptProgress_)))return;
        Incident incident;
        incident.marker=*stale;
        incident.detected=now;
        incident.frameBeat=frame;
        incident.networkBeat=journal_.networkBeat.load(std::memory_order_relaxed);
        incident.statusBegin=journal_.statusBegin.load(std::memory_order_relaxed);
        incident.statusEnd=journal_.statusEnd.load(std::memory_order_relaxed);
        incident.pid=GetCurrentProcessId();
        incident.workerThread=GetCurrentThreadId();
        incident.paused=paused;
        incident.foreground=Foreground();
        FILETIME utc{};
        GetSystemTimeAsFileTime(&utc);
        const Tick wall = (static_cast<Tick>(utc.dwHighDateTime) << 32) | utc.dwLowDateTime;
        const Tick stamp=lastFileStamp_=(std::max)(wall,lastFileStamp_+1);
        incident.stem = "NoReturnStandalone.hang." + std::to_string(incident.pid) + "." + std::to_string(stamp);
        const auto receipt = folder / (incident.stem + ".json");
        auto save = [&](DumpState state, DWORD error) {
            std::ostringstream out;
            incident.Write(out, state, error);
            SaveFile(receipt, out.str());
        };
        const auto check=journal_.Stale(now);
        if(!check||check->progress!=stale->progress||check->frame!=stale->frame||check->encounter!=stale->encounter||
           check->scope!=stale->scope)return;
        if(receiptOnly){
            ++receiptCount_;lastReceiptEncounter_=stale->encounter;lastReceiptFrame_=stale->frame;lastReceiptProgress_=stale->progress;
            save(DumpState::ReceiptOnly,0);
            return;
        }
        if(stale->scope==Scope::Between && journal_.frameBeat.load(std::memory_order_relaxed)!=frame)return;
        if(pause()==1){lastPaused_=now;return;}
        if(scheduler_waits::verifiedImage.load()) incident.waitSample=scheduler_waits::ReadIncident(now,frame);
        incident.activity=process_activity::Latest();
        first_=incident;
        state_.store(DumpState::Writing, std::memory_order_release);
        save(DumpState::Writing, 0);
        error_ = dumper.Write(folder / (first_.stem + ".dmp"));
        const auto result = error_ ? DumpState::Failed : DumpState::Written;
        save(result, error_);
        state_.store(result, std::memory_order_release);
    }
    template<class Pause>
    void Run(std::stop_token stop, const std::filesystem::path& folder, Pause pause) {
        Run(stop,folder,pause,[](Tick){});
    }
    template<class Pause,class Maintenance>
    void Run(std::stop_token stop, const std::filesystem::path& folder, Pause pause, Maintenance maintain) {
        StackDump dumper;
        while (!stop.stop_requested()) {
            Poll(folder, GetTickCount64(), pause, dumper);
            maintain(GetTickCount64());
            Sleep(100);
        }
    }
    void WriteStatus(std::ostream& out) const {
        const auto state = State();
        out << "{\"earlyCaptureRing\":" << (freeze::shared.load()?"true":"false") << ",\"watchdogTick\":" << pollTick_.load(std::memory_order_relaxed)
            << ",\"workerError\":" << workerError_.load(std::memory_order_relaxed)
            << ",\"receiptOnlyCount\":" << receiptCount_.load(std::memory_order_relaxed)
            << ",\"gameFrameTick\":" << journal_.frameBeat.load(std::memory_order_relaxed)
            << ",\"networkWorkerTick\":" << journal_.networkBeat.load(std::memory_order_relaxed)
            << ",\"eligibleEncounter\":" << journal_.eligibleEncounter.load(std::memory_order_relaxed)
            << ",\"marker\":";
        if (const auto m = journal_.Read()) WriteMarker(out, *m); else out << "null";
        out << ",\"firstStale\":";
        if (state == DumpState::Watching) out << "null";
        else first_.Write(out, state, state == DumpState::Failed ? error_ : 0,
                          laterReady_.load(std::memory_order_acquire)?&later_:nullptr);
        out<<",\"schedulerPinsReady\":"<<(scheduler_waits::verifiedImage.load()?"true":"false");
        out << '}';
    }
};
inline Watchdog watchdog(journal);
}
}
