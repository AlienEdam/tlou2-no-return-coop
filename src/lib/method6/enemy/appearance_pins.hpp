#pragma once
#include <cstdint>
namespace nr_appearance::pins {
struct Pin {std::uint32_t rva,length;std::uint64_t hash;const char* name{};};
inline constexpr Pin SpawnProcess{0x1bc5290,64,0x478dc48b6b3d6d19ULL,"SpawnProcess"};
inline constexpr Pin RunnerResolve{0x509190,64,0x52d4cd95a005ed57ULL,"RunnerResolve"};
inline constexpr Pin ResolveLook{0x152f620,32,0xe8ef95f04669e995ULL,"ResolveLook"};
inline constexpr Pin PreviewCall{0x1ce83be,40,0x496007aa98f4da72ULL,"PreviewCall"};
inline constexpr Pin FinalCall{0x1b0640e,64,0x429f22c4cf3845d0ULL,"FinalCall"};
inline constexpr Pin SecondaryLook{0x15313a7,28,0x870062eebdf38445ULL,"SecondaryLook"};
inline constexpr Pin LookReady{0x95b260,32,0x99bb55c1a84a51e1ULL,"LookReady"};
inline constexpr Pin CharacterDefinition{0x152f7b0,32,0x604fcf83d8eae387ULL,"CharacterDefinition"};
inline constexpr Pin SelectTask{0x1b73b10,32,0x35594c143e8c4767ULL,"SelectTask"};
}
