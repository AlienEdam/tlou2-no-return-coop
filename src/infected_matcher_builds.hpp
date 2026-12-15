// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "infected_matcher.hpp"
#include "freeze_telemetry.hpp"
#include <bit>
#include <ostream>

namespace standalone::infected_matcher {
enum class BuildProof : unsigned { NoJob, Unreadable, Incomplete, Unresolved, Unlisted, DifferentProgram, Catalogue, Selected };
inline constexpr std::array proofNames{"no returned job","unreadable list","incomplete command graph",
                                       "unresolved foreground","unlisted foreground","stock program differs from selected track","catalogued foreground","selected motion track"};
enum class Sampler : unsigned { Unresolved, Plain, Motion };
inline constexpr std::array samplerNames{"unresolved","plain","direct motion"};
struct TrackEvidence {
    Id stateSid{},selectedSid{},extraLayer{};
    unsigned layerIndex{UINT32_MAX},instances{};
    Sampler sampler{};
    float samplerTime{};
    Step refusal{Step::Count};
    bool checked{};
};
struct Clip {
    Id sid{};float phase{};Gait gait{};
    BuildProof proof{BuildProof::NoJob};
    TrackEvidence track{};
};
enum class Route { Native, Host, Stock, Protected, Unavailable };
inline constexpr std::array routes{"matcher","host replay","stock fallback","existing signed path","no returned job"};

// One bounded row per verified host publisher build or guest draw decision.
// The worker publishes just values. Only the journal writer formats them.
inline freeze::Ring<26,4096> builds;
inline void RecordBuild(bool host,const Draw& d,Route route,const Clip& returned,const TrackEvidence& track){
    builds.Put({host,d.frame,d.scope,d.spawner,d.occurrence,d.id,d.peer,d.generation,
                static_cast<unsigned>(d.reason),static_cast<unsigned>(route),static_cast<unsigned>(d.step),
                track.checked?track.layerIndex:UINT32_MAX,track.instances,track.stateSid,track.selectedSid,
                static_cast<unsigned>(track.sampler),track.extraLayer,
                track.checked?static_cast<Id>(track.refusal):UINT64_MAX,static_cast<unsigned>(returned.proof),
                returned.sid,returned.sid?std::bit_cast<unsigned>(returned.phase):UINT32_MAX,d.motionSet,d.posture,
                std::bit_cast<unsigned>(track.samplerTime),d.expectedClip,std::bit_cast<unsigned>(d.expectedPhase)});
}
inline void WriteBuildJournal(std::ostream& out,Id& last){
    const auto end=builds.next.load(std::memory_order_acquire);
    const auto begin=(std::max)(last+1,end>builds.slots.size()?end-builds.slots.size()+1:Id{1});
    Id missing=begin-last-1;
    bool comma=false;
    out<<",\"infectedMatcherBuilds\":[";
    for(auto n=begin;n<=end;++n){
        const auto& slot=builds.slots[(n-1)%builds.slots.size()];
        if(slot.tag.load(std::memory_order_acquire)!=2*n){++missing;continue;}
        std::array<Id,26> a{};
        for(unsigned i=0;i<a.size();++i)a[i]=slot.values[i].load(std::memory_order_relaxed);
        if(slot.tag.load(std::memory_order_acquire)!=2*n||a[8]>=names.size()||a[9]>=routes.size()||
           a[15]>=samplerNames.size()||a[18]>=proofNames.size()){++missing;continue;}
        if(comma)out<<',';comma=true;
        out<<"{\"build\":"<<n<<",\"side\":\""<<(a[0]?"host":"guest")<<"\",\"frame\":"<<a[1]
           <<",\"scope\":"<<a[2]<<",\"spawner\":"<<a[3]<<",\"occurrence\":"<<a[4]<<",\"id\":"<<a[5]
           <<",\"peer\":"<<a[6]<<",\"generation\":"<<a[7]<<",\"reason\":\""<<names[a[8]]
           <<"\",\"returnedRoute\":\""<<(a[0]?"host original":routes[a[9]])<<"\",\"decisionGate\":\""
           <<(a[10]<stepNames.size()?stepNames[a[10]]:"")<<"\",\"baseLayerIndex\":";
        if(a[11]==UINT32_MAX)out<<"null";else out<<a[11];
        out<<",\"baseInstances\":"<<a[12]<<",\"newestStateSid\":"<<a[13]<<",\"selectedTrackSid\":"<<a[14]
           <<",\"sampler\":\""<<samplerNames[a[15]]<<"\",\"refusingLayerSid\":"<<a[16]<<",\"layerResult\":\""
           <<(a[17]==UINT64_MAX?"not inspected":a[17]<stepNames.size()?stepNames[a[17]]:"verified")
           <<"\",\"foreground\":\""<<proofNames[a[18]]<<"\",\"foregroundSid\":"<<a[19]<<",\"foregroundPhase\":";
        if(!a[19])out<<"null";else out<<std::bit_cast<float>(static_cast<unsigned>(a[20]));
        out<<",\"motionSet\":"<<a[21]<<",\"posture\":"<<a[22]<<",\"selectedSamplerTime\":";
        if(a[15])out<<std::bit_cast<float>(static_cast<unsigned>(a[23]));else out<<"null";
        out<<",\"expectedClip\":"<<a[24]<<",\"expectedPhase\":";
        if(a[24])out<<std::bit_cast<float>(static_cast<unsigned>(a[25]));else out<<"null";
        out<<'}';
    }
    last=end;out<<"],\"infectedMatcherBuildDrops\":"<<missing;
}
}
