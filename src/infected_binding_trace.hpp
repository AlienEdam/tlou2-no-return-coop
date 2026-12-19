#pragma once
#include "ordinary_frame.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <sstream>
#include <string_view>

// Socket worker enrolls immutable lives. Builders only touch fixed atomic
// counters and try the detail journal once. No evidence is read by playback.
namespace standalone::infected_binding {
using Id=std::uint64_t;
enum Check : unsigned { None, Epoch, Actor, Binding, FlagsRead, Removed, IdRead, Identity,
    GenRead, Generation, LookRead, Look, BackRead, Back, HandleRead, Occupant, Rebound,
    Controller, Model, Hierarchy, Rig, Lease, Death, Job, Read, Changed, Matcher, CheckCount };
inline constexpr const char* checks[]{"none","no epoch","no actor","binding changed","flags unreadable","removed",
    "ID unreadable","ID changed","generation unreadable","generation changed","look unreadable","look changed",
    "back pointer unreadable","back pointer changed","handle unreadable","handle points elsewhere","binding changed during check",
    "controller changed","model changed","hierarchy changed","rig","lease","death","job binding","read failed","multiple changes","matcher identity"};
enum Cause : unsigned { Stable, Move, Dead, ControlOnly, ModelOnly, HierarchyOnly, Unreadable, Reuse, Multiple, Other, CauseCount };
inline constexpr const char* causes[]{"stable","living move","dead or removed","controller only","model only","hierarchy only",
    "read failed","different identity","multiple changes","other"};
enum Outcome : unsigned { Stored, Ownership, Duplicate, Payload, Clock, Deferred, Opening, Table, Decode,
    RigRefusal, DeathRefusal, Stock, NoJob, Host, Held, Matched, Protected, Unmatched, OutcomeCount };
inline constexpr const char* outcomes[]{"stored","ownership","duplicate or old","payload","clock","deferred","opening refused",
    "missing clip table","decoder","rig refusal","death or unverified life","stock","no job","host","held host","matcher","protected","unmatched controller"};
enum Strict : unsigned { NA, Allow, Reject, Unknown };
inline constexpr const char* strict[]{"not a move","would allow","would refuse","unknown"};
static_assert(std::size(checks)==CheckCount&&std::size(causes)==CauseCount&&std::size(outcomes)==OutcomeCount);
enum ReadSite : unsigned { NoRead, Flags, BodyId, Gen, Appearance, BackPointer, HandleBody, Control,
    Instance, Override, Base, VisibleId, BodyHierarchy, JobSkeleton, JobHierarchy, JobHierarchyId, JobId, Joints, SiteCount };
inline constexpr const char* sites[]{"none","flags","ID","generation","look","back pointer","handle occupant",
    "controller","instance","override","base","visible skeleton ID","body hierarchy","job skeleton","job hierarchy",
    "job hierarchy ID","job skeleton ID","joint count"};
static_assert(std::size(sites)==SiteCount);
struct Key {
    Id scope{},spawner{},id{},handle{};
    unsigned occurrence{},generation{};
    bool operator==(const Key&)const=default;
};
struct State {Id control{},model{},hierarchy{};};
struct Event {
    Id binding{},registered{},current{},requested{},requestedControl{},frame{},tick{},serial{},jointHash{},instance{},atCheck{};
    State observed{};
    unsigned slot{32},life{},sequence{},fence{},sender{},visible{},reads{},start{};
    Check failed{};
    Cause cause{};
    Outcome result{Ownership};
    Strict would{};
    unsigned components{},gap{};
    ReadSite firstRead{};
    bool draw{},post{},stock{},sampleFailed{},terminal{},recovered{};
    void ResetCheck(){failed=None;firstRead=NoRead;recovered=false;atCheck=0;}
    bool ReadFailed()const{return firstRead!=NoRead||sampleFailed;}
    std::array<float,6> local{};
    void Fail(Check why){if(!failed)failed=why;}
};
struct Post {Id frame{},actor{},handle{},rig{},model{},id{};unsigned generation{};};
inline thread_local Event* active{};
struct Scope {
    Event* previous{active};
    explicit Scope(Event* e){active=e;}
    ~Scope(){active=previous;}
};
// Preserve the original short circuit and every original load, even when a
// later retry succeeds. Never repeat a gameplay read to guess what failed.
inline bool Observed(bool ok,ReadSite site){
    if(!ok&&active&&!active->firstRead)active->firstRead=site;
    return ok;
}
inline void Recovered(){if(active&&active->firstRead)active->recovered=true;}
inline bool Test(bool ok,Check why){
    if(!ok&&active)active->Fail(why);
    return ok;
}
inline bool OccupantMatches(Id current,Id actor){
    if(active&&!active->failed)active->atCheck=current;
    return Test(current==actor,Occupant);
}
inline void Fail(Check why){if(active)active->Fail(why);}
inline void Result(Outcome value){if(active)active->result=value;}
inline void Played(unsigned seq,bool held){
    if(active){active->sequence=seq;active->result=held?Held:Host;}
}
struct Bucket {
    std::atomic<unsigned> code{},count{},waiting{},followed{},open{},stockFrames{},placedWaiting{},placed{};
};
struct Life {
    Key key{};
    Id original{},look{};
    State first{};
    std::atomic<unsigned> sender{},stock{},returns{},reads{},failures{},terminalArrivals{},removedArrivals{};
    // High word identifies the open interval. Low word counts its failures.
    std::atomic<Id> pending{};
    std::atomic<Id> lastStock{},lastRoot{},paired{};
    std::array<Bucket,64> buckets{};
    void Placement(Id frame){
        if(frame&&lastRoot==frame&&lastStock==frame&&paired.exchange(frame)!=frame)
            for(auto& b:buckets)if(b.code.load(std::memory_order_relaxed))b.placed+=b.placedWaiting.exchange(0);
    }
};
class Journal {
    static constexpr unsigned Capacity=2048,First=128,MaxLives=1024;
    struct History {Id total{};std::array<Event,Capacity> events{};};
    History history_{};
    struct Watch {std::atomic<Id> handle{},frame{};std::atomic<unsigned> generation{},life{};};
    std::array<Watch,32> watched_{};
    // Allocate the fixed bank once at initialization, outside all callbacks.
    std::unique_ptr<Life[]> lives_=std::make_unique<Life[]>(MaxLives+1);
    std::atomic<unsigned> used_{};
    // A delayed detail publisher can catch up with a return even after
    // another gap opened. If the stamp wrapped, omit the row explicitly.
    std::atomic<unsigned> nextGap_{MaxLives};
    std::array<std::atomic<Id>,Capacity> closed_{};
    std::atomic<unsigned> unknownTerminal_{},unknownRemoved_{};
    std::array<std::atomic<Id>,Capacity> end_{};
    std::atomic_flag busy_{};
    std::atomic<Id> dropped_{},unidentified_{},overflow_{},unreadable_{},readCount_{},lateFrames_{};
    static Id Index(Id serial){return serial<=First?serial-1:First+(serial-First-1)%(Capacity-First);}
    static unsigned Code(const Event& e){
        const auto detail=e.components+8*(e.firstRead+SiteCount*(unsigned(e.recovered)+2*unsigned(e.sampleFailed)));
        return 1+unsigned(e.draw)+2*(e.failed+CheckCount*(e.result+OutcomeCount*(e.cause+CauseCount*(e.would+4*detail))));
    }
    void Count(Life& l,const Event& e){
        const auto code=Code(e);
        for(unsigned j=0;j<l.buckets.size();++j){
            auto& b=l.buckets[(code+j)%l.buckets.size()];
            unsigned key=b.code.load(std::memory_order_relaxed);
            if(!key&&b.code.compare_exchange_strong(key,code))key=code;
            if(key!=code)continue;
            ++b.count;
            if(e.failed){
                ++b.waiting;++b.placedWaiting;++b.open;
            }
            return;
        }
        ++overflow_;
    }
    void Advance(Life& l,const Event& e){
        if(e.stock&&e.frame){
            auto last=l.lastStock.load();
            if(last<e.frame&&l.lastStock.compare_exchange_strong(last,e.frame)){
                ++l.stock;
                if(unsigned(l.pending.load()))for(auto& b:l.buckets)if(b.code.load(std::memory_order_relaxed)){
                    b.followed+=b.waiting.exchange(0);
                    b.stockFrames+=b.open.load();
                }
            }else if(last!=e.frame)++lateFrames_;
            l.Placement(e.frame);
        }
        if(e.result!=Host&&e.result!=Held)return;
        if(!unsigned(l.pending.load()))return;
        const auto interval=l.pending.exchange(Id(++nextGap_)<<32);
        if(unsigned(interval)){
            const auto gap=unsigned(interval>>32);
            const auto stop=l.stock.load();
            closed_[gap%Capacity]=(Id(gap)<<32)|stop;
            ++l.returns;
            for(auto& b:l.buckets)if(b.code.load(std::memory_order_relaxed)){
                b.waiting=0;b.placedWaiting=0;b.open=0;
            }
            if(unsigned(interval)==1&&e.gap==gap)return;
            for(auto& marker:end_){
                auto value=marker.load(std::memory_order_relaxed);
                if((value>>32)==gap)marker.compare_exchange_strong(value,(Id(stop)<<32)|(value&0xffffffffu)|Closed);
            }
        }
    }
    static constexpr Id Closed=Id{1}<<63;
public:
    // Called by the roster writer only. Never recycle an index under a reader.
    unsigned Enroll(Key key,Id actor,Id look,State first){
        const auto n=used_.load();
        for(unsigned i=n;i;--i)if(lives_[i].key==key)return i;
        if(n==MaxLives){++overflow_;return 0;}
        auto& l=lives_[n+1];l.key=key;l.original=actor;l.first=first;l.look=look;
        l.pending=Id(n+1)<<32;
        used_.store(n+1,std::memory_order_release);
        return n+1;
    }
    Life& At(unsigned i){return lives_[i];}
    void Retired(unsigned life,bool terminal){
        if(!life){++(terminal?unknownTerminal_:unknownRemoved_);return;}
        auto& l=lives_[life];
        ++(terminal?l.terminalArrivals:l.removedArrivals);
    }
    void Root(Id scope,Id id,unsigned gen,Id frame){
        for(unsigned i=used_.load();i;--i){
            auto& l=lives_[i];const auto& k=l.key;
            if(k.scope==scope&&k.id==id&&k.generation==gen){
                l.lastRoot=frame;l.Placement(frame);return;
            }
            if(k.scope<scope)break;
        }
    }
private:
    void Account(Event& e){
        readCount_+=e.reads;
        if(!e.life){if(e.draw)++unidentified_;return;}
        auto& l=lives_[e.life];
        if(!e.post){
            l.reads+=e.reads;
            if(e.ReadFailed())++unreadable_;
            e.start=l.stock;
            Count(l,e);
            if(e.failed){++l.failures;e.gap=unsigned(l.pending.fetch_add(1)>>32);}
            Advance(l,e);
        }
        if(e.draw&&e.slot<watched_.size()&&l.key.handle&&e.requested&&e.requested==e.current&&e.result!=NoJob){
            auto& w=watched_[e.slot];w.frame=e.frame;w.life=e.life;w.generation=l.key.generation;w.handle=l.key.handle;
        }
    }
    void Publish(Event e){
        if(!e.life)return;
        if(busy_.test_and_set(std::memory_order_acquire)){++dropped_;return;}
        e.serial=history_.total+1;
        const auto idx=Index(e.serial);
        end_[idx]=e.failed?(Id(e.gap)<<32)|unsigned(e.serial):0;
        // Either the return sees our marker, or its stamp is already visible.
        // Never attach this failure to the next interval for the same life.
        if(e.failed&&unsigned(lives_[e.life].pending.load()>>32)!=e.gap){
            const auto stamp=closed_[e.gap%Capacity].load();
            if(unsigned(stamp>>32)!=e.gap){
                // Retire the overwritten ring entry too. Restoring its old
                // marker could undo a concurrent return for another life.
                end_[idx]=0;
                history_.total=e.serial;
                history_.events[idx]={};
                ++dropped_;busy_.clear(std::memory_order_release);return;
            }
            end_[idx]=Closed|(Id(unsigned(stamp))<<32)|unsigned(e.serial);
        }
        history_.total=e.serial;
        history_.events[idx]=e;
        busy_.clear(std::memory_order_release);
    }
public:
    void Record(Event e){Account(e);Publish(e);}
    template<class ReadLocal>void Finish(const Post& p,ReadLocal read){
        if(!p.frame||!p.handle||!p.actor)return;
        for(const auto& w:watched_){
            if(w.handle!=p.handle||w.frame!=p.frame||w.generation!=p.generation)continue;
            Event e{};e.life=w.life;
            const auto& k=lives_[e.life].key;
            if(k.id!=p.id||k.handle!=p.handle||k.generation!=p.generation)continue;
            e.post=true;e.frame=p.frame;e.current=p.actor;e.observed.model=p.model;e.instance=p.rig;
            e.jointHash=read(e.local);
            if(e.jointHash)Record(e);
            return;
        }
    }
    // Offline fixtures force the same miss as a concurrent status snapshot.
    friend struct JournalFixture;
    std::string Json();
};
inline Journal journal;
inline std::string Journal::Json(){
    auto h=std::make_unique<History>();
    const bool busy=busy_.test_and_set(std::memory_order_acquire);
    if(!busy){*h=history_;busy_.clear(std::memory_order_release);}
    constexpr unsigned budget=1024*1024;
    std::ostringstream out;
    out<<"{\"total\":"<<h->total<<",\"dropped\":"<<dropped_.load()<<",\"busy\":"<<(busy?"true":"false")
       <<",\"unidentifiedDraws\":"<<unidentified_.load()<<",\"overflow\":"<<overflow_.load()
       <<",\"lateFrames\":"<<lateFrames_.load()<<",\"unreadable\":"<<unreadable_.load()<<",\"reads\":"<<readCount_.load()
       <<",\"unknownTerminal\":"<<unknownTerminal_.load()<<",\"unknownRemoved\":"<<unknownRemoved_.load()
       <<",\"componentBits\":\"1 controller, 2 model, 4 hierarchy\""
       <<",\"columns\":\"stage,firstFailure,outcome,cause,strict,readFailed,count,followedByStock,stockWithHostRoot,open,stockFrames,componentChanges,firstReadFailure,recoveredRead,sampleReadFailed\""
       <<",\"identityTotals\":[";
    unsigned omitted{},samples{};
    const auto n=used_.load();
    for(unsigned i=n;i;--i){
        const auto& l=lives_[i];const auto& k=l.key;
        if(out.tellp()>budget-16384){omitted=i;break;}
        out<<(i==n?"":",")<<"{\"life\":"<<i<<",\"scope\":"<<k.scope<<",\"spawner\":"<<k.spawner
           <<",\"occurrence\":"<<k.occurrence<<",\"id\":"<<k.id<<",\"generation\":"<<k.generation
           <<",\"handle\":"<<k.handle<<",\"original\":"<<l.original<<",\"look\":"<<l.look
           <<",\"firstControl\":"<<l.first.control<<",\"firstModel\":"<<l.first.model<<",\"firstHierarchy\":"<<l.first.hierarchy
           <<",\"reads\":"<<l.reads.load()<<",\"failures\":"<<l.failures.load()<<",\"stockFrames\":"<<l.stock.load()
           <<",\"terminalArrivals\":"<<l.terminalArrivals.load()<<",\"removedArrivals\":"<<l.removedArrivals.load()
           <<",\"returns\":"<<l.returns.load()<<",\"rows\":[";
        bool comma=false;
        for(const auto& b:l.buckets){
            auto code=b.code.load();if(!code)continue;
            --code;const bool draw=code%2!=0;code/=2;
            const auto first=code%CheckCount;code/=CheckCount;
            const auto outcome=code%OutcomeCount;code/=OutcomeCount;
            const auto cause=code%CauseCount;code/=CauseCount;
            const auto detail=code/4,site=(detail/8)%SiteCount,flags=detail/(8*SiteCount);
            out<<(comma?",":"")<<"[\""<<(draw?"draw":"receive")<<"\",\""<<checks[first]<<"\",\""<<outcomes[outcome]
               <<"\",\""<<causes[cause]<<"\",\""<<strict[code%4]<<"\","<<unsigned(site||flags/2)<<','<<b.count.load()<<','<<b.followed.load()
               <<','<<b.placed.load()<<','<<b.open.load()<<','<<b.stockFrames.load()
               <<','<<detail%8<<",\""<<sites[site]<<"\","<<flags%2<<','<<flags/2<<']';comma=true;
        }
        out<<"]}";
    }
    out<<"],\"omittedLives\":"<<omitted<<",\"events\":[";
    const auto retained=(std::min)(h->total,Id{Capacity});
    // Keep failures ahead of context when the status budget is tight.
    for(unsigned pass=0;pass<2;++pass)for(Id j=0;j<retained;++j){
        const auto serial=j<First?j+1:h->total-(j-First);
        const auto idx=Index(serial);const auto& e=h->events[idx];
        if(!e.serial||(e.failed?0u:1u)!=pass||out.tellp()>budget-1536)continue;
        const auto mark=end_[idx].load();
        out<<(samples++?",":"")<<"{\"serial\":"<<e.serial<<",\"life\":"<<e.life<<",\"frame\":"<<e.frame<<",\"tick\":"<<e.tick
           <<",\"stage\":\""<<(e.post?"post":e.draw?"draw":"receive")<<"\",\"binding\":"<<e.binding<<",\"slot\":"<<e.slot
           <<",\"atCheck\":"<<e.atCheck<<",\"registered\":"<<e.registered<<",\"current\":"<<(e.current?std::to_string(e.current):"null")
           <<",\"requestedBody\":"<<(e.requested?std::to_string(e.requested):"null")<<",\"requestedControl\":"<<e.requestedControl
           <<",\"instance\":"<<e.instance<<",\"control\":"<<e.observed.control<<",\"model\":"<<e.observed.model<<",\"hierarchy\":"<<e.observed.hierarchy
           <<",\"failed\":\""<<checks[e.failed]<<"\",\"cause\":\""<<causes[e.cause]<<"\",\"result\":\""<<(e.post?"unassigned post":outcomes[e.result])
           <<"\",\"stock\":"<<e.stock<<",\"strict\":\""<<strict[e.would]<<"\",\"readFailed\":"<<e.ReadFailed()
           <<",\"componentChanges\":"<<e.components<<",\"firstReadFailure\":\""<<sites[e.firstRead]<<"\",\"recoveredRead\":"<<e.recovered
           <<",\"sampleReadFailed\":"<<e.sampleFailed
           <<",\"sequence\":"<<e.sequence<<",\"fence\":"<<e.fence<<",\"senderSkeleton\":"<<e.sender
           <<",\"bodySkeleton\":"<<e.visible<<",\"stockBeforeHost\":";
        if((mark&Closed)&&unsigned(mark)==unsigned(serial))out<<unsigned((mark&~Closed)>>32)-e.start;
        else out<<"null";
        out<<",\"jobAssociation\":null,\"finalCoreHash\":"<<e.jointHash<<",\"localJoints1and2\":";
        if(!e.jointHash)out<<"null";
        else{out<<'[';for(unsigned k=0;k<e.local.size();++k)out<<(k?",":"")<<e.local[k];out<<']';}
        out<<'}';
    }
    out<<"],\"omittedEvents\":"<<retained-samples<<'}';
    return out.str();
}
}
