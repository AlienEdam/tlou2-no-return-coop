#pragma once
#include "clicker_performer_pose.hpp"
#include "partner_head_pose.hpp"
#include "partner_hideout_pose.hpp"
#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <span>
#include <stop_token>
#include <string>
#include <vector>
namespace standalone::r97_players {
using Id=std::uint64_t;
using Span=std::span<const std::uint8_t>;
using Mac=std::array<std::uint8_t,32>;
// The peer's run attempt is local bookkeeping. Only common scene coordinates enter signed packets.
inline Id Scene(Id node,Id sub,std::uint32_t start){
    if(!node||!sub)return 0;
    Id hash=14695981039346656037ULL;
    for(auto field:std::array<Id,3>{node,sub,start})
        for(unsigned i=0;i<8;++i){hash=(hash^static_cast<std::uint8_t>(field))*1099511628211ULL;field>>=8;}
    return hash?hash:1;
}
using NativeCreate=std::uintptr_t(__fastcall*)(std::uintptr_t,std::uintptr_t,std::uintptr_t);
void Install();
void InstallFrames(std::uintptr_t game);
void ServeFaceStreams(const std::filesystem::path& gameDir,std::stop_token stop);
std::string FaceStreamStatus();
std::string BodyStreamStatus();
std::string HeadPoseStatus();
void ResetFrames();
using FrameSeat=std::uintptr_t(*)(unsigned);
using PerformerDemand=bool(*)(std::uintptr_t,Id,clicker_pose::Demand&);
inline std::atomic<PerformerDemand> performerDemand{};
inline std::atomic<Id> performerAccepted[2]{},performerNative[2]{};
inline std::atomic<Id> performerRoleDrawn[2]{},performerMissingAsset[2]{},performerNoPhase[2]{};
inline std::atomic<Id> performerLastFrame[2]{},performerPastFirstFrame[2]{};
inline std::atomic<Id> grabSharedStock{},grabSharedReplay{},grabSharedNativeOnGap{};
inline void RecordPerformerFrame(clicker_pose::Role role,clicker_pose::ClipFrame frame){
    const auto index=static_cast<unsigned>(role);
    performerLastFrame[index].store((Id{frame.count}<<32)|std::bit_cast<std::uint32_t>(frame.index),std::memory_order_relaxed);
    if(frame.index>1.f)performerPastFirstFrame[index].fetch_add(1,std::memory_order_relaxed);
}
inline std::atomic<Id> finisherRecoveryBody{},finisherRecoveryNative{},finisherRecoveryHeld{};
using VictimCreate=std::uintptr_t(*)(std::uintptr_t,std::uintptr_t,std::uintptr_t);
void BindFinisherVictim(VictimCreate);
using VictimCurrent=bool(*)(std::uintptr_t,std::uintptr_t,const clicker_pose::Demand&);
std::uintptr_t VictimProgram(std::uintptr_t actor,std::uintptr_t control,std::uintptr_t context,std::uintptr_t list,
                             const clicker_pose::Demand&,VictimCurrent,bool& missing);
bool HasDrawableRole(std::uintptr_t actor,Id clip);
bool ReturningPerformer(std::uintptr_t actor,std::uintptr_t control,const clicker_pose::Demand&);
bool StillDrawingPerformer(std::uintptr_t actor,std::uintptr_t control,const clicker_pose::Demand&);
void BindFrameSeats(FrameSeat resolve);
int __fastcall FrameRole(std::uintptr_t ac,std::uintptr_t& actor);
void FrameStart();
void FrameDelta(float seconds);
void StateAlive(bool alive);
void OwnerSpine(std::uintptr_t actor,float* spine20);
void OwnerPostFrame(std::uintptr_t actor);
bool ExclusiveFrame(std::uintptr_t actor);
void RetirePostFrame(bool owner);
void CollectHideout(std::uintptr_t actor);
partner_hideout::Pose SolvedHideout(std::uintptr_t actor);
void ShowInventory(std::uintptr_t actor,const partner_hideout::Pose& pose);
void CollectInventory(std::uintptr_t actor);
void BeforeInventoryAttachments(std::uintptr_t actor);
void RefreshInventoryProp(std::uintptr_t actorOrProp);
void ShowHideout(std::uintptr_t actor,const partner_hideout::Pose& pose);
bool SolvedHead(std::uintptr_t actor,partner_head::Pose& head,float* spine20,partner_head::Selection* target=nullptr);
std::vector<std::uint8_t> CaptureFrame(std::uint32_t sequence,std::uint32_t rawMs);
bool IngestFrame(std::uintptr_t actor,std::uint32_t sequence,Span payload,double arrivalMs);
void ApplyFrame(std::uintptr_t actor,const float* spine20,float weaponIk,const partner_head::Pose* head=nullptr,bool supportGrip=false,
                partner_head::SampleKey sample={});
void SentHead(const partner_head::SampleKey&,const partner_head::Pose&,partner_head::Selection={});
void ReceivedHead(const partner_head::SampleKey&,const partner_head::Pose&);
void TraceEvaluated(std::uintptr_t actor,bool jobInput);
void PostFrame(std::uintptr_t actor);
std::uintptr_t __fastcall CreateFrame(bool remote,std::uintptr_t actor,std::uintptr_t ac,std::uintptr_t ctx,std::uintptr_t list,NativeCreate original);
void Pair(Id host,Id guest,bool active,std::uint32_t sharedStart=0);
void Bind(std::uintptr_t local,std::uintptr_t peer,Id ticket,Id node,Id sub,std::uint32_t start);
void Refresh(Id now);
void Clock(std::uintptr_t peer,Id ownerUs,Id now);
Id Micros();
std::uint32_t Body(unsigned op,std::uintptr_t actor,std::uint32_t generation,std::uintptr_t rig,std::uint32_t ticket,std::uint32_t action);
bool Marker(Span);
bool Receive(Span bytes,Id now,const std::function<bool(Span,Span)>& verify);
void Send(const std::function<Mac(Span)>& sign,const std::function<bool(Span)>& transmit);
void Hold(std::uintptr_t actor,Id until);
inline std::atomic<std::uintptr_t> dodgeBody{};
inline std::atomic<Id> dodgeUntil{};
bool Held(std::uintptr_t actor,Id now);
using SoloDodgePose=bool(*)(std::uintptr_t,Id) noexcept;
inline std::atomic<SoloDodgePose> soloDodgePose{};
inline bool NativeDodgePose(std::uintptr_t actor,Id now){
    if(Held(actor,now))return true;
    const auto read=soloDodgePose.load(std::memory_order_acquire);
    return read&&read(actor,now);
}
bool NonDodgeHeld(std::uintptr_t actor,Id now);
}
