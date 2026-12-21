#pragma once
#include "partner_backpack_measure.hpp"
#include <array>
#include <atomic>
#include <cstdint>
namespace standalone::partner_backpack {
inline std::atomic<std::uint64_t> sampled{},sampledOpen{},lastSourceArt{},lastObserverArt{};
inline std::atomic<std::uint64_t> opened{},closed{},refused{},placed{},verified{};
inline std::atomic<std::uint64_t> inventorySamples{},inventoryBodyWrites{},spawnAttempts{},spawnReadbacks{};
inline std::atomic<std::uint64_t> nativeLeaveHeld{},nativeHideHeld{},ownerRootRead{},ownerRootMiss{},propMeshCaptured{},propMeshShown{};
inline std::atomic<std::uint64_t> presentationRoots{},attachmentCallbacks{},publicationCallbacks{},publicationRoots{};
enum class FloorCheck { Matched, OfferChanged, LockBusy, BindingChanged, LeaseEnded, ControllerStowed, PropHidden,
                        ActorOccupied, RootUnavailable, PublishedRootChanged, Count };
inline constexpr std::array floorCheckNames{"matched","offerChanged","lockBusy","bindingChanged","leaseEnded",
    "controllerStowed","propHidden","actorOccupied","rootUnavailable","publishedRootChanged"};
static_assert(floorCheckNames.size()==static_cast<unsigned>(FloorCheck::Count));
inline std::array<std::atomic<std::uint64_t>,floorCheckNames.size()> publicationChecks{};
inline std::array<std::atomic<std::uint64_t>,5> ownerPhases{},displayPhases{},publishedPhases{},maxRootErrorMm{};
inline std::atomic<std::uint64_t> trackedRootReadbacks{},maximumPlacementErrorMm{};
inline void NoteMaximum(std::atomic<std::uint64_t>& maximum,std::uint64_t value){
    auto old=maximum.load(std::memory_order_relaxed);
    while(old<value&&!maximum.compare_exchange_weak(old,value,std::memory_order_relaxed)){}
}
inline std::atomic<std::uint64_t> beforeModelHide{},passiveForcedLeaves{},unavailableDraw{},confirmedDraw{},repairedDraw{},
    repairedWorn{},confirmedWorn{},capturedRendered{},pendingRendered{},pendingAssets{},readyAssets{},selectedOwnerArt{},
    factoryMisses{},otherArtSkipped{},finalRepairs{},finalRoots{},replacedLook{};
template<class Out> inline void WritePhases(Out& out,const auto& counts){
    out<<'[';for(unsigned i=0;i<counts.size();++i){if(i)out<<',';out<<counts[i].load();}out<<']';
}
namespace orientation {inline void Write(std::ostream& out);}
template<class Out> inline void WriteReceipt(Out& out){
    out<<"{\"captured\":"<<sampled.load()<<",\"capturedOpen\":"<<sampledOpen.load()
       <<",\"ownerBagLook\":"<<lastSourceArt.load()<<",\"observerBagLook\":"<<lastObserverArt.load()
       <<",\"confirmedOpen\":"<<opened.load()<<",\"confirmedClose\":"<<closed.load()
       <<",\"incompleteTransitions\":"<<refused.load()<<",\"correctedPropRoots\":"<<placed.load()
       <<",\"verifiedPropRoots\":"<<verified.load()<<",\"activeInventorySamples\":"<<inventorySamples.load()
       <<",\"inventoryJointWrites\":"<<inventoryBodyWrites.load()<<",\"remotePropSpawnAttempts\":"<<spawnAttempts.load()
       <<",\"remotePropSpawnReadbacks\":"<<spawnReadbacks.load()
       <<",\"closedMenuLeaveHeld\":"<<nativeLeaveHeld.load()<<",\"closedMenuHideHeld\":"<<nativeHideHeld.load()
       <<",\"ownerPropRootRead\":"<<ownerRootRead.load()<<",\"ownerPropRootUnavailable\":"<<ownerRootMiss.load()
       <<",\"ownerPropShapeSamples\":"<<propMeshCaptured.load()<<",\"observerPropShapeWrites\":"<<propMeshShown.load()
       <<",\"ownerInventoryPhases\":";WritePhases(out,ownerPhases);
    out<<",\"observerInventoryPhases\":";WritePhases(out,displayPhases);
    out<<",\"preDrawHidesHeld\":"<<beforeModelHide.load()<<",\"ordinaryForcedStowsHeld\":"<<passiveForcedLeaves.load()
       <<",\"propDrawUnavailable\":"<<unavailableDraw.load()<<",\"propDrawMaskConfirmed\":"<<confirmedDraw.load()
       <<",\"propDrawRepairs\":"<<repairedDraw.load()<<",\"wornRowRepairs\":"<<repairedWorn.load()
       <<",\"wornRowHidden\":"<<confirmedWorn.load()<<",\"ownerRenderedRoots\":"<<capturedRendered.load()
       <<",\"observerRenderedRootPending\":"<<pendingRendered.load()<<",\"bagResourcesPending\":"<<pendingAssets.load()
       <<",\"bagResourcesReady\":"<<readyAssets.load()<<",\"ownerLookSelectedAtCreate\":"<<selectedOwnerArt.load()
       <<",\"factoryUnavailable\":"<<factoryMisses.load()<<",\"differentExistingLook\":"<<otherArtSkipped.load()
       <<",\"completedPropRoots\":"<<finalRoots.load()<<",\"completedPropRootRepairs\":"<<finalRepairs.load()
       <<",\"inventoryPresentationRoots\":"<<presentationRoots.load()<<",\"propAttachmentCallbacks\":"<<attachmentCallbacks.load()
       <<",\"propPublicationCallbacks\":"<<publicationCallbacks.load()<<",\"propPublicationRoots\":"<<publicationRoots.load()
       <<",\"publicationChecks\":{";
    for(unsigned i=0;i<floorCheckNames.size();++i){
        if(i)out<<',';
        out<<'"'<<floorCheckNames[i]<<"\":"<<publicationChecks[i].load();
    }
    out<<"},\"matchedPublicationPhases\":";WritePhases(out,publishedPhases);
    out<<",\"maximumPublishedRootErrorMm\":";WritePhases(out,maxRootErrorMm);
    const auto readbacks=trackedRootReadbacks.load();
    out<<",\"trackedRootReadbacks\":"<<readbacks<<",\"maximumPlacementErrorMm\":";
    if(readbacks)out<<maximumPlacementErrorMm.load();else out<<"null";
    out<<",\"drawnBackpack\":";measure::Write(out);
    out<<",\"orientation\":";orientation::Write(out);
    out<<",\"replacedPrivateLook\":"<<replacedLook.load()<<'}';
}
}
