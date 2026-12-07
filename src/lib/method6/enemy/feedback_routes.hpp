#pragma once
#include "pins.hpp"
namespace nr_feedback::routes {
inline constexpr nr_r3_pin::Pin VoiceSubmit{0x334940,0xa35dd06b456cc5fcULL,79,"VoiceSubmit"};
inline constexpr nr_r3_pin::Pin VoiceReturn{0x334d7d,0x42275969279322acULL,30,"VoiceReturn"};
inline constexpr nr_r3_pin::Pin VoiceScript{0x334f2f,0x79a2b7731a56cd34ULL,52,"VoiceScript"};
inline constexpr nr_r3_pin::Pin VoiceActor{0x1d5280b,0x51737b4d71fd15a8ULL,50,"VoiceActor"};
inline constexpr nr_r3_pin::Pin VoiceOwner{0x33497e,0x88bca7ab9697e2c8ULL,58,"VoiceOwner"};
inline constexpr nr_r3_pin::Pin VoiceRequestCopy{0x334af6,0xaa6965a8117d25ddULL,96,"VoiceRequestCopy"};
inline constexpr nr_r3_pin::Pin TracerBasis{0x11d146a,0xd907d92c8d8d0797ULL,30,"TracerBasis"};
inline constexpr nr_r3_pin::Pin TracerTarget{0x11d1870,0xa0ee11b6fc9402ceULL,33,"TracerTarget"};
inline constexpr nr_r3_pin::Pin TracerWorld{0x11d1992,0x69ddc0cf327f2e5fULL,27,"TracerWorld"};
inline constexpr nr_r3_pin::Pin ParticleAlive{0x1b5c4cc,0x16a0c8fa2c7f4a1bULL,27,"ParticleAlive"};
inline constexpr nr_r3_pin::Pin TracerInitDispatch{0x14cdf0b,0x100c8d43270895d0ULL,22,"TracerInitDispatch"};
inline constexpr std::array All{VoiceSubmit,VoiceReturn,VoiceScript,VoiceActor,VoiceOwner,VoiceRequestCopy,
    TracerBasis,TracerTarget,TracerWorld,ParticleAlive,TracerInitDispatch};
}
