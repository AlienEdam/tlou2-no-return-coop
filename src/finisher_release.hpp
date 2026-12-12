#pragma once
#include <memory>
#include "bystander_pair.hpp"
#include "finisher_victim_ticket.hpp"
#include "lib/join-run/native_memory.hpp"
#include <mutex>
#include <sstream>

namespace standalone::finisher_release {
using bystander::Id;
using bystander::Pose;
using bystander::Stage;
using Handle=native_join::native::Handle;
struct Actor {
    std::uintptr_t body{};
    Handle handle{};
    Id entity{};
    bool operator==(const Actor&)const=default;
    explicit operator bool()const{return body&&handle.slot&&handle.generation&&entity;}
};
struct Stream {
    Id lease{},frame{},at{},received{},continuity{},teleports{};
    std::uintptr_t body{};
    Handle handle{};
    std::uint32_t owner{},life{},seq{};
    bool live{};
    Id renderInterval{},lastBreak{},lastTeleport{};
};
struct End {
    Id scope{},wire{};
    Stage stage{};
    Actor partner{};
    Stream held{};
    Id stageArrival{};
    bool Current(const finisher_victim::PlayerStage& latest)const{
        return wire&&latest.ended&&scope==latest.scope&&wire==latest.wire&&stage.action==latest.episode&&
            stage.move==latest.move&&stage.target==bystander::Target{latest.spawner,latest.host,latest.guest,
                static_cast<std::uint16_t>(latest.occurrence)};
    }
};
enum class Refusal { None, Continuity, Rebind, Teleport, Episode };
inline Refusal Continuity(const End& end,const Stream& stream){
    const auto& held=end.held;
    if(stream.body!=end.partner.body||stream.handle!=end.partner.handle||
       (held.lease&&(stream.lease!=held.lease||held.body!=stream.body||held.handle!=stream.handle)))
        return Refusal::Rebind;
    if(!held.live||!stream.live||!held.owner||!held.life||held.owner!=stream.owner||held.life!=stream.life)
        return Refusal::Continuity;
    if(held.teleports!=stream.teleports||(end.stageArrival&&stream.lastTeleport>=end.stageArrival))return Refusal::Teleport;
    if(held.continuity!=stream.continuity||held.renderInterval!=stream.renderInterval||
       (end.stageArrival&&stream.lastBreak>=end.stageArrival)||stream.received<held.received||
       static_cast<std::int32_t>(stream.seq-held.seq)<=0)return Refusal::Continuity;
    return Refusal::None;
}
class Tracker {
    std::mutex lock_;
    End previous_{},pending_{};
    Id seenScope_{},seenWire_{};
    std::atomic<bool> watching_{},ready_{};
    std::array<Id,5> refusals_{};
    Id signedEnds_{},qualified_{};
public:
    // Script service can revisit a waiting stage. A newer authenticated stage supersedes it.
    void StageSeen(End row,bool ended,bool nativeFinisher,bool fresh=true){
        std::lock_guard guard(lock_);
        if(row.scope==seenScope_&&row.wire<=seenWire_)return;
        seenScope_=row.scope;seenWire_=row.wire;
        if(pending_.wire)++refusals_[unsigned(Refusal::Episode)];
        ready_=false;pending_={};
        if(nativeFinisher&&ended){
            ++signedEnds_;
            if(!fresh)++refusals_[unsigned(Refusal::Continuity)];
            else if(!previous_.wire||previous_.scope!=row.scope||previous_.stage.action!=row.stage.action||
               previous_.stage.stage!=row.stage.stage||previous_.stage.move!=row.stage.move||
               previous_.stage.target!=row.stage.target||previous_.wire>=row.wire)++refusals_[unsigned(Refusal::Episode)];
            else if(!row.partner||previous_.partner!=row.partner||
                (previous_.stage.ticket.generation[0]&&row.stage.ticket.generation[0]&&
                 previous_.stage.ticket.generation[0]!=row.stage.ticket.generation[0]))++refusals_[unsigned(Refusal::Rebind)];
            else{row.held=previous_.held;row.stageArrival=previous_.stageArrival;pending_=row;ready_=true;}
        }
        if(!ended&&previous_.scope==row.scope&&previous_.stage.action==row.stage.action&&
           previous_.stage.target==row.stage.target&&previous_.partner==row.partner&&previous_.stage.move==row.stage.move){
            row.held=previous_.held;row.stageArrival=previous_.stageArrival;
        }
        previous_=nativeFinisher&&fresh&&!ended?row:End{};
        watching_=previous_.wire!=0;
    }
    void Observe(const Stream& stream,bool held){
        if(!watching_.load(std::memory_order_relaxed))return;
        std::lock_guard guard(lock_);
        if(!previous_.wire)return;
        if(!held){previous_.held={};return;}
        if(!previous_.held.frame&&previous_.partner.body==stream.body&&previous_.partner.handle==stream.handle)
            previous_.held=stream;
    }
    void Lost(Refusal reason=Refusal::Continuity){
        if(!watching_.load(std::memory_order_relaxed)&&!ready_.load(std::memory_order_relaxed))return;
        std::lock_guard guard(lock_);
        if(ready_){++refusals_[unsigned(reason)];pending_={};ready_=false;}
        if(previous_.held.frame)previous_.held.live=false;
    }
    std::optional<End> Take(Id scope,const Actor& actor,const Stream& stream,const finisher_victim::PlayerStage& latest){
        if(!ready_.load())return {};
        std::lock_guard guard(lock_);
        if(!pending_.wire)return {};
        auto end=pending_;pending_={};ready_=false;
        auto reason=Refusal::None;
        if(end.scope!=scope||!end.Current(latest))reason=Refusal::Episode;
        else if(end.partner!=actor)reason=Refusal::Rebind;
        else reason=Continuity(end,stream);
        if(reason!=Refusal::None){++refusals_[unsigned(reason)];return {};}
        return end;
    }
    void DrawDecision(Refusal reason){
        std::lock_guard guard(lock_);
        if(reason==Refusal::None)++qualified_;else ++refusals_[unsigned(reason)];
    }
    std::string Counts(){
        std::lock_guard guard(lock_);std::ostringstream out;
        out<<"\"enabled\":"<<(enabled?"true":"false")<<",\"signedEnds\":"<<signedEnds_<<",\"sameLifeQualified\":"<<qualified_
           <<",\"continuityRefusals\":"<<refusals_[1]<<",\"rebindRefusals\":"<<refusals_[2]
           <<",\"teleportRefusals\":"<<refusals_[3]<<",\"episodeRefusals\":"<<refusals_[4];return out.str();
    }
};
inline Tracker tracker;
inline std::optional<End> ForReturn(Tracker& source,Id scope,const Actor& actor,const Stream& stream){
    if(!enabled.load(std::memory_order_relaxed))return {};
    return source.Take(scope,actor,stream,finisher_victim::received.load());
}
inline float Distance(const Pose& a,const Pose& b){
    return std::hypot(a.position[0]-b.position[0],a.position[1]-b.position[1],a.position[2]-b.position[2]);
}
inline float Angle(const Pose& a,const Pose& b){
    double dot{},aa{},bb{};
    for(unsigned i=0;i<4;++i){double x=a.rotation[i],y=b.rotation[i];dot+=x*y;aa+=x*x;bb+=y*y;}
    return static_cast<float>(2.*std::acos(std::clamp(std::abs(dot)/std::sqrt(aa*bb),0.,1.))*180./std::numbers::pi);
}
class Measurements {
    struct Row {
        Id scope{},episode{},wire{},lease{},frame{};
        Handle handle{};std::uintptr_t body{};
        Pose from{},shown{},rig{};
        bool post{};float offset{};double started{},converged{-1};
        std::optional<bool> submitted{};
    };
    std::mutex lock_;
    std::array<Row,64> rows_{};
    Id count_{},large_{},postCount_{},completions_{};
    std::atomic<Id> waitingFrame_{};
public:
    void First(const End& end,const Stream& stream,double now,float offset,const Pose& from,const Pose& shown){
        std::lock_guard guard(lock_);
        auto& r=rows_[count_++%rows_.size()];
        r={end.scope,end.stage.action,end.wire,stream.lease,stream.frame,stream.handle,stream.body,from,shown,{},false,offset,now};
        if(offset>4.f)++large_;
        waitingFrame_=stream.frame;
    }
    bool Wants(Id frame)const{return frame&&waitingFrame_.load(std::memory_order_relaxed)==frame;}
    void Submitted(Id lease,Id frame,bool placed){
        std::lock_guard guard(lock_);
        if(!count_)return;
        auto& r=rows_[(count_-1)%rows_.size()];
        if(r.frame==frame&&r.lease==lease)r.submitted=placed;
    }
    void Post(Id lease,Id frame,std::uintptr_t body,Handle handle,const Pose& rig){
        if(!Wants(frame))return;
        std::lock_guard guard(lock_);
        if(!count_)return;
        auto& r=rows_[(count_-1)%rows_.size()];
        if(r.post||r.lease!=lease||r.frame!=frame||r.handle!=handle||r.body!=body)return;
        r.rig=rig;r.post=true;++postCount_;
    }
    void Complete(const End& end,double now){
        std::lock_guard guard(lock_);
        for(auto& r:rows_)if(r.scope==end.scope&&r.wire==end.wire&&r.frame&&r.converged<0){
            r.converged=now-r.started;++completions_;return;
        }
    }
    std::string Status(){
        std::ostringstream out;out<<"{"<<tracker.Counts();
        struct Snapshot {
            decltype(large_) large;
            decltype(count_) count;
            decltype(postCount_) postCount;
            decltype(completions_) completions;
            decltype(rows_) rows;
        };
        auto snapshot=std::make_unique<Snapshot>();
        {
            std::lock_guard guard(lock_);
            snapshot->large=large_;
            snapshot->count=count_;
            snapshot->postCount=postCount_;
            snapshot->completions=completions_;
            snapshot->rows=rows_;
        }
        out<<",\"offsetsOver4m\":"<<snapshot->large<<",\"firstDraws\":"<<snapshot->count<<",\"postPasses\":"<<snapshot->postCount
           <<",\"converged\":"<<snapshot->completions<<",\"rows\":[";
        const Id begin=snapshot->count>snapshot->rows.size()?snapshot->count-snapshot->rows.size():0;
        for(Id i=begin;i<snapshot->count;++i){
            const auto& r=snapshot->rows[i%snapshot->rows.size()];if(i!=begin)out<<',';
            out<<"{\"scope\":"<<r.scope<<",\"episode\":"<<r.episode<<",\"endWire\":"<<r.wire<<",\"generation\":"<<r.handle.generation
               <<",\"frame\":"<<r.frame<<",\"offsetM\":"<<r.offset<<",\"firstStepM\":"<<Distance(r.from,r.shown)
               <<",\"firstAngleDeg\":"<<Angle(r.from,r.shown)<<",\"firstPostPassRigDeltaM\":";
            if(r.post)out<<Distance(r.from,r.rig);else out<<"null";
            out<<",\"submittedToRigM\":";if(r.post)out<<Distance(r.shown,r.rig);else out<<"null";
            out<<",\"firstPostPassRigAngleDeg\":";if(r.post)out<<Angle(r.from,r.rig);else out<<"null";
            out<<",\"placementSucceeded\":";if(r.submitted)out<<(*r.submitted?"true":"false");else out<<"null";
            out<<",\"convergedMs\":";if(r.converged>=0)out<<r.converged;else out<<"null";
            out<<'}';
        }
        out<<"]}";return out.str();
    }
};
inline Measurements measurements;
}
