#pragma once
#include <windows.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <utility>

// Shared by the game and its read-only child. The same on-disk layout is used by the
// offline decoder. A tag publishes the complete slot after its payload has been written.
namespace standalone::freeze {
using Word = std::uint64_t;
using Cell = std::atomic<Word>;
static_assert(sizeof(Cell) == 8 && Cell::is_always_lock_free);
constexpr Word Magic = 0x31474e495246524eULL;
constexpr Word Format = 1, ThresholdMs = 2250, SampleGapMs = 750;
enum class Op : Word { Between, Callback, Collect, Service, Stage, Controller, Reach, Submit, Post };
inline constexpr std::array names{"between-callbacks", "vm-callback", "signed-collect", "signed-service",
    "signed-stage", "controller-readback", "reach", "native-submit", "post-submit-readback"};
enum class Role : size_t { Game, Network, Status, Count };
struct Ticket { Word spawner{}, occurrence{}, episode{}, phase{}, wire{}; };
struct Context { Word callback{}, service{}, invocation{}, frame{}, symbol{}; Ticket ticket{}; Op open{}; };
template<size_t N> struct Slot { Cell tag{}; std::array<Cell,N> values{}; };
template<size_t N, size_t Count> struct Ring {
    Cell next{};
    std::array<Slot<N>,Count> slots{};
    void Put(const std::array<Word,N>& values) noexcept {
        Word sequenceNumber;
        Slot<N>* slot;
        for (;;) {
            sequenceNumber = next.fetch_add(1, std::memory_order_relaxed) + 1;
            slot = &slots[(sequenceNumber-1)%Count];
            auto old = slot->tag.load(std::memory_order_relaxed);
            if (!(old & 1) && old < 2*sequenceNumber &&
                slot->tag.compare_exchange_strong(old,2*sequenceNumber-1,std::memory_order_acq_rel)) break;
        }
        for(size_t i=0;i<N;++i) slot->values[i].store(values[i],std::memory_order_relaxed);
        slot->tag.store(2*sequenceNumber,std::memory_order_release);
    }
};
// 16 words per stage event: tick, TID, encounter, callback, service, stage invocation,
// game serial, symbol, spawner, occurrence, episode, phase, wire, op, entry flag, active op.
struct Shared {
    Cell magic{}, version{}, pid{}, birth{}, encounter{}, since{}, frame{}, pause{}, id{};
    std::array<Cell,static_cast<size_t>(Role::Count)> threads{};
    std::array<Cell,256> render{}; // Actual job threads observed in this process.
    Ring<16,512> events{};
    Ring<7,2048> exceptions{}; // tick, TID, source site, SEH code, module base, instruction RVA, address
    Cell gameBase{},pluginBase{};
};
static_assert(sizeof(Shared)==(9+3+256+1+512*17+1+2048*8+2)*8);
inline std::atomic<Shared*> shared{};
enum class FaultOrigin:unsigned {GuardedRead,EngineCall,Other};
inline std::array<std::array<Cell,3>,203> siteTotals{};
inline FaultOrigin Origin(Word site,Word module,Word game){
    if(module&&module==game)return FaultOrigin::EngineCall;
    if(site==9||site==26||site==87)return FaultOrigin::GuardedRead;
    return FaultOrigin::Other;
}
inline thread_local Context context{};
inline Word Birth(HANDLE process) noexcept {
    FILETIME created{},exit{},kernel{},user{};
    return GetProcessTimes(process,&created,&exit,&kernel,&user)?
        (Word(created.dwHighDateTime)<<32)|created.dwLowDateTime : 0;
}
inline void Thread(Role role) noexcept {
    if(auto* s=shared.load(std::memory_order_acquire))
        s->threads[static_cast<size_t>(role)].store(GetCurrentThreadId(),std::memory_order_relaxed);
}
inline void RenderJob() noexcept {
    static thread_local bool registered{};
    if(registered) return;
    if(auto* s=shared.load(std::memory_order_acquire)){
        const Word tid=GetCurrentThreadId();
        for(auto& cell:s->render){
            Word empty{};
            if(cell.compare_exchange_strong(empty,tid,std::memory_order_relaxed)||empty==tid){registered=true;return;}
        }
    }
}
inline void Encounter(Word encounter,Word now) noexcept {
    if(auto* s=shared.load();s&&s->encounter.load()!=encounter){
        s->since.store(now);
        s->encounter.store(encounter);
    }
}
inline void Frame(Word now) noexcept {
    if(auto* s=shared.load(std::memory_order_acquire)){
        s->threads[0].store(GetCurrentThreadId(),std::memory_order_relaxed);
        s->frame.store(now,std::memory_order_release);
    }
}
inline void ObservedPause(int value) noexcept {
    if(auto* s=shared.load(std::memory_order_acquire))s->pause.store(value==1?(GetTickCount64()<<2)|1:0);
}
inline bool PausedAt(const Shared& state,Word beat) noexcept {
    const auto reading=state.pause.load();
    return (reading&3)==1 && (reading>>2)>=beat;
}
class Span {
    Shared* s_{};
    Context before_{};
    Op op_;
    void Mark(bool entering,Op active) const noexcept {
        const auto& c=context; const auto& t=c.ticket;
        s_->events.Put({GetTickCount64(),GetCurrentThreadId(),s_->encounter.load(),c.callback,c.service,
            c.invocation,c.frame,c.symbol,t.spawner,t.occurrence,t.episode,t.phase,t.wire,
            static_cast<Word>(op_),static_cast<Word>(entering),static_cast<Word>(active)});
    }
public:
    explicit Span(Op op,Ticket ticket={},Word frame=0,Word symbol=0) noexcept : op_(op) {
        auto* s=shared.load(std::memory_order_acquire);
        if(!s||!s->encounter.load()||(op!=Op::Callback&&!context.callback))return;
        s_=s; before_=context;
        if(op==Op::Callback){
            context={};context.callback=++s->id;context.frame=frame;context.symbol=symbol;
        } else if(op==Op::Collect||op==Op::Service)context.service=++s->id;
        else if(op==Op::Stage){context.invocation=++s->id;context.ticket=ticket;}
        context.open=op;Mark(true,op);
    }
    ~Span() { if(s_){Mark(false,before_.open);context=before_;} }
    Span(const Span&)=delete;
};
template<class Fn> decltype(auto) Call(Op op,Fn&& fn) {
    Span span(op);return std::forward<Fn>(fn)();
}
inline int Filter(Word site,int disposition,const EXCEPTION_POINTERS* info) noexcept {
    if(disposition==1 && info && info->ExceptionRecord){
        if(auto* s=shared.load(std::memory_order_acquire)){
            const DWORD saved=GetLastError();
            const auto* record=info->ExceptionRecord;
            MEMORY_BASIC_INFORMATION region{};
            const Word ip=reinterpret_cast<Word>(record->ExceptionAddress);
            const Word base=VirtualQuery(record->ExceptionAddress,&region,sizeof(region)) && region.Type==MEM_IMAGE
                ? reinterpret_cast<Word>(region.AllocationBase):0;
            if(site<siteTotals.size())++siteTotals[site][static_cast<unsigned>(Origin(site,base,s->gameBase.load()))];
            s->exceptions.Put({GetTickCount64(),GetCurrentThreadId(),site,record->ExceptionCode,base,
                               base?ip-base:0,ip});
            SetLastError(saved);
        }
    }
    return disposition;
}
}
#define NR_FREEZE_FILTER(site, ...) ::standalone::freeze::Filter(site,(__VA_ARGS__),GetExceptionInformation())
