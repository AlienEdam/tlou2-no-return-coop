#pragma once
#include "bystander_pair.hpp"
#include "motion_snapshot.hpp"
#include "finisher_release.hpp"
#include "clicker_grab_takeover.hpp"
#include "tw_movement.hpp"
#include "lib/join-run/native_memory.hpp"
#include <atomic>
#include <memory>
#include <mutex>
#include <sstream>
#include <string_view>
#include <vector>

namespace standalone::bystander {
namespace mem=native_join::native;
struct Lease {
    Id scope{},action{},enemyId{};
    std::uintptr_t copy{},infected{};
    mem::Handle playerHandle{},infectedHandle{};
    Pose root{};
    Writer writer{Writer::AI};
    Id playerMove{},enemyMove{};
    std::array<Id,2> clips{};
    unsigned victim{};
    Id copyId{};
    Stage stage{};
    Id wire{};
    PlacedPhases placed{};
    unsigned roles{3};
    std::optional<Pose> grabbedPlayerRig{};
    Id grabRigThrough{};
    bool grabReturnStarted{};
    float ownerGrabPhase{-1.f};
    bool measuredPlayerLayer{},sharedStandingLayer{};
};
inline bool HasGrabRig(const Lease& l,std::uintptr_t actor,Id now){
    return actor&&actor==l.copy&&l.writer==Writer::Authored&&(l.roles&1)&&l.victim==0&&
        l.stage.victim==0&&l.stage.action==l.action&&l.action&&l.wire&&l.grabbedPlayerRig&&
        l.grabRigThrough&&now<=l.grabRigThrough;
}
inline bool SameGrabExit(const Lease& prior,Id scope,const Frame& edge,std::uintptr_t body,mem::Handle handle,Id entity){
    return prior.scope==scope&&prior.action==edge.move.action&&prior.stage.target==edge.move.target&&
        prior.stage.victim==0&&edge.move.victim==0&&prior.stage.stage<=edge.move.stage&&prior.wire<=edge.sequence&&
        prior.copy==body&&prior.playerHandle==handle&&prior.copyId==entity;
}
inline std::atomic<Id> grabRigMatched{},grabRigCorrected{},grabRigMissed{},grabLayersContinued{};
inline std::atomic<std::shared_ptr<const Lease>> drawing;
inline bool EntersRunnerStream(const Lease* prior,Id scope,Id action,mem::Handle infected){
    return !prior||prior->writer!=Writer::OwnerStream||prior->scope!=scope||prior->action!=action||prior->infectedHandle!=infected;
}
inline bool ReleasedAuthoredRunner(const Lease* prior,Id scope,const Target& target,Id actor,mem::Handle handle,std::uintptr_t body){
    return prior&&prior->writer==Writer::Authored&&prior->scope==scope&&prior->stage.target==target&&
        prior->enemyId==actor&&prior->infectedHandle==handle&&prior->infected==body;
}
inline bool FinalStreamSample(const Lease& prior,Id scope,const Frame& end){
    const auto& s=end.move;
    if(!end.released||prior.scope!=scope||prior.action!=s.action||prior.stage.target!=s.target||
       prior.wire>=end.sequence||prior.stage.stage>s.stage)return false;
    if(prior.stage.stage==s.stage)return prior.writer==Writer::OwnerStream;
    // The last unplayable stage and END may arrive in the same service pass.
    return SourceRefusal(s)!=nullptr;
}
inline std::atomic<std::uintptr_t> leasedEnemy{},leasedCopy{};
inline std::atomic<Id> localConflict{};
// r220 (GOAL 62): set by the bystander runtime; arms a copy hand-back from its displayed pose.
inline void (*returnCopyFromNative)(std::uintptr_t,const finisher_release::Stream&){};
// r220 (GOAL 62): remembers the copy whose root left ordinary placement (a native hold,
// contact or dodge). The first ordinary frame afterwards takes the edge exactly once.
struct NativeRootEdge {
    std::uintptr_t held{};
    void Hold(std::uintptr_t body){held=body;}
    bool Take(std::uintptr_t body){const bool edge=held&&held==body;held=0;return edge;}
};
inline bool (*scopeLive)(Id){};
inline bool (*losingCopy)(Id,const Stage&,mem::Handle){};
enum class Destination { RunnerStream, RunnerAI, PlayerStream };
struct FendOffDraw {
    Pose pose{};
    Id through{};
    bool ordinary{};
    // The ordinary stream is independently measured. Once it agrees with the
    // last grab draw, use it directly for every subsequent player frame.
    bool Follow(const Pose& origin,const Pose& target){
        if(!ordinary){
            const float minRotationDot=std::cos(7.5f*std::numbers::pi_v<float>/180.f);
            ordinary=pair_alignment::SamePlayerPose(origin,target,.30f*.30f,minRotationDot);
        }
        if(ordinary)pose=target;
        return ordinary;
    }
};
struct GrabReturnView {
    Id scope{},action{},wire{},entity{};
    mem::Handle handle{};
    Pose pose{};
    bool operator==(const GrabReturnView&)const=default;
};
inline const char* WriterName(Writer w){
    return w==Writer::Authored?"authored pair":w==Writer::OwnerStream?"signed root":"native action";
}
// Refuse late ENDs before they can drop a newer stage or fade its layers.
inline bool StaleRelease(const Lease* live,Id scope,const Frame& end){
    if(!live||!end.released||live->scope!=scope)return false;
    return live->action!=end.move.action||live->stage.target!=end.move.target||
        live->stage.stage>end.move.stage||live->wire>=end.sequence;
}
struct ReturnLocator {
    Id scope{},action{},stage{},entity{};
    std::uintptr_t body{};
    mem::Handle handle{};
    Destination destination{};
    Handback glide{};
    double armedMs{};
    unsigned frames{};
    bool waiting{},notedEscapeCatchup{};
    Id wire{};
    Stage provenance{};
    float exitPhase{-1.f};Id clip{};
    std::optional<ClickerEscapeOffset> escape{};
    std::optional<FendOffDraw> fendOff{};
    std::optional<finisher_release::End> finisher{};
    const char* before{"unobserved"};
    const char* after{"unobserved"};
};
inline void (*observeEnemyReturn)(const ReturnLocator&){};
inline double UptimeMs(){return static_cast<double>(GetTickCount64());}
inline void WriteStage(std::ostream& out,const Stage& s,Id wire){
    out<<",\"signedWire\":"<<wire<<",\"playerWire\":"<<s.ticket.playerWire<<",\"infectedWire\":"<<s.ticket.infectedWire
       <<",\"nativeMoveToken\":"<<s.ticket.allocation<<",\"generations\":["<<s.ticket.generation[0]<<','<<s.ticket.generation[1]
       <<"],\"moves\":["<<s.move<<','<<s.enemyMove<<"],\"clips\":["<<s.clips[0]<<','<<s.clips[1]<<"],\"victim\":"<<s.victim
       <<",\"observedVictimPhase\":"<<s.ticket.observedVictimPhase<<",\"referencePhase\":"<<s.ticket.referencePhase<<",\"reference\":";
    if(!s.solved)out<<"null";
    else{
        const auto& p=s.reference;
        out<<'['<<p.position[0]<<','<<p.position[1]<<','<<p.position[2];
        for(float q:p.rotation)out<<','<<q;
        out<<']';
    }
    if(s.playerAttacksMode>=0)out<<",\"bystanderPlayerAttacks\":"<<s.playerAttacksMode;
}
inline void WriteRoleEvidence(std::ostream& out,const RoleEvidence& e){
    if(e.tracks[0]==TrackState::Unknown&&e.tracks[1]==TrackState::Unknown)return;
    out<<",\"ownerRoleProof\":\""<<ProofName(e.proof)<<"\",\"ownerTrackSlots\":[\""
       <<TrackName(e.tracks[0])<<"\",\""<<TrackName(e.tracks[1])<<"\"]";
}
inline bool (*returnBodyAlive)(const ReturnLocator&){};
class Handbacks {
    struct Record {
        Id tick{},scope{},action{},stage{},entity{};
        Destination destination{};
        float metres{},degrees{},seconds{};
        float elapsed{},sinceArm{};
        unsigned frames{};
        const char* event{};
        Id wire{};
        Stage provenance{};
        std::optional<Pose> firstTarget{};
        mem::Handle handle{};
        Pose from{},shown{};
        float exitPhase{-1.f};Id clip{};
        const char* before{};
        const char* after{};
    };
    std::mutex lock_;
    std::vector<ReturnLocator> slots_;
    struct Acquired {Id scope{},entity{},action{},wire{};mem::Handle handle{};const char* writer{};};
    Acquired current_{};
    std::array<Record,128> journal_{};
    Id records_{};
    std::atomic<bool> armed_{};
    void Note(const ReturnLocator& s,double now,const char* event){
        const float elapsed=s.frames?static_cast<float>((std::max)(0.,now-s.glide.first)*.001):0.f;
        const auto& provenance=s.finisher?s.finisher->stage:s.provenance;
        journal_[records_++%journal_.size()]={static_cast<Id>(now),s.scope,s.finisher?provenance.action:s.action,
            s.finisher?provenance.stage:s.stage,s.entity,s.destination,
            s.glide.metres,s.glide.degrees,s.glide.seconds,elapsed,static_cast<float>((std::max)(0.,now-s.armedMs)*.001),s.frames,event,
            s.finisher?s.finisher->wire:s.wire,provenance,{},s.handle,s.glide.from,{},s.exitPhase,s.clip,s.before,s.after};
    }
public:
    bool Armed()const{return armed_.load();}
    std::optional<GrabReturnView> GrabReturn(std::uintptr_t body,Id now){
        if(!body||!Armed())return {};
        std::unique_lock guard(lock_,std::try_to_lock);
        if(guard)for(const auto& s:slots_){
            if(s.body==body&&s.destination==Destination::PlayerStream&&s.fendOff&&now<=s.fendOff->through&&
               scopeLive&&scopeLive(s.scope)&&localConflict.load()!=s.action)
                return GrabReturnView{s.scope,s.action,s.wire,s.entity,s.handle,s.fendOff->pose};
        }
        return {};
    }
    // r223: a slot for this body and destination armed by anything other than the given action.
    bool HoldsOther(Destination destination,std::uintptr_t body,Id action){
        if(!armed_.load())return false;
        std::lock_guard guard(lock_);
        return std::any_of(slots_.begin(),slots_.end(),[&](const auto& s){return s.body==body&&s.destination==destination&&s.action!=action;});
    }
    bool Holds(Destination destination,std::uintptr_t body){
        if(!armed_.load())return false;
        std::lock_guard guard(lock_);
        return std::any_of(slots_.begin(),slots_.end(),[&](const auto& s){return s.body==body&&s.destination==destination;});
    }
    void Cancel(std::uintptr_t body=0){
        if(!armed_.load())return;
        std::lock_guard guard(lock_);
        const double now=UptimeMs();
        std::erase_if(slots_,[&](const auto& s){
            if(body&&s.body!=body)return false;
            Note(s,now,"cancelled");return true;
        });
        armed_.store(!slots_.empty());
    }
    void CancelAction(Id scope,const Stage& stage){
        if(!armed_.load())return;
        std::lock_guard guard(lock_);
        const double now=UptimeMs();
        std::erase_if(slots_,[&](const auto& s){
            if(s.scope!=scope||s.action!=stage.action||s.provenance.target!=stage.target||
               s.provenance.victim!=1||s.stage>stage.stage)return false;
            Note(s,now,"native signed route");return true;
        });
        armed_.store(!slots_.empty());
    }
    void Take(const Lease& lease){
        if(!(lease.roles&2))return;
        std::lock_guard guard(lock_);
        current_={lease.scope,lease.enemyId,lease.action,lease.wire,lease.infectedHandle,WriterName(lease.writer)};
        std::erase_if(slots_,[&](auto& s){
            if(s.body!=lease.infected||s.destination==Destination::PlayerStream)return false;
            if(s.destination==Destination::RunnerStream&&s.scope==lease.scope&&s.action==lease.action&&
               s.provenance.target==lease.stage.target&&s.handle==lease.infectedHandle&&s.entity==lease.enemyId)return false;
            s.after=WriterName(lease.writer);Note(s,UptimeMs(),"new pair took body");return true;
        });
        armed_.store(!slots_.empty());
    }
    void Arm(ReturnLocator slot,double now=UptimeMs()){
        std::lock_guard guard(lock_);
        if(slot.wire&&slot.destination==Destination::RunnerAI&&current_.scope==slot.scope&&
           current_.entity==slot.entity&&current_.handle==slot.handle&&current_.wire>=slot.wire&&
           current_.action!=slot.action){
            slot.after=current_.writer;Note(slot,now,"older pair already replaced");return;
        }
        if(slot.wire&&slot.destination==Destination::RunnerAI)for(const auto& s:slots_){
            if(s.scope==slot.scope&&s.entity==slot.entity&&s.handle==slot.handle&&s.wire>=slot.wire){
                Note(slot,now,"stale return");return;
            }
        }
        // A released runner can still be gliding while another runner takes the copy.
        std::erase_if(slots_,[&](const auto& s){
            if(s.body!=slot.body&&s.scope==slot.scope&&mem::Resolve(s.handle)==s.body)return false;
            Note(s,now,"replaced");return true;
        });
        slot.armedMs=now;slots_.push_back(slot);armed_.store(true);
    }
    void RouteToStream(Id scope,const Stage& stage,Id wire,Id entity,mem::Handle handle,std::uintptr_t body){
        if(!armed_.load())return;
        std::lock_guard guard(lock_);
        const double now=UptimeMs();
        std::erase_if(slots_,[&](ReturnLocator& s){
            if(s.body!=body||s.destination==Destination::PlayerStream)return false;
            s.after="signed root";
            if(s.destination==Destination::RunnerAI&&!s.glide.sampled&&s.scope==scope&&s.wire<wire&&s.action==stage.action&&
               s.provenance.target==stage.target&&s.entity==entity&&s.handle==handle){
                s.escape.reset();
                s.destination=Destination::RunnerStream;s.action=stage.action;s.stage=stage.stage;s.wire=wire;s.provenance=stage;
                Note(s,now,"released body to signed stream");return false;
            }
            Note(s,now,"signed stream took body");return true;
        });
        armed_.store(!slots_.empty());
    }
    bool Draw(Destination destination,std::uintptr_t body,double now,const Pose& target,Pose& shown,const finisher_release::Stream* stream=nullptr){
        if(!armed_.load())return false;
        std::lock_guard guard(lock_);
        auto s=std::find_if(slots_.begin(),slots_.end(),[&](const auto& slot){return slot.body==body&&slot.destination==destination;});
        if(s==slots_.end())return false;
        if(scopeLive&&scopeLive(s->scope)&&returnBodyAlive&&returnBodyAlive(*s)&&localConflict.load()!=s->action){
            if(!ValidPose(target)){
                if(!s->waiting){Note(*s,now,"waiting for valid ordinary locator");s->waiting=true;}
                return false;
            }
            s->after=destination==Destination::RunnerAI?"ordinary navigation":
                destination==Destination::RunnerStream?"signed root":"player stream";
            const bool first=!s->glide.sampled;
            if(s->fendOff&&s->fendOff->Follow(s->glide.from,target)){
                if(now<=s->fendOff->through){
                    shown=target;
                    if(!s->frames){
                        Note(*s,now,"measured fend-off to ordinary player");
                        auto& row=journal_[(records_-1)%journal_.size()];row.firstTarget=target;row.shown=shown;
                    }
                    ++s->frames;
                    return true;
                }
                Note(*s,now,"complete");
                slots_.erase(s);armed_.store(!slots_.empty());return false;
            }
            if(s->finisher){
                using namespace finisher_release;
                const auto why=!s->finisher->Current(finisher_victim::received.load())?Refusal::Episode:
                    stream?Continuity(*s->finisher,*stream):Refusal::Continuity;
                if(why!=Refusal::None){
                    tracker.DrawDecision(why);s->finisher.reset();
                    if(!first&&s->glide.metres>4.f){
                        Note(*s,now,"finisher return interrupted");slots_.erase(s);armed_.store(!slots_.empty());return false;
                    }
                }else if(first)tracker.DrawDecision(Refusal::None);
            }
            const bool blending=s->glide.Draw(target,now,shown,s->finisher.has_value(),s->escape?&*s->escape:nullptr);
            if(first&&destination!=Destination::PlayerStream&&observeEnemyReturn)observeEnemyReturn(*s);
            if(s->finisher&&first)
                finisher_release::measurements.First(*s->finisher,*stream,now,s->glide.metres,s->glide.from,blending?shown:target);
            if(blending){
                if(s->fendOff)s->fendOff->pose=shown;
                ++s->frames;
                if(first){
                    Note(*s,now,"started");
                    auto& row=journal_[(records_-1)%journal_.size()];row.firstTarget=target;row.shown=shown;
                }
                if(!first&&s->escape&&!s->notedEscapeCatchup&&s->escape->remainingPosition<=.5f){
                    s->notedEscapeCatchup=true;
                    Note(*s,now,"clicker escape navigation caught up");
                    auto& row=journal_[(records_-1)%journal_.size()];row.firstTarget=target;row.shown=shown;
                }
                return true;
            }
            const char* end=!first?"complete":s->glide.metres>4.f?"teleport":"already aligned";
            if(s->finisher)finisher_release::measurements.Complete(*s->finisher,now);
            Note(*s,now,end);
            if(first){
                auto& row=journal_[(records_-1)%journal_.size()];row.firstTarget=target;row.shown=target;
            }
        }else Note(*s,now,"scope, combat or body ended");
        slots_.erase(s);armed_.store(!slots_.empty());return false;
    }
    bool Present(Destination destination,std::uintptr_t body,const Pose& target,Pose& shown,const finisher_release::Stream* stream=nullptr){
        return Armed()&&Draw(destination,body,UptimeMs(),target,shown,stream);
    }
    std::string Status(){
        struct Snapshot {
            decltype(journal_) journal;
            decltype(records_) records;
        };
        auto snapshot=std::make_unique<Snapshot>();
        {
            std::lock_guard guard(lock_);
            snapshot->journal=journal_;
            snapshot->records=records_;
        }
        std::ostringstream out;out<<"[";
        const auto start=snapshot->records>(Id)snapshot->journal.size()?snapshot->records-snapshot->journal.size():0;
        for(auto i=start;i<snapshot->records;++i){
            const auto& r=snapshot->journal[i%snapshot->journal.size()];
            if(i!=start)out<<',';
            const char* dest=r.destination==Destination::RunnerStream?"refused runner to P2":r.destination==Destination::RunnerAI?"released runner to P1 AI":"copy to P2";
            out<<"{\"tick\":"<<r.tick<<",\"scope\":"<<r.scope<<",\"action\":"<<r.action<<",\"stage\":"<<r.stage<<",\"body\":\""<<r.entity
               <<"\",\"destination\":\""<<dest<<"\",\"glideDistanceM\":"<<r.metres<<",\"angleDeg\":"<<r.degrees
               <<",\"glideWindowSeconds\":"<<r.seconds<<",\"glideDurationSeconds\":"<<r.elapsed
               <<",\"secondsSinceArm\":"<<r.sinceArm<<",\"frames\":"<<r.frames<<",\"event\":\""<<r.event<<'"';
            out<<",\"writerBefore\":\""<<r.before<<"\",\"writerAfter\":\""<<r.after<<"\"";
            out<<",\"handbackClip\":"<<r.clip<<",\"handbackExitPhase\":";
            if(r.exitPhase>=0)out<<r.exitPhase;else out<<"null";
            WriteStage(out,r.provenance,r.wire);
            if(r.firstTarget){
                out<<",\"bodyHandle\":"<<r.handle.slot<<",\"bodyGeneration\":"<<r.handle.generation;
                const auto pose=[&](const char* key,const Pose& p){
                    out<<",\""<<key<<"\":["<<p.position[0]<<','<<p.position[1]<<','<<p.position[2];
                    for(float q:p.rotation)out<<','<<q;
                    out<<']';
                };
                if(r.event==std::string_view("clicker escape navigation caught up")){
                    pose("escapeOrigin",r.from);pose("navigationInput",*r.firstTarget);pose("navigationOutput",r.shown);
                    out<<'}';continue;
                }
                pose("fromDisplayedLocator",r.from);pose("firstOrdinaryDraw",r.shown);
                out<<",\"firstOrdinaryLocator\":["<<r.firstTarget->position[0]<<','<<r.firstTarget->position[1]<<','<<r.firstTarget->position[2];
                for(float q:r.firstTarget->rotation)out<<','<<q;
                out<<']';
            }
            out<<'}';
        }
        out<<']';return out.str();
    }
};
inline Handbacks handbacks;
using OrdinaryWrite=void(*)(unsigned,std::uintptr_t,const Pose&,const char*);
inline OrdinaryWrite observeOrdinary{};
inline std::atomic<unsigned> ordinaryWatch{};
inline bool WantsOrdinary(unsigned role){return (ordinaryWatch.load(std::memory_order_relaxed)&(1u<<role))!=0;}
inline void OrdinaryWritten(unsigned role,std::uintptr_t actor,const Pose& pose,const char* writer){
    if(WantsOrdinary(role)&&observeOrdinary&&ValidPose(pose))observeOrdinary(role,actor,pose,writer);
}
// Script-thread publishers only. Camera readers never acquire a draw pointer.
// Use whole words for the target so the snapshot includes no padding.
struct CameraPlacement {
    Id scope{},action{},wire{},through{};
    std::array<Id,4> target{};
    Id copy{},infected{},copyId{},enemyId{};
    mem::Handle playerHandle{},infectedHandle{};
    static std::array<Id,4> Key(const Target& t){return {t.spawner,t.host,t.guest,t.occurrence};}
};
inline MotionSnapshot<CameraPlacement> leasePlacement,referencePlacement;
inline void (*observeLease)(const Lease*){};
inline void (*enemyLeaseEdge)(const Lease&,bool opening){};
inline void Unpublish(){
    const auto prior=enemyLeaseEdge?drawing.load():nullptr;
    leasePlacement.StoreWith({},[]{
        leasedCopy.store(0,std::memory_order_release);
        leasedEnemy.store(0,std::memory_order_release);
        drawing.store({});
    });
    if(prior&&(prior->roles&2))enemyLeaseEdge(*prior,false);
    if(observeLease)observeLease(nullptr);
}
inline void PublishLease(const Lease& l){
    const auto prior=enemyLeaseEdge?drawing.load():nullptr;
    handbacks.Take(l);
    auto draw=std::make_shared<const Lease>(l);
    const auto enemy=(l.roles&2)?l.infected:0;
    const auto copy=l.writer==Writer::Authored&&(l.roles&1)?l.copy:0;
    leasePlacement.StoreWith({l.scope,l.action,l.wire,0,CameraPlacement::Key(l.stage.target),
            copy,enemy,l.copyId,l.enemyId,l.playerHandle,l.infectedHandle},[&]{
        drawing.store(std::move(draw));
        leasedEnemy.store(enemy,std::memory_order_release);
        leasedCopy.store(copy,std::memory_order_release);
    });
    if(enemyLeaseEdge&&(!prior||prior->scope!=l.scope||prior->infectedHandle!=l.infectedHandle||
       prior->action!=l.action||((prior->roles^l.roles)&2))){
        if(prior&&(prior->roles&2))enemyLeaseEdge(*prior,false);
        if(enemy)enemyLeaseEdge(l,true);
    }
    if(observeLease)observeLease(&l);
}
inline bool EnemyValid(const Lease& l){
    Id id{};
    return scopeLive&&scopeLive(l.scope)&&l.action!=localConflict.load()&&l.infected&&
        (!losingCopy||!losingCopy(l.scope,l.stage,l.infectedHandle))&&
        mem::Resolve(l.infectedHandle)==l.infected&&mem::Read(l.infected+0xc0,id)&&
        l.enemyId==id&&l.infected!=mem::Player(0)&&l.infected!=mem::Player(1);
}
inline std::shared_ptr<const Lease> Enemy(std::uintptr_t actor){
    if(!actor||leasedEnemy.load(std::memory_order_acquire)!=actor)return {};
    auto l=drawing.load();
    return l&&(l->roles&2)&&actor==l->infected&&EnemyValid(*l)?l:nullptr;
}
// A dying infected can retire its half of an authored pair while the player
// copy's evaluated layer continues independently of the infected handle.
struct TailBinding {Id scope{},action{},id{};std::uintptr_t body{};mem::Handle player{};};
inline std::atomic<std::shared_ptr<const TailBinding>> tailBinding;
inline std::atomic<Id> tailThrough{};
inline bool TailOwns(std::uintptr_t body){
    if(!body||tailThrough.load(std::memory_order_acquire)<GetTickCount64())return false;
    auto b=tailBinding.load();Id id{};
    return b&&b->body==body&&scopeLive&&scopeLive(b->scope)&&localConflict.load()!=b->action&&
        mem::Seat(1)==b->player&&mem::Resolve(b->player)==body&&mem::Player(0)!=body&&mem::Read(body+0xc0,id)&&id==b->id;
}
inline bool Copy(std::uintptr_t actor){
    if(!actor||leasedCopy.load(std::memory_order_acquire)!=actor)return TailOwns(actor);
    const auto l=drawing.load();
    return l&&(l->roles&1)&&l->writer==Writer::Authored&&l->copy==actor&&mem::Seat(1)==l->playerHandle&&
           mem::Resolve(l->playerHandle)==actor&&mem::Player(0)!=actor&&EnemyValid(*l);
}
inline bool CopyVictim(std::uintptr_t actor){
    if(!Copy(actor))return false;
    const auto l=drawing.load();
    return l&&l->writer==Writer::Authored&&l->copy==actor&&l->victim==0;
}
inline void PhysicalTakes(std::uintptr_t actor,std::uintptr_t selected,mem::Handle physical){
    if(actor)handbacks.Cancel(actor);
    if(const auto l=Enemy(actor)){
        localConflict.store(l->action,std::memory_order_release);
        grab_selection::Record(l->scope,l->stage,l->wire,selected,physical,
                               {actor,l->enemyId,l->infectedHandle.slot,l->infectedHandle.generation});
    }
}
}
