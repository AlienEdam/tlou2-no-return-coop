#pragma once
#include "bystander_pair.hpp"
#include "tw_movement.hpp"
#include "native-join-run/native_memory.hpp"
#include <atomic>
#include <memory>
#include <mutex>
#include <sstream>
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
};
inline std::atomic<std::shared_ptr<const Lease>> drawing;
inline bool EntersRunnerStream(const Lease* prior,Id scope,Id action,mem::Handle infected){
    return !prior||prior->writer!=Writer::OwnerStream||prior->scope!=scope||prior->action!=action||prior->infectedHandle!=infected;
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
inline bool (*scopeLive)(Id){};
enum class Destination { RunnerStream, RunnerAI, PlayerStream };
struct ReturnLocator {
    Id scope{},action{},stage{},entity{};
    std::uintptr_t body{};
    mem::Handle handle{};
    Destination destination{};
    Handback glide{};
    double armedMs{};
    unsigned frames{};
    bool waiting{};
    Id wire{};
    Stage provenance{};
};
inline double UptimeMs(){return static_cast<double>(GetTickCount64());}
inline void WriteStage(std::ostream& out,const Stage& s,Id wire){
    out<<",\"signedWire\":"<<wire<<",\"playerWire\":"<<s.ticket.playerWire<<",\"infectedWire\":"<<s.ticket.infectedWire
       <<",\"nativeMoveToken\":"<<s.ticket.allocation<<",\"generations\":["<<s.ticket.generation[0]<<','<<s.ticket.generation[1]
       <<"],\"moves\":["<<s.move<<','<<s.enemyMove<<"],\"clips\":["<<s.clips[0]<<','<<s.clips[1]<<"],\"victim\":"<<s.victim
       <<",\"observedVictimPhase\":"<<s.ticket.observedVictimPhase<<",\"referencePhase\":"<<s.ticket.referencePhase<<",\"reference\":";
    if(!s.solved){out<<"null";return;}
    const auto& p=s.reference;
    out<<'['<<p.position[0]<<','<<p.position[1]<<','<<p.position[2];
    for(float q:p.rotation)out<<','<<q;
    out<<']';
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
    };
    std::mutex lock_;
    std::vector<ReturnLocator> slots_;
    std::array<Record,128> journal_{};
    Id records_{};
    std::atomic<bool> armed_{};
    void Note(const ReturnLocator& s,double now,const char* event){
        const float elapsed=s.frames?static_cast<float>((std::max)(0.,now-s.glide.first)*.001):0.f;
        journal_[records_++%journal_.size()]={static_cast<Id>(now),s.scope,s.action,s.stage,s.entity,s.destination,
            s.glide.metres,s.glide.degrees,s.glide.seconds,elapsed,static_cast<float>((std::max)(0.,now-s.armedMs)*.001),s.frames,event,
            s.wire,s.provenance,{},s.handle,s.glide.from,{}};
    }
public:
    bool Armed()const{return armed_.load();}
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
    void Arm(ReturnLocator slot,double now=UptimeMs()){
        std::lock_guard guard(lock_);
        // A released runner can still be gliding while another runner takes the copy.
        std::erase_if(slots_,[&](const auto& s){
            if(s.body!=slot.body&&s.scope==slot.scope&&mem::Resolve(s.handle)==s.body)return false;
            Note(s,now,"replaced");return true;
        });
        slot.armedMs=now;slots_.push_back(slot);armed_.store(true);
    }
    bool Draw(Destination destination,std::uintptr_t body,double now,const Pose& target,Pose& shown){
        if(!armed_.load())return false;
        std::lock_guard guard(lock_);
        auto s=std::find_if(slots_.begin(),slots_.end(),[&](const auto& slot){return slot.body==body&&slot.destination==destination;});
        if(s==slots_.end())return false;
        if(scopeLive&&scopeLive(s->scope)&&returnBodyAlive&&returnBodyAlive(*s)&&localConflict.load()!=s->action){
            if(!ValidPose(target)){
                if(!s->waiting){Note(*s,now,"waiting for valid ordinary locator");s->waiting=true;}
                return false;
            }
            const bool first=!s->glide.sampled;
            if(s->glide.Draw(target,now,shown)){
                ++s->frames;
                if(first){
                    Note(*s,now,"started");
                    auto& row=journal_[(records_-1)%journal_.size()];row.firstTarget=target;row.shown=shown;
                }
                return true;
            }
            const char* end=!first?"complete":s->glide.metres>4.f?"teleport":"already aligned";
            Note(*s,now,end);
            if(first){
                auto& row=journal_[(records_-1)%journal_.size()];row.firstTarget=target;row.shown=target;
            }
        }else Note(*s,now,"scope, combat or body ended");
        slots_.erase(s);armed_.store(!slots_.empty());return false;
    }
    bool Present(Destination destination,std::uintptr_t body,const Pose& target,Pose& shown){
        return Armed()&&Draw(destination,body,UptimeMs(),target,shown);
    }
    std::string Status(){
        std::lock_guard guard(lock_);
        std::ostringstream out;out<<"[";
        const auto start=records_>(Id)journal_.size()?records_-journal_.size():0;
        for(auto i=start;i<records_;++i){
            const auto& r=journal_[i%journal_.size()];
            if(i!=start)out<<',';
            const char* dest=r.destination==Destination::RunnerStream?"refused runner to P2":r.destination==Destination::RunnerAI?"released runner to P1 AI":"copy to P2";
            out<<"{\"tick\":"<<r.tick<<",\"scope\":"<<r.scope<<",\"action\":"<<r.action<<",\"stage\":"<<r.stage<<",\"body\":\""<<r.entity
               <<"\",\"destination\":\""<<dest<<"\",\"glideDistanceM\":"<<r.metres<<",\"angleDeg\":"<<r.degrees
               <<",\"glideWindowSeconds\":"<<r.seconds<<",\"glideDurationSeconds\":"<<r.elapsed
               <<",\"secondsSinceArm\":"<<r.sinceArm<<",\"frames\":"<<r.frames<<",\"event\":\""<<r.event<<'"';
            WriteStage(out,r.provenance,r.wire);
            if(r.firstTarget){
                out<<",\"bodyHandle\":"<<r.handle.slot<<",\"bodyGeneration\":"<<r.handle.generation;
                const auto pose=[&](const char* key,const Pose& p){
                    out<<",\""<<key<<"\":["<<p.position[0]<<','<<p.position[1]<<','<<p.position[2];
                    for(float q:p.rotation)out<<','<<q;
                    out<<']';
                };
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
inline void Unpublish(){
    leasedCopy.store(0,std::memory_order_release);
    leasedEnemy.store(0,std::memory_order_release);
    drawing.store({});
}
inline void PublishLease(const Lease& l){
    drawing.store(std::make_shared<const Lease>(l));
    leasedEnemy.store(l.infected,std::memory_order_release);
    leasedCopy.store(l.writer==Writer::Authored?l.copy:0,std::memory_order_release);
}
inline bool EnemyValid(const Lease& l){
    Id id{};
    return scopeLive&&scopeLive(l.scope)&&l.action!=localConflict.load()&&l.infected&&
        mem::Resolve(l.infectedHandle)==l.infected&&mem::Read(l.infected+0xc0,id)&&
        l.enemyId==id&&l.infected!=mem::Player(0)&&l.infected!=mem::Player(1);
}
inline std::shared_ptr<const Lease> Enemy(std::uintptr_t actor){
    if(!actor||leasedEnemy.load(std::memory_order_acquire)!=actor)return {};
    auto l=drawing.load();
    return l&&actor==l->infected&&EnemyValid(*l)?l:nullptr;
}
inline bool Copy(std::uintptr_t actor){
    if(!actor||leasedCopy.load(std::memory_order_acquire)!=actor)return false;
    const auto l=drawing.load();
    return l&&l->writer==Writer::Authored&&l->copy==actor&&mem::Seat(1)==l->playerHandle&&
           mem::Resolve(l->playerHandle)==actor&&mem::Player(0)!=actor&&EnemyValid(*l);
}
inline bool CopyVictim(std::uintptr_t actor){
    if(!Copy(actor))return false;
    const auto l=drawing.load();
    return l&&l->writer==Writer::Authored&&l->copy==actor&&l->victim==0;
}
inline void PhysicalTakes(std::uintptr_t actor){
    if(actor)handbacks.Cancel(actor);
    if(const auto l=Enemy(actor))localConflict.store(l->action,std::memory_order_release);
}
}
