#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <compare>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <locale>
#include <map>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace standalone::enemy_motion {
using Id=std::uint64_t;
using Point=std::array<float,3>;
struct Room {
    Id hostBoot{},guestBoot{};
    unsigned run{},encounter{};
    auto operator<=>(const Room&)const=default;
    explicit operator bool()const{return hostBoot&&guestBoot&&hostBoot!=guestBoot&&run&&encounter;}
};
struct Actor {
    Room room{};
    Id spawner{},hostId{},guestId{};
    unsigned occurrence{},generation{},kind{};
    bool host{};
    Id bodyAddress{},handle{},rigAddress{},model{},segment{};
    auto operator<=>(const Actor&)const=default;
};
struct Context {
    const char* nav="unobserved";
    const char* writer="unobserved";
    const char* root="unobserved";
    const char* owner="unobserved";
    std::optional<Point> stock,beforeJob;
    Id navFrame{},callerRva{};
};
struct Draw {
    Actor actor{};
    Id frame{},us{};
    std::optional<Point> rig;
    Context context{};
    int wireAgeMs=-1;
    bool visible{},alive{};
    std::optional<Point> body,wire;
};
struct Clock {
    Room room{};
    Id sentUs{},atUs{};
    bool hostReceive{};
    Id segment{};
};
struct Relocation {
    Actor actor{};
    Id frame{},us{};
    const char* cause{};
    const char* nav{};
    Point before{},after{},target{};
    Id navFrame{};
};
// A call's source and destination are sampled separately. The second read is
// the body at matrix entry, or the displayed rig at body-setter entry.
struct WriterCall {
    Actor actor{};
    Id beginUs{},endUs{},firstFrame{},lastFrame{},callerRva{};
    const char* site{};
    bool matrix{};
    Point before{},after{};
    std::optional<Point> submitted,otherAtEntry,navigationResult;
    bool submittedInWorld{};
};
inline constexpr char RootLocalSetter[]="UpdateRootLocator local pose";
inline constexpr char JobMatrixStore[]="animation job 0x40 matrix commit";
inline constexpr char ActorMatrixStore[]="actor frame group matrix commit";
struct StalkerRootCounts {
    std::atomic<Id> mapped{}, measured{}, stockOver1m{}, stockAwayOver1m{}, replaced{}, replacedAwayOver1m{};
    std::atomic<Id> noSource{}, localAction{}, unknownAction{}, invalidBinding{}, changed{}, busy{};
    std::atomic<Id> bodyReads{}, bodyOver1m{}, matrixReads{}, matrixOver1m{};
    void Write(std::ostream& out) const {
        out<<"{\"mappedCalls\":"<<mapped<<",\"measuredProposals\":"<<measured
           <<",\"stockFromRigOver1m\":"<<stockOver1m<<",\"stockAwayFromHostOver1m\":"<<stockAwayOver1m
           <<",\"translationsReplaced\":"<<replaced<<",\"awayProposalsReplaced\":"<<replacedAwayOver1m
           <<",\"noFreshHostPair\":"<<noSource<<",\"localAction\":"<<localAction<<",\"unreadableAction\":"<<unknownAction
           <<",\"invalidBindingOrParent\":"<<invalidBinding<<",\"ownershipChanged\":"<<changed<<",\"historyBusy\":"<<busy
           <<",\"bodyReadbacks\":"<<bodyReads<<",\"bodyOver1m\":"<<bodyOver1m
           <<",\"actorMatrixReadbacks\":"<<matrixReads<<",\"actorMatrixOver1m\":"<<matrixOver1m<<'}';
    }
};
inline Id Micros(double ms){
    return std::isfinite(ms)&&ms>0&&ms<1.e14?static_cast<Id>(ms*1000.+.5):0;
}
inline float Distance(const Point& a,const Point& b){
    return std::hypot(a[0]-b[0],a[1]-b[1],a[2]-b[2]);
}
inline const char* Kind(unsigned kind){
    constexpr const char* names[]{"untyped","runner","stalker","clicker","shambler","bloater"};
    return kind<std::size(names)?names[kind]:"untyped";
}
inline void WriteRoom(std::ostream& out,const Room& r){
    out<<r.hostBoot<<','<<r.guestBoot<<','<<r.run<<','<<r.encounter;
}
inline void WritePoint(std::ostream& out,const Point& p){
    out<<'['<<p[0]<<','<<p[1]<<','<<p[2]<<']';
}
struct Batch {
    struct Boundary {Room room;bool opened;Id draws,drops,segment;};
    std::vector<Boundary> boundaries;
    std::vector<Draw> draws;
    std::vector<Clock> clocks;
    std::vector<Relocation> relocations;
    std::vector<WriterCall> writers;
    bool Empty()const{return draws.empty()&&clocks.empty()&&relocations.empty()&&boundaries.empty()&&writers.empty();}
    void Clear(){draws.clear();clocks.clear();relocations.clear();boundaries.clear();writers.clear();}
    std::string Encode(Id seq)const{
        std::ostringstream out;
        out.imbue(std::locale::classic());out.precision(std::numeric_limits<float>::max_digits10);
        std::map<Actor,unsigned> ids;
        std::vector<Actor> actors;
        const auto actorId=[&](const Actor& a){
            const auto [it,added]=ids.try_emplace(a,static_cast<unsigned>(actors.size()));
            if(added)actors.push_back(a);
            return it->second;
        };
        std::map<std::string_view,unsigned> labels;
        std::vector<std::string_view> names;
        const auto label=[&](const char* s){
            const auto [it,added]=labels.try_emplace(s,static_cast<unsigned>(names.size()));
            if(added)names.push_back(s);
            return it->second;
        };
        out<<"{\"v\":1,\"batch\":"<<seq<<",\"draws\":[";
        bool comma=false;
        for(const auto& d:draws){
            if(comma)out<<',';comma=true;
            out<<'['<<actorId(d.actor)<<','<<d.frame<<','<<d.us<<','<<d.alive<<','<<d.visible<<',';
            if(d.rig)WritePoint(out,*d.rig);else out<<"null";
            out<<','<<label(d.context.nav)<<','<<label(d.context.writer)<<','<<label(d.context.root)
               <<','<<label(d.context.owner)<<','<<d.wireAgeMs;
            for(const auto* value:{&d.body,&d.wire,&d.context.stock,&d.context.beforeJob}){
                out<<',';if(*value)WritePoint(out,**value);else out<<"null";
            }
            out<<','<<d.context.navFrame<<','<<d.context.callerRva<<']';
        }
        out<<"],\"relocations\":[";comma=false;
        for(const auto& e:relocations){
            if(comma)out<<',';comma=true;
            out<<'['<<actorId(e.actor)<<','<<e.frame<<','<<e.us<<','<<label(e.cause)<<','<<label(e.nav)<<',';
            WritePoint(out,e.before);out<<',';WritePoint(out,e.after);out<<',';WritePoint(out,e.target);out<<','<<e.navFrame<<']';
        }
        out<<"],\"writes\":[";comma=false;
        for(const auto& w:writers){
            if(comma)out<<',';comma=true;
            out<<'['<<actorId(w.actor)<<','<<w.beginUs<<','<<w.endUs<<','<<w.firstFrame<<','<<w.lastFrame
               <<','<<w.matrix<<','<<label(w.site)<<','<<w.callerRva<<',';
            WritePoint(out,w.before);out<<',';WritePoint(out,w.after);
            for(const auto* p:{&w.submitted,&w.otherAtEntry,&w.navigationResult}){out<<',';if(*p)WritePoint(out,**p);else out<<"null";}
            out<<','<<w.submittedInWorld<<']';
        }
        out<<"],\"actors\":[";comma=false;
        for(const auto& a:actors){
            if(comma)out<<',';comma=true;
            out<<'[';WriteRoom(out,a.room);
            out<<','<<a.spawner<<','<<a.occurrence<<','<<a.hostId<<','<<a.guestId<<','<<a.generation
               <<','<<std::quoted(Kind(a.kind))<<','<<a.host<<','<<a.bodyAddress<<','<<a.handle
               <<','<<a.rigAddress<<','<<a.model<<','<<a.segment<<']';
        }
        out<<"],\"labels\":[";comma=false;
        for(auto s:names){if(comma)out<<',';comma=true;out<<std::quoted(s);}
        out<<"],\"clocks\":[";comma=false;
        for(const auto& c:clocks){
            if(comma)out<<',';comma=true;
            out<<'[';WriteRoom(out,c.room);out<<','<<c.sentUs<<','<<c.atUs<<','<<c.hostReceive<<','<<c.segment<<']';
        }
        out<<"],\"rooms\":[";comma=false;
        for(const auto& e:boundaries){
            if(comma)out<<',';comma=true;
            out<<'[';WriteRoom(out,e.room);out<<','<<e.opened<<','<<e.draws<<','<<e.drops<<','<<e.segment<<']';
        }
        out<<"]}\n";return out.str();
    }
};
class Journal {
    std::mutex lock_;
    Room room_{};
    Id roomDraws_{},roomDrops_{},segment_{};
    Batch active_,writing_; // Only the status writer touches writing_ after the swap.
    std::vector<Relocation> detail_;
    std::atomic<Id> observed_{},dropped_{},saved_{},errors_{},batches_{},relocations_{};
    // Backpressure only. Successfully drained batches have no encounter-length limit.
    static constexpr size_t QueueLimit=131072,DetailLimit=4096;
    // Keep the last living identity by rig: the body and model can both move
    // without changing this instance or its handle. The bitset only rejects
    // unrelated engine calls. Every match must pass the exact lookup as well.
    std::map<Id,Actor> watched_;
    std::array<std::atomic<Id>,4> rigBits_{};
    static auto RigBit(Id rig){return ((rig>>4)^(rig>>12)^(rig>>20))&255;}
    void Watch(const Draw& d){
        const auto& a=d.actor;
        if(a.host||!a.rigAddress||!a.handle||!a.guestId||!a.hostId)return;
        auto it=watched_.find(a.rigAddress);
        if(!d.alive){
            if(it!=watched_.end()&&it->second.handle==a.handle&&it->second.generation==a.generation)watched_.erase(it);
            return;
        }
        if(it==watched_.end()&&watched_.size()>=DetailLimit){++writerDrops;return;}
        auto& watch=it==watched_.end()?watched_[a.rigAddress]:it->second;
        watch=a;watch.segment=segment_;
        const auto bit=RigBit(a.rigAddress);
        if(!(rigBits_[bit/64].load(std::memory_order_relaxed)&(Id{1}<<(bit%64))))
            rigBits_[bit/64].fetch_or(Id{1}<<(bit%64),std::memory_order_relaxed);
    }
public:
    std::atomic<Id> rosterBusy{},unstableReads{};
    std::array<std::atomic<Id>,2> writerCalls{},writerChanges{},writerMetreSteps{};
    std::atomic<Id> rootLocalMetreSteps{},jobMatrixMetreSteps{};
    StalkerRootCounts stalkerRoot;
    std::atomic<Id> writerBusy{},writerInvalid{},writerDrops{};
    bool MayWatch(Id rig)const{
        const auto bit=RigBit(rig);
        return rig&&(rigBits_[bit/64].load(std::memory_order_relaxed)&(Id{1}<<(bit%64)));
    }
    Actor WatchedRig(Id rig){
        if(!MayWatch(rig))return {};
        std::unique_lock g(lock_,std::try_to_lock);
        if(!g){++writerBusy;return {};}
        const auto it=watched_.find(rig);
        return it==watched_.end()?Actor{}:it->second;
    }
    void Writer(const WriterCall& w){
        const auto channel=static_cast<unsigned>(w.matrix);
        ++writerCalls[channel];
        const auto delta=Distance(w.before,w.after);
        if(w.actor.kind==2 && w.site==RootLocalSetter){
            ++stalkerRoot.bodyReads;
            if(delta>1.f)++stalkerRoot.bodyOver1m;
        }
        if(w.actor.kind==2 && w.site==ActorMatrixStore){
            ++stalkerRoot.matrixReads;
            if(delta>1.f)++stalkerRoot.matrixOver1m;
        }
        if(delta<=.001f)return;
        ++writerChanges[channel];
        if(delta>1.f){
            ++writerMetreSteps[channel];
            if(w.site==RootLocalSetter)++rootLocalMetreSteps;
            if(w.site==JobMatrixStore)++jobMatrixMetreSteps;
        }
        std::unique_lock g(lock_,std::try_to_lock);
        if(!g){++writerDrops;return;}
        const auto& a=w.actor;
        const auto it=watched_.find(a.rigAddress);
        if(a.room!=room_||a.segment!=segment_||it==watched_.end()){++writerInvalid;return;}
        const auto& live=it->second;
        if(live.handle!=a.handle||live.generation!=a.generation||live.spawner!=a.spawner||
           live.occurrence!=a.occurrence||live.guestId!=a.guestId||live.hostId!=a.hostId){++writerInvalid;return;}
        if(active_.writers.size()>=QueueLimit){++writerDrops;return;}
        active_.writers.push_back(w);
    }
    void SetRoom(Room r){
        std::lock_guard g(lock_);
        if(room_==r)return;
        watched_.clear();
        for(auto& bits:rigBits_)bits.store(0,std::memory_order_relaxed);
        if(room_)active_.boundaries.push_back({room_,false,roomDraws_,roomDrops_,segment_});
        room_=r;roomDraws_=roomDrops_=0;
        if(room_)active_.boundaries.push_back({room_,true,0,0,++segment_});
    }
    Room CurrentRoom(){std::lock_guard g(lock_);return room_;}
    void Timing(bool hostReceive,double echo,double arrival){
        const auto sent=Micros(echo),at=Micros(arrival);
        if(!sent||!at)return;
        std::lock_guard g(lock_);
        if(!room_)return;
        if(active_.clocks.size()>=QueueLimit){++dropped_;return;}
        active_.clocks.push_back({room_,sent,at,hostReceive,segment_});
    }
    void Observe(const Draw& d){
        if(!d.actor.room||!d.frame||!d.us||!d.actor.generation||!d.actor.spawner)return;
        std::lock_guard g(lock_);
        if(d.actor.room!=room_)return;
        Watch(d);
        ++observed_;++roomDraws_;
        if(active_.draws.size()>=QueueLimit){++dropped_;++roomDrops_;return;}
        active_.draws.emplace_back(d).actor.segment=segment_;
    }
    void Relocated(const Relocation& e){
        if(!e.actor.room||!e.actor.generation)return;
        std::lock_guard g(lock_);
        if(e.actor.room!=room_)return;
        ++relocations_;
        if(detail_.size()<DetailLimit)detail_.push_back(e);
        if(active_.relocations.size()>=QueueLimit){++dropped_;return;}
        active_.relocations.emplace_back(e).actor.segment=segment_;
    }
    template<class Sink> void Drain(Sink sink){
        if(writing_.Empty()){
            std::lock_guard g(lock_);
            if(active_.Empty())return;
            std::swap(writing_,active_);
        }
        if(!sink(writing_.Encode(batches_.load()+1))){++errors_;return;}
        saved_+=writing_.draws.size();++batches_;writing_.Clear();
    }
    std::string Status(){
        std::vector<Relocation> detail;
        Id count;
        {std::lock_guard g(lock_);detail=detail_;count=relocations_.load();}
        std::ostringstream out;out.imbue(std::locale::classic());
        out<<"{\"sampleEveryFrames\":1,\"observations\":"<<observed_<<",\"savedDraws\":"<<saved_
           <<",\"batches\":"<<batches_<<",\"queueDrops\":"<<dropped_<<",\"writeFailures\":"<<errors_
           <<",\"busyRosterReads\":"<<rosterBusy<<",\"unstableDrawReads\":"<<unstableReads
           <<",\"writerCalls\":{\"body\":"<<writerCalls[0]<<",\"matrix\":"<<writerCalls[1]
           <<",\"bodyChangesOver1mm\":"<<writerChanges[0]<<",\"matrixChangesOver1mm\":"<<writerChanges[1]
           <<",\"bodyStepsOver1m\":"<<writerMetreSteps[0]<<",\"matrixStepsOver1m\":"<<writerMetreSteps[1]
           <<",\"updateRootLocatorBodyOver1m\":"<<rootLocalMetreSteps<<",\"job40MatrixOver1m\":"<<jobMatrixMetreSteps
           <<",\"stalkerRootLocator\":";
        stalkerRoot.Write(out);
        out<<",\"lookupBusy\":"<<writerBusy<<",\"invalidated\":"<<writerInvalid<<",\"dropped\":"<<writerDrops<<'}'
           <<",\"relocationCount\":"<<count<<",\"additionalRelocationsInMotionFile\":"<<count-detail.size()
           <<",\"relocations\":[";
        bool comma=false;
        for(const auto& e:detail){
            if(comma)out<<',';comma=true;
            out<<"{\"room\":[";WriteRoom(out,e.actor.room);
            out<<"],\"spawner\":"<<e.actor.spawner<<",\"occurrence\":"<<e.actor.occurrence
               <<",\"hostId\":"<<e.actor.hostId<<",\"guestId\":"<<e.actor.guestId<<",\"generation\":"<<e.actor.generation
               <<",\"archetype\":"<<std::quoted(Kind(e.actor.kind))<<",\"frame\":"<<e.frame<<",\"us\":"<<e.us
               <<",\"cause\":"<<std::quoted(e.cause)<<",\"navigation\":"<<std::quoted(e.nav)<<",\"navigationFrame\":"<<e.navFrame
               <<",\"bodyGapBeforeM\":"<<Distance(e.before,e.target)<<",\"bodyGapAfterM\":"<<Distance(e.after,e.target)<<'}';
        }
        out<<"]}";return out.str();
    }
};
inline Journal journal;
inline Actor GuestActor(Id spawner,unsigned occurrence,Id host,Id guest,unsigned generation,unsigned kind){
    return {journal.CurrentRoom(),spawner,host,guest,occurrence,generation,kind,false};
}
}
