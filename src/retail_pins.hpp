#pragma once
#include "start_report.hpp"
#include <array>
#include <cstdint>
namespace standalone::retail {
inline constexpr char gameHash[]="5bab2dccf313b1b89f41957aab679a618be8a135e65cff9bfd40ce0069ec8d31";
struct Pin {std::uintptr_t at; std::uint64_t hash;};
inline constexpr std::uintptr_t controllerVelocity=0x1d379f0;
inline constexpr std::uintptr_t enemyDamageDispatch=0x395360;
inline constexpr std::uintptr_t singleBulletDispatchCall=0x11a0aee;
inline constexpr std::uintptr_t npcTakeDamage=0x64ca50;
inline constexpr std::uintptr_t positionalHitReturn=0x64cc98;
inline constexpr std::uintptr_t objectLocator=0xd45510;
inline constexpr std::uintptr_t worldClockMultiplier=0x423f00;
inline constexpr std::uintptr_t gameClockNow=0xd3afb0;
inline constexpr std::uintptr_t playerHealth=0xc91b40;
inline constexpr std::uintptr_t playerTakeDamage=0xca8910;
inline constexpr std::uintptr_t buddyPathUpdateCall=0xb0ed33;
inline constexpr std::uintptr_t buddyPathUpdate=0xb107a0;
inline constexpr std::uintptr_t playerPathUpdateCall=0xb0ed3b;
inline constexpr std::uintptr_t playerPathUpdate=0xb123f0;
inline constexpr std::uintptr_t cameraHudQueryCall=0x824db2;
inline constexpr std::uintptr_t cameraHudQuery=0xf7a730;
inline constexpr std::uintptr_t conditionalHudCleanupCall=0xf7b71e;
inline constexpr std::uintptr_t hudCleanup=0x1f21570;
inline constexpr std::uintptr_t promptReceiverCall=0x87e2a9;
inline constexpr std::uintptr_t promptReceiver=0x1f21500;
inline constexpr std::uintptr_t promptDispatch=0x87e2b6;
inline constexpr std::uintptr_t promptSkip=0x87e2e9;
inline constexpr std::uintptr_t actorLookupCompare=0xe52000;
inline constexpr std::uintptr_t actorLookupNext=0xe52006;
inline constexpr std::uintptr_t layerPlaybackDispatch=0x1880412;
inline constexpr std::uintptr_t layerQueryFalse=0x188042a;
inline constexpr std::uintptr_t widgetFirstChildCall=0x1e544e4;
inline constexpr std::uintptr_t widgetFirstChild=0x1340b10;
inline constexpr std::uintptr_t attachmentCall=0xdbb2bb;
inline constexpr std::uintptr_t attachments=0x1ceb380;
inline constexpr std::uintptr_t modelJoint=0x1353e10;
inline constexpr std::uintptr_t worldJoint=0x1353b80;
inline constexpr std::uintptr_t frameCall=0x2bb67b;
inline constexpr std::uintptr_t frameCallee=0x1d065e0;
inline constexpr std::uintptr_t nameCall=0xdb0093;
inline constexpr std::uintptr_t initNameCall=0xdb19f9;
inline constexpr std::uintptr_t seatNames=0xdb19c5;
inline constexpr std::uintptr_t nameCallee=0x1342320;
inline constexpr std::uintptr_t firstHub=0x104ce50;
inline constexpr std::uintptr_t storeHub=0x104be10;
inline constexpr std::uintptr_t scriptStoreHub=0x1050595;
inline constexpr std::uintptr_t setRoot=0x1dc93c0;
inline constexpr std::uintptr_t infectedNavigationStep=0x1d4ed90;
inline constexpr std::uintptr_t retireHandle=0x1341480;
inline constexpr std::uintptr_t widgetFind=0x1e51810;
inline constexpr std::uintptr_t taskSelect=0x1b73b10;
inline constexpr std::uintptr_t findDefinition=0x1c31df0;
inline constexpr std::uintptr_t setRunInfo=0x104c440;
inline constexpr std::uintptr_t setDifficulty=0x424240;
inline constexpr std::uintptr_t currentSymbol=0xd64710;
inline constexpr std::uintptr_t broadcast=0x1650830;
inline constexpr std::uintptr_t scriptInHub=0x104fc60;
inline constexpr std::uintptr_t scriptPaused=0xd542f0;
inline constexpr std::uintptr_t spawnRegistration=0xdc22e9;
inline constexpr std::uintptr_t spawnOptions=0xdc248b;
inline constexpr std::uintptr_t slotFromSpawn=0xdc2306;
inline constexpr std::uintptr_t nameArgs=0xdb007d;
inline constexpr std::uintptr_t readFocus=0x1b3e830;
inline constexpr std::uintptr_t takeFocus=0x1ffa270;
inline constexpr std::uintptr_t cameraAssist=0x824940;
inline constexpr std::uintptr_t assistCall=0x81f2b8;
inline constexpr std::uintptr_t pickCamera=0xc5d7c0;
inline constexpr std::uintptr_t addListener=0x1a52c90;
inline constexpr std::uintptr_t removeListener=0x1a53630;
inline constexpr std::uintptr_t addListenerCall=0x1e5f028;
inline constexpr std::uintptr_t removeListenerTail=0x1e5f1e1;
inline constexpr std::uintptr_t listenerOwnerStore=0x1e5f00c;
inline constexpr std::uintptr_t listenerNode=0x380a398;
inline constexpr Pin pins[]={
    {controllerVelocity,0xa64132b13612bf2dULL},
    {enemyDamageDispatch,0x939e11d427358fe3ULL},
    {singleBulletDispatchCall,0x42d80d5826f6354bULL},
    {npcTakeDamage,0xf3c662e8587cc093ULL},
    {objectLocator,0x488276f111f51d31ULL},
    {worldClockMultiplier,0x465ac3e49d3cfadeULL},
    {gameClockNow,0x63da9e6f9806db2bULL},
    {playerHealth,0x6fda10fb8c949186ULL},
    {playerTakeDamage,0x031f7f45bccea3bdULL},
    {buddyPathUpdateCall,0x0dacff2fe7864448ULL},
    {buddyPathUpdate,0x16e373f7cb47c481ULL},
    {playerPathUpdateCall,0xc682394092aed1cfULL},
    {playerPathUpdate,0x762f6d54ae161357ULL},
    {cameraHudQueryCall,0x0f57bb02dfb31bf5ULL},
    {cameraHudQuery,0x2acd539c67062037ULL},
    {conditionalHudCleanupCall,0x834e905282953932ULL},
    {hudCleanup,0x0bb20d549d04b2beULL},
    {promptReceiverCall,0xf4fc4be4201a084eULL},
    {promptReceiver,0x05c3d17f82e99b97ULL},
    {promptDispatch,0x269ff27ff885bd64ULL},
    {promptSkip,0x887ca64d66139391ULL},
    {actorLookupCompare,0x72196c536f267c30ULL},
    {actorLookupNext,0xde8e7cd4045fcc35ULL},
    {0x1880400,0x4dc04d2e9d48f3bdULL}, // Layer and current playback lookups
    {layerPlaybackDispatch,0x27eb74415c8c1a25ULL},
    {layerQueryFalse,0x7cff16d5ec36516cULL},
    {widgetFirstChildCall,0x548c84903307c252ULL},
    {widgetFirstChild,0xebb577a27b4ebea7ULL},
    {attachmentCall,0xc80a2de285d69175ULL},
    {attachments,0x693afc7d03b65582ULL},
    {modelJoint,0xb90a5a52e9fdd0caULL},
    {worldJoint,0xb7227852e86092d4ULL},
    {frameCall,0x7177dda6216709b4ULL},
    {frameCallee,0x7a2e0b0887703473ULL},
    {nameCall,0x9464a20105a2c595ULL},
    {initNameCall,0x848a40d667c6cae5ULL},
    {seatNames,0x85ef1546d61395f1ULL},
    {nameCallee,0x32c3188333e252ecULL},
    {firstHub,0x3dae458ca676990bULL},
    {storeHub,0x52bafe594efcecf2ULL},
    {scriptStoreHub,0x6ecac15b010ebd1fULL},
    {setRoot,0xd876ce32c60310f9ULL},
    {infectedNavigationStep,0xa7c6a58a9bd87134ULL},
    {0x1d59828,0x1e2e1ade18b549f8ULL}, // navigation caller consumes the returned world locator
    {0x1d5987f,0xfa19e1d055466b26ULL}, // caller's locator-valid flag
    {retireHandle,0xecd5a4b78809947dULL},
    {widgetFind,0xb80cb8dc81d115e4ULL},
    {taskSelect,0x35594c143e8c4767ULL},
    {findDefinition,0x8e15c01b112a67cbULL},
    {setRunInfo,0x900b26d9f4f02d9aULL},
    {setDifficulty,0xa4a6ebc0c18ae7f9ULL},
    {currentSymbol,0x1e1928617b184694ULL},
    {broadcast,0xb6be265e4bf38af1ULL},
    {scriptInHub,0xcfea16fa2062b633ULL},
    {scriptPaused,0x1e7c9beb1225ea69ULL},
    {spawnRegistration,0x603facf49695b57dULL},
    {spawnOptions,0xe004795763b99b2aULL},
    {slotFromSpawn,0x6332f54787afcfa4ULL},
    {nameArgs,0xbbd787e4bcd70489ULL},
    {readFocus,0x6a9e83eb559ccc5aULL},
    {takeFocus,0x7699b3e372b6c0bfULL},
    {cameraAssist,0x354ccb3471b67d51ULL},
    {assistCall,0x7d0222e6b03b6439ULL},
    {pickCamera,0x7453f39e7bcaae5aULL},
    {addListener,0x302125ab6e6069f7ULL},
    {removeListener,0x42064fd1ccd376fcULL},
    {addListenerCall,0x4c3f035774c92a25ULL},
    {removeListenerTail,0x58d470317bc70c70ULL},
    {listenerOwnerStore,0x63521d22868006feULL},
};
inline bool Matches(std::uintptr_t base, Pin p) {
    std::array<unsigned char,32> bytes{};
    if(!native_join::native::ReadBytes(base+p.at,bytes.data(),bytes.size()))return false;
    std::uint64_t h=14695981039346656037ULL; for(auto b:bytes)h=(h^b)*1099511628211ULL;
    if(h!=p.hash)::standalone::start_report::Note(p.at,bytes.size());
    return h==p.hash;
}
}
