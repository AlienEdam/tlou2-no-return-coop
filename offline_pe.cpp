// Exercise startup against a private image mapping. This executable does not
// run any instruction from the mapped game or open a game process.
#include <windows.h>
#include <array>
#include <cstdint>
#include <cstdio>
#include <string>
#include "src/player_dodge_callback.hpp"
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string_view>
#include <type_traits>
#include <tuple>
#include "MinHook.h"
#include "src/script_clock.hpp"
#include "src/r20_off_guard_core.hpp"
namespace standalone {bool PhysicalMeleePlacementReady();bool VerifyEnemyStuns(std::uintptr_t);bool VerifyPlayerMeleeParticipants(std::uintptr_t);bool VerifyEnemyHealthMethods(std::uintptr_t base);bool Prepare(std::uintptr_t base,bool withPractice,std::string_view imageHash);bool VerifyPlayerLocator(std::uintptr_t base);bool VerifyPlayerRootCommit(std::uintptr_t base);bool VerifyEnemyAwareness(std::uintptr_t base);bool VerifyEnemyContinuation(std::uintptr_t base);bool VerifyEnemyDeathPresentation(std::uintptr_t base);bool VerifyPeerDeathDamage(std::uintptr_t base);bool VerifyPlayerDodge(std::uintptr_t base);bool VerifyPlayerFeedback(std::uintptr_t base);bool VerifyAssaultClocks(std::uintptr_t base);bool VerifyAssaultHud(std::uintptr_t base);bool VerifyEnemyWeapons(std::uintptr_t base);bool VerifyEnemyShots(std::uintptr_t base);}
namespace standalone {bool VerifyThrowableRanges(std::uintptr_t);bool VerifyFlamethrower(std::uintptr_t);bool VerifyStaticBulletSurface(std::uintptr_t);}
namespace boundary_support {std::string FileHash(const std::wstring& path);}
namespace dodge_callback=standalone::player_dodge::dodge_callback;
static bool ReadDodgeCalls(std::uintptr_t base,const char* profile){
    for(const auto site:{dodge_callback::MergeCall,dodge_callback::EventCall}){
        const auto* bytes=reinterpret_cast<const unsigned char*>(base+site);
        if(bytes[0]!=0xe8)return false;
        std::printf("r164 %s mapped call %llx: %02x %02x %02x %02x %02x\n",profile,
            static_cast<unsigned long long>(site),static_cast<unsigned>(bytes[0]),
            static_cast<unsigned>(bytes[1]),static_cast<unsigned>(bytes[2]),
            static_cast<unsigned>(bytes[3]),static_cast<unsigned>(bytes[4]));
    }
    return true;
}
using Verify=bool(*)(std::uintptr_t);
static bool RejectAltered(std::uintptr_t base,std::uintptr_t rva,Verify verify){
    // This SEC_IMAGE is private to the fixture. Never change the file on disk.
    auto* address=reinterpret_cast<volatile std::uint8_t*>(base+rva);
    auto* page=const_cast<std::uint8_t*>(address);
    DWORD old{},ignored{};
    if(!VirtualProtect(page,1,PAGE_EXECUTE_WRITECOPY,&old))return false;
    const auto saved=*address;
    *address=static_cast<std::uint8_t>(saved^1);
    const bool refused=!verify(base);
    *address=saved;
    return VirtualProtect(page,1,old,&ignored)&&refused&&verify(base);
}
extern "C" {std::uintptr_t TestPromptDispatch(void*);extern void* StandalonePromptResume;extern void* StandalonePromptSkip;extern std::uint64_t StandaloneMissingPrompts;}
extern "C" {std::uintptr_t StandaloneCheckActorEntry(void*);extern void* StandaloneActorLookupResume;extern void* StandaloneActorLookupNext;extern std::uint64_t StandaloneEmptyActorEntries;}
static std::uintptr_t WithReceiver(void*) {return 412;}
static std::uintptr_t WithoutReceiver(void*) {return 19;}
extern "C" {
    unsigned TestLayerPlaybackQuery(void*);
    void TestLayerPlaybackPresent();
    extern void* StandaloneLayerPlaybackResume;
    extern void* StandaloneLayerQueryFalse;
    extern std::uint64_t StandaloneEmptyLayerPlaybacks;
}
struct PlaybackSample {unsigned result; unsigned queries;};
extern "C" unsigned RecordLayerPlaybackResult(PlaybackSample* playback) {
    ++playback->queries;
    return playback->result;
}
static unsigned MissingPlaybackResult() {return 0;}
static bool CheckLayerPlaybackQuery(std::uintptr_t base) {
    if(StandaloneLayerQueryFalse!=reinterpret_cast<void*>(base+0x188042a)||!StandaloneLayerPlaybackResume)return false;
    // These continuations belong to this offline executable. The mapped game is never executed.
    StandaloneLayerPlaybackResume=reinterpret_cast<void*>(&TestLayerPlaybackPresent);
    StandaloneLayerQueryFalse=reinterpret_cast<void*>(&MissingPlaybackResult);
    PlaybackSample active{1,0},inactive{0,0};
    const auto before=StandaloneEmptyLayerPlaybacks;
    if(TestLayerPlaybackQuery(nullptr)!=0||StandaloneEmptyLayerPlaybacks!=before+1)return false;
    if(TestLayerPlaybackQuery(&active)!=1||TestLayerPlaybackQuery(&inactive)!=0)return false;
    if(active.queries!=1||inactive.queries!=1||StandaloneEmptyLayerPlaybacks!=before+1)return false;
    std::cout<<"PASS r143 empty animation playback and original valid results\n";
    return true;
}
int wmain(int argc,wchar_t** argv) {
    const bool ordinary=argc==4&&std::wstring_view(argv[3])==L"--ordinary";
    if(argc!=3&&!ordinary)return 1;
    const auto file=CreateFileW(argv[1],GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    if(file==INVALID_HANDLE_VALUE)return 2;
    const auto image=CreateFileMappingW(file,nullptr,PAGE_READONLY|SEC_IMAGE,0,0,nullptr);
    if(!image)return 3;
    const auto base=reinterpret_cast<std::uintptr_t>(MapViewOfFile(image,FILE_MAP_READ,0,0,0));
    if(!base)return 4;
    // The final byte in each range lies beyond the first verifier buffer.
    for(const auto at:{0xc58c19,0x11c6c28})
        if(!RejectAltered(base,at,&standalone::VerifyThrowableRanges))return 203;
    for(const auto at:{0xd430f0,0xd61310,0xd4f310,0x1eed490,0x1eee500,0x114e7a0})
        if(!RejectAltered(base,at,&standalone::VerifyFlamethrower))return 201;
    for(const auto at:{0x11a7d00,0x11a27c0,0x11a4a40,0x11a7410,0x11a8990,0x1d042e0})
        if(!RejectAltered(base,at,&standalone::VerifyStaticBulletSurface))return 202;
    if(!standalone::VerifyPlayerLocator(base)||!standalone::VerifyPlayerRootCommit(base))return 80;
    if(ordinary){
        // A simultaneous second view cannot occupy the same virtual address.
        const auto second=reinterpret_cast<std::uintptr_t>(MapViewOfFile(image,FILE_MAP_READ,0,0,0));
        if(!second)return 82;
        const bool secondVerified=second!=base&&standalone::VerifyEnemyHealthMethods(second)&&standalone::VerifyPlayerLocator(second)&&standalone::VerifyPlayerRootCommit(second)&&standalone::VerifyEnemyDeathPresentation(second)&&standalone::VerifyPeerDeathDamage(second)&&standalone::VerifyPlayerDodge(second)&&standalone::VerifyPlayerFeedback(second)&&standalone::VerifyAssaultClocks(second)&&standalone::VerifyAssaultHud(second)&&standalone::VerifyEnemyWeapons(second)&&standalone::VerifyEnemyShots(second);
        UnmapViewOfFile(reinterpret_cast<void*>(second));
        if(!secondVerified)return 82;
        if(!standalone::VerifyEnemyHealthMethods(base))return 96;
        for(const auto offset:{0x18,0x20,0x58})
            if(!RejectAltered(base,0x2fc1050+offset,&standalone::VerifyEnemyHealthMethods))return 96;
        if(!standalone::VerifyPeerDeathDamage(base))return 97;
        constexpr std::array<unsigned,12> deathDamagePins{0x6304c1,0x1270a80,0x4a8d90,0x1d4fbb0,0x1fec030,0x1fec2c0,
            0x2affea8,0x2b9e658+0x12f0,0x2b9c020+0x12f0,0x2badd30+0x12f0,0x2fc1050+0xb8,0x2fc1050+0xc8};
        for(const auto rva:deathDamagePins)if(!RejectAltered(base,rva,&standalone::VerifyPeerDeathDamage))return 98;
        if(!standalone::VerifyEnemyDeathPresentation(base))return 88;
        for(const auto rva:{0x3f24d0,0x2b9e658+0xce0,0x2b9c020+0xce0,0x2badd30+0xce0})
            if(!RejectAltered(base,rva,&standalone::VerifyEnemyDeathPresentation))return 89;
        constexpr std::array<std::uintptr_t,9> shotPins{0x118cef0,0x4e2be0,0x117db50,0x1183570,0x1161a40,0x4e48fb,0x11a0ac0,0x2da3df0+0xc68,0x2dae510+0xc68};
        for(const auto at:shotPins)if(!RejectAltered(base,at,&standalone::VerifyEnemyShots))return 99;
        constexpr std::array<std::uintptr_t,8> weaponPins{0x4f29b0,0x6810f0,0x4f1a6a,0x1d62620,0x1d505f0,0x2badd30+0xd38,0x2b9e658+0xd38,0x2bd3050+0x1b0};
        for(const auto at:weaponPins)if(!RejectAltered(base,at,&standalone::VerifyEnemyWeapons))return 97;
        constexpr std::array<std::uintptr_t,8> timerPins{0x1e221a0,0x1e22280,0x1e2230d,0x1e2233d,0x1574c00,0x1e1b020,0x2af562c,0x1e222b7};
        if(!standalone::VerifyAssaultClocks(base))return 119;
        for(const auto rva:timerPins)if(!RejectAltered(base,rva,&standalone::VerifyAssaultClocks))return 120;
        if(!standalone::VerifyAssaultHud(base)||!RejectAltered(base,0x16528f0,&standalone::VerifyAssaultHud))return 94;
        if(!standalone::VerifyPlayerFeedback(base))return 92;
        constexpr std::array<std::uintptr_t,17> feedbackPins{0xb7e290,0xb7c7a2,0xf1b070,0xb7f1d8,0xee1030,0xee10b5,0xee24df,0x1477f50,0xd52ff5,0x1f23310,0x1fec030,0x1fecf70,0xdabea0,0xedcb90,0x2fc1050+0x58,0x2fc1050+0xb8,0x2d29af8};
        for(const auto rva:feedbackPins)if(!RejectAltered(base,rva,&standalone::VerifyPlayerFeedback))return 93;
        constexpr std::array<unsigned,10> participants{0xe7a1e4,0xe7a0e4,0xe7a10e,0xe79efc,0xe5266c,0xe41bf3,0xefb282,0xefaf60,0xefb015,0xe52a40};
        if(!standalone::VerifyPlayerMeleeParticipants(base))return 121;
        for(auto rva:participants)if(!RejectAltered(base,rva,&standalone::VerifyPlayerMeleeParticipants))return 122;
        if(!standalone::VerifyPlayerDodge(base))return 90;
        for(const auto rva:{0xef9de0,0xe7a364,0xd45510})if(!RejectAltered(base,rva,&standalone::VerifyPlayerDodge))return 91;
        if(!standalone::VerifyEnemyContinuation(base))return 86;
        for(const auto rva:{0xefb4f0,0xefb1f6})if(!RejectAltered(base,rva,&standalone::VerifyEnemyContinuation))return 87;
        if(!standalone::VerifyEnemyStuns(base))return 123;
        for(const auto rva:{0x640210,0x210a0e0,0x210a370,0x210a850,0xd52500,0x210b190})
            if(!RejectAltered(base,rva,&standalone::VerifyEnemyStuns))return 124;
        if(!standalone::VerifyEnemyAwareness(base))return 84;
        for(const auto rva:{0x6c8b70,0x6c8cc0,0x63ebd5,0x6412d0,0x641438})
            if(!RejectAltered(base,rva,&standalone::VerifyEnemyAwareness))return 85;
        for(const auto rva:{0x133d870,0x1dc9320,0x2cfc988+0x210})
            if(!RejectAltered(base,rva,&standalone::VerifyPlayerLocator))return 81;
        constexpr std::array<std::uintptr_t,6> rootPins{0xdb7ffd,0x1dc9470,0xb0dde0,0x90a110,0x1fec2c0,0xec5d60};
        for(const auto rva:rootPins)if(!RejectAltered(base,rva,&standalone::VerifyPlayerRootCommit))return 83;
        // Read the exact sites before and after normal startup on a second, independent mapping.
        constexpr std::array<std::uintptr_t,74> gameplay{0xed04aa,0xc248e2,0xcb83c0,0xce95b4,0xec8ca9,dodge_callback::MergeCall,dodge_callback::EventCall,0x1880412,0x114e7a0,0x11a7410,0x11a8990,0x1d042e0,0x11a7d00,0x11a27c0,0x11a4a40,0x8808f0,0x1341470,0x1bbb570,0xc5a200,0x11cb7d0,0x1182940,0x117f850,0x118cef0,0x428b40,0xd21570,0xd27cd0,0xdc38e0,0x11c6420,0x1dd7630,0x11d1bb0,0x1189f30,0xefb282,0xe7a1e4,0x1e221a0,0x6810f0,0x16528f0,0xb7e290,0xf1b070,0xee1030,0x1477f50,0x1f23310,0xef9de0,0x6e3763,0xefb4f0,0xe7a364,0xdb7ffd,0x1ceb380,0x2b794e,0xcd3d50,0x48b990,0x5a07d0,0xeb9e78,0xeb828b,0xeb82e1,0x2b9f79,0xec8270,0xec8342,0xec82d9,0xec7bb0,0xe52718,0x6e259e,0x6e36f0,0xe41c11,0xe5265e,0x68dc14,0x6918c4,0x689266,0x68dbea,0x68dc94,0x69189a,0x691944,0x6e2d00,0x1b0a970,standalone::r20_off_guard::OffGuardRva};
        constexpr std::array<std::uintptr_t,13> practiceOnly{0xe41fe3,0xe4225e,0xe4264a,0xe422b3,0xe426a3,0xe8ecdf,0xe41fbe,0x68dc68,0x691918,0xe427b1,0xe409f9,0xe40028,0xe4004f};
        constexpr std::array<std::uintptr_t,5> stockCamera{0xeb8120,0x1b25190,0xedcb90,0xedd34a,0xedd0bf};
        auto snapshot=[base](const auto& addresses){
            std::array<std::array<unsigned char,5>,std::tuple_size_v<std::remove_cvref_t<decltype(addresses)>>> bytes{};
            for(std::size_t i=0;i<addresses.size();++i)std::memcpy(bytes[i].data(),reinterpret_cast<void*>(base+addresses[i]),5);
            return bytes;
        };
        const auto cameraBefore=snapshot(stockCamera);
        const auto ordinaryBefore=snapshot(gameplay);const auto diagnosticBefore=snapshot(practiceOnly);
        if(!standalone::Prepare(base,false,boundary_support::FileHash(argv[1]))||!standalone::PhysicalMeleePlacementReady()||MH_EnableHook(MH_ALL_HOOKS)!=MH_OK)return 23;
        if(!dodge_callback::ready){std::cerr<<dodge_callback::LastRefusal()<<"\n";return 206;}
        if(!ReadDodgeCalls(base,"ordinary"))return 205;
        const auto applied=snapshot(gameplay);
        for(std::size_t i=0;i<gameplay.size();++i)if(applied[i]==ordinaryBefore[i])return 24;
        if(snapshot(practiceOnly)!=diagnosticBefore||snapshot(stockCamera)!=cameraBefore)return 25;
        if(MH_DisableHook(MH_ALL_HOOKS)!=MH_OK||MH_Uninitialize()!=MH_OK)return 26;
        if(snapshot(gameplay)!=ordinaryBefore||snapshot(practiceOnly)!=diagnosticBefore||snapshot(stockCamera)!=cameraBefore)return 27;
        if(!CheckLayerPlaybackQuery(base))return 204;
        UnmapViewOfFile(reinterpret_cast<void*>(base));CloseHandle(image);CloseHandle(file);
        std::ofstream out{std::filesystem::path(argv[2])};
        out<<"{\"passed\":true,\"profile\":\"ordinary\",\"physicalMeleePlacementReady\":true,\"playerGunHookEntries\":6,\"molotovHookEntries\":4,\"mineHookEntries\":5,\"throwableFullRangeTailChecks\":2,\"flamePhysicalHookEntries\":1,\"flameTamperChecks\":6,\"surfaceHookEntries\":6,\"surfaceTamperChecks\":6,\"arrowBurstHookEntries\":1,\"playerLocatorTamperCases\":3,\"enemyStunPinChecks\":6,\"enemyAwarenessPinChecks\":5,\"enemyContinuationPinChecks\":2,\"enemyDeathPredicatePinChecks\":4,\"enemyHealthMethodChecks\":3,\"peerDeathDamagePinChecks\":"<<deathDamagePins.size()<<",\"peerDeathAmount\":10000,\"playerDodgePinChecks\":3,\"playerParticipantPinChecks\":10,\"enemyWeaponPinChecks\":8,\"enemyShotPinChecks\":9,\"assaultTimerPinChecks\":8,\"assaultHudPinChecks\":1,\"playerHitFeedbackPinChecks\":17,\"playerRootCommitTamperCases\":"<<rootPins.size()<<",\"secondRetailImageView\":true,\"gameplaySites\":"<<gameplay.size()
           <<",\"stunnedRunnerPromptInstalledAndRestored\":true,\"ownerMeleeCameraSitesVerified\":true,\"stockMeleeCameraPathsIntact\":true,\"practiceOnlySitesLeftStock\":"<<practiceOnly.size()<<",\"emptyLayerPlaybackGuard\":true,\"gameInstructionsExecuted\":false}\n";
        out.close();if(!out)return 28;
        std::cout<<"PASS ordinary standalone AI and melee hooks active with practice observers disabled\n";
        return 0;
    }
    // Inspect entry and per-call hooks that belong to different game systems.
    namespace offGuard=standalone::r20_off_guard;
    constexpr std::array<std::uintptr_t,106> sites={0xc248e2,0xcb83c0,0xce95b4,0xec8ca9,0x1880412,0x114e7a0,0x11a7410,0x11a8990,0x1d042e0,0x11a7d00,0x11a27c0,0x11a4a40,0x8808f0,0x1341470,0x1bbb570,0xc5a200,0x11cb7d0,0x1182940,0x117f850,0x118cef0,0x428b40,0xd21570,0xd27cd0,0xdc38e0,0x11c6420,0x1dd7630,0x11d1bb0,0x1189f30,0xdb7ffd,0x2b794e,0xcd3d50,0x48b990,0x5a07d0,0xeb9e78,0xeb828b,0xeb82e1,0x2b9f79,0xec8270,0xec8342,0xec82d9,0xec7bb0,0xe52718,0x6e259e,0xe41c11,0xe5265e,0xe41fe3,0xe4225e,0xe4264a,0xe422b3,0xe426a3,0xe8ecdf,0x2bb67b,0xdb0093,0xdb19f9,0x81f2b8,0x1e5f028,0xc5d7c0,0x104c440,0x1650830,0x1ceb380,0x87e2b6,0x824db2,0xf7b71e,0xb0ed33,0xb0ed3b,0x6295a0,0x402a60,0x395360,0x17b9980,0xe52000,0x1e544e4,0x1feb9a0,0x11b6ed0,0x1feb7d0,0x1fecf70,0x1613510,0x14427a0,0x6a3170,0x4fc3a0,0x1d58840,0xe08ce4,0x1bc5290,0x509190,0x14cd790,0x334940,0x1eee910,0xe70be0,0xe70b90,offGuard::OffGuardRva,0x6e2d00,0x1b0a970,0x689266,0x6e36f0,0xe41fbe,0x68dc68,0x691918,0x68dbea,0x68dc94,0x69189a,0x691944,0x68dc14,0x6918c4,0xe427b1,0xe409f9,0xe40028,0xe4004f};
    // Cache release, heap check, native teardown and the next player update retain their original code.
    constexpr std::array<std::uintptr_t,41> nativeSites={dodge_callback::MergeCall,dodge_callback::EventCall,0xeb8120,0x1b25190,0xedcb90,0xedd34a,0xedd0bf,0x16e7c0,0xec82a7,0xec82bb,0xec8356,0xec7ba0,0xed09a0,0xec83a0,0xe62100,0xe36eb0,0x133da80,0x6e0f10,0xe52590,0xdabea0,0xe94b30,0xede220,0xe8ecd0,0x1357770,0x4b5bc0,0x1257fc4,0xb0efb5,0xb0f0b5,0xb0ed43,0x1699bd0,0x63eb30,0x63dfe0,0x641130,0x4892d0,0xe41b10,0xe51b50,0x3ab4f0,0xda9320,0x68a3f0,0xe3f760,0xe40a90};
    std::array<std::array<unsigned char,5>,nativeSites.size()> nativeBefore{};
    for(std::size_t i=0;i<nativeSites.size();++i)std::memcpy(nativeBefore[i].data(),reinterpret_cast<void*>(base+nativeSites[i]),5);
    std::array<std::array<unsigned char,5>,sites.size()> before{};
    for(std::size_t i=0;i<sites.size();++i)std::memcpy(before[i].data(),reinterpret_cast<void*>(base+sites[i]),5);
    if(!standalone::Prepare(base,true,boundary_support::FileHash(argv[1]))){std::cerr<<"retail preparation refused\n";return 5;}
    const auto* header=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS64*>(base+header->e_lfanew);
    const auto slot=*reinterpret_cast<const std::uintptr_t*>(base+offGuard::InfectedTable+offGuard::OffGuardSlot);
    if(slot!=base+offGuard::OffGuardRva&&slot!=nt->OptionalHeader.ImageBase+offGuard::OffGuardRva){
        std::cerr<<"infected off-guard table differs from r97\n";return 19;
    }
    const auto directory=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    const auto* functions=reinterpret_cast<const RUNTIME_FUNCTION*>(base+directory.VirtualAddress);
    auto fullEntry=[&](std::uintptr_t entry,std::size_t size){
        for(std::size_t i=0;i<directory.Size/sizeof(*functions);++i)
            if(functions[i].BeginAddress==entry)return functions[i].EndAddress==entry+size;
        return false;
    };
    using namespace standalone::script_clock;
    const auto clockAt=reinterpret_cast<std::uintptr_t>(native.current)-base;
    const auto rateAt=reinterpret_cast<std::uintptr_t>(native.multiplier)-base;
    if(clockAt!=0xd3afb0||rateAt!=0x423f00||!fullEntry(clockAt,0xa5)||!fullEntry(rateAt,0x13b)||
       !fullEntry(encounter_join_pin::PlayerHealthEntry.rva,0x9b)||!fullEntry(encounter_join_pin::TakeDamageEntry.rva,0x16f)){
        std::cerr<<"script wrappers must start at complete retail functions\n";return 14;
    }
    if(!fullEntry(0xeb8120,0x1f5)||!fullEntry(0x1b25190,0x176)||!fullEntry(0xedd010,0x1b4))return 31;
    if(!fullEntry(0xec8270,0x26)||!fullEntry(0xec7bb0,0x38)||!fullEntry(0xec83a0,0x18)||!fullEntry(0xe36eb0,0xa4a))return 30;
    if(!fullEntry(0x6e0f10,0x60)||!fullEntry(0x6e2272,0x6b)||!fullEntry(0x1ff4810,0x87)||
       !fullEntry(0x1ff48a0,0x21)||!fullEntry(0xe52590,0x25)||!fullEntry(0xe94b30,0x150))return 29;
    if(!fullEntry(0x689040,0x304)||!fullEntry(0x682640,0xa5))return 20;
    if(!fullEntry(0xe41b10,0x206e)||!fullEntry(0xe51b50,0x7e)||!fullEntry(0x68da90,0x27d)||
       !fullEntry(0x691880,0xf3)||!fullEntry(0xda9320,0x90)||!fullEntry(0x68a3f0,0x363)||
       !fullEntry(0xe3f760,0x11cd)||!fullEntry(0xe40a90,0xc8))return 21;
    constexpr std::array<unsigned char,6> onePlayer={0xb8,1,0,0,0,0xc3};
    if(std::memcmp(reinterpret_cast<const void*>(base+0x3ab4f0),onePlayer.data(),onePlayer.size()))return 22;
    if(!fullEntry(0xc92c90,0x2c9)||!fullEntry(0x416100,0xeb)||!fullEntry(0xbdb720,0x7e)||
       !fullEntry(0xbde850,0xaf)||!fullEntry(0xd9c920,0x239)||!fullEntry(0xdabea0,0x87))return 17;
    if(!fullEntry(0x1feb9a0,0x92)||!fullEntry(0x1d4fbb0,0x41)||!fullEntry(0xe7c350,0xa0)||
       !fullEntry(0xe7c4a0,0xae)||!fullEntry(0xe7c550,0xae)||!fullEntry(0x11b6ed0,0x914)||
       !fullEntry(0x1feb7d0,0x1cb)||!fullEntry(0x1fecf70,0x84))return 18;
    if(MH_EnableHook(MH_ALL_HOOKS)!=MH_OK){std::cerr<<"enabling mapped hooks failed\n";return 6;}
    constexpr std::array<unsigned char,5> stockStunnedChoices{0x48,0x85,0xff,0x75,0x09};
    if(std::memcmp(reinterpret_cast<const void*>(base+0xed04aa),stockStunnedChoices.data(),stockStunnedChoices.size()))return 207;
    if(!ReadDodgeCalls(base,"practice"))return 205;
    for(std::size_t i=0;i<sites.size();++i)if(!std::memcmp(before[i].data(),reinterpret_cast<void*>(base+sites[i]),5))return 7;
    for(std::size_t i=0;i<nativeSites.size();++i)if(std::memcmp(nativeBefore[i].data(),reinterpret_cast<void*>(base+nativeSites[i]),5))return 13;
    if(MH_DisableHook(MH_ALL_HOOKS)!=MH_OK||MH_Uninitialize()!=MH_OK)return 8;
    for(std::size_t i=0;i<sites.size();++i)if(std::memcmp(before[i].data(),reinterpret_cast<void*>(base+sites[i]),5))return 9;
    if(StandalonePromptSkip!=reinterpret_cast<void*>(base+0x87e2e9)||!StandalonePromptResume)return 11;
    StandalonePromptResume=reinterpret_cast<void*>(&WithReceiver);StandalonePromptSkip=reinterpret_cast<void*>(&WithoutReceiver);
    if(TestPromptDispatch(nullptr)!=19||TestPromptDispatch(&before)!=412||StandaloneMissingPrompts!=1)return 12;
    if(StandaloneActorLookupNext!=reinterpret_cast<void*>(base+0xe52006)||!StandaloneActorLookupResume)return 15;
    StandaloneActorLookupResume=reinterpret_cast<void*>(&WithReceiver);
    StandaloneActorLookupNext=reinterpret_cast<void*>(&WithoutReceiver);
    if(StandaloneCheckActorEntry(nullptr)!=19||StandaloneCheckActorEntry(&before)!=412||StandaloneEmptyActorEntries!=1)return 16;
    if(!CheckLayerPlaybackQuery(base))return 204;
    UnmapViewOfFile(reinterpret_cast<void*>(base));CloseHandle(image);CloseHandle(file);
    std::ofstream result{std::filesystem::path(argv[2])};
    result<<"{\"passed\":true,\"allStartupHooksInstalledAndRemoved\":true,\"sampledSites\":"<<sites.size()
          <<",\"stunnedRunnerPromptLeftStock\":true,\"originalCommandSpawnAndLandingHooks\":true,\"legacyPaletteHookInactive\":true,\"partnerNavigationCallSitesVerified\":true,\"nativeCacheTeardownAndHeapCheckIntact\":true"
          <<",\"playerGunHookEntries\":6,\"molotovHookEntries\":4,\"mineHookEntries\":5,\"throwableFullRangeTailChecks\":2,\"flamePhysicalHookEntries\":1,\"flameTamperChecks\":6,\"surfaceHookEntries\":6,\"surfaceTamperChecks\":6,\"arrowBurstHookEntries\":1,\"audioCaptureAndNativeAwarenessPinsVerified\":true,\"productionClockTargetsAtFunctionStarts\":true,\"playerDamageTargetsAtFunctionStarts\":true"
          <<",\"equipmentTargetsAtFunctionStarts\":true,\"meleeFinishHookAndParticipantsVerified\":true"
          <<",\"infectedOffGuardSelectorVerified\":true,\"hostEnemyEvaluationHooksVerified\":true,\"intrinsicTargetAccessorIntact\":true,\"coordinatorCallSiteVerified\":true"
          <<",\"ownerMeleeCameraSitesVerified\":true,\"stockMeleeCameraPathsIntact\":true,\"hostDefenderSnapshotSiteVerified\":true,\"naturalPartnerProbeSitesVerified\":true,\"scopedNpcEventsVerified\":true,\"nativeParticipantOwnerVerified\":true,\"stockMeleeLeafSitesVerified\":true,\"coordinatorPlayerIterationVerified\":true,\"stockNpcCandidateSearchVerified\":true,\"stockClipRoleChecksVerified\":true"
          <<",\"infectedActorGuardBranchesTested\":true,\"nullPromptGuardBranchesTested\":true,\"gameProcessStarted\":false,\"emptyLayerPlaybackGuard\":true,\"gameInstructionsExecuted\":false}\n";
    result.close();if(!result)return 10;
    std::cout<<"PASS production startup hooks installed and restored on a private retail image mapping\n";
    return 0;
}
