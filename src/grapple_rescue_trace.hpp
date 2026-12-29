#pragma once
#include "rescue_speech.hpp"
#include "finisher_lookup.hpp"
#include <memory>
#include "grapple_rescue.hpp"
#include "rescue_successors.hpp"
#include "rescue_turn.hpp"
#include "rescue_continuity.hpp"
#include "rescue_reference.hpp"
#include "interaction_history.hpp"
#include "playback_options.hpp"
#include "melee_trace.hpp"
#include "ordinary_transition.hpp"
#include <sstream>

namespace standalone::grapple_rescue {
inline std::atomic<Id> soloTargetPresses{},noStockSearch{},noStockPredicate{};
inline std::array<std::atomic<Id>,static_cast<unsigned>(Refusal::Count)> hostRefusals{};
inline std::atomic<Id> rearApproachReservations{},ownerRearApproachSearches{};
inline std::atomic<Id> ownerPreparedHelperEmpties{},ownerStockPreparations{},ownerRepeatedPreparations{};
inline std::atomic<Id> ownerHelperUseChecks{},ownerEmptyHelperAtUse{},ownerHelperUseRefusals{};
inline std::atomic<Id> emptyPairedContinuationAttackers{},missingSearchAttackers{},emptySearchesDeclined{},scriptPartnerSearchesDeclined{},attackerlessMovesDropped{};
inline std::atomic<Id> helperStockAtUse{},helperRestoredAtUse{},helperStockEarlyOuts{};
inline std::atomic<Id> helperSecondUseStock{},helperSecondUseRestored{},helperSecondUseUnverified{};
inline std::atomic<Id> helperLaterUseStock{},helperLaterUseRestored{},helperLaterUseUnverified{};
inline std::atomic<Id> ownerHelperGetterCalls{},ownerNullHelperGetterResults{};
struct PausedStart {
    rescue_turn::Key key{};
    Id enemy{},move{};
    unsigned generation{};
    const char* path{};
};
inline void Write(std::ostream& s,const PausedStart& r){
    rescue_turn::Write(s,r.key);
    s<<",\"infected\":"<<r.enemy<<",\"generation\":"<<r.generation
     <<",\"move\":"<<r.move<<",\"path\":\""<<r.path<<"\"}";
}
inline rescue_turn::Ring<PausedStart,128> pausedStarts;
struct SearchRole {
    Id actor{};
    unsigned generation{};
    bool prepared{},matches{},emptyHandle{},handleRead{};
    Id slot{};
};
struct HelperCopy {
    bool selfVerified{},handleRead{},emptyHandle{};
    unsigned generation{};
    Id slot{};
    SearchRole before{},after{};
};
struct SearchWitness {
    std::array<SearchRole,2> before{},after{};
    std::optional<std::array<SearchRole,2>> prepared,beforePreparation,secondUse;
    std::optional<Id> secondProcess;
    std::optional<HelperCopy> helperCopy;
    std::optional<std::array<SearchRole,2>> atUse;
    unsigned preparations{},changedPass{},getterCalls{},getterMonitorMask{};
    const char* changeStep{};
    const char* registeredHelperType{"unobserved"};
    const char* helperGetter{"unobserved"};
    bool getterReturnedHelper{},getterReturnedNull{},countedPreparationLoss{};
    const char* preparationRefusal{};
    const char* helperUsePath{"unobserved"};
    const char* helperUseReason{};
    bool helperRestored{},correctedHelperInput{};
    unsigned candidates{},named{},enabled{},vmCalls{};
    Id predicate{},vmHelper{},vmInfected{};
    bool found{};
    std::optional<bool> rearApproach{};
};
struct RangeSample {
    Pose signedHelper{}, infected{};
    std::optional<Pose> displayedHelper{}, victim{};
    bool rescuerSide{};
    std::optional<Pose> currentHelper{};
    const char* gate{};
};
struct TraceRow {
    Id tick{},frame{},scope{};
    Attempt id{};
    const char* event{};
    Id value{};
    std::array<Id,3> actors{};
    std::array<unsigned,3> generations{};
    RescueDraws draws{};
    bool measured{};
    const char* reason{};
    std::optional<SearchWitness> search{};
    std::optional<RangeSample> range{};
    Id quietMs{};
};
struct PressSample {
    Id scope{},edge{},grab{},pending{},sampleMs{},ordinal{};
    const char* source{};
    Reach displayedStock{Reach::Unmeasured};
    bool sprintValid{},sprint{};
    bool operator==(const PressSample&)const=default;
};
inline interaction_history::History<PressSample,std::optional<Pose>> pressSamples;
struct Handback {
    Id scope{},grab{},press{},elapsed{},camera{},controller{},weapon{},move{};
    int inputs{},switching{};float metres{};
    bool firstMove{};
    bool operator==(const Handback&)const=default;
};
inline interaction_history::History<Handback,std::nullptr_t> handbacks;
struct CameraSample {
    Id scope{},grab{},press{},sequence{},target{},helperClip{};
    unsigned helperGeneration{},targetGeneration{};
    const char* result{};
    Id frame{};
    bool operator==(const CameraSample&)const=default;
};
inline interaction_history::History<CameraSample,std::nullptr_t,256> cameraSamples;
inline void WriteCameraSamples(std::ostream& out){
    cameraSamples.Write(out,[](auto& o,const CameraSample& r,std::nullptr_t){
        o<<",\"scope\":"<<r.scope<<",\"grab\":"<<r.grab<<",\"press\":"<<r.press<<",\"sequence\":"<<r.sequence
         <<",\"firstFrame\":"<<r.frame<<",\"guestTarget\":"<<r.target<<",\"signedHelperClip\":"<<r.helperClip
         <<",\"helperGeneration\":"<<r.helperGeneration<<",\"targetGeneration\":"<<r.targetGeneration
         <<",\"result\":\""<<r.result<<"\"";
    });
}
struct HostPressRead {
    Id scope{},grab{},press{},sequence{},helperTick{},holdEpisode{};
    unsigned generation{};
    bool local{};
    const char* gate{};
    bool operator==(const HostPressRead&)const=default;
};
inline interaction_history::History<HostPressRead,Pose> hostPressReads;
inline void ReadPress(const Message& m,Id scope,Id now,bool local,const char* gate){
    if(!m.hostHold||m.step!=Step::Request)return;
    const auto& h=*m.hostHold;
    hostPressReads.Observe(now,{scope,m.id.grab.token,m.id.press,m.sequence,h.tick,h.hold.episode,
                               h.hold.generation,local,gate},h.helper);
}
inline void WriteHostReads(std::ostream& out){
    hostPressReads.Write(out,[](auto& o,const HostPressRead& r,const Pose& pose){
        o<<",\"scope\":"<<r.scope<<",\"grab\":"<<r.grab<<",\"press\":"<<r.press<<",\"sequence\":"<<r.sequence
         <<",\"helperTick\":"<<r.helperTick<<",\"episode\":"<<r.holdEpisode<<",\"generation\":"<<r.generation
         <<",\"localHelper\":"<<r.local<<",\"gate\":\""<<r.gate<<"\",\"helperPosition\":["
         <<pose.position[0]<<','<<pose.position[1]<<','<<pose.position[2]<<']';
    });
}
inline void WritePressSamples(std::ostream& out){
    pressSamples.Write(out,[](auto& o,const PressSample& p,const std::optional<Pose>& pose){
        o<<",\"scope\":"<<p.scope<<",\"edge\":"<<p.edge<<",\"grab\":"<<p.grab<<",\"pendingPress\":"<<p.pending
         <<",\"sprintValid\":"<<p.sprintValid<<",\"sprint\":"<<p.sprint
         <<",\"displayedStockReach\":"<<static_cast<unsigned>(p.displayedStock)<<",\"ordinal\":"<<p.ordinal<<",\"offerMs\":"<<p.sampleMs<<",\"source\":\""<<p.source<<"\",\"signedHelperPosition\":";
        if(pose)o<<'['<<pose->position[0]<<','<<pose->position[1]<<','<<pose->position[2]<<']';else o<<"null";
    });
}
class Journal {
    std::mutex mutex_;
    std::array<TraceRow,192> rows_{};
    Id count_{};
public:
    void Note(const char* event,Id scope,const Attempt& id,Id value=0,
              std::array<Id,3> actors={},std::array<unsigned,3> gens={},const RescueDraws* draws=nullptr,
              const char* reason=nullptr,const SearchWitness* search=nullptr,const std::optional<RangeSample>& range={},bool nonblocking=false,Id quietMs=0){
        speech::Milestone(event,scope,id,value,reason);
        std::unique_lock lock(mutex_,std::defer_lock);
        if(nonblocking){if(!lock.try_lock())return;}else lock.lock();
        rows_[count_++%rows_.size()]={melee_trace::Now(),ordinary_transition::Frame(),scope,id,event,value,actors,gens,
                                      draws?*draws:RescueDraws{},draws!=nullptr,reason,search?std::optional{*search}:std::nullopt,range,quietMs};
    }
    std::string Json(){
        std::ostringstream s;
        struct Snapshot {
            decltype(count_) count;
            decltype(rows_) rows;
        };
        auto snapshot=std::make_unique<Snapshot>();
        {
            std::lock_guard lock(mutex_);
            snapshot->count=count_;
            snapshot->rows=rows_;
        }
        s<<"{\"total\":"<<snapshot->count<<",\"successors\":"<<successors::records.Json();
        s<<",\"pausedLocalStarts\":";pausedStarts.Json(s);
        s
            <<",\"reservedSinglePerformerTarget\":"<<soloTargetPresses.load()<<",\"startWithoutSearch\":"<<noStockSearch.load()
            <<",\"searchWithoutPredicate\":"<<noStockPredicate.load()<<",\"rearApproachReservations\":"<<rearApproachReservations.load()
            <<",\"ownerRearApproachSearches\":"<<ownerRearApproachSearches.load()
            <<",\"emptyPairedContinuationAttackers\":"<<emptyPairedContinuationAttackers.load()
            <<",\"missingSearchAttackers\":"<<missingSearchAttackers.load()
            <<",\"emptySearchesDeclined\":"<<emptySearchesDeclined.load()
            <<",\"scriptPartnerSearchesDeclined\":"<<scriptPartnerSearchesDeclined.load()
            <<",\"attackerlessMovesDropped\":"<<attackerlessMovesDropped.load()
            <<",\"ownerPreparedHelperEmpties\":"<<ownerPreparedHelperEmpties.load()
            <<",\"ownerStockPreparations\":"<<ownerStockPreparations.load()<<",\"ownerRepeatedPreparations\":"<<ownerRepeatedPreparations.load()
            <<",\"ownerHelperUseChecks\":"<<ownerHelperUseChecks.load()<<",\"ownerEmptyHelperAtUse\":"<<ownerEmptyHelperAtUse.load()
            <<",\"helperStockAtUse\":"<<helperStockAtUse.load()<<",\"helperRestoredAtUse\":"<<helperRestoredAtUse.load()
          <<",\"helperStockEarlyOuts\":"<<helperStockEarlyOuts.load()
          <<",\"helperSecondUseStock\":"<<helperSecondUseStock.load()<<",\"helperSecondUseRestored\":"<<helperSecondUseRestored.load()
          <<",\"helperSecondUseUnverified\":"<<helperSecondUseUnverified.load()
          <<",\"helperLaterUseStock\":"<<helperLaterUseStock.load()<<",\"helperLaterUseRestored\":"<<helperLaterUseRestored.load()
          <<",\"helperLaterUseUnverified\":"<<helperLaterUseUnverified.load()
          <<",\"ownerHelperUseRefusals\":"<<ownerHelperUseRefusals.load()<<",\"ownerHelperGetterCalls\":"<<ownerHelperGetterCalls.load()
            <<",\"ownerNullHelperGetterResults\":"<<ownerNullHelperGetterResults.load()<<",\"events\":[";
        const Id first=snapshot->count>(Id)snapshot->rows.size()?snapshot->count-snapshot->rows.size():0;
        for(Id i=first;i<snapshot->count;++i){
            const auto& r=snapshot->rows[i%snapshot->rows.size()];const auto& g=r.id.grab;
            if(i!=first)s<<',';s<<"{\"event\":\""<<r.event<<"\",\"qpc\":"<<r.tick<<",\"frame\":"<<r.frame
                <<",\"scope\":"<<r.scope<<",\"victimHost\":"<<g.victimHost<<",\"grab\":"<<g.token<<",\"press\":"<<r.id.press
                <<",\"target\":["<<g.target.spawner<<','<<g.target.occurrence<<','<<g.target.host<<','<<g.target.guest
                <<"],\"variant\":\""<<(g.variant==Variant::Wall?"wall":"open")<<"\",\"value\":"<<r.value;
            if(std::string_view(r.event)=="melee still attached after presentation")
                s<<",\"inputAgeMs\":"<<r.value<<",\"sincePresentationStopMs\":"<<r.quietMs;
            if(std::string_view(r.event)=="melee still attached after copy samples")
                s<<",\"inputAgeMs\":"<<r.value<<",\"sinceLastCopySampleMs\":"<<r.quietMs;
            if(r.measured&&(std::string_view(r.event)=="rescue awaiting verified floor"||
                            std::string_view(r.event)=="rescue helper placement readback differed")){
                const bool floor=std::string_view(r.event)=="rescue awaiting verified floor";
                const auto& a=r.draws[0].world.position;const auto& b=r.draws[floor?1:2].world.position;
                s<<",\"placementWriter\":\""<<(floor?"stock projection (before write)":"TW player locator")<<"\"";
                s<<",\"errorMetresXYZ\":[";for(unsigned axis=0;axis<3;++axis){
                    if(axis)s<<',';
                    const float error=b[axis]-a[axis];if(std::isfinite(error))s<<error;else s<<"null";
                }
                s<<']';
            }
            if(r.reason)s<<",\"reason\":\""<<r.reason<<'\"';
            if(r.range){
                const auto& sample=*r.range;
                const auto xyz=[&](const std::optional<Pose>& p){
                    if(!p){s<<"null";return;}
                    s<<'['<<p->position[0]<<','<<p->position[1]<<','<<p->position[2]<<']';
                };
                const auto rotation=[&](const Pose& p){
                    const auto& q=p.rotation;
                    s<<'['<<q[0]<<','<<q[1]<<','<<q[2]<<','<<q[3]<<']';
                };
                if(sample.rescuerSide){
                    const auto& a=sample.signedHelper.position;const auto& b=sample.infected.position;
                    s<<",\"rescuerRange\":{\"helper\":";xyz(sample.signedHelper);
                    s<<",\"helperRotation\":";rotation(sample.signedHelper);
                    s<<",\"grabber\":";xyz(sample.infected);
                    s<<",\"horizontalM\":"<<std::hypot(a[0]-b[0],a[2]-b[2])
                     <<",\"heightM\":"<<std::abs(a[1]-b[1])<<'}';
                }else{
                    s<<",\"hostRangeCheck\":{\"signedHelper\":";xyz(sample.signedHelper);
                    s<<",\"signedRotation\":";rotation(sample.signedHelper);
                    if(sample.gate){
                        s<<",\"gate\":\""<<sample.gate<<"\",\"currentHelper\":";xyz(sample.currentHelper);
                        if(sample.currentHelper){
                            const auto& p=*sample.currentHelper;
                            const auto& h=p.position;const auto& e=sample.infected.position;const auto& a=sample.signedHelper.position;
                            const auto length=std::hypot(h[0]-e[0],h[1]-e[1],h[2]-e[2]);
                            s<<",\"currentRotation\":";rotation(p);
                            s<<",\"helperDriftM\":"<<std::hypot(a[0]-h[0],a[1]-h[1],a[2]-h[2])
                             <<",\"currentHorizontalM\":"<<std::hypot(h[0]-e[0],h[2]-e[2])
                             <<",\"currentHeightM\":"<<std::abs(h[1]-e[1])<<",\"currentDistanceM\":"<<length
                             <<",\"currentProjectionM\":"<<ApproachProjection(p,sample.infected)
                             <<",\"currentRequiredM\":"<<length*StockApproachCosine;
                        }
                    }
                    s<<",\"displayedHelper\":";xyz(sample.displayedHelper);
                    s<<",\"hostInfectedBody\":";xyz(sample.infected);
                    s<<",\"hostVictimBody\":";xyz(sample.victim);
                    const auto& a=sample.signedHelper.position;const auto& b=sample.infected.position;
                    const auto& q=sample.infected.rotation;
                    const auto distance=std::hypot(a[0]-b[0],a[1]-b[1],a[2]-b[2]);
                    s<<",\"hostInfectedRotation\":["<<q[0]<<','<<q[1]<<','<<q[2]<<','<<q[3]<<']'
                     <<",\"approachProjectionM\":"<<ApproachProjection(sample.signedHelper,sample.infected)
                     <<",\"requiredProjectionM\":"<<distance*StockApproachCosine<<",\"distanceM\":"<<distance
                     <<",\"exclusiveLimitM\":"<<StockContactMetres<<'}';
                }
            }
            if(r.search){
                const auto& w=*r.search;
                s<<",\"stockSearch\":{\"candidates\":"<<w.candidates<<",\"named\":"<<w.named<<",\"enabled\":"<<w.enabled
                 <<",\"namedVmCalls\":"<<w.vmCalls<<",\"predicate\":"<<w.predicate<<",\"vmHelper\":"<<w.vmHelper
                 <<",\"vmInfected\":"<<w.vmInfected<<",\"found\":"<<w.found;
                if(w.rearApproach)s<<",\"ownerRearApproach\":"<<*w.rearApproach;
                if(w.preparationRefusal)s<<",\"preparationRefusal\":\""<<w.preparationRefusal<<'"';
                s<<",\"stockPreparations\":"<<w.preparations<<",\"registeredHelperType\":\""<<w.registeredHelperType
                 <<"\",\"helperGetter\":\""<<w.helperGetter<<"\",\"getterCalls\":"<<w.getterCalls<<",\"getterMonitorMask\":"<<w.getterMonitorMask
                 <<",\"getterReturnedHelper\":"<<w.getterReturnedHelper<<",\"getterReturnedNull\":"<<w.getterReturnedNull;
                s<<",\"helperUsePath\":\""<<w.helperUsePath<<'"';
                if(w.helperUseReason)s<<",\"helperUseReason\":\""<<w.helperUseReason<<'"';
                if(w.correctedHelperInput)s<<",\"correctedHelperInput\":true";
                if(w.changeStep)s<<",\"helperChangeStep\":\""<<w.changeStep<<"\",\"changePass\":"<<w.changedPass;
                if(w.helperCopy){
                    const auto& copy=*w.helperCopy;
                    s<<",\"helperCopy\":{\"selfVerified\":"<<copy.selfVerified<<",\"handleRead\":"<<copy.handleRead
                     <<",\"emptyHandle\":"<<copy.emptyHandle<<",\"slot\":"<<copy.slot<<",\"generation\":"<<copy.generation
                     <<",\"beforeRead\":"<<copy.before.handleRead<<",\"beforeSlot\":"<<copy.before.slot<<",\"beforeGeneration\":"<<copy.before.generation
                     <<",\"afterRead\":"<<copy.after.handleRead<<",\"afterSlot\":"<<copy.after.slot<<",\"afterGeneration\":"<<copy.after.generation<<'}';
                }
                const auto roles=[&](const char* key,const auto& pair){
                    s<<",\""<<key<<"\":[";
                    for(unsigned n=0;n<pair.size();++n){
                        const auto& role=pair[n];if(n)s<<',';
                        s<<"{\"actor\":"<<role.actor<<",\"handleRead\":"<<role.handleRead<<",\"slot\":"<<role.slot<<",\"generation\":"<<role.generation
                         <<",\"prepared\":"<<role.prepared<<",\"matches\":"<<role.matches<<",\"emptyHandle\":"<<role.emptyHandle<<'}';
                    }
                    s<<']';
                };
                roles("before",w.before);
                if(w.beforePreparation)roles("beforePreparation",*w.beforePreparation);
                if(w.secondUse)roles("atSecondUse",*w.secondUse);
                if(w.secondProcess)s<<",\"secondUseProcess\":"<<*w.secondProcess;
                if(w.prepared)roles("prepared",*w.prepared);
                if(w.atUse)roles("atHelperUse",*w.atUse);
                roles("after",w.after);s<<'}';
            }
            if(r.actors[0])s<<",\"actors\":["<<r.actors[0]<<','<<r.actors[1]<<','<<r.actors[2]<<"],\"generations\":["
                           <<r.generations[0]<<','<<r.generations[1]<<','<<r.generations[2]<<']';
            if(r.measured){s<<",\"helperVictimInfected\":[";
                for(unsigned j=0;j<3;++j){if(j)s<<',';const auto& d=r.draws[j];s<<'['<<d.clip<<','<<d.phase;
                    for(unsigned k=0;k<3;++k)s<<','<<d.world.position[k];for(float q:d.world.rotation)s<<','<<q;s<<']';}
                s<<']';}
            s<<'}';
        }
        s<<']';
        if(playback_options::rescueHostDecides.load()){
            s<<",\"hostDecisionRefusals\":{";
            for(unsigned i=1;i<hostRefusals.size();++i){
                if(i>1)s<<',';
                s<<'"'<<RefusalNames[i]<<"\":"<<hostRefusals[i].load();
            }
            s<<'}';
        }
        s<<",\"copyPlacements\":";continuity::placements.Json(s);
        s<<",\"turn\":";rescue_turn::Json(s);
        s<<",\"grabReference\":";rescue_reference::Json(s);
        s<<",\"observerFinishers\":";finisher_lookup::checks.Json(s);
        s<<",\"pressSamples\":";WritePressSamples(s);
        s<<",\"helperCamera\":";WriteCameraSamples(s);
        s<<",\"victimHandback\":";handbacks.Write(s,[](auto& o,const Handback& h,std::nullptr_t){
            o<<",\"scope\":"<<h.scope<<",\"grab\":"<<h.grab<<",\"press\":"<<h.press<<",\"elapsedMs\":"<<h.elapsed
             <<",\"cameraController\":"<<h.camera<<",\"cameraSelector\":"<<h.controller<<",\"weapon\":"<<h.weapon
             <<",\"switching\":"<<h.switching<<",\"inputFlags\":"<<h.inputs<<",\"meleeMove\":"<<h.move
             <<",\"horizontalMetres\":"<<h.metres<<",\"firstMovement\":"<<h.firstMove;
        });
        s<<",\"hostPressReads\":";WriteHostReads(s);
        s<<'}';return s.str();
    }
};
inline Journal journal;

// VM-thread diagnostics only. No ownership, packet or playback decision reads
// this record. A gap in independent copy samples cannot prove a native clip ended.
struct AttachmentTrace {
    Id scope{},at{};
    Attempt id{};
    const char* reason{};
    bool copy{};
    unsigned reported{};
    void Stopped(Id room,const Attempt& press,Id now,const char* why){
        if(copy&&scope==room&&id==press&&now>=at&&now-at<=350)return;
        *this={room,now,press,why};
    }
    void CopySample(Id room,const Attempt& press,Id now,float phase){
        *this={room,now,press,phase>=1.f?"copy reached final phase":"copy samples lapsed, clip end unverified",true};
    }
    void Observe(Id room,const HelperChoice& input,const Attempt& displayed,Id now){
        if(!reason)return;
        if(scope!=room||input.state!=Step::Started||input.current!=id){*this={};return;}
        if(displayed==id||now<at||now<input.since)return;
        const Id quiet=now-at;
        if(copy&&quiet<=350)return;
        // Bound each uninterrupted gap, including a reservation that never clears.
        const unsigned band=quiet>=30000?4:quiet>=5000?3:quiet>=1000?2:1;
        if(band<=reported)return;
        reported=band;
        journal.Note(copy?"melee still attached after copy samples":"melee still attached after presentation",
                     room,id,now-input.since,{}, {},nullptr,reason,nullptr,{},true,quiet);
    }
};
inline AttachmentTrace attachmentTrace;
inline void NoteRefusal(Id scope,const Message& message){
    journal.Note("rescue refused",scope,message.id,0,{}, {},nullptr,Name(message.decision?message.decision->refusal:Refusal::Legacy));
}
}
