#pragma once
#include "../native-join-run/native_memory.hpp"
namespace nr {
using Clock=std::uint64_t;
using native_join::native::Read;
namespace profile {
inline constexpr std::uintptr_t AssetRegistry=0x360e588;
inline constexpr std::uintptr_t AssetManager=0x4250be0;
inline constexpr std::uintptr_t AssetStringCache=0x360e598;
inline constexpr std::uintptr_t LevelDefinitions=0x360e590;
inline constexpr std::uintptr_t FindLevelDefinition=0x1c31df0;
inline constexpr std::uintptr_t ConstructActorWant=0x1ab41e0;
inline constexpr std::uintptr_t AddActorWant=0x1af3430;
inline constexpr std::uintptr_t QueryActorAsset=0x1a511b0;
inline constexpr std::uintptr_t LookManager=0x407c0d0;
inline constexpr std::uintptr_t LookDependenciesReady=0x95b260;
inline constexpr std::uintptr_t ResolveCharacterDefinition=0x152f7b0;
inline constexpr std::uintptr_t ResolveLook=0x152f620;
}
}
