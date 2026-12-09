#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include "appearance_scope.hpp"
#include "wave_constructor.hpp"
namespace standalone::r97_look {
using Id=std::uint64_t;
using Script=Id*(__fastcall*)(Id*,Id,const Id*,void*);
using Vm=bool(__fastcall*)(void*,const Id*,unsigned,Id*,void*);
using Waiting=bool(*)(Id,Id);
struct PairBody { Id host{}, guest{}, actor{}; unsigned generation{}; };
using ReadPair=PairBody(*)(void*,Id,Id,std::uint32_t,std::uint32_t,Id,unsigned);
void VerifyPairs(void* context,ReadPair read);
void EarlyConstructor(bool timedOut);
inline constexpr Id BirthWaitMs=15000,RecipeWaitMs=60000;
struct Key{std::uint32_t run{},encounter{},generation{};Id spawner{};std::uint16_t ordinal{};Admission admission{};};
struct alignas(16) Spawn{std::array<std::byte,1024> state{};};
using Payload=std::array<std::uint8_t,336>;
bool Install(std::uintptr_t game);
bool SetGate(Vm original,Waiting wait);
bool Dispatch(void* object,const Id* args,unsigned argc,Id* result,void* context,Id caller);
void Link(const Admission& link);
void Observe();
bool Wait(const Key& key,bool hostSpawnExpected);
void Begin(Spawn& spawn,const Key& key,wave_spawns::Placement* wave=nullptr,Id signedHost=0);
Id* Call(Spawn* spawn,Script original,Id* out,Id argc,const Id* args,void* context);
bool Guarded(Spawn& spawn,Script original,Id* out,Id argc,const Id* args,void* context);
void Commit(Spawn& spawn,bool recorded,Id id,bool succeeded);
bool Marker(std::span<const std::uint8_t> bytes);
bool Next(Id now,Payload& bytes);
void Sent(bool success);
bool Receive(std::span<const std::uint8_t> bytes,Id now);
std::string Status();
}
