// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <string>
namespace standalone::infected_matcher {
enum class Step : unsigned {
    HostProducerCalls, HostProducerOtherCaller, HostProducerUnbound,
    HostProducerInvalidIntent, HostIntentsCaptured, HostBuildOutputs,
    HostBuildNotOrdinary, HostBuildUnclassified, GuestProducerCalls,
    GuestProducerOtherCaller, GuestProducerUnbound, GuestIntentsApplied,
    GuestInterestSent, GuestInterestSendFailed, HostInterestReceived,
    HostInterestRejectedPeer, HostInterestRejectedWire, HostInterestRejectedChannel,
    HostInterestAccepted, HostMotionCandidates, HostMotionNoInterest,
    HostMotionNoBinding, HostMotionProtected, HostMotionNoCapture,
    HostMotionCaptureAge, HostMotionNoOutput, HostMotionSent,
    HostMotionSendFailed, GuestMotionReceived, GuestMotionRejectedPeer,
    GuestMotionRejectedWire, GuestMotionRejectedChannel, GuestMotionChannelAccepted,
    GuestMotionRejectedBinding, GuestMotionRejectedRoomOrAge, GuestMotionRejectedSequence,
    GuestMotionRejectedLife, GuestMotionRejectedRoot, GuestMotionAccepted,
    GuestInputNoEndpoint, GuestInputPlainRoot, GuestInputArrivalAge,
    GuestInputCaptureAge, GuestDrawsAdmitted, GuestDrawsReplayed,
    GuestDrawsStock, GuestDrawsSigned, GuestDrawsUnavailable,
    GuestFeedRejectedStance,
    GuestFeedWriteFailed,
    GuestFeedChangedAtDraw,
    GuestOutputTrackUnavailable,
    GuestOutputProgramUnavailable,
    GuestOutputGaitOrPhase,
    GuestOutputTrackChanged,
    GuestOutputListUnavailable,
    HostMotionRecoveredCapture,
    GuestDrawSameCapture,
    WireBadLink,
    WireStaleLink,
    WireWrongRole,
    WireWrongBoot,
    WireWrongRoom,
    WireOldInterest,
    WireOldMotion,
    WireStaleMotion,
    WireNoSlot,
    GuestTrackRegistry,
    GuestTrackExtraLayer,
    GuestTrackLayout,
    GuestTrackCallback,
    GuestTrackState,
    GuestTrackSampler,
    GuestTrackArt,
    GuestBindingNotFound,
    GuestBindingRetired,
    GuestBindingOwner,
    GuestBindingEpoch,
    GuestBindingSkeleton,
    GuestBindingRender,
    WireWrongPeer,
    WireNoKey,
    WireBadMac,
    WireBadPayload,
    GuestRigSourceMissing, GuestRigLocalMissing, GuestRigDifferent, GuestRigRecovered, GuestTrackUnlistedSampler,
    Count
};
inline constexpr std::array stepNames{
    "hostProducerCalls", "hostProducerOtherCaller", "hostProducerUnbound",
    "hostProducerInvalidIntent", "hostIntentsCaptured", "hostBuildOutputs",
    "hostBuildNotOrdinary", "hostBuildUnclassified", "guestProducerCalls",
    "guestProducerOtherCaller", "guestProducerUnbound", "guestIntentsApplied",
    "guestInterestSent", "guestInterestSendFailed", "hostInterestReceived",
    "hostInterestRejectedPeer", "hostInterestRejectedWire", "hostInterestRejectedChannel",
    "hostInterestAccepted", "hostMotionCandidates", "hostMotionNoInterest",
    "hostMotionNoBinding", "hostMotionProtected", "hostMotionNoCapture",
    "hostMotionCaptureAge", "hostMotionNoOutput", "hostMotionSent",
    "hostMotionSendFailed", "guestMotionReceived", "guestMotionRejectedPeer",
    "guestMotionRejectedWire", "guestMotionRejectedChannel", "guestMotionChannelAccepted",
    "guestMotionRejectedBinding", "guestMotionRejectedRoomOrAge", "guestMotionRejectedSequence",
    "guestMotionRejectedLife", "guestMotionRejectedRoot", "guestMotionAccepted",
    "guestInputNoEndpoint", "guestInputPlainRoot", "guestInputArrivalAge",
    "guestInputCaptureAge", "guestDrawsAdmitted", "guestDrawsReplayed",
    "guestDrawsStock", "guestDrawsSigned", "guestDrawsUnavailable",
    "guestFeedRejectedStance",
    "guestFeedWriteFailed",
    "guestFeedChangedAtDraw",
    "guestOutputTrackUnavailable",
    "guestOutputProgramUnavailable",
    "guestOutputGaitOrPhase",
    "guestOutputTrackChanged",
    "guestOutputListUnavailable",
    "hostMotionRecoveredCapture",
    "guestDrawSameCapture",
    "wireBadLink",
    "wireStaleLink",
    "wireWrongRole",
    "wireWrongBoot",
    "wireWrongRoom",
    "wireOldInterest",
    "wireOldMotion",
    "wireStaleMotion",
    "wireNoSlot",
    "guestTrackRegistry",
    "guestTrackExtraLayer",
    "guestTrackLayout",
    "guestTrackCallback",
    "guestTrackState",
    "guestTrackSampler",
    "guestTrackArt",
    "guestBindingNotFound",
    "guestBindingRetired",
    "guestBindingOwner",
    "guestBindingEpoch",
    "guestBindingSkeleton",
    "guestBindingRender",
    "wireWrongPeer",
    "wireNoKey",
    "wireBadMac",
    "wireBadPayload",
    "guestRigSourceMissing", "guestRigLocalMissing", "guestRigDifferent", "guestRigRecovered", "guestTrackUnlistedSampler",
};
static_assert(stepNames.size()==static_cast<unsigned>(Step::Count));
inline std::array<std::atomic<std::uint64_t>,stepNames.size()> pipeline{};
inline std::atomic<bool> enabled{},samplersPinned{},predicatesPinned{};
inline void Note(Step step){pipeline[static_cast<unsigned>(step)].fetch_add(1,std::memory_order_relaxed);}
inline std::string PipelineStatus(bool active,bool hookReady){
    if(!active)return {};
    std::string result=",\"infectedMatcherPipeline\":{\"producerReady\":";
    result+=hookReady?"true":"false";
    result+=samplersPinned.load()?",\"samplersReady\":true":",\"samplersReady\":false";
    result+=predicatesPinned.load()?",\"layerChecksReady\":true":",\"layerChecksReady\":false";
    for(unsigned i=0;i<stepNames.size();++i){
        result+=",\"";result+=stepNames[i];result+="\":";
        result+=std::to_string(pipeline[i].load(std::memory_order_relaxed));
    }
    return result+"}";
}
}
