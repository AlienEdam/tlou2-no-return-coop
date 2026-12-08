// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <ostream>
#include <string_view>

namespace standalone::partner_backpack::evidence {
// Each (look, check, package) keeps its first failure through later successful polls and scene changes.
struct ResourceRow {
    std::uint64_t art{},observations{},pending{},firstPendingMs{},lastMs{};
    const char* check{};
    std::array<char,128> package{};
    int lastState{},firstPendingState{};
    unsigned nativeLoaded{},nativeTotal{},firstPendingLoaded{},firstPendingTotal{};
};
class ResourceHistory {
    std::mutex lock_;
    std::array<ResourceRow,192> rows_{};
    unsigned used_{};
    std::uint64_t overflow_{};
public:
    void Observe(std::uint64_t art,const char* check,std::string_view package,int state,bool pending,
                 std::uint64_t now,unsigned loaded=0,unsigned total=0){
        std::lock_guard guard(lock_);
        const auto end=rows_.begin()+used_;
        auto row=std::find_if(rows_.begin(),end,[&](const auto& r){
            return r.art==art&&std::string_view(r.check)==check&&std::string_view(r.package.data())==package;
        });
        if(row==end){
            if(used_==rows_.size()||package.size()>=rows_[0].package.size()){++overflow_;return;}
            ++used_;row->art=art;row->check=check;
            std::copy(package.begin(),package.end(),row->package.begin());
        }
        ++row->observations;row->lastState=state;row->lastMs=now;
        row->nativeLoaded=loaded;row->nativeTotal=total;
        if(pending){
            if(!row->pending){
                row->firstPendingState=state;row->firstPendingMs=now;
                row->firstPendingLoaded=loaded;row->firstPendingTotal=total;
            }
            ++row->pending;
        }
    }
    void Write(std::ostream& out){
        std::array<ResourceRow,192> rows;unsigned used;std::uint64_t overflow;
        {std::lock_guard guard(lock_);used=used_;overflow=overflow_;std::copy_n(rows_.begin(),used,rows.begin());}
        out<<"{\"overflow\":"<<overflow<<",\"rows\":[";
        for(unsigned i=0;i<used;++i){
            if(i)out<<',';
            const auto& r=rows[i];
            out<<"{\"bagLook\":"<<r.art<<",\"check\":\""<<r.check<<"\",\"package\":\""<<r.package.data()
               <<"\",\"n\":"<<r.observations<<",\"pending\":"<<r.pending<<",\"firstPendingState\":";
            if(r.pending)out<<r.firstPendingState;else out<<"null";
            out<<",\"firstPendingMs\":"<<r.firstPendingMs<<",\"lastState\":"<<r.lastState<<",\"lastMs\":"<<r.lastMs
               <<",\"firstPendingLoaded\":"<<r.firstPendingLoaded<<",\"firstPendingTotal\":"<<r.firstPendingTotal
               <<",\"nativeLoaded\":"<<r.nativeLoaded<<",\"nativeTotal\":"<<r.nativeTotal<<'}';
        }
        out<<"]}";
    }
};
inline ResourceHistory resources;

struct OwnerRequest {std::uintptr_t actor{};std::uint64_t art{};unsigned generation{},phase{};};
struct OwnerList {
    OwnerRequest request{};std::uint64_t tick{};unsigned count{},omitted{};
    struct Clip {std::uint64_t sid{};unsigned source{};};
    std::array<Clip,24> clips{};
};
inline std::atomic<std::uint64_t> ownerListUntil{};
inline std::atomic<OwnerRequest> ownerRequest{};
inline std::array<std::atomic<OwnerList>,5> ownerLists{};
inline void WriteOwnerLists(std::ostream& out){
    out<<'[';
    bool first=true;
    for(auto& lane:ownerLists){
        const auto list=lane.load();if(!list.tick)continue;
        if(!first)out<<',';first=false;
        out<<"{\"bagLook\":"<<list.request.art<<",\"actorGeneration\":"<<list.request.generation
           <<",\"inventoryPhase\":"<<list.request.phase<<",\"ms\":"<<list.tick<<",\"omitted\":"<<list.omitted<<",\"clips\":[";
        for(unsigned i=0;i<list.count;++i){
            if(i)out<<',';
            out<<"{\"sid\":"<<list.clips[i].sid<<",\"source\":"<<list.clips[i].source<<'}';
        }
        out<<"]}";
    }
    out<<']';
}

enum class Gate : unsigned { OwnerBinding,OwnerClipMissing,OwnerClip,PeerClipMissing,PeerClip,PropMissing,
    WrongLook,PrivateBinding,WaitForLid,VmUnavailable,Expired,RequestChanged,Occupied,NoEntity,
    NoDuration,ProbeRefused,LidRig,LidJoint,LidRead,LidStationary,LidMoved,LayerRefused,LayerStarted,PeerUntracked,ControllerNotReady,DrawPrivacy,OpenIssued,ProbeStarted,NativePlayRefused,LayerReset,PanelRead,PanelMoved,ProbeRigChanged,
    Capability,UnknownPhase,NoBagLook,OwnerWorn,NoRequest,NoBinding,Scripts,ClipIndex,NoTwin,ProbeDelay,ProbeBaseline,ProbeBaselineMissing,ProbeFollowupMissing,UnsupportedRig,PanelAbsent,Proof,SwapVisible,SwapUnmeasured,AssetWait,AssetFault,ActorRebound,ProbeSubmitted,WarmDeferred,
    ServiceSeen,AssetContext,DemandChanged,SpawnController,AssetInterval,CreateInterval,SpawnIneligible,SpawnWorld,CreateFailed,SpawnUnconfirmed,OfferClosed,SpawnGuard,RevealProof,RevealFallback,SwapRolledBack,SwapRetry,SwapRollbackUnmeasured,Count };
inline constexpr std::array gateNames{"ownerBindingUnavailable","ownerClipMissing","ownerClipPresent","peerClipMissing","peerClipPresent",
    "privatePropMissing","wrongPropLook","privateBindingRefused","waitingForLid","vmUnavailable","expiredRequest","changedRequest",
    "actorOccupied","missingPropEntity","noCandidateDuration","probePlayRefused","lidRigUnavailable","lidJointAbsent",
    "lidReadFailed","lidStationary","lidMoved","layerPlayRefused","layerStarted","peerTrackAbsent","stockControllerUnavailable","sharedDrawRefused","stockOpenIssued","probeStarted","nativePlayRefused","probeStateReset",
    "ellieTopPanelRead","ellieTopPanelMoved","probeRigChanged",
    "openCapabilityUnavailable","inventoryPhaseUnknown","signedBagLookMissing","ownerBagStillWorn","noVmPlayRequest","presentationBindingMissing","playbackScriptsUnavailable","invalidBodyClip","propTwinNotFound","waitingForProbeInterval","probeBaselineTaken","probeBaselineUnavailable","probeFollowupUnavailable","openingJointRigUnsupported","openingPanelJointMissing","currentClipProofPublished","visibleLooseAndHiddenWorn","visibleSwapUnconfirmed","bagResourcePollPending","bagResourcePollRefused","playbackSeatChanged","vmRequestSubmitted","openingWarmupDeferred",
    "vmRequestServiced","resourceServiceUnavailable","propDemandChanged","spawnControllerUnavailable","waitingForResourcePoll","waitingForPropCreate","propCreateIneligible","propSpawnWorldUnavailable","propCreateFailed","createdPropUnconfirmed","propDemandClosed","propFactoryUnavailable","revealedWithLidProof","revealedWithoutLidProof","incompleteSwapRestored","waitingForVisibleSwapRetry","incompleteSwapStowUnconfirmed"};
static_assert(gateNames.size()==static_cast<unsigned>(Gate::Count));
struct Event {
    std::uint64_t art{},binding{},tick{},propClip{};
    unsigned actorGeneration{},propGeneration{},bodyClip{};
    float lidTravelM{};
    std::uint64_t outfit{},boundArt{};
};
#include "partner_backpack_outfits.inl"
struct GateRow {std::atomic<std::uint64_t> count{};std::atomic<Event> last{};};
inline std::array<GateRow,gateNames.size()> gates;
inline void Note(Gate gate,const Event& event){
    const auto index=static_cast<unsigned>(gate);
    outfits.GateHit(gate,event);
    auto& row=gates[index];row.count.fetch_add(1,std::memory_order_relaxed);
    static thread_local std::array<Event,gateNames.size()> previous{};
    auto& last=previous[index];
    if(event.tick>=last.tick&&event.tick-last.tick<100&&event.art==last.art&&event.binding==last.binding&&
       event.actorGeneration==last.actorGeneration&&event.propGeneration==last.propGeneration&&
       event.bodyClip==last.bodyClip&&event.propClip==last.propClip)return;
    last=event;row.last.store(event,std::memory_order_relaxed);
}
inline void WriteGates(std::ostream& out){
    out<<'{';
    for(unsigned i=0;i<gates.size();++i){
        if(i)out<<',';
        const auto& row=gates[i];const auto e=row.last.load();
        out<<'"'<<gateNames[i]<<"\":{\"n\":"<<row.count.load()<<",\"bagLook\":"<<e.art
           <<",\"binding\":"<<e.binding<<",\"ms\":"<<e.tick<<",\"actorGeneration\":"<<e.actorGeneration
           <<",\"propGeneration\":"<<e.propGeneration<<",\"bodyClip\":"<<e.bodyClip<<",\"propClipSid\":"<<e.propClip
           <<",\"lidTravelM\":"<<e.lidTravelM<<'}';
    }
    out<<'}';
}
}
