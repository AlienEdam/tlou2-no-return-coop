#pragma once
#include "pins.hpp"
namespace nr_feedback::pins {
inline constexpr nr_r3_pin::Pin ShotCueConstructor{0x1dd7630,0x3c9ada305e2ad34aULL,56,"ShotCueConstructor"};
inline constexpr nr_r3_pin::Pin ShotSoundSites{0x1184564,0x5e2f01b1682c7b71ULL,24,"ShotSoundSites"};
inline constexpr nr_r3_pin::Pin AlternateSoundSite{0x1184867,0x06e90ea587218068ULL,25,"AlternateSoundSite"};
inline constexpr nr_r3_pin::Pin TracerSpawnSite{0x119e76c,0x289af5b5b0d2c0e4ULL,96,"TracerSpawnSite"};
inline constexpr nr_r3_pin::Pin TracerEndSite{0x119e261,0x77c08cb02a3a85f8ULL,17,"TracerEndSite"};
inline constexpr nr_r3_pin::Pin TracerEnd{0x11d1bb0,0x716563341f36a884ULL,53,"TracerEnd"};
inline constexpr nr_r3_pin::Pin TracerInit{0x11d1300,0x6400765a109a8e21ULL,64,"TracerInit"};
inline constexpr nr_r3_pin::Pin TracerSettings{0x11d11a0,0x9df4c0533bbd263aULL,72,"TracerSettings"};
inline constexpr nr_r3_pin::Pin ResolveSettings{0x1356d60,0xcc0794268acd4ae5ULL,62,"ResolveSettings"};
inline constexpr nr_r3_pin::Pin DescribeProcess{0x14cd0e0,0x004179f6e0be8215ULL,62,"DescribeProcess"};
inline constexpr nr_r3_pin::Pin DescribeFlags{0x153a640,0x41adc5c37fc1e4b6ULL,48,"DescribeFlags"};
inline constexpr nr_r3_pin::Pin System{0x1270a80,0x3617dd8677cc09acULL,48,"System"};
inline constexpr nr_r3_pin::Pin LocatorInit{0x133da40,0x5b28b8ec7ca67930ULL,64,"LocatorInit"};
inline constexpr nr_r3_pin::Pin LocatorSet{0x133eaa0,0x40530727543b1f98ULL,63,"LocatorSet"};
inline constexpr nr_r3_pin::Pin LocatorPosition{0x133db30,0x7e4dc60b7c6826b8ULL,63,"LocatorPosition"};
inline constexpr nr_r3_pin::Pin ActorEffect{0x1d52670,0x1eeba63ac88307f7ULL,56,"ActorEffect"};
inline constexpr nr_r3_pin::Pin CharacterEffect{0x90a860,0x88aef32481796e4dULL,79,"CharacterEffect"};
inline constexpr nr_r3_pin::Pin VoiceParameters{0x161c1b0,0x8620663104eddb2fULL,39,"VoiceParameters"};
inline constexpr nr_r3_pin::Pin Say{0x31d940,0x89817384233b37c4ULL,64,"Say"};
inline constexpr nr_r3_pin::Pin HudPlayerBank{0xf1a6a0,0x89a0c4fb2676887aULL,72,"HudPlayerBank"};
inline constexpr nr_r3_pin::Pin HudBankIndex{0xf1a703,0x7972865d4a3c6216ULL,41,"HudBankIndex"};
inline constexpr nr_r3_pin::Pin HudShow{0xf7bea0,0xec065c741b5858dcULL,66,"HudShow"};
inline constexpr std::array All{ShotCueConstructor,ShotSoundSites,AlternateSoundSite,TracerSpawnSite,TracerEndSite,TracerEnd,TracerInit,TracerSettings,ResolveSettings,DescribeProcess,DescribeFlags,System,LocatorInit,LocatorSet,LocatorPosition,ActorEffect,CharacterEffect,VoiceParameters,Say,HudPlayerBank,HudBankIndex,HudShow};
}
