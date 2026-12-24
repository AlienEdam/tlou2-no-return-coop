// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "worker_deadline.hpp"
#include <windows.h>
#include <intrin.h>
#include <array>
#include <atomic>
#include <bit>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <memory>
#include <sstream>
#include <thread>
#include <semaphore>
#include "partner_input_attachment.hpp"
#include "partner_motion_warning.hpp"

namespace standalone::partner_input {
using Id=std::uint64_t;
enum class Stage : unsigned {
    Bind, WireRoot, WireSpine, WireHead, WireTrack, DecodedRoot, DecodedSpine, DecodedHead, DecodedTrack,
    WireCommand, AnimationCommand, JointWrite, DrawBefore, DrawAfter, BoundLocal, BoundWorld, RootInput, RootOutput,
    VelocityBefore, VelocityAfter, VelocityProbe, MotionInput, CollisionStore, CollisionRead,
    LegJointBefore, LegJoint, LegOffset, LegBound, LegPlane, LegOrigin, DrawCommand, RigInput, RigOutput, JobInput, Guard, LegLocal, Count
};
inline constexpr const char* names[]{"rebind","wire root","wire spine","wire head","wire inventory track","decoded root",
    "decoded spine","decoded head","decoded inventory track","wire animation operand","decoded animation command","TW joint write","TW draw output","TW post-animation output",
    "bound local pose","bound world pose","root placement input","root placement output",
    "velocity before store","velocity after store","velocity probe","collision motion source",
    "collision displacement store","collision displacement read","joint before evaluation","evaluated joint",
    "leg offset","leg bound pose","leg ground plane","leg projected origin","TW draw command","rig matrix input",
    "rig matrix output","animation job input bank","r516 guard","leg raw local pose"};
static_assert(std::size(names)==static_cast<unsigned>(Stage::Count));
inline constexpr bool Wire(Stage s){return s>=Stage::WireRoot&&s<=Stage::AnimationCommand;}
struct Life {
    Id ticket{},node{},sub{},run{},handle{},generation{},actor{},controller{},look{},outfit{},rig{};
    bool operator==(const Life&)const=default;
};
struct Context {Life life{}; Id epoch{},seq{},stream{},start{};};
inline std::atomic<bool> enabled{true};
// Native binding publishers serialize on the existing render lock. Readers never wait.
inline std::atomic<Id> revision{},lifeNumber{},latestSeq{},wireTag{},wireEpoch{};
inline std::array<std::atomic<Id>,sizeof(Life)/sizeof(Id)> identity{};
inline thread_local Context animationPacket{};
inline thread_local const Context* activeJob{};
inline Context Job(){return activeJob?*activeJob:Context{};}
inline const char* (*outfitName)(Id){};
inline Life lastLive{},prior{}; // frame thread only
inline std::atomic<Id> fastActor{},fastController{},fastRig{};
inline Context Current(){
    Context c{};
    const auto rev=revision.load();
    if(rev&1)return {};
    std::array<Id,identity.size()> words{};
    for(unsigned i=0;i<words.size();++i)words[i]=identity[i].load(std::memory_order_relaxed);
    c.life=std::bit_cast<Life>(words);c.epoch=lifeNumber.load();c.seq=latestSeq.load();
    if(wireEpoch.load(std::memory_order_acquire)==c.epoch){
        const auto tag=wireTag.load();c.stream=tag>>32;c.start=static_cast<unsigned>(tag);
    }
    return revision.load()==rev?c:Context{};
}
inline void Bind(Life id){
    if(!enabled.load(std::memory_order_relaxed)||prior==id)return;
    ++revision;
    if(id.actor){
        if(id.ticket!=lastLive.ticket||id.generation!=lastLive.generation||id.handle!=lastLive.handle||
           id.run!=lastLive.run||id.node!=lastLive.node||id.sub!=lastLive.sub||id.look!=lastLive.look){++lifeNumber;latestSeq=0;}
        lastLive=id;
    }
    prior=id;
    const auto words=std::bit_cast<std::array<Id,identity.size()>>(id);
    for(unsigned i=0;i<words.size();++i)identity[i].store(words[i],std::memory_order_relaxed);
    fastActor=id.actor;fastController=id.controller;fastRig=id.rig;
    ++revision;
}
inline Context Actor(Id actor){
    if(!actor||actor!=fastActor.load(std::memory_order_relaxed)||!enabled.load(std::memory_order_relaxed))return {};
    const auto c=Current();return c.life.actor==actor?c:Context{};
}
// One authenticated receive worker publishes owner life intervals. An old
// packet may be decoded by the channel but cannot acquire the newer life's history.
inline Context WireLife(Context c,unsigned stream,unsigned life,unsigned seq){
    struct Seen {Id epoch{};unsigned stream{},start{},last{};};
    thread_local Seen seen{};
    if(!c.life.actor)return {};
    if(seen.epoch!=c.epoch)seen={c.epoch,stream,life,seq};
    if(stream!=seen.stream&&static_cast<int>(stream-seen.stream)<=0)return {};
    if(stream==seen.stream&&life&&seen.start&&life!=seen.start&&
       (static_cast<int>(life-seen.last)<=0||static_cast<int>(seq-life)<0))return {};
    if(stream!=seen.stream||(life&&seen.start&&life!=seen.start)){
        auto expected=c.epoch;
        if(!lifeNumber.compare_exchange_strong(expected,expected+1))return {};
        ++c.epoch;seen={c.epoch,stream,life,seq};
    }else if(static_cast<int>(seq-seen.last)>=0){seen.last=seq;if(life)seen.start=life;}
    c.seq=seq;c.stream=stream;c.start=life;
    wireTag.store((Id{stream}<<32)|life);wireEpoch.store(c.epoch,std::memory_order_release);
    return c;
}
struct Sample {
    Id epoch{},tick{},order{},seq{},actor{},where{},stream{},start{};
    unsigned field{},count{},bad{},thread{};
    std::array<unsigned,20> bits{};
};
constexpr unsigned capacity=1024;
struct Slot {std::atomic_flag busy{};Sample row{};};
// Eight rolling samples per 16 ms per stage keep a busy command stream from
// evicting an entire two-second window. Each bad trigger is retained separately.
struct History {std::array<std::atomic<unsigned>,128> cursors{};std::array<Slot,capacity> rows{};};
inline History history[std::size(names)];
// Claim both firsts with the observation order. Two simultaneous guards must
// not split a single first-invalid/first-guard event into two flushes.
alignas(16) inline volatile LONG64 clockAndLatch[2]{};
struct StampResult {Id order;bool first,firstGuard;};
// Bulk banks can contain uninitialized rows. Only a selected operand can
// acquire a latch. Each group and the verified guard share one atomic clock.
inline constexpr Id Group(Stage stage){
    if(stage==Stage::JobInput||stage==Stage::DrawBefore||stage==Stage::DrawAfter||
       stage==Stage::LegJointBefore)return 0;
    if(Wire(stage))return 1;
    if(stage>=Stage::VelocityBefore&&stage<=Stage::CollisionRead)return 2;
    if(stage==Stage::Guard)return 2;
    if((stage>=Stage::LegJoint&&stage<=Stage::LegOrigin)||stage==Stage::LegLocal)return 4;
    if(stage==Stage::JointWrite||stage==Stage::DrawCommand)return 8;
    return 16;
}
inline StampResult Stamp(Id epoch,Id group,bool guard){
    constexpr unsigned shift=6;
    constexpr Id guardBit=32;
    alignas(16) thread_local LONG64 seen[2]{};
    for(;;){
        const auto state=static_cast<Id>(seen[1]);
        const auto previous=state>>shift;
        const auto flags=epoch==previous?state&((Id{1}<<shift)-1):0;
        const bool current=epoch&&epoch>=previous;
        const bool first=current&&group&&!(flags&group);
        const bool firstGuard=current&&guard&&!(flags&guardBit);
        const auto next=seen[0]+1;
        const auto latch=first||firstGuard?static_cast<LONG64>((epoch<<shift)|flags|group|(guard?guardBit:0)):seen[1];
        if(_InterlockedCompareExchange128(clockAndLatch,latch,next,seen)){
            seen[0]=next;seen[1]=latch;return {static_cast<Id>(next),first,firstGuard};
        }
    }
}
inline Id Serial(){return Stamp(0,0,false).order;}
inline std::atomic<Id> files{},errors{},missed{},guards{};
inline constexpr Id recordCap=16;
inline std::atomic<Id> recordRequests{},repeatGuards{};
// The verified stock controller can precede publication of a binding (epoch
// zero). Keep these identities separate from the bound life's latch.
struct UnboundGuard {alignas(16) volatile LONG64 key[2]{};};
inline UnboundGuard unboundGuards[recordCap];
inline bool FirstUnboundGuard(const Life& life){
    for(auto& slot:unboundGuards){
        alignas(16) LONG64 seen[2]{};
        if(_InterlockedCompareExchange128(slot.key,life.generation,life.handle,seen))return true;
        if(static_cast<Id>(seen[0])==life.handle&&static_cast<Id>(seen[1])==life.generation)return false;
    }
    return false;
}
// Only repeats enter this ring. Status reads atomic words without taking a
// worker's slot. Odd versions are in flight, even versions identify a hit.
struct GuardSlot {
    std::atomic<Id> version{},life{},generation{},sequence{},tick{};
    std::array<std::atomic<unsigned>,4> bits{};
};
inline std::array<GuardSlot,32> recentGuards{};
inline void RememberGuard(const Context& c,const Sample& r){
    const Id number=++repeatGuards;
    auto& slot=recentGuards[(number-1)%recentGuards.size()];
    auto version=slot.version.load();
    if((version&1)||version>=2*number||!slot.version.compare_exchange_strong(version,2*number-1)){
        ++missed;return;
    }
    slot.life=c.epoch;slot.generation=c.life.generation;slot.sequence=c.seq;slot.tick=r.tick;
    for(unsigned i=0;i<slot.bits.size();++i)slot.bits[i]=r.bits[i];
    slot.version=2*number;
}
inline void GuardStatus(std::ostream& out){
    const Id end=repeatGuards.load();
    bool comma=false;
    out<<'[';
    for(Id i=end>recentGuards.size()?end-recentGuards.size():0;i<end;++i){
        const auto& slot=recentGuards[i%recentGuards.size()];
        if(slot.version.load()!=2*(i+1))continue;
        const Id life=slot.life.load(),generation=slot.generation.load(),seq=slot.sequence.load(),tick=slot.tick.load();
        std::array<unsigned,4> bits{};
        for(unsigned k=0;k<bits.size();++k)bits[k]=slot.bits[k].load();
        if(slot.version.load()!=2*(i+1))continue;
        if(comma)out<<',';
        comma=true;
        out<<"{\"stage\":\""<<names[unsigned(Stage::Guard)]<<"\",\"life\":"<<life<<",\"generation\":"<<generation
           <<",\"sequence\":"<<seq<<",\"tick\":"<<tick<<",\"bits\":["<<bits[0]<<','<<bits[1]<<','<<bits[2]<<','<<bits[3]<<"]}";
    }
    out<<']';
}
struct FirstEvent {
    Id order{},life{},generation{},sequence{},outfit{};
    unsigned stage{unsigned(Stage::Count)};
};
inline std::atomic<std::shared_ptr<const FirstEvent>> latest{};
inline FirstEvent Latest(){
    const auto row=latest.load();
    return row?*row:FirstEvent{};
}
inline void PublishFirst(const Context& c,const Sample& hit,Stage stage)noexcept{
    try{
        const auto row=std::make_shared<const FirstEvent>(FirstEvent{hit.order,c.epoch,c.life.generation,c.seq,c.life.outfit,unsigned(stage)});
        auto priorRow=latest.load();
        while((!priorRow||priorRow->order<hit.order)&&!latest.compare_exchange_weak(priorRow,row)){}
    }catch(...){++missed;}
}
// The first writer for a frame owns the expensive snapshot. Other workers
// commit their own trigger without waiting for the snapshot writer.
// Reservations are never recycled within the 16-attempt launch budget.
inline std::atomic<Id> frameNumber{},fullHistories{};
inline motion_warning::Key KeyFor(const Context& c){
    return {c.epoch,c.life.generation,c.life.actor,c.life.controller,frameNumber.load()};
}
// Keep the earliest observed bad operand per game frame independently of
// the per-life file budget. A busy slot costs one observation, never a wait.
struct FrameFault {
    std::atomic_flag busy{};
    Id frame{};
    Stage stage{};
    Sample sample{};
};
inline std::array<FrameFault,64> frameFaults{};
inline void RememberFault(Id frame,Stage stage,const Sample& r){
    auto& slot=frameFaults[frame%frameFaults.size()];
    if(slot.busy.test_and_set(std::memory_order_acquire)){++missed;return;}
    if(frame>slot.frame||(frame==slot.frame&&(!slot.sample.order||r.order<slot.sample.order))){
        slot.frame=frame;slot.stage=stage;slot.sample=r;
    }
    slot.busy.clear(std::memory_order_release);
}
inline void FrameFaultStatus(std::ostream& out){
    out<<",\"firstInvalidByFrame\":[";
    bool comma=false;
    for(auto& slot:frameFaults){
        if(slot.busy.test_and_set(std::memory_order_acquire))continue;
        const auto r=slot.sample;const auto stage=slot.stage;const auto frame=slot.frame;
        slot.busy.clear(std::memory_order_release);
        if(!r.order)continue;
        if(comma)out<<',';
        comma=true;
        out<<"{\"frame\":"<<frame<<",\"order\":"<<r.order<<",\"tick\":"<<r.tick
           <<",\"stage\":\""<<names[unsigned(stage)]<<"\",\"field\":"<<r.field
           <<",\"thread\":"<<r.thread<<",\"life\":"<<r.epoch<<",\"sequence\":"<<r.seq
           <<",\"actor\":"<<r.actor<<",\"invalidMask\":"<<r.bad<<",\"bits\":[";
        for(unsigned k=0;k<r.count;++k)out<<(k?",":"")<<r.bits[k];
        out<<"]}";
    }
    out<<']';
}
struct HistoryKey {Id frame,epoch,order;};
inline std::array<std::atomic<std::shared_ptr<const HistoryKey>>,recordCap> histories{};
inline Id HistoryOwner(const Sample& hit,Id frame){
    if(!frame||!hit.epoch)return hit.order;
    const auto proposed=std::make_shared<const HistoryKey>(HistoryKey{frame,hit.epoch,hit.order});
    for(auto& cell:histories){
        std::shared_ptr<const HistoryKey> winner{};
        if(cell.compare_exchange_strong(winner,proposed))return hit.order;
        if(winner->epoch==hit.epoch&&winner->frame==frame)return winner->order;
    }
    return hit.order;
}
inline void (*capturePackets)(Bytes&,const Sample&){};
inline void (*captureDraws)(Bytes&,const Sample&){};
inline void (*encodeDraws)(std::ostream&,Bytes&){};
inline std::filesystem::path prefix; // immutable once hooks run
inline void JsonRow(std::ostream& out, Stage stage,const Sample& r){
    out<<"{\"stage\":\""<<names[static_cast<unsigned>(stage)]<<"\",\"source\":\""<<(Wire(stage)?"wire":"local")
       <<"\",\"uptimeMs\":"<<r.tick<<",\"order\":"<<r.order<<",\"thread\":"<<r.thread<<",\"sequence\":"<<r.seq
       <<",\"ownerStream\":"<<r.stream<<",\"ownerLifeStart\":"<<r.start<<",\"actor\":"<<r.actor<<",\"address\":"<<r.where<<",\"field\":"<<r.field<<",\"invalidMask\":"<<r.bad<<",\"bits\":[";
    for(unsigned i=0;i<r.count;++i)out<<(i?",":"")<<r.bits[i];
    out<<']';
    if(stage==Stage::CollisionStore)out<<",\"observation\":\""<<(r.field==0xde7ab9?"predicted clear":r.field==0x1d3643d?"readback":"store operand")<<"\"";
    out<<'}';
}
struct Snapshot {
    struct Row {Stage stage;Sample sample;};
    std::vector<Row> rows;
    Bytes packets,banks;
    void Capture(const Sample& hit){
        rows.reserve(std::size(history)*capacity);
        for(unsigned s=0;s<std::size(history);++s){
            for(auto& slot:history[s].rows){
                if(slot.busy.test_and_set(std::memory_order_acquire)){++missed;continue;}
                const Sample row=slot.row;slot.busy.clear(std::memory_order_release);
                if(!row.order||row.epoch!=hit.epoch||row.order>hit.order||row.tick>hit.tick||hit.tick-row.tick>2000)continue;
                rows.push_back({static_cast<Stage>(s),row});
            }
        }
        if(capturePackets)capturePackets(packets,hit);
        if(captureDraws)captureDraws(banks,hit);
    }
    void Encode(std::ostream& out){
        out<<",\"history\":[";
        bool comma=false;
        for(const auto& row:rows){
            if(comma)out<<',';
            JsonRow(out,row.stage,row.sample);comma=true;
        }
        out<<']';
        Attachment(out,"animationPackets",packets);
        if(encodeDraws)encodeDraws(out,banks);
        else Attachment(out,"poseBanks",banks);
    }
};
inline std::atomic<Id> queued{},completed{},skippedHistories{};
struct Incident {
    std::atomic<bool> ready{};
    Id order{};
    std::string trigger;
    std::unique_ptr<Snapshot> snapshot;
};
// One pre-touched file-backed page per attempt. Publish length last. A process
// exit leaves the trigger recoverable even during capture or a partial JSON
// write. Only the writer requests storage flushes (no power-loss guarantee).
struct Spool {
    static constexpr unsigned page=4096;
    HANDLE file=INVALID_HANDLE_VALUE,mapping{};
    char* pages{};
    std::array<Incident,recordCap> jobs{};
    std::atomic<unsigned> inFlight{},producers{};
    auto& Wake() noexcept {return motion_warning::wake;}
    bool Open(){
        auto path=prefix;path+=L".triggers";
        file=CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE)return false;
        mapping=CreateFileMappingW(file,nullptr,PAGE_READWRITE,0,page*recordCap,nullptr);
        if(!mapping)return false;
        pages=static_cast<char*>(MapViewOfFile(mapping,FILE_MAP_WRITE,0,0,0));
        return pages&&InitializePages(pages);
    }
    static bool InitializePages(char* base){
        __try{std::memset(base,0,page*recordCap);return true;}
        __except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
    static bool Commit(char* slot,const char* bytes,size_t length){
        if(length>page-sizeof(LONG))return false;
        __try{
            std::memcpy(slot+sizeof(LONG),bytes,length);
            InterlockedExchange(reinterpret_cast<volatile LONG*>(slot),static_cast<LONG>(length));
            return true;
        }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
    }
    ~Spool(){
        if(pages)UnmapViewOfFile(pages);
        if(mapping)CloseHandle(mapping);
        if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);
    }
    bool Write(Incident& job){
        std::ostringstream out;
        out.write(job.trigger.data(),job.trigger.size()-1);
        if(job.snapshot)job.snapshot->Encode(out);
        out<<"}\n";const auto data=std::move(out).str();
        auto path=prefix;path+=L"."+std::to_wstring(job.order)+L".json";
        const auto target=CreateFileW(path.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(target==INVALID_HANDLE_VALUE)return false;
        DWORD written{};
        const bool ok=WriteFile(target,data.data(),static_cast<DWORD>(data.size()),&written,nullptr)&&written==data.size()&&(result_trace::Closing()||FlushFileBuffers(target));
        CloseHandle(target);return ok;
    }
    unsigned journalFlushes{}; // writer only, observed after drain
    void (*beforeComplete)(Id,unsigned){}; // optional offline ordering witness
    void Serve(std::stop_token stop,void (*beforeWrite)()){
        for(;;){
            Wake().acquire();
            while(Wake().try_acquire()){}
            if(result_trace::Expired())return;
            motion_warning::Serve(prefix);
            if(beforeWrite&&!stop.stop_requested())beforeWrite();
            for(auto& job:jobs){
                if(result_trace::Expired())return;
                if(!job.ready.exchange(false))continue;
                // The incident can arrive during a warning wake. Acquire the
                // committed job before flushing, independent of wake counts.
                const bool mapped=result_trace::Closing()||FlushViewOfFile(pages,0)!=0;
                if((!result_trace::Closing()&&!FlushFileBuffers(file))||!mapped)++errors;
                else ++journalFlushes;
                try{if(Write(job))++files;else ++errors;}catch(...){++errors;}
                if(job.snapshot){job.snapshot.reset();--inFlight;}
                if(beforeComplete)beforeComplete(job.order,journalFlushes);
                ++completed;completed.notify_all();
            }
            if(stop.stop_requested()&&(completed==queued||result_trace::Closing())){
                motion_warning::Serve(prefix);
                return;
            }
        }
    }
};
inline std::atomic<std::shared_ptr<Spool>> activeSpool{};
struct Writer {
    std::shared_ptr<Spool> spool;
    std::jthread worker;
    explicit Writer(void (*beforeWrite)()=nullptr,void (*beforeComplete)(Id,unsigned)=nullptr)noexcept{
        if(!enabled||prefix.empty())return;
        try{
            spool=std::make_shared<Spool>();
            spool->beforeComplete=beforeComplete;
            if(!spool->Open()){++errors;return;}
            worker=std::jthread([held=spool,beforeWrite](std::stop_token stop){held->Serve(stop,beforeWrite);});
            activeSpool.store(spool);
        }catch(...){++errors;}
    }
    ~Writer(){
        if(!worker.joinable())return;
        activeSpool.store({});
        while(spool->producers.load()&&!result_trace::Expired())std::this_thread::yield();
        {
            motion_warning::Lock lock;
            if(lock.ok)motion_warning::Finish(true);
        }
        worker.request_stop();spool->Wake().release();result_trace::Finish(worker,"incident writer");
    }
    static void Drain(){
        const auto target=queued.load();
        for(auto n=completed.load();n<target;n=completed.load())completed.wait(n);
    }
};
inline void Save(const Context& c,Stage stage,const Sample& hit,bool first,Id frame,Id index) noexcept {
    try{
        auto spool=activeSpool.load();
        if(!spool){++errors;return;}
        ++spool->producers;
        struct Done {Spool& s;~Done(){--s.producers;}} done{*spool};
        if(activeSpool.load()!=spool)return;
        std::ostringstream out;
        out<<"{\"format\":1,\"windowMs\":2000,\"first\":"<<(first?"true":"false")<<",\"guard\":"<<(stage==Stage::Guard?"true":"false")
           <<",\"life\":"<<c.epoch<<",\"generation\":"<<c.life.generation<<",\"handle\":"<<c.life.handle
           <<",\"room\":["<<c.life.node<<','<<c.life.sub<<','<<c.life.run<<"],\"controller\":"<<c.life.controller
           <<",\"requestedLook\":"<<c.life.look<<",\"displayedOutfit\":"<<c.life.outfit<<",\"trigger\":";
        JsonRow(out,stage,hit);
        const std::string_view outfit=outfitName?outfitName(c.life.outfit):"unknown";
        out<<",\"character\":\""<<outfit.substr(0,outfit.find('-'))<<"\",\"outfitName\":\""<<outfit<<"\"";
        const auto anchor=HistoryOwner(hit,frame);
        out<<",\"frame\":"<<frame<<",\"historyOrder\":"<<anchor;
        out<<'}';
        auto& job=spool->jobs[index];job.order=hit.order;job.trigger=std::move(out).str();
        if(!Spool::Commit(spool->pages+index*Spool::page,job.trigger.data(),job.trigger.size()))++errors;
        if(anchor==hit.order){
            // At most two full histories, including the one being written.
            // Never wait for space. An overloaded anchor retains its trigger.
            if(spool->inFlight.fetch_add(1)<2){
                try{
                    auto snapshot=std::make_unique<Snapshot>();
                    snapshot->Capture(hit);job.snapshot=std::move(snapshot);++fullHistories;
                }catch(...){++errors;}
            }
            if(!job.snapshot){--spool->inFlight;++skippedHistories;}
        }
        ++queued;job.ready=true;spool->Wake().release();
    }catch(...){++errors;}
}
// The conversion and the nested stock setter can both observe a first bad
// value. Keep only bounded trigger records until the setter has returned.
struct Pending {
    Context context;Stage stage;Sample hit;bool first;Id frame,index;
};
struct Deferred {
    inline static thread_local Deferred* active{};
    Deferred* prior=active;
    Pending pending[4];
    unsigned count{};
    Deferred(){active=this;}
    ~Deferred(){
        active=prior;
        auto error=GetLastError();
        for(unsigned i=0;i<count;++i){
            auto& p=pending[i];Save(p.context,p.stage,p.hit,p.first,p.frame,p.index);
        }
        SetLastError(error);
    }
};
inline void Observe(Context c,Stage stage,const void* data,unsigned n,unsigned field=0,Id where=0){
    if(result_trace::Closing()||!c.life.actor||!data||!n||n>20||(stage!=Stage::Guard&&c.epoch!=lifeNumber.load()))return;
    Sample r{};r.epoch=c.epoch;r.actor=c.life.actor;r.seq=c.seq;r.field=field;r.where=where;r.count=n;
    r.stream=c.stream;r.start=c.start;
    std::memcpy(r.bits.data(),data,n*4);
    for(unsigned i=0;i<n;++i)if((r.bits[i]&0x7f800000u)==0x7f800000u)r.bad|=1u<<i;
    if(stage==Stage::CollisionRead||stage==Stage::CollisionStore||stage==Stage::Guard||
       stage==Stage::VelocityBefore||stage==Stage::VelocityAfter)r.bad&=7;
    // Only the composed world pose has a spare translation W. The raw
    // local pose at +0x130 still uses the full local validity test.
    if((stage==Stage::LegBound||stage==Stage::BoundWorld)&&n==8)r.bad&=~8u;
    if((stage>=Stage::LegJoint&&stage<=Stage::LegOrigin)||stage==Stage::LegLocal){
        motion_warning::Edit(KeyFor(c),[&](auto& row){
            row.present|=motion_warning::Feet;
            const auto bit=1u<<(unsigned(stage)-unsigned(Stage::LegJoint));
            row.footMask|=bit;if(r.bad)row.badFeet|=bit;
        });
    }
    r.tick=GetTickCount64();r.thread=GetCurrentThreadId();
    const bool guard=stage==Stage::Guard;
    const Id observedFrame=r.bad?frameNumber.load():0;
    const auto stamp=Stamp(c.epoch,r.bad?Group(stage):0,guard);
    r.order=stamp.order;
    if(r.bad)RememberFault(observedFrame,stage,r);
    const Id frame=observedFrame;
    if(stamp.first)PublishFirst(c,r,stage);
    bool flush=stamp.first;
    if(guard){
        ++guards;
        flush=flush||stamp.firstGuard||(!c.epoch&&FirstUnboundGuard(c.life));
        if(!flush){
            RememberGuard(c,r);
            return;
        }
    }
    // Reserve before serialization, including failed writes and concurrent flushes.
    const auto index=flush?recordRequests.fetch_add(1):0;
    if(index>=recordCap)return;
    auto& h=history[static_cast<unsigned>(stage)];
    const auto bucket=(r.tick/16)%h.cursors.size();
    auto& slot=h.rows[bucket*8+(h.cursors[bucket].fetch_add(1,std::memory_order_relaxed)%8)];
    if(!slot.busy.test_and_set(std::memory_order_acquire)){slot.row=r;slot.busy.clear(std::memory_order_release);}else ++missed;
    if(flush&&Deferred::active){
        auto& d=*Deferred::active;
        if(d.count<std::size(d.pending))d.pending[d.count++]={c,stage,r,stamp.first,frame,index};
        else ++missed;
        return;
    }
    if(flush){const DWORD error=GetLastError();Save(c,stage,r,stamp.first,frame,index);SetLastError(error);}
}
inline void Command(Context c,Stage stage,const unsigned* words,unsigned count,unsigned offset=0){
    if(!c.life.actor)return;
    for(unsigned i=0;i<count;){
        const auto size=words[i]>>16,op=words[i]&0xffffu;
        if(!size||size>count-i)break;
        if((op==7||op==8||op==9)&&size>=6)Observe(c,stage,words+i+5,1,offset+i+5);
        i+=size;
    }
}
// Only diagnostic reads of stock buffers use SEH. An unavailable page is missing evidence.
inline void Native(Context c,Stage stage,const void* p,unsigned n,unsigned field=0){
    if(!c.life.actor||!p||n>20)return;
    __try {Observe(c,stage,p,n,field,reinterpret_cast<Id>(p));}
    __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION||GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR?
             EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH){++missed;}
}
inline Context Controller(Id controller){
    if(!controller||controller!=fastController.load(std::memory_order_relaxed)||!enabled.load(std::memory_order_relaxed))return {};
    const auto c=Current();return c.life.controller==controller?c:Context{};
}
template<class Write> inline bool JointWrite(Id actor,Id address,void* data,unsigned bytes,Write write){
    Observe(Actor(actor),Stage::JointWrite,data,bytes/4,bytes,address);
    return write(address,data,bytes,true);
}
inline std::string Status(){
    const auto row=Latest();const auto s=row.stage;std::ostringstream out;
    out<<"{\"enabled\":"<<(enabled?"true":"false")<<",\"lastFirstStage\":\""<<(s<std::size(names)?names[s]:"")
       <<"\",\"generation\":"<<row.generation<<",\"sequence\":"<<row.sequence<<",\"life\":"<<row.life<<",\"event\":"<<row.order
       <<",\"outfit\":\""<<(outfitName?outfitName(row.outfit):"unknown")<<"\",\"source\":\""
       <<(s<std::size(names)?(Wire(static_cast<Stage>(s))?"wire":"local"):"")<<"\",\"guardHits\":"<<guards.load()
       <<",\"recordsQueued\":"<<queued.load()<<",\"historyUnavailable\":"<<skippedHistories.load()
       <<",\"fullHistories\":"<<fullHistories.load()<<",\"recordsFlushed\":"<<files.load()<<",\"writeErrors\":"<<errors.load()<<",\"unavailableSamples\":"<<missed.load();
    const auto requests=recordRequests.load();
    out<<",\"recordCap\":"<<recordCap<<",\"recordsSuppressed\":"<<(requests>recordCap?requests-recordCap:0)
       <<",\"recentGuards\":";
    GuardStatus(out);
    FrameFaultStatus(out);
    out<<",\"movementWarnings\":{\"updates\":"<<motion_warning::observed.load()
       <<",\"windows\":"<<motion_warning::reserved.load()<<",\"drops\":"<<motion_warning::dropped.load()
       <<",\"flushes\":"<<motion_warning::written.load()<<",\"errors\":"<<motion_warning::errors.load()<<'}';
    out<<'}';return out.str();
}
}
