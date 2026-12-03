#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <span>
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
void InitializeFaceStreams(const std::filesystem::path& gameDir) noexcept;
std::string FaceStreamStatus();
void ResetFrames();
using FrameSeat=std::uintptr_t(*)(unsigned);
void BindFrameSeats(FrameSeat resolve);
int __fastcall FrameRole(std::uintptr_t ac,std::uintptr_t& actor);
void FrameStart();
void FrameDelta(float seconds);
void StateAlive(bool alive);
void OwnerSpine(std::uintptr_t actor,float* spine20);
std::vector<std::uint8_t> CaptureFrame(std::uint32_t sequence,std::uint32_t rawMs);
bool IngestFrame(std::uintptr_t actor,std::uint32_t sequence,Span payload,double arrivalMs);
void ApplyFrame(std::uintptr_t actor,const float* spine20,float weaponIk);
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
