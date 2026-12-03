#pragma once
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <ostream>

namespace standalone::host_frame {
using Time = std::uint64_t;
inline Time Now(){
    using namespace std::chrono;
    return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}
enum class Part { Other, Queue, Resolve, Reach, Journal191, Journal192, VictimRoots, Hold,
                  Enemies, Melee, Owner, Hits, Paired, Contact, Awareness, Effects, Count };
inline constexpr std::array Names{"otherUs","signedStageQueueUs","resolveObservedUs","reachReadsUs",
    "r191JournalUs","r192JournalUs","guestVictimRootsUs","holdReplayUs","enemiesUs","meleeUs",
    "ownerObservationUs","guestHitsUs","pairedMeleeUs","contactUs","awarenessUs","effectsAndAudioUs"};
static_assert(Names.size()==static_cast<unsigned>(Part::Count));
struct Row {
    Time frame{},scope{},tick{},interval{},service{},workerOverlap{},queueDepth{},oldestAge{};
    Time incomingPeak{},preScriptExpiries{},maxExpiredAge{};
    std::array<Time,Names.size()> costs{};
};
struct Active {
    Row row{};
    Time began{},switched{};
    Part part{Part::Other};
    void Switch(Part next,Time now){
        row.costs[static_cast<unsigned>(part)]+=now-switched;
        part=next;switched=now;
    }
};
inline thread_local Active* current{};
class Timer {
    Active* frame_;
    Part previous_{};
public:
    explicit Timer(Part part,bool enabled=true):frame_(enabled?current:nullptr){
        if(frame_){previous_=frame_->part;frame_->Switch(part,Now());}
    }
    ~Timer(){if(frame_)frame_->Switch(previous_,Now());}
    Timer(const Timer&)=delete;
};
template<class F> void Measure(Part part,F&& work){Timer cost(part);work();}
struct Worst {
    std::array<Row,32> rows{};
    unsigned count{};
    Time frames{};
    void Add(const Row& row){
        ++frames;
        const auto before=[](const Row& a,const Row& b){
            return a.interval!=b.interval?a.interval>b.interval:a.service>b.service;
        };
        if(count==rows.size()&&!before(row,rows.back()))return;
        unsigned i=count<rows.size()?count++:count-1;
        while(i&&before(row,rows[i-1])){rows[i]=rows[i-1];--i;}
        rows[i]=row;
    }
};
// The network worker and script callback only exchange fixed-size records.
// An interval ends at script service completion. Worker overlap is measured
// independently and must never be added to the exclusive script times.
class Journal {
    std::mutex lock_;
    Worst worst_{};
    Time previousEnd_{},previousScope_{},previousWorker_{},workerAt_{},workerTotal_{};
    Time lastStatusUs_{},lastAdmittedTick_{};
    Time WorkerAt(Time now)const{return workerTotal_+(workerAt_?now-workerAt_:0);}
public:
    template<class Clock> void Status(bool start,Clock clock){
        std::lock_guard guard(lock_);
        const auto now=clock();
        if(start)workerAt_=now;
        else if(workerAt_){lastStatusUs_=now-workerAt_;workerTotal_+=lastStatusUs_;workerAt_=0;}
    }
    template<class Clock> Time Begin(Active& a,Clock clock){
        std::lock_guard guard(lock_);
        a.began=a.switched=clock();
        lastAdmittedTick_=a.row.tick;
        return WorkerAt(a.began);
    }
    template<class Clock> void Finish(Active& a,Time initialWorker,Clock clock){
        std::lock_guard guard(lock_);
        const auto end=clock(),busy=WorkerAt(end);
        a.Switch(Part::Other,end);
        auto& row=a.row;
        row.service=end-a.began;
        const bool follows=previousEnd_&&previousScope_==row.scope;
        row.interval=follows?end-previousEnd_:row.service;
        row.workerOverlap=busy-(follows?previousWorker_:initialWorker);
        worst_.Add(row);
        previousEnd_=end;previousScope_=row.scope;previousWorker_=busy;
    }
    void Pause(){std::lock_guard guard(lock_);previousEnd_=0;}
    Worst Snapshot(){std::lock_guard guard(lock_);return worst_;}
    void Write(std::ostream& out,Time tick){
        Worst snapshot;Time lastStatus{},lastTick{};
        {std::lock_guard guard(lock_);snapshot=worst_;lastStatus=lastStatusUs_;lastTick=lastAdmittedTick_;}
        out<<"{\"frames\":"<<snapshot.frames<<",\"lastCompletedStatusSerializationUs\":"<<lastStatus
           <<",\"lastAdmittedTick\":"<<lastTick<<",\"msSinceLastAdmission\":";
        if(lastTick&&tick>=lastTick)out<<tick-lastTick;else out<<"null";
        out<<",\"worstFrames\":[";
        for(unsigned i=0;i<snapshot.count;++i){
            const auto& r=snapshot.rows[i];
            if(i)out<<',';
            out<<"{\"frame\":"<<r.frame<<",\"scope\":"<<r.scope<<",\"tick\":"<<r.tick
               <<",\"frameIntervalUs\":"<<r.interval<<",\"scriptServiceUs\":"<<r.service
               <<",\"statusSerializationWorkerOverlapUs\":"<<r.workerOverlap
               <<",\"queueDepth\":"<<r.queueDepth<<",\"oldestAgeMs\":"<<r.oldestAge
               <<",\"incomingPeakSinceService\":"<<r.incomingPeak<<",\"expiredBeforeService\":"<<r.preScriptExpiries
               <<",\"maxExpiredAgeMs\":"<<r.maxExpiredAge;
            for(unsigned j=0;j<Names.size();++j)out<<",\""<<Names[j]<<"\":"<<r.costs[j];
            out<<'}';
        }
        out<<"]}";
    }
};
inline Journal journal;
class Frame {
    Active active_{};
    Time initialWorker_{};
public:
    Frame(Time frame,Time scope,Time tick){
        // ServiceEnemies serializes these callbacks even when the VM changes thread.
        static bool tracking=false;
        if(!scope){if(tracking)journal.Pause();tracking=false;return;}
        tracking=true;
        active_.row.frame=frame;active_.row.scope=scope;active_.row.tick=tick;
        initialWorker_=journal.Begin(active_,Now);current=&active_;
    }
    ~Frame(){if(active_.row.scope){current=nullptr;journal.Finish(active_,initialWorker_,Now);}}
    Frame(const Frame&)=delete;
};
}
