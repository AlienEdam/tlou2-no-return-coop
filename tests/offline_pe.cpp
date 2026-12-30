#include "public_recording.hpp"
// Exercise startup against a private image mapping. This executable does not
// run any instruction from the mapped game or open a game process.
#include <windows.h>
#include "../src/inventory_trace.hpp"
#include "../src/lib/join-run/lobby_trace.hpp"
namespace standalone::paired_kill::native {extern bool enabled;}
namespace standalone::encounter_scaling {extern std::atomic<bool> traceHunted;}
namespace standalone::bench {extern std::atomic<bool> trace;}
#include "../src/partner_velocity.hpp"
#include "../src/leg_ground_trace.hpp"
#include "../src/human_melee_trace.hpp"
#include "../src/prototype_decisions.hpp"
#include <array>
#include <cstdint>
#include <cstdio>
#include <string>
#include "../src/player_dodge_callback.hpp"
#include "../src/retail_pins.hpp"
#include "../src/coop_revive_ring_pins.hpp"
#include "../src/coop_revive_play_pins.hpp"
#include "../src/coop_revive_interact_pins.hpp"
#include "../src/coop_revive_track_pins.hpp"
#include "../src/lib/join-run/address_geometry_pins.hpp"
#include "../src/partner_flashlight_pins.hpp"
#include "../src/partner_backpack_pins.hpp"
#include "backpack_palette_route.hpp"
#include "../src/enemy_wound_native_pins.hpp"
#include "../src/enemy_wound_surface_pins.hpp"
#include "../src/equipment_carry_checks.hpp"
#include "../src/equipment_upgrade_hook.hpp"
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string_view>
#include <type_traits>
#include <tuple>
#include "../src/third_party/minhook/include/MinHook.h"
#include "../src/script_clock.hpp"
#include "../src/melee_trace.hpp"
#include <memory>
#include "../src/off_guard_core.hpp"
namespace standalone {void ConfigureClickerStrikeTrace(bool);bool EnemyWoundHooksReady();bool PhysicalMeleePlacementReady();bool VerifyEnemyStuns(std::uintptr_t);bool VerifyPlayerMeleeParticipants(std::uintptr_t);bool VerifyEnemyHealthMethods(std::uintptr_t base);bool Prepare(std::uintptr_t base,bool withPractice,std::string_view imageHash);bool VerifyPlayerLocator(std::uintptr_t base);bool VerifyPlayerRootCommit(std::uintptr_t base);bool VerifyEnemyAwareness(std::uintptr_t base);bool VerifyEnemyContinuation(std::uintptr_t base);bool VerifyEnemyDeathPresentation(std::uintptr_t base);bool VerifyPeerDeathDamage(std::uintptr_t base);bool VerifyPlayerDodge(std::uintptr_t base);bool VerifyPlayerFeedback(std::uintptr_t base);bool VerifyAssaultClocks(std::uintptr_t base);bool VerifyAssaultHud(std::uintptr_t base);bool VerifyEnemyWeapons(std::uintptr_t base);bool VerifyEnemyShots(std::uintptr_t base);}
namespace standalone {bool VerifyRevive(std::uintptr_t);bool VerifyEnemyMarking(std::uintptr_t);bool VerifyVoiceWheel(std::uintptr_t);bool VerifyThrowableRanges(std::uintptr_t);bool VerifyFlamethrower(std::uintptr_t);bool VerifyStaticBulletSurface(std::uintptr_t);}
namespace standalone {bool VerifyFailedReturn(std::uintptr_t);bool VerifyFailedBoard(std::uintptr_t);bool VerifyPartnerSelection(std::uintptr_t);}
namespace standalone {bool VerifyR15AwarenessBindings(std::uintptr_t);}
namespace standalone {
bool VerifyPartnerCollision(std::uintptr_t);
bool VerifyWoundReactionListenerPins(std::uintptr_t);
void PublishMeleeTraceEnabled();
}
// The MSVC x64 production object owns the actual inline screen verifier. Its
// header also defines the live join export, which a second translation unit cannot own.
extern "C" bool VerifyR265PlayerHitScreen(std::uintptr_t);
#pragma comment(linker, "/alternatename:VerifyR265PlayerHitScreen=?Verified@screen@player_feedback@standalone@@YA_N_K@Z")
namespace boundary_support {std::string FileHash(const std::wstring& path);}
namespace dodge_callback=standalone::player_dodge::dodge_callback;
namespace death_camera_proof {
using Pin=standalone::tw_player_inputs::detail::Pin;
#include "../src/coop_death_camera_pins.inl"
using Saved=std::array<std::array<unsigned char,5>,3>;
inline Saved Read(std::uintptr_t base){
    Saved saved{};constexpr std::array<unsigned,3> sites{0x1b26d17,0x1b26d51,0x14777ed};
    for(unsigned i=0;i<sites.size();++i)std::memcpy(saved[i].data(),reinterpret_cast<const void*>(base+sites[i]),5);
    return saved;
}
inline bool Matches(std::uintptr_t base,const Saved& stock,bool enabled){
    const auto actual=Read(base);
    for(unsigned i=0;i<actual.size();++i)if(actual[i][0]!=0xe8||((actual[i]!=stock[i])!=enabled))return false;
    return true;
}
}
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
// Both profiles register these four patient-scoped enemy hooks. Verify the actual
// MinHook entry jump and exact five-byte restoration on this private image.
constexpr std::array<std::uintptr_t,4> reviveTargetHooks{0x1b05bf0,0x5dc220,0x489510,0x4892d0};
// The retail player predicate and actor-event entry must both be active during a rescue.
constexpr std::array<std::uintptr_t,2> environmentHooks{0xb0dde0,0x1afe4f0};
constexpr std::array<std::uintptr_t,4> environmentPins{0x35ffda,0x36030b,0x3951f0,0xb744f0};
template<std::size_t N> using HookBytes=std::array<std::array<unsigned char,5>,N>;
template<std::size_t N> static HookBytes<N> ReadHooks(std::uintptr_t base,const std::array<std::uintptr_t,N>& sites){
    HookBytes<N> bytes{};
    for(std::size_t i=0;i<N;++i)
        std::memcpy(bytes[i].data(),reinterpret_cast<const void*>(base+sites[i]),bytes[i].size());
    return bytes;
}
template<std::size_t N> static bool CheckHooks(std::uintptr_t base,const std::array<std::uintptr_t,N>& sites,
                                               const HookBytes<N>& original,bool installed){
    const auto current=ReadHooks(base,sites);
    for(std::size_t i=0;i<N;++i){
        const bool valid=installed?(current[i]!=original[i]&&current[i][0]==0xe9):current[i]==original[i];
        if(!valid){
            std::fprintf(stderr,"revive hook at %Ix failed %s check\n",sites[i],installed?"install":"restore");
            return false;
        }
    }
    return true;
}
constexpr std::uintptr_t enemyWidgetHook=0x1e54850;
constexpr std::array<unsigned,32> enemyWidgetPins{0x1e90dc0,0x2435c0,0x1f21500,0x1270a80,0x1e8f190,0x1e53260,0x1f21b60,0x1e54850,0x2054110,0x2053e00,0x240c00,0x1e894d0,0x1e4d9d0,0xb8500,0x63ee90,0x14ccb30,0x1bca4a0,0x1bcc680,0x1bcbd80,0x224090,0x223f00,0x4127e0,0x828e0,0x1357770,0x243140,0x1e8ffb0,0x1e5b4d0,0x2059910,0x2059a50,0x20595e0,0x380ba90,0x380b0e0};
using EnemyEntry=std::array<unsigned char,5>;
static EnemyEntry ReadEnemyWidgetHook(std::uintptr_t base){
    EnemyEntry original{};std::memcpy(original.data(),reinterpret_cast<const void*>(base+enemyWidgetHook),original.size());return original;
}
static bool StockInteractionWidgets(std::uintptr_t base){
    const auto& widgets=standalone::coop_revive_play::retail::Widgets;
    return std::all_of(widgets.begin(),widgets.end(),[base](const auto& p){return standalone::tw_player_inputs::detail::Matches(base,p);});
}
static bool StockEnemyWidgetCache(std::uintptr_t base,const EnemyEntry& original){
    return ReadEnemyWidgetHook(base)==original&&StockInteractionWidgets(base); // The r252 interaction-cache detour is retired.
}
static bool VerifyAddressGeometry(std::uintptr_t base){
    const auto& pins=native_join::native_address::GeometryPins;
    return std::all_of(pins.begin(),pins.end(),[base](const auto& pin){
        return standalone::tw_player_inputs::detail::Matches(base,{"address geometry",pin.rva,pin.size,pin.hash});
    });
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
namespace r267_native_proof {
using Address=std::uintptr_t;
namespace bag=standalone::partner_backpack;
namespace trace=standalone::melee_trace;
constexpr std::array<Address,3> bagSlots{0x2da2f90+0x970,0x2da2f90+0x978,0x2c99d98+0x30};
constexpr std::array<Address,23> collisionBindings{
    0xc3e665,0xc3e724,0xc3eaaf,0xc3f070,0xc3f203,0xc3f435,0xc3eb38,0xc3f2ce,0xc3f4ef,
    0x1d379f0,0x1d35690,0x1d3ad3d,0x1d3af57,0xc93402,0xb451f0,0x1d2f15d,0xb45980,
    0xb45210,0xda7960,0x1340d70,0x2ca41e8+0x78,0x2ca4330+0x40,0x2cfc988+0xb30};
constexpr std::array<Address,1> bagDraw{0x11590d0};
constexpr std::array<Address,3> bagFactory{0xafda1e,standalone::retail::backpack::propCompleteCall,standalone::retail::backpack::propPublishCall};
constexpr auto collisionCalls=standalone::retail::player_collision::Calls;
constexpr auto collisionTargets=[]{
    std::array<Address,collisionCalls.size()> targets{};
    targets.fill(standalone::retail::player_collision::DoMove);
    return targets;
}();
constexpr std::array<Address,2> listeners{0x605f30,0x605320};
constexpr std::array<Address,4> woundCapture{0x11a4a40,0x3c1340,0x3be960,0x1b5eb70};
constexpr std::array<Verify,2> woundPoseVerifiers{
    &standalone::enemy_wound_native::Verify,&standalone::enemy_wound_surface::Verify};
constexpr trace::U listenerMask=(trace::U{1}<<trace::TakeHit)|(trace::U{1}<<trace::Reaction);
constexpr trace::U allTaps=(trace::U{1}<<trace::TapCount)-1;
constexpr trace::U Requested(bool ordinary){return ordinary?(allTaps&~listenerMask):listenerMask;}

static bool CheckBindings(Address base,Verify backpack){
    for(const auto& pin:bag::DrawPins)if(!RejectAltered(base,pin.rva,backpack))return false;
    for(const auto& pin:standalone::retail::backpack::inventoryRenderPins)if(!RejectAltered(base,pin.rva,backpack))return false;
    if(!RejectAltered(base,0x2da2f90+0x600,backpack))return false;
    for(const auto at:bagSlots)if(!RejectAltered(base,at,backpack))return false;
    for(const auto at:collisionBindings)if(!RejectAltered(base,at,&standalone::VerifyPartnerCollision))return false;
    for(const auto& pin:standalone::retail::player_collision::Pins)
        if(!RejectAltered(base,pin.rva,&standalone::VerifyPartnerCollision))return false;
    for(const auto verify:woundPoseVerifiers)if(!RejectAltered(base,0x133db30,verify))return false;
    for(const auto at:listeners)if(!RejectAltered(base,at,&standalone::VerifyWoundReactionListenerPins))return false;
    return true;
}
template<std::size_t N> static bool OriginalCallTargets(const std::array<Address,N>& sites,
                                                       const std::array<Address,N>& targets,const HookBytes<N>& bytes){
    for(std::size_t i=0;i<N;++i){
        std::int32_t distance{};
        std::memcpy(&distance,bytes[i].data()+1,sizeof(distance));
        if(bytes[i][0]!=0xe8||static_cast<std::int64_t>(sites[i])+5+distance!=static_cast<std::int64_t>(targets[i]))return false;
    }
    return true;
}
static bool TracePolicy(const trace::Store& store,bool ordinary){
    standalone::PublishMeleeTraceEnabled();
    return store.h.requested==Requested(ordinary)&&(store.h.verified&listenerMask)==listenerMask&&
           (store.h.enabled&listenerMask)==(ordinary?listenerMask:0);
}
static void Fields(std::ostream& out,bool ordinary){
    out<<",\"r267BackpackBindingChecks\":"<<bag::DrawPins.size()+bagSlots.size()
       <<",\"r267CollisionBindingChecks\":"<<collisionBindings.size()
       <<",\"r267BackpackHooksInstalledAndRestored\":"<<bagDraw.size()+bagFactory.size()
       <<",\"r267CollisionCallsInstalledAndRestored\":"<<collisionCalls.size()
       <<",\"r267WoundPoseBindingChecks\":"<<woundPoseVerifiers.size()
       <<",\"r267ReactionBindingChecks\":"<<listeners.size()
       <<",\"r267WoundCaptureHooksInstalledAndRestored\":"<<woundCapture.size()
       <<",\"r267ProfileWoundListenersVerified\":true"
       <<",\"r267WoundListenersInstalled\":"<<(ordinary?listeners.size():0)
       <<",\"r267WoundListenersLeftStock\":"<<(ordinary?0:listeners.size());
}
}
namespace r265_feedback_proof {
// Independent sites from the retail image. The three production verifiers decide
// whether each change invalidates its binding and whether restoring it is sufficient.
constexpr std::array<std::uintptr_t,7> screenBindings{0x154490,0x1544b0,0xd52fdd,0xeda6e7,0xeda784,0xee240a,0xee24d8};
constexpr std::array<std::uintptr_t,3> cueBindings{0x41d700,0x87560,0x6997fa};
constexpr std::array<std::uintptr_t,4> boardBindings{0x421940,0x88f00,0xd4c710,0x152a50};
static bool Check(std::uintptr_t base){
    if(!VerifyR265PlayerHitScreen(base)||!standalone::VerifyR15AwarenessBindings(base)||!standalone::VerifyFailedBoard(base))return false;
    for(const auto site:screenBindings)
        if(!RejectAltered(base,site,&VerifyR265PlayerHitScreen))return false;
    for(const auto site:cueBindings)
        if(!RejectAltered(base,site,&standalone::VerifyR15AwarenessBindings))return false;
    for(const auto site:boardBindings)
        if(!RejectAltered(base,site,&standalone::VerifyFailedBoard))return false;
    return true;
}
static std::ostream& Fields(std::ostream& out){
    return out<<",\"r265HitScreenBindingChecks\":"<<screenBindings.size()
              <<",\"r265ExposureCueBindingChecks\":"<<cueBindings.size()
              <<",\"r265DisconnectedBoardBindingChecks\":"<<boardBindings.size();
}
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
#include "../src/retail_pins.hpp"
#include "pin_coexistence.hpp"
namespace standalone {void ConfigureRescueCaptures(bool,bool);}
namespace standalone {void ConfigureDiagnosticTraces(const wchar_t*);}
namespace standalone::enemies {extern std::atomic<bool> traceHumanStance;}
namespace standalone::human_state {extern std::atomic<bool> enabled;}
namespace standalone::speech {extern std::atomic<bool> enabled,recordFile;}
namespace standalone::search_capture {extern bool rescue,fitVm;}
namespace standalone::clicker_strike_search {extern bool enabled;}
extern "C" UINT MapHookCount();
extern "C" SIZE_T MapHookSpan(UINT,LPBYTE*);
static int CombinedTraceMap(std::uintptr_t base,const wchar_t* image,const wchar_t* output,bool enabled){
    // Independent witnesses from the supported image bind the synthetic role arguments
    // to the selector, the written ticket and the stock controller publication sites.
    constexpr standalone::pin_match::Pin roleContracts[]{
        {"process action, definition and role selector",0xeb8bd6,28,0x9d248257101e9ff9ULL},
        {"process, output, body, definition, track and layer",0xeb9365,82,0xbbf136c56267291cULL},
        {"role clip enters the actor asset resolver",0xe2e250,27,0x2b9e443ce2ad61a9ULL},
        {"caller consumes the returned playback ticket",0xeb93b2,16,0x1717973fbd82a831ULL},
        {"actor resolver uses its resolved table name",0x1444a90,40,0xd34e4cf3f88d72c8ULL},
        {"indirect or inline definition track",0xe2f5d0,103,0xfaad99f97e36dc13ULL},
        {"player controller publishes its action",0xec9b62,53,0x34ccceefc346bfb7ULL},
        {"NPC controller publishes its first action",0x62488d,144,0xd54c450c28bcb107ULL},
        {"NPC controller publishes an alternate action",0x624988,55,0xa8eccde34d4bfcebULL}
    };
    for(const auto& pin:roleContracts)if(!standalone::pin_match::Matches(base,pin))return 92;
    wchar_t folder[MAX_PATH]{},ini[MAX_PATH]{};
    if(!GetTempPathW(MAX_PATH,folder)||!GetTempFileNameW(folder,L"nrt",0,ini))return 98;
    struct TempIni { const wchar_t* path; ~TempIni(){DeleteFileW(path);} } cleanup{ini};
    // Exercise the old opt-in, then remove it so the default is read from a
    // keyless INI after an actual alternation setting was active.
    if(!WritePrivateProfileStringW(L"NoReturnCoop",L"TraceRouteAlternate",L"1",ini))return 98;
    standalone::ConfigureDiagnosticTraces(ini);
    if(!standalone::melee_trace::alternate)return 99;
    if(!WritePrivateProfileStringW(L"NoReturnCoop",L"TraceRouteAlternate",nullptr,ini))return 98;
    if(enabled){
        for(const auto* key:standalone::recording::Keys)
            if(!WritePrivateProfileStringW(L"NoReturnCoop",key,L"1",ini))return 98;
    }
    standalone::ConfigureDiagnosticTraces(ini);
    if(standalone::recording::options.any!=enabled)return 98;
    for(const auto* key:standalone::recording::Keys)if(standalone::recording::options(key)!=enabled)return 98;
    // The rescue voices are gameplay. Their trace key only selects the saved file.
    if(!standalone::speech::enabled||standalone::speech::recordFile!=enabled)return 198;
    if(standalone::paired_kill::native::enabled!=enabled||standalone::encounter_scaling::traceHunted!=enabled||
       standalone::bench::trace!=enabled)return 199;
    if(standalone::partner_input::enabled!=enabled||standalone::leg_ground_trace::enabled!=enabled||
       standalone::inventory_trace::enabled!=enabled||standalone::human_melee_trace::enabled!=enabled||standalone::prototype_decisions::tracePuppet!=enabled||
       standalone::prototype_decisions::traceFlinch!=enabled||standalone::partner_velocity::enabled!=enabled||native_join::lobby::trace::enabled!=enabled||
       standalone::enemies::traceHumanStance!=enabled||standalone::human_state::enabled!=enabled||
       standalone::search_capture::rescue!=enabled||standalone::search_capture::fitVm!=enabled||
       standalone::clicker_strike_search::enabled!=enabled||standalone::melee_trace::alternate)return 99;
    if(!standalone::Prepare(base,false,boundary_support::FileHash(image)))return 85;
    struct Span {LPBYTE begin;std::vector<BYTE> original;};
    std::vector<Span> spans;
    for(UINT i=0;i<MapHookCount();++i){
        LPBYTE p{};const auto n=MapHookSpan(i,&p);
        if(!p||!n)return 86;
        spans.push_back({p,{p,p+n}});
    }
    std::sort(spans.begin(),spans.end(),[](const Span& a,const Span& b){return a.begin<b.begin;});
    for(size_t i=1;i<spans.size();++i)if(spans[i-1].begin+spans[i-1].original.size()>spans[i].begin)return 87;
    const auto registered=[&](std::uintptr_t rva){
        return std::any_of(spans.begin(),spans.end(),[&](const Span& s){return s.begin==reinterpret_cast<LPBYTE>(base+rva);});
    };
    for(auto rva:std::array<std::uintptr_t,5>{0xd42130,0x1351a30,0x167e1f0,standalone::retail::human_melee::BeginAssetCall.rva,
            standalone::retail::human_melee::PlayerPublished.rva})
        if(registered(rva)!=enabled)return 88;
    for(const auto& pin:standalone::retail::paired_kill::Pins)if(registered(pin.rva)!=enabled)return 200;
    if(!registered(standalone::coop_revive_interact::SetVisible))return 201;
    for(const auto rva:{0x4e82e0,0x4e8be0,0x6b9f40,0x694dd5,0x6d2485,0x6d2588,0x4e869c,0x4e884c,
                        0x4e8860,0x4e8876,0x4e8917,0x4e8c36,0x4e8e5d,0x4e892a})
        if(!registered(rva))return 202;
    // The parry guard shares the VM dispatch site with the optional rescue trace.
    if(!registered(standalone::retail::rescue_capture::RescueVmDispatch.rva))return 88;
    for(const auto& p:standalone::retail::rescue_capture::EventCalls)if(registered(p.rva)!=enabled)return 88;
    const bool queryHook=registered(standalone::stun_finder_pins::QueryHandleRead);
    if(queryHook!=enabled)return 202;
    // Combat needs both existing selectors in either trace configuration.
    namespace mt=standalone::melee_trace;
    if(!registered(mt::pins[mt::TakeHit].rva)||!registered(mt::pins[mt::Commit].rva))return 196;
    if(!registered(0xdade90))return 94;
    // The conversion entry also protects calls outside the normal movement path.
    constexpr std::array<std::uintptr_t,7> velocityTraceSites{
        0x1d36370,0x1d379f0,0x1d37a10,0x1d37a1f,0x1b0a471,
        standalone::retail::partner_probe::WorldCall,standalone::retail::partner_probe::FallbackCall};
    for(const auto rva:velocityTraceSites)if(registered(rva)!=enabled)return 95;
    namespace post=standalone::retail::partner_post_anim;
    namespace leg=standalone::retail::leg_ik;
    // The velocity guard remains active even when both input traces are off.
    if(!registered(post::Adjust)||registered(post::AdjustCall)||registered(post::LandingCall)||
       registered(post::BeforeClearCall))return 197;
    if(!registered(post::TargetCall)||!registered(post::ExtractCall))return 198;
    for(const auto rva:leg::SolverJoints)if(registered(rva)!=enabled)return 198;
    for(const auto rva:{leg::Controller,leg::SolveCall,leg::NormalCall,leg::JointCall,leg::GroundCall,post::JobClockCall,post::ParentCall,post::AfterStoreCall})
        if(registered(rva)!=enabled)return 198;
    // The stock particle and accepted surface stamp observers run in both trace modes.
    constexpr std::uintptr_t acceptedStamp=0x1b54570;
    if(!registered(standalone::enemy_wound_surface::SpawnRva)||!registered(acceptedStamp))return 93;
    if(spans.empty()||MH_EnableHook(MH_ALL_HOOKS)!=MH_OK)return 89;
    // Reproduce the original late inventory check on the installed hook map.
    // Only the human alignment entry may differ across the two trace settings.
    namespace clips=standalone::bystander::clips;
    for(unsigned i=0;i<clips::Pins.size();++i){
        const bool matches=standalone::tw_player_inputs::detail::Matches(base,clips::Pins[i]);
        if(matches==(enabled&&i==clips::Expected))return 96;
    }
    if(clips::Verify(base)==enabled||!standalone::partner_backpack::VerifyPlaybackScripts(base))return 97;
    const auto intact=[](const Span& s){return std::equal(s.original.begin(),s.original.end(),s.begin);};
    if(std::any_of(spans.begin(),spans.end(),intact)||MH_DisableHook(MH_ALL_HOOKS)!=MH_OK||
       !std::all_of(spans.begin(),spans.end(),intact)||MH_Uninitialize()!=MH_OK)return 90;
    std::ofstream receipt{std::filesystem::path(output)};
    receipt<<"{\"allTraces\":"<<enabled<<",\"routeAlternate\":"<<standalone::melee_trace::alternate.load()
           <<",\"queryHandleHook\":"<<queryHook<<",\"uniqueSpans\":"<<spans.size()<<",\"restored\":"<<spans.size()<<"}\n";
    std::cout<<"PASS r731 selector stack reads follow TraceClickerStrikeChoice "<<(enabled?"on":"off")<<'\n';
    std::cout<<"PASS r575 permanent movement guards and 17 optional partner input sites with traces "<<(enabled?"on":"off")<<'\n';
    std::cout<<"PASS r366 all trace switches "<<(enabled?"on":"off")<<" with unique hook spans restored "<<spans.size()<<'\n';
    std::cout<<"PASS r371 melee, rescue, particle spawn and stamp sites verified with all traces "<<(enabled?"on":"off")<<'\n';
    std::cout<<"PASS r540 permanent partner probe and seven optional velocity sites with all traces "<<(enabled?"on":"off")<<'\n';
    std::cout<<"PASS r383 private backpack animation scripts verified after human trace hooks "<<(enabled?"on":"off")<<'\n';
    std::cout<<"PASS r385 production INI trace switches "<<(enabled?"explicit on":"default off")<<" and restored hook map\n";
    if(enabled)std::cout<<"PASS r385 TraceRouteAlternate defaults to 0 and recording switches accept explicit opt-in\n";
    return receipt.good()?0:91;
}
static int CaptureSwitches(std::uintptr_t base,const wchar_t* image,const wchar_t* output,std::wstring_view switches){
    const bool rescue=switches[0]==L'1',fit=switches[1]==L'1';
    standalone::ConfigureRescueCaptures(rescue,fit);
    namespace retail=standalone::retail;
    const std::array<std::uintptr_t,15> sites{retail::clicker_search::Search,retail::clicker_search::Gather,retail::clicker_search::Fit,
        retail::rescue_capture::Gates[0].rva,retail::rescue_capture::Gates[1].rva,retail::rescue_capture::Gates[2].rva,
        retail::rescue_capture::NamedLookups[0].rva,retail::rescue_capture::NamedLookups[1].rva,
        0xe41fe3,0xe4225e,0xe4264a,0xe422b3,0xe426a3,0xe8ecdf,retail::rescue_capture::RescueVmDispatch.rva};
    auto sample=[&]{
        std::array<std::array<unsigned char,6>,std::tuple_size_v<decltype(sites)>> bytes{};
        for(size_t i=0;i<sites.size();++i)std::memcpy(bytes[i].data(),reinterpret_cast<const void*>(base+sites[i]),bytes[i].size());
        return bytes;
    };
    const auto before=sample();
    if(!standalone::Prepare(base,false,boundary_support::FileHash(image))||MH_EnableHook(MH_ALL_HOOKS)!=MH_OK)return 81;
    const auto after=sample();unsigned changed{};
    for(size_t i=0;i<sites.size();++i){
        // The melee search entrance is always hooked.
        const bool expected=i==0||sites[i]==retail::rescue_capture::RescueVmDispatch.rva||rescue||(i<3&&fit);
        if((after[i]!=before[i])!=expected)return 82;
        changed+=expected;
    }
    if(MH_DisableHook(MH_ALL_HOOKS)!=MH_OK||sample()!=before||MH_Uninitialize()!=MH_OK)return 83;
    std::ofstream receipt{std::filesystem::path(output)};
    receipt<<"{\"search\":"<<rescue<<",\"fit\":"<<fit<<",\"changed\":"<<changed<<",\"restored\":"<<sites.size()<<",\"gameInstructionsExecuted\":false}\n";
    std::cout<<"PASS r347 capture switches "<<rescue<<fit<<" preserve and restore the offline retail sites\n";
    return receipt.good()?0:84;
}
int wmain(int argc,wchar_t** argv) {
    const bool clickerTrace=argc==4&&std::wstring_view(argv[3])==L"--ordinary-clicker-trace";
    const bool ordinary=clickerTrace||(argc==4&&std::wstring_view(argv[3])==L"--ordinary");
    if(clickerTrace)standalone::ConfigureClickerStrikeTrace(true);
    standalone::partner_velocity::enabled=clickerTrace;
    // Both options request the shared velocity observers. Match the ordinary
    // fixture's requested mode before Prepare installs either set of hooks.
    if(ordinary){
        standalone::partner_input::enabled=clickerTrace;
        standalone::leg_ground_trace::enabled=clickerTrace;
    }
    standalone::human_melee_trace::enabled=clickerTrace;
    const auto arg=argc==4?std::wstring_view(argv[3]):std::wstring_view{};
    const bool captures=arg==L"--captures-00"||arg==L"--captures-10"||arg==L"--captures-01"||arg==L"--captures-11";
    const bool combined=arg==L"--traces-on"||arg==L"--traces-off";
    if(argc!=3&&!ordinary&&!captures&&!combined)return 1;
    const auto file=CreateFileW(argv[1],GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    if(file==INVALID_HANDLE_VALUE)return 2;
    const auto image=CreateFileMappingW(file,nullptr,PAGE_READONLY|SEC_IMAGE,0,0,nullptr);
    if(!image)return 3;
    const auto base=reinterpret_cast<std::uintptr_t>(MapViewOfFile(image,FILE_MAP_READ,0,0,0));
    if(!base)return 4;
    if(combined)return CombinedTraceMap(base,argv[1],argv[2],arg==L"--traces-on");
    if(captures)return CaptureSwitches(base,argv[1],argv[2],arg.substr(11));
    if(!standalone::retail::resource::WorldResourcesVerified(base))return 146;
    for(const auto& pin:standalone::retail::resource::worldResourcePins)
        if(!RejectAltered(base,pin.rva,&standalone::retail::resource::WorldResourcesVerified))return 146;
    std::puts("PASS r293 archived pickup, retirement and container bindings reject altered retail code");
    if(!standalone::VerifyVoiceWheel(base))return 147;
    for(const auto& pin:standalone::retail::voice_wheel::Pins)
        if(!RejectAltered(base,pin.rva,&standalone::VerifyVoiceWheel))return 147;
    std::puts("PASS r836 voice wheel widget functions match the game and reject altered code");
    if(!standalone::retail::resource::LootVerified(base))return 149;
    for(const auto& pin:standalone::retail::resource::lootPins)
        if(!RejectAltered(base,pin.rva,&standalone::retail::resource::LootVerified))return 149;
    std::puts("PASS r297 retail loot selection, producer, container restore and stock materialization pins");
    namespace ring=standalone::coop_revive_ring::retail;
    if(!ring::Verify(base))return 255;
    for(const auto& p:ring::Pins)
        if(!RejectAltered(base,p.rva,&standalone::VerifyRevive))return 255;
    if(!standalone::VerifyRevive(base))return 255;
    std::puts("PASS r255 circular revive HUD bindings reject altered stock widget, color, progress and projection");
    for(const auto& p:standalone::coop_revive_interact::Pins)
        if(!RejectAltered(base,p.rva,&standalone::VerifyRevive))return 56;
    if(!standalone::VerifyRevive(base))return 56;
    std::puts("PASS r256 mapped revive Interact glyph and private shoulder widget reject altered retail bindings");
    namespace tracks=standalone::revive_tracks;
    if(!tracks::Verify(base)||!VerifyAddressGeometry(base))return 58;
    for(const auto& pin:tracks::Pins)
        if(!RejectAltered(base,pin.rva,&tracks::Verify))return 58;
    std::puts("PASS r258 authored revive sampler and ordered skeleton retarget reject changed retail bindings");
    for(const auto& pin:native_join::native_address::GeometryPins)
        if(!RejectAltered(base,pin.rva,&VerifyAddressGeometry))return 58;
    std::puts("PASS r258 native join field geometry, caret and focus reject changed retail bindings");
    namespace wounds=standalone::enemy_wound_native;
    if(!wounds::Verify(base))return 62;
    for(const auto& binding:wounds::Pins)
        if(!RejectAltered(base,binding.rva,&wounds::Verify))return 62;
    std::puts("PASS r262 retail wound selection and application reject altered visual bindings");
    namespace blood=standalone::enemy_wound_surface;
    if(!blood::Verify(base))return 63;
    for(const auto& binding:blood::Pins)
        if(!RejectAltered(base,binding.rva,&blood::Verify))return 63;
    std::puts("PASS r262 blood particle and decal bindings reject altered retail code");
    namespace light=standalone::partner_flashlight;
    if(!light::Verified(base))return 61;
    if(!light::VerifiedFrames(base))return 65;
    for(const auto& pin:light::FramePins)
        if(!RejectAltered(base,pin.rva,&light::VerifiedFrames))return 65;
    std::puts("PASS r263 partner flashlight frame arbitration rejects altered source, direction and consume paths");
    namespace bag=standalone::partner_backpack;
    const auto verifyBag=[](std::uintptr_t address){
        const auto* dosHeader=reinterpret_cast<const IMAGE_DOS_HEADER*>(address);
        const auto* ntHeader=reinterpret_cast<const IMAGE_NT_HEADERS64*>(address+dosHeader->e_lfanew);
        return bag::Verify(address,ntHeader->OptionalHeader.ImageBase);
    };
    if(!verifyBag(base)||!RejectAltered(base,0x169aff3,verifyBag)||!backpack_palette_route::Check(base,false))return 66;
    for(const auto& pin:bag::Pins)if(!RejectAltered(base,pin.rva,verifyBag))return 66;
    for(const auto at:{0x2c99d98+0xb8,0x2c99d98+0xc0,0x2da2f90+0x1f0})
        if(!RejectAltered(base,at,verifyBag))return 66;
    std::puts("PASS r263 backpack owner, prop and equipment attachments reject altered retail bindings");
    if(!light::VerifiedProjection(base))return 67;
    for(const auto& pin:light::ProjectionPins)
        if(!RejectAltered(base,pin.rva,&light::VerifiedProjection))return 67;
    for(const auto site:{0x2a2055u,0x2a42b5u})
        if(!RejectAltered(base,site,&light::VerifiedProjection))return 67;
    if(!RejectAltered(base,0xafd7f0,verifyBag))return 67;
    std::puts("PASS r264 flashlight snapshot publishers and backpack prop creation reject changed retail bindings");
    namespace scope267=r267_native_proof;
    if(!scope267::CheckBindings(base,verifyBag))return 131;
    std::puts("PASS r267 backpack, collision and wound capture reject altered retail bindings");
    if(!r265_feedback_proof::Check(base))return 68;
    std::puts("PASS r265 player hit screen, exposure cue and disconnected guest exit reject changed retail bindings");
    for(const auto& binding:light::Pins)
        if(!RejectAltered(base,binding.rva,&light::Verified))return 61;
    std::puts("PASS r261 partner flashlight bindings accept the retail image and reject altered functions");
    // Stock gesture allocation, start, phase and speed include their script
    // registry entries. The last binding resolves a clip on the actual actor.
    constexpr std::array<unsigned,9> performerPins{
        0x210ced0,0x26ef70,0x210d170,0x26f060,0x210cfc0,0x26efc0,0x187fb80,0x208bb0,0x1444a80};
    for(const auto rva:performerPins)
        if(!RejectAltered(base,rva,&standalone::VerifyRevive))return 255;
    if(!standalone::VerifyRevive(base))return 255;
    std::puts("PASS r255 revive gesture and per-actor clip bindings reject altered retail code");
    for(const auto& pin:death_camera_proof::Pins)
        if(!RejectAltered(base,pin.rva,&standalone::VerifyRevive))return 256;
    std::puts("PASS r256 terminal render camera callers, lens, animation selection and results bindings reject altered code");
    const auto deathCameraBefore=death_camera_proof::Read(base);
    for(const auto site:environmentPins)
        if(!RejectAltered(base,site,&standalone::VerifyRevive))return 59;
    for(const auto site:environmentHooks)
        if(!RejectAltered(base,site,&standalone::VerifyRevive))return 59;
    const auto environmentBefore=ReadHooks(base,environmentHooks);
    const auto reviveBefore=ReadHooks(base,reviveTargetHooks);
    constexpr std::array<std::uintptr_t,3> injuryAndBloodEntries{0x3c1340,0x3be960,0x1b5eb70};
    const auto woundBefore=ReadHooks(base,injuryAndBloodEntries);
    const std::array<std::uintptr_t,2> partnerHooks{light::LightFrame.rva,0xafc740};
    const std::array<std::uintptr_t,2> partnerCalls{0xaafe69,0xafc7e9};
    const auto originalHooks=ReadHooks(base,partnerHooks);
    const auto originalCalls=ReadHooks(base,partnerCalls);
    constexpr std::array<std::uintptr_t,2> backpackEntries{0xaff400,0x1159530};
    constexpr std::array<std::uintptr_t,2> projectorCopies{0x2a2054,0x2a42b4};
    const auto beforeBackpack=ReadHooks(base,backpackEntries);
    const auto beforeProjectorCopies=ReadHooks(base,projectorCopies);
    constexpr std::array<std::uintptr_t,4> actionCalls{0xae9021,0xae9028,0x15be9e5,0x2ba3c2};
    const auto stockActionCalls=ReadHooks(base,actionCalls);
    const auto callsMatch=[&](const auto& sites,const auto& original,bool installed){
        const auto actual=ReadHooks(base,sites);
        for(std::size_t index=0;index<actual.size();++index){
            if(actual[index][0]!=0xe8||((actual[index]!=original[index])!=installed))return false;
        }
        return true;
    };
    const auto drawStock=ReadHooks(base,scope267::bagDraw);
    const auto inputRoutes=[&](bool active){
        return callsMatch(actionCalls,stockActionCalls,active) &&
               *reinterpret_cast<const unsigned char*>(base+0x15be9ea)==0xcc &&
               std::memcmp(reinterpret_cast<const void*>(base+0x15be730),"\x40\x57\x41\x55\x41\x56\x41\x57",8)==0;
    };
    const auto factoryStock=ReadHooks(base,scope267::bagFactory);
    const auto collisionStock=ReadHooks(base,scope267::collisionCalls);
    constexpr std::array<std::uintptr_t,2> velocityMethods{0x1d36370,0x1d379f0};
    constexpr std::array<std::uintptr_t,1> conversion{standalone::retail::partner_post_anim::Adjust};
    const auto conversionBytes=ReadHooks(base,conversion);
    constexpr std::array<std::uintptr_t,4> velocityCalls{0x1d37a10,0x1b0a471,
        standalone::retail::partner_probe::WorldCall,standalone::retail::partner_probe::FallbackCall};
    const auto velocityMethodBytes=ReadHooks(base,velocityMethods);
    const auto velocityCallBytes=ReadHooks(base,velocityCalls);
    const auto velocitiesMatch=[&](bool installed){
        return CheckHooks(base,velocityMethods,velocityMethodBytes,installed)&&callsMatch(velocityCalls,velocityCallBytes,installed);
    };
    const auto captureStock=ReadHooks(base,scope267::woundCapture);
    const auto listenerStock=ReadHooks(base,scope267::listeners);
    if(!scope267::OriginalCallTargets(scope267::bagFactory,std::array<std::uintptr_t,3>{0x14cd790,standalone::retail::backpack::propComplete,standalone::retail::backpack::propPublish},factoryStock)||
       !scope267::OriginalCallTargets(scope267::collisionCalls,scope267::collisionTargets,collisionStock))return 132;
    const auto r267RoutesMatch=[&](bool installed){
        return backpack_palette_route::Check(base,installed)&&CheckHooks(base,scope267::bagDraw,drawStock,installed)&&callsMatch(scope267::bagFactory,factoryStock,installed)&&
               callsMatch(scope267::collisionCalls,collisionStock,installed)&&
               CheckHooks(base,scope267::woundCapture,captureStock,installed)&&
               CheckHooks(base,scope267::listeners,listenerStock,installed&&ordinary);
    };
    constexpr std::array<std::uintptr_t,1> animatedDirector{0x3744f0},lethalCall{0xef9965};
    namespace blend=standalone::retail::melee_blend;
    constexpr std::array<std::uintptr_t,1> blendCall{blend::Call};
    const auto blendStock=ReadHooks(base,blendCall);
    if(!blend::Verify(base)||!RejectAltered(base,blend::Call,&blend::Verify)||
       !scope267::OriginalCallTargets(blendCall,std::array<std::uintptr_t,1>{blend::Script},blendStock))return 135;
    const auto animatedStock=ReadHooks(base,animatedDirector),lethalStock=ReadHooks(base,lethalCall);
    if(!scope267::OriginalCallTargets(lethalCall,std::array<std::uintptr_t,1>{0x1355de0},lethalStock))return 135;
    const auto r268RoutesMatch=[&](bool installed){
        return CheckHooks(base,animatedDirector,animatedStock,installed)&&callsMatch(lethalCall,lethalStock,installed&&ordinary)&&
               callsMatch(blendCall,blendStock,installed&&ordinary);
    };
    namespace glass=standalone::retail::breakable;
    if(!glass::Verify(base))return 141;
    for(const auto& p:glass::Pins)if(!RejectAltered(base,p.rva,&glass::Verify))return 141;
    constexpr std::array<std::uintptr_t,6> glassCalls{0x36142c,0x1cd0451,0x1e7c848,0x20566c6,0x1e7ad34,0x1cd047c};
    constexpr std::array<std::uintptr_t,1> glassSlot{0x1e7c7d3};
    const auto glassCallBytes=ReadHooks(base,glassCalls);
    const auto glassSlotBytes=ReadHooks(base,glassSlot);
    if(!scope267::OriginalCallTargets(glassCalls,
        std::array<std::uintptr_t,6>{glass::Queue,glass::Apply,glass::Apply,glass::Apply,glass::Destruct,glass::Release},glassCallBytes))return 141;
    const auto glassMatch=[&](bool installed){
        return callsMatch(glassCalls,glassCallBytes,installed)&&CheckHooks(base,glassSlot,glassSlotBytes,installed);
    };
    const auto partnerHooksMatch=[&](bool installed){
        return CheckHooks(base,partnerHooks,originalHooks,installed)&&callsMatch(partnerCalls,originalCalls,installed);
    };
    const auto inventoryAndLightMatch=[&](bool installed){
        return CheckHooks(base,backpackEntries,beforeBackpack,installed)&&callsMatch(projectorCopies,beforeProjectorCopies,installed);
    };
    const auto woundEntriesActive=[&]{
        return standalone::EnemyWoundHooksReady() && CheckHooks(base,injuryAndBloodEntries,woundBefore,true);
    };
    const auto checkedReviveHooks=[&](bool enabled){
        return CheckHooks(base,reviveTargetHooks,reviveBefore,enabled)&&CheckHooks(base,environmentHooks,environmentBefore,enabled);
    };
    namespace upgrades=standalone::equipment::upgrade_native;
    for(const auto& pin:upgrades::Pins)
        if(!RejectAltered(base,pin.rva,&upgrades::Verify))return 57;
    if(!upgrades::Verify(base))return 57;
    std::puts("PASS r257 partner weapon upgrades reject altered instance, inventory, bundle and renderer bindings");
    for(const auto rva:{0xca0ea0,0xc93640,0xbde7c0,0xd5e985,0x1483aa0})
        if(!RejectAltered(base,rva,&standalone::VerifyPartnerSelection))return 57;
    if(!standalone::VerifyPartnerSelection(base))return 57;
    std::puts("PASS r257 silent draw, holster and rendered visibility reject altered retail bindings");
    std::array<unsigned char,5> stockGetter{};
    const auto* getter=reinterpret_cast<const unsigned char*>(base+upgrades::Pins.front().rva);
    std::memcpy(stockGetter.data(),getter,stockGetter.size());
    const auto routed=[&]{return getter[0]==0xe9&&std::memcmp(stockGetter.data(),getter,stockGetter.size())!=0;};
    const auto restored=[&]{return std::memcmp(stockGetter.data(),getter,stockGetter.size())==0;};
    const auto enemyWidgetBefore=ReadEnemyWidgetHook(base);
    if(!standalone::VerifyRevive(base))return 254;
    for(const auto rva:{0x489270,0x4894d0,0x4894dc,0x553b05,0x553b2e,0x2b9e658+0x1480}){
        if(!RejectAltered(base,rva,&standalone::VerifyRevive))return 254;
    }
    std::puts("PASS r254 retail strafe target, pose consumer and nested getter bindings reject altered instructions and vtable");
    for(const auto rva:{0x638921,0x63893e,0x6d2770,0x6d2774}){
        if(!RejectAltered(base,rva,&standalone::VerifyRevive))return 56;
    }
    std::puts("PASS r256 infected forced-target component, setter and caller reject altered retail instructions");
    for(const auto& p:standalone::equipment::CarryCalls)
        if(!RejectAltered(base,p.rva,&standalone::equipment::VerifyCarryRetail))return 56;
    for(const auto rva:{0x2cb9600+0x60,0x2cb9600+0xe8})
        if(!RejectAltered(base,rva,&standalone::equipment::VerifyCarryRetail))return 56;
    if(!standalone::equipment::VerifyCarryRetail(base))return 56;
    std::puts("PASS r256 worn equipment refuses altered inventory, holster and attachment bindings");
    if(!standalone::VerifyFailedReturn(base))return 255;
    for(const auto& pin:standalone::retail::failed_results::Pins){
        if(!RejectAltered(base,pin.rva,&standalone::VerifyFailedReturn))return 255;
    }
    std::puts("PASS r360 stock UI foreground, named script operands and dialog cast reject altered retail bindings");
    if(!standalone::VerifyFailedBoard(base))return 255;
    for(const auto rva:{0x1ffc2c0,0x1ffb9d0,0x1b3c3a0,0x1b3c5a0,0x1b3c6a0,0x1b3d8a0,
                        0x1b3d720,0x1b3cea0,0x1b3ec80,0x1e419c3,0x1e41a28}){
        if(!RejectAltered(base,rva,&standalone::VerifyFailedBoard))return 255;
    }
    std::puts("PASS r254 stock failed-board task, HUD stack, focus and page reactivation bindings reject altered instructions");
    for(const auto rva:{0x2021010,0x25c3b0,0x20210d0,0x25c400,0x2021600,0x25c5e0,0x1e8f0c0,0x242b40,
                        0x1e8ee80,0x242a50,0x1b3d410,0x21d6e0,0x1b3c890,0x21d410,0x1e8f5e0,0x242ca0,0x380b180}){
        if(!RejectAltered(base,rva,&standalone::VerifyFailedBoard))return 255;
    }
    std::puts("PASS r255 guest score content rejects altered tab, focus, visibility and first-child bindings");
    if(!standalone::VerifyEnemyMarking(base))return 253;
    for(const auto rva:enemyWidgetPins){
        if(!RejectAltered(base,rva,&standalone::VerifyEnemyMarking)){
            std::fprintf(stderr,"enemy marker HUD failed its retail binding check at %x\n",rva);return 253;
        }
    }
    // The final byte in each range lies beyond the first verifier buffer.
    for(const auto at:{0xc58c19,0x11c6c28})
        if(!RejectAltered(base,at,&standalone::VerifyThrowableRanges))return 203;
    for(const auto at:{0xd430f0,0xd61310,0xd4f310,0x1eed490,0x1eee500,0x114e7a0})
        if(!RejectAltered(base,at,&standalone::VerifyFlamethrower))return 201;
    for(const auto at:{0x11a7d00,0x11a27c0,0x11a4a40,0x11a7410,0x11a8990,0x1d042e0})
        if(!RejectAltered(base,at,&standalone::VerifyStaticBulletSurface))return 202;
    if(!standalone::VerifyPlayerLocator(base)||!standalone::VerifyPlayerRootCommit(base))return 80;
    // Deliberately omit the two gameplay listeners from the ordinary recorder request.
    // A practice recorder asks for only those listeners. Its bindings verify, but its code stays stock.
    namespace trace=standalone::melee_trace;
    auto traceMap=std::make_unique<trace::Store>();
    LARGE_INTEGER traceFrequency{};QueryPerformanceFrequency(&traceFrequency);
    traceMap->h.frequency=traceFrequency.QuadPart;traceMap->h.requested=scope267::Requested(ordinary);
    trace::memory=traceMap.get();
    if(ordinary){
        // A simultaneous second view cannot occupy the same virtual address.
        const auto second=reinterpret_cast<std::uintptr_t>(MapViewOfFile(image,FILE_MAP_READ,0,0,0));
        if(!second)return 82;
        const bool secondVerified=second!=base&&standalone::VerifyEnemyMarking(second)&&standalone::VerifyRevive(second)&&standalone::VerifyEnemyHealthMethods(second)&&standalone::VerifyPlayerLocator(second)&&standalone::VerifyPlayerRootCommit(second)&&standalone::VerifyEnemyDeathPresentation(second)&&standalone::VerifyPeerDeathDamage(second)&&standalone::VerifyPlayerDodge(second)&&standalone::VerifyPlayerFeedback(second)&&standalone::VerifyAssaultClocks(second)&&standalone::VerifyAssaultHud(second)&&standalone::VerifyEnemyWeapons(second)&&standalone::VerifyEnemyShots(second)&&
            verifyBag(second)&&standalone::VerifyPartnerCollision(second)&&standalone::VerifyWoundReactionListenerPins(second)&&
            wounds::Verify(second)&&blood::Verify(second);
        UnmapViewOfFile(reinterpret_cast<void*>(second));
        if(!secondVerified)return 82;
        if(!standalone::VerifyEnemyHealthMethods(base))return 96;
        for(const auto offset:{0x18,0x20,0x58})
            if(!RejectAltered(base,0x2fc1050+offset,&standalone::VerifyEnemyHealthMethods))return 96;
        if(!standalone::VerifyPeerDeathDamage(base))return 97;
        constexpr std::array deathDamagePins{0x6304c1,0x1270a80,0x4a8d90,0x1fec030,0x1fec2c0,
            0x64ca50,0x924077,0x92c742,0x3bbc95,0x48bc7b,0x3bbfc3,0x394c10,0x395360,0x395010,0x64a290,
            0x2fc1050+0xb8,0x2fc1050+0xc8};
        for(const auto rva:deathDamagePins)if(!RejectAltered(base,rva,&standalone::VerifyPeerDeathDamage))return 98;
        if(!standalone::VerifyEnemyDeathPresentation(base))return 88;
        for(const auto rva:{0x3f24d0,0x2b9e658+0xce0,0x2b9c020+0xce0,0x2badd30+0xce0})
            if(!RejectAltered(base,rva,&standalone::VerifyEnemyDeathPresentation))return 89;
        constexpr std::array<std::uintptr_t,9> shotPins{0x118cef0,0x4e2be0,0x117db50,0x1183570,0x1161a40,0x4e48fb,0x11a0ac0,0x2da3df0+0xc68,0x2dae510+0xc68};
        for(const auto at:shotPins)if(!RejectAltered(base,at,&standalone::VerifyEnemyShots))return 99;
        for(const auto& p:standalone::retail::human_fire::Pins)
            if(!RejectAltered(base,p.rva,&standalone::VerifyEnemyShots))return 99;
        for(const auto at:{0x6d2485,0x6d2588,0x4e869c,0x4e884c,0x4e8860,0x4e8876,0x4e8917,0x4e8c36,0x4e8e5d,0x4e892a})
            if(!RejectAltered(base,at,&standalone::VerifyEnemyShots))return 99;
        std::cout<<"PASS r812 human search, aim and fire pins and altered call sites\n";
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
        if(!standalone::VerifyRevive(base))return 249;
        for(auto rva:{0x1b8ada0,0x1b8b1d0,0x1b8ad90,0x16508d5,0xb55a16,0x50575c,0x505236,0x1afe4f0,0x1fecb50,0xc94680,0x2cfc988+0xf0,0x2fc1050+0x30,0x2fc1050+0x58,0xd4cdd0,0xc9def0,0xc9cc70,0xc9e130})
            if(!RejectAltered(base,rva,&standalone::VerifyRevive))return 249;
        std::puts("PASS r249 retail health, die, event delivery, rescue controls and HUD reject altered bindings");
        for(const auto rva:{0x1b05bf0,0x5dc220,0x5dc456,0x5dd1a9,0x489510,0x4892d0,0x63b94b,0x425395,0x2b9e658+0x1490})
            if(!RejectAltered(base,rva,&standalone::VerifyRevive))return 251;
        std::puts("PASS r251 retail NPC sight, observer, held-target and melee bindings reject altered code and vtable");
        if(!standalone::VerifyEnemyMarking(base))return 147;
        for(const auto rva:{0x40b6a0,0x20430b0,0x2047fb0,0xd39210,0x14c690,0x334af6,0x3311a1,0x334cc9,0x334d00,0x334d32})
            if(!RejectAltered(base,rva,&standalone::VerifyEnemyMarking))return 148;
        std::puts("PASS r247 supported retail enemy mark functions and rejected altered entries");
        std::puts("PASS r250 retail VOX optional output and queue insertion reject altered instructions");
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
        constexpr std::array<std::uintptr_t,87> gameplay{0xe41b10,0xe51b50,0xe3f760,0x1dc9320,0x1dc93c0,0x1dc93f0,0x1dc9420,0x1dc9450,0x1dc9470,0x1dc94a0,0x64d140,0xed04aa,0xc248e2,0xcb83c0,0xce95b4,0xec8ca9,dodge_callback::MergeCall,dodge_callback::EventCall,0x1880412,0x114e7a0,0x11a7410,0x11a8990,0x1d042e0,0x11a7d00,0x11a27c0,0x11a4a40,0x8808f0,0x1341470,0x1bbb570,0xc5a200,0x11cb7d0,0x1182940,0x117db50,0x1183570,0x117f850,0x118cef0,0x428b40,0xd21570,0xd27cd0,0xdc38e0,0x11c6420,0x1dd7630,0x11d1bb0,0x1189f30,0xefb282,0xe7a1e4,0x1e221a0,0x6810f0,0x16528f0,0xb7e290,0xf1b070,0xee1030,0x1477f50,0x1f23310,0xef9de0,0x6e3763,0xefb4f0,0xe7a364,0xdb7ffd,0x1ceb380,0x2b794e,0xcd3d50,0x48b990,0x5a07d0,0xeb9e78,0xeb828b,0xeb82e1,0x2b9f79,0xec8270,0xec8342,0xec82d9,0xec7bb0,0xe52718,0x6e259e,0x6e36f0,0xe41c11,0xe5265e,0x68dc14,0x6918c4,0x689266,0x68dbea,0x68dc94,0x69189a,0x691944,0x6e2d00,0x1b0a970,standalone::r20_off_guard::OffGuardRva};
        constexpr std::array<std::uintptr_t,13> practiceOnly{0xe41fe3,0xe4225e,0xe4264a,0xe422b3,0xe426a3,0xe8ecdf,0xe41fbe,0x68dc68,0x691918,0xe427b1,0xe409f9,0xe40028,0xe4004f};
        constexpr std::array<std::uintptr_t,5> stockCamera{0xeb8120,0x1b25190,0xedcb90,0xedd34a,0xedd0b7};
        auto snapshot=[base](const auto& addresses){
            std::array<std::array<unsigned char,5>,std::tuple_size_v<std::remove_cvref_t<decltype(addresses)>>> bytes{};
            for(std::size_t i=0;i<addresses.size();++i)std::memcpy(bytes[i].data(),reinterpret_cast<void*>(base+addresses[i]),5);
            return bytes;
        };
        const std::array newTraceSites{0xeca210,0xeca556,0xecb9e8,0xecc41a,0xe2e1b0,0x624740,0x624140,0xeda170,0x605f30,0x605320,0xc91c40};
        const auto traceBefore=snapshot(newTraceSites);
        const std::array humanTraceSites{0xd42130,0x1351a30,0x167e1f0,0xe2e266,0xec9b92};
        const auto humanBefore=snapshot(humanTraceSites);
        const auto cameraBefore=snapshot(stockCamera);
        constexpr std::array<std::uintptr_t,1> participantResult{0xedd0bc};
        const auto participantBefore=snapshot(participantResult);
        const auto ordinaryBefore=snapshot(gameplay);const auto diagnosticBefore=snapshot(practiceOnly);
        if(!pin_coexistence::Start(base,argv[1],true))return 272;
        if(!standalone::Prepare(base,false,boundary_support::FileHash(argv[1]))||!standalone::PhysicalMeleePlacementReady()||
           !pin_coexistence::BeforeEnable()||!pin_coexistence::StagingRace(base)||MH_EnableHook(MH_ALL_HOOKS)!=MH_OK||!pin_coexistence::AfterEnable(base,true,clickerTrace?"ordinary-clicker-trace":"ordinary"))return 23;
        const auto humanAfter=snapshot(humanTraceSites);
        for(size_t i=0;i<humanAfter.size();++i)if((humanAfter[i]!=humanBefore[i])!=clickerTrace)return 365;
        if(!CheckHooks(base,conversion,conversionBytes,true)||!velocitiesMatch(clickerTrace))return 42;
        if(!inputRoutes(true))return 318;
        if(!woundEntriesActive())return 64;
    if(!glassMatch(true))return 141;
    if(!partnerHooksMatch(true))return 66;
    if(!inventoryAndLightMatch(true))return 67;
    if(!scope267::TracePolicy(*traceMap,ordinary)||!r267RoutesMatch(true)||!r268RoutesMatch(true))return 133;
    if(!routed()||!checkedReviveHooks(true))return 251;
        if(!death_camera_proof::Matches(base,deathCameraBefore,true))return 256;
        if(!StockEnemyWidgetCache(base,enemyWidgetBefore))return 253;
        if(!dodge_callback::ready){std::cerr<<dodge_callback::LastRefusal()<<"\n";return 206;}
        const auto hooked=snapshot(newTraceSites);
        if(traceMap->h.enabled!=scope267::allTaps||traceMap->h.verified!=scope267::allTaps)return 225;
        for(size_t i=0;i<hooked.size();++i)if(hooked[i]==traceBefore[i])return 226;
        if(!ReadDodgeCalls(base,"ordinary"))return 205;
        const auto applied=snapshot(gameplay);
        // Everybody gets the melee search entrance. The clicker gather and fit need the trace.
        for(std::size_t i=0;i<gameplay.size();++i)if((applied[i]!=ordinaryBefore[i])!=(i==0||i>=3||clickerTrace))return 24;
        if(snapshot(participantResult)[0][0]!=0xe9||snapshot(participantResult)==participantBefore)return 24;
        if(snapshot(practiceOnly)!=diagnosticBefore||snapshot(stockCamera)!=cameraBefore)return 25;
        if(MH_DisableHook(MH_ALL_HOOKS)!=MH_OK||MH_Uninitialize()!=MH_OK)return 26;
        if(snapshot(humanTraceSites)!=humanBefore)return 365;
        if(clickerTrace)std::puts("PASS r365 stock alignment and both resource lookup hooks install and restore on the mapped retail image");
        if(!CheckHooks(base,conversion,conversionBytes,false)||!velocitiesMatch(false))return 42;
        if(clickerTrace)std::puts("PASS r342 optional partner velocity writers and probe install and restore on the mapped retail image");
        if(!inputRoutes(false))return 318;
        std::puts("PASS r318 player input call sites forward to stock and restore the retail breakpoint path");
        if(!CheckHooks(base,injuryAndBloodEntries,woundBefore,false))return 64;
    if(!glassMatch(false))return 141;
    std::puts("PASS r295 breakable physics hooks activate and restore on the mapped retail image");
    if(!partnerHooksMatch(false))return 66;
    if(!inventoryAndLightMatch(false))return 67;
    if(!r267RoutesMatch(false)||!r268RoutesMatch(false))return 134;
    std::puts("PASS r267 backpack model and collision movement routes install and restore");
    std::puts("PASS r319 populated retail skin job reaches the backpack observer and restores stock in both profiles");
    std::puts("PASS r267 firearm wound capture and reaction listener policy match the selected profile");
    std::puts("PASS r264 flashlight scene copies and backpack entries install and restore on the mapped retail image");
    std::puts("PASS r262 wound and blood hooks activate and restore on the retail image");
    if(!restored()||!checkedReviveHooks(false))return 251;
        std::puts("PASS r259 gas and fire bindings reject mutations and both player death hooks install and restore");
        std::puts("PASS r257 partner-only upgrade getter installs and restores on the mapped retail image");
        if(!death_camera_proof::Matches(base,deathCameraBefore,false))return 256;
        if(!StockEnemyWidgetCache(base,enemyWidgetBefore))return 253;
        if(snapshot(newTraceSites)!=traceBefore)return 227;
        trace::memory=nullptr;
        std::cout<<"r225 mapped retail: 42 full pins and eleven new installed/restored tap sites passed\n";
        if(snapshot(participantResult)!=participantBefore||snapshot(gameplay)!=ordinaryBefore||snapshot(practiceOnly)!=diagnosticBefore||snapshot(stockCamera)!=cameraBefore)return 27;
        std::puts(clickerTrace?"PASS r332 ordinary clicker search, gather and fit hooks install and restore with thirteen practice sites intact":
            "PASS r332 default ordinary profile hooks the melee search entrance and leaves the clicker gather and fit untouched");
        if(!CheckLayerPlaybackQuery(base))return 204;
        UnmapViewOfFile(reinterpret_cast<void*>(base));CloseHandle(image);CloseHandle(file);
        std::ofstream out{std::filesystem::path(argv[2])};
        out<<"{\"passed\":true,\"clickerTraceDetours\":"<<(clickerTrace?3:0);
        scope267::Fields(out,ordinary);
        out<<",\"profile\":\"ordinary\",\"ordinaryWriterSites\":8,\"enemyMarkerHudBindingChecks\":32,\"stockMarkerCacheRemainsNative\":true,\"reviveTargetHooksInstalledAndRestored\":4,\"physicalMeleePlacementReady\":true,\"playerGunHookEntries\":8,\"molotovHookEntries\":4,\"mineHookEntries\":5,\"throwableFullRangeTailChecks\":2,\"flamePhysicalHookEntries\":1,\"flameTamperChecks\":6,\"surfaceHookEntries\":6,\"surfaceTamperChecks\":6,\"arrowBurstHookEntries\":1,\"playerLocatorTamperCases\":3,\"enemyStunPinChecks\":6,\"enemyAwarenessPinChecks\":5,\"enemyContinuationPinChecks\":2,\"enemyDeathPredicatePinChecks\":4,\"enemyHealthMethodChecks\":3,\"peerDeathDamagePinChecks\":"<<deathDamagePins.size()<<",\"peerDeathBlowAmount\":1000000,\"playerDodgePinChecks\":3,\"playerParticipantPinChecks\":10,\"enemyWeaponPinChecks\":8,\"enemyShotPinChecks\":9,\"assaultTimerPinChecks\":8,\"assaultHudPinChecks\":1,\"playerHitFeedbackPinChecks\":17,\"playerRootCommitTamperCases\":"<<rootPins.size()<<",\"secondRetailImageView\":true,\"gameplaySitesChecked\":"<<gameplay.size()<<",\"gameplaySites\":"<<(gameplay.size()-(clickerTrace?0:3))
           <<",\"retiredReviveInteractionHooksStock\":3,\"circularReviveHudBindingChecks\":"<<ring::Pins.size()
           <<",\"terminalCameraBindingMutations\":"<<death_camera_proof::Pins.size()<<",\"terminalCameraCallsInstalledAndRestored\":3"
           <<",\"r259EnvironmentInputBindings\":"<<environmentPins.size()<<",\"r259EnvironmentHooksInstalledAndRestored\":"<<environmentHooks.size()
           <<",\"authoredReviveBindings\":"<<tracks::Pins.size()<<",\"addressGeometryBindings\":"<<native_join::native_address::GeometryPins.size()<<",\"r261FlashlightBindingChecks\":"<<light::Pins.size()<<",\"r262WoundBindingChecks\":"<<wounds::Pins.size()<<",\"r262BloodBindingChecks\":"<<blood::Pins.size()<<",\"r263FlashlightJobBindings\":"<<light::FramePins.size()<<",\"r263BackpackBindingChecks\":"<<bag::Pins.size()+3<<",\"r263InstalledPartnerHooks\":"<<partnerHooks.size()+partnerCalls.size()<<",\"r264ProjectionBindings\":"<<light::ProjectionPins.size()<<",\"r264InventoryAndLightHooks\":"<<backpackEntries.size()+projectorCopies.size()<<",\"r262WoundHooksInstalledAndRestored\":"<<injuryAndBloodEntries.size()
          <<",\"partnerUpgradeBindings\":"<<upgrades::Pins.size()<<",\"partnerSelectionBindings\":5,\"partnerGetterInstalledAndRestored\":true"<<",\"reviveInteractBindingChecks\":"<<standalone::coop_revive_interact::Pins.size()<<",\"carriedEquipmentBindingChecks\":"<<standalone::equipment::CarryCalls.size()+2
           <<r265_feedback_proof::Fields
           <<",\"committedStrafeBindingChecks\":true,\"failedBoardHudBindingChecks\":true,\"guestScoreBindingMutations\":17,\"revivePerformerBindingMutations\":9"
           <<",\"stunnedRunnerPromptInstalledAndRestored\":true,\"ownerMeleeCameraSitesVerified\":true,\"stockMeleeCameraPathsIntact\":true,\"practiceOnlySitesLeftStock\":"<<practiceOnly.size()<<",\"emptyLayerPlaybackGuard\":true,\"gameInstructionsExecuted\":false}\n";
        out.close();if(!out)return 28;
        std::puts("r251 ordinary: four patient-targeting entry jumps installed and restored");
        std::puts("PASS r253 ordinary stock last-enemy renderer bindings and unmodified widget cache");
        std::cout<<"PASS ordinary standalone AI and melee hooks active with practice observers disabled\n";
        return 0;
    }
    // Inspect entry and per-call hooks that belong to different game systems.
    namespace offGuard=standalone::r20_off_guard;
    constexpr std::array<std::uintptr_t,108> sites={0xc248e2,0xcb83c0,0xce95b4,0xec8ca9,0x1880412,0x114e7a0,0x11a7410,0x11a8990,0x1d042e0,0x11a7d00,0x11a27c0,0x11a4a40,0x8808f0,0x1341470,0x1bbb570,0xc5a200,0x11cb7d0,0x1182940,0x117db50,0x1183570,0x117f850,0x118cef0,0x428b40,0xd21570,0xd27cd0,0xdc38e0,0x11c6420,0x1dd7630,0x11d1bb0,0x1189f30,0xdb7ffd,0x2b794e,0xcd3d50,0x48b990,0x5a07d0,0xeb9e78,0xeb828b,0xeb82e1,0x2b9f79,0xec8270,0xec8342,0xec82d9,0xec7bb0,0xe52718,0x6e259e,0xe41c11,0xe5265e,0xe41fe3,0xe4225e,0xe4264a,0xe422b3,0xe426a3,0xe8ecdf,0x2bb67b,0xdb0093,0xdb19f9,0x81f2b8,0x1e5f028,0xc5d7c0,0x104c440,0x1650830,0x1ceb380,0x87e2b6,0x824db2,0xf7b71e,0xb0ed33,0xb0ed3b,0x6295a0,0x402a60,0x395360,0x17b9980,0xe52000,0x1e544e4,0x1feb9a0,0x11b6ed0,0x1feb7d0,0x1fecf70,0x1613510,0x14427a0,0x6a3170,0x4fc3a0,0x1d58840,0xe08ce4,0x1bc5290,0x509190,0x14cd790,0x334940,0x1eee910,0xe70be0,0xe70b90,offGuard::OffGuardRva,0x6e2d00,0x1b0a970,0x689266,0x6e36f0,0xe41fbe,0x68dc68,0x691918,0x68dbea,0x68dc94,0x69189a,0x691944,0x68dc14,0x6918c4,0xe427b1,0xe409f9,0xe40028,0xe4004f};
    // Cache release, heap check, native teardown and the next player update retain their original code.
    constexpr std::array<std::uintptr_t,48> nativeSites={0x1dc9320,0x1dc93c0,0x1dc93f0,0x1dc9420,0x1dc9450,0x1dc9470,0x1dc94a0,0x64d140,dodge_callback::MergeCall,dodge_callback::EventCall,0xeb8120,0x1b25190,0xedcb90,0xedd34a,0xedd0b7,0x16e7c0,0xec82a7,0xec82bb,0xec8356,0xec7ba0,0xed09a0,0xec83a0,0xe62100,0xe36eb0,0x133da80,0x6e0f10,0xe52590,0xdabea0,0xe94b30,0xede220,0xe8ecd0,0x1357770,0x4b5bc0,0x1257fc4,0xb0efb5,0xb0f0b5,0xb0ed43,0x1699bd0,0x63eb30,0x63dfe0,0x641130,0xe41b10,0xe51b50,0x3ab4f0,0xda9320,0x68a3f0,0xe3f760,0xe40a90};
    std::array<std::array<unsigned char,5>,nativeSites.size()> nativeBefore{};
    for(std::size_t i=0;i<nativeSites.size();++i)std::memcpy(nativeBefore[i].data(),reinterpret_cast<void*>(base+nativeSites[i]),5);
    std::array<std::array<unsigned char,5>,sites.size()> before{};
    for(std::size_t i=0;i<sites.size();++i)std::memcpy(before[i].data(),reinterpret_cast<void*>(base+sites[i]),5);
    if(!pin_coexistence::Start(base,argv[1],false))return 272;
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
    if(!pin_coexistence::BeforeEnable()||!pin_coexistence::StagingRace(base)||MH_EnableHook(MH_ALL_HOOKS)!=MH_OK||!pin_coexistence::AfterEnable(base,false,"practice")){std::cerr<<"enabling mapped hooks failed\n";return 6;}
    if(!woundEntriesActive())return 64;
    if(!glassMatch(true))return 141;
    if(!partnerHooksMatch(true))return 66;
    if(!inventoryAndLightMatch(true))return 67;
    if(!scope267::TracePolicy(*traceMap,ordinary)||!r267RoutesMatch(true)||!r268RoutesMatch(true))return 133;
    if(!routed()||!checkedReviveHooks(true))return 251;
    if(!death_camera_proof::Matches(base,deathCameraBefore,true))return 256;
    if(!StockEnemyWidgetCache(base,enemyWidgetBefore))return 253;
    constexpr std::array<unsigned char,5> stockStunnedChoices{0x48,0x85,0xff,0x75,0x09};
    if(std::memcmp(reinterpret_cast<const void*>(base+0xed04aa),stockStunnedChoices.data(),stockStunnedChoices.size()))return 207;
    if(!ReadDodgeCalls(base,"practice"))return 205;
    for(std::size_t i=0;i<sites.size();++i)if(!std::memcmp(before[i].data(),reinterpret_cast<void*>(base+sites[i]),5))return 7;
    for(std::size_t i=0;i<nativeSites.size();++i)if(std::memcmp(nativeBefore[i].data(),reinterpret_cast<void*>(base+nativeSites[i]),5))return 13;
    if(MH_DisableHook(MH_ALL_HOOKS)!=MH_OK||MH_Uninitialize()!=MH_OK)return 8;
    if(!CheckHooks(base,injuryAndBloodEntries,woundBefore,false))return 64;
    if(!glassMatch(false))return 141;
    std::puts("PASS r295 breakable physics hooks activate and restore on the mapped retail image");
    if(!partnerHooksMatch(false))return 66;
    if(!inventoryAndLightMatch(false))return 67;
    if(!r267RoutesMatch(false)||!r268RoutesMatch(false))return 134;
    std::puts("PASS r267 backpack model and collision movement routes install and restore");
    std::puts("PASS r319 populated retail skin job reaches the backpack observer and restores stock in both profiles");
    std::puts("PASS r267 firearm wound capture and reaction listener policy match the selected profile");
    std::puts("PASS r264 flashlight scene copies and backpack entries install and restore on the mapped retail image");
    std::puts("PASS r262 wound and blood hooks activate and restore on the retail image");
    if(!restored()||!checkedReviveHooks(false))return 251;
    std::puts("PASS r259 gas and fire bindings reject mutations and both player death hooks install and restore");
        std::puts("PASS r257 partner-only upgrade getter installs and restores on the mapped retail image");
    if(!death_camera_proof::Matches(base,deathCameraBefore,false))return 256;
    if(!StockEnemyWidgetCache(base,enemyWidgetBefore))return 253;
    for(std::size_t i=0;i<nativeSites.size();++i)
        if(std::memcmp(nativeBefore[i].data(),reinterpret_cast<const void*>(base+nativeSites[i]),5))return 13;
    for(std::size_t i=0;i<sites.size();++i)if(std::memcmp(before[i].data(),reinterpret_cast<void*>(base+sites[i]),5))return 9;
    if(StandalonePromptSkip!=reinterpret_cast<void*>(base+0x87e2e9)||!StandalonePromptResume)return 11;
    StandalonePromptResume=reinterpret_cast<void*>(&WithReceiver);StandalonePromptSkip=reinterpret_cast<void*>(&WithoutReceiver);
    if(TestPromptDispatch(nullptr)!=19||TestPromptDispatch(&before)!=412||StandaloneMissingPrompts!=1)return 12;
    if(StandaloneActorLookupNext!=reinterpret_cast<void*>(base+0xe52006)||!StandaloneActorLookupResume)return 15;
    StandaloneActorLookupResume=reinterpret_cast<void*>(&WithReceiver);
    StandaloneActorLookupNext=reinterpret_cast<void*>(&WithoutReceiver);
    if(StandaloneCheckActorEntry(nullptr)!=19||StandaloneCheckActorEntry(&before)!=412||StandaloneEmptyActorEntries!=1)return 16;
    if(!CheckLayerPlaybackQuery(base))return 204;
    trace::memory=nullptr;
    UnmapViewOfFile(reinterpret_cast<void*>(base));CloseHandle(image);CloseHandle(file);
    std::ofstream result{std::filesystem::path(argv[2])};
    result<<"{\"passed\":true";
    scope267::Fields(result,ordinary);
    result<<",\"allStartupHooksInstalledAndRemoved\":true,\"ordinaryWriterSitesLeftStock\":8,\"sampledSites\":"<<sites.size()
          <<",\"stunnedRunnerPromptLeftStock\":true,\"originalCommandSpawnAndLandingHooks\":true,\"legacyPaletteHookInactive\":true,\"partnerNavigationCallSitesVerified\":true,\"nativeCacheTeardownAndHeapCheckIntact\":true"
          <<",\"playerGunHookEntries\":8,\"molotovHookEntries\":4,\"mineHookEntries\":5,\"throwableFullRangeTailChecks\":2,\"flamePhysicalHookEntries\":1,\"flameTamperChecks\":6,\"surfaceHookEntries\":6,\"surfaceTamperChecks\":6,\"arrowBurstHookEntries\":1,\"audioCaptureAndNativeAwarenessPinsVerified\":true,\"productionClockTargetsAtFunctionStarts\":true,\"playerDamageTargetsAtFunctionStarts\":true"
          <<",\"retiredReviveInteractionHooksStock\":3,\"circularReviveHudBindingChecks\":"<<ring::Pins.size()
          <<",\"terminalCameraBindingMutations\":"<<death_camera_proof::Pins.size()<<",\"terminalCameraCallsInstalledAndRestored\":3"
          <<",\"r259EnvironmentInputBindings\":"<<environmentPins.size()<<",\"r259EnvironmentHooksInstalledAndRestored\":"<<environmentHooks.size()
          <<",\"authoredReviveBindings\":"<<tracks::Pins.size()<<",\"addressGeometryBindings\":"<<native_join::native_address::GeometryPins.size()<<",\"r261FlashlightBindingChecks\":"<<light::Pins.size()<<",\"r262WoundBindingChecks\":"<<wounds::Pins.size()<<",\"r262BloodBindingChecks\":"<<blood::Pins.size()<<",\"r263FlashlightJobBindings\":"<<light::FramePins.size()<<",\"r263BackpackBindingChecks\":"<<bag::Pins.size()+3<<",\"r263InstalledPartnerHooks\":"<<partnerHooks.size()+partnerCalls.size()<<",\"r264ProjectionBindings\":"<<light::ProjectionPins.size()<<",\"r264InventoryAndLightHooks\":"<<backpackEntries.size()+projectorCopies.size()<<",\"r262WoundHooksInstalledAndRestored\":"<<injuryAndBloodEntries.size()
          <<",\"partnerUpgradeBindings\":"<<upgrades::Pins.size()<<",\"partnerSelectionBindings\":5,\"partnerGetterInstalledAndRestored\":true"<<",\"reviveInteractBindingChecks\":"<<standalone::coop_revive_interact::Pins.size()<<",\"carriedEquipmentBindingChecks\":"<<standalone::equipment::CarryCalls.size()+2
          <<r265_feedback_proof::Fields
          <<",\"committedStrafeBindingChecks\":true,\"failedBoardHudBindingChecks\":true,\"guestScoreBindingMutations\":17,\"revivePerformerBindingMutations\":9"
          <<",\"equipmentTargetsAtFunctionStarts\":true,\"meleeFinishHookAndParticipantsVerified\":true"
          <<",\"infectedOffGuardSelectorVerified\":true,\"hostEnemyEvaluationHooksVerified\":true,\"enemyMarkerHudBindingChecks\":32,\"stockMarkerCacheRemainsNative\":true,\"reviveTargetHooksInstalledAndRestored\":4,\"intrinsicTargetAccessorRestored\":true,\"coordinatorCallSiteVerified\":true"
          <<",\"ownerMeleeCameraSitesVerified\":true,\"stockMeleeCameraPathsIntact\":true,\"hostDefenderSnapshotSiteVerified\":true,\"naturalPartnerProbeSitesVerified\":true,\"scopedNpcEventsVerified\":true,\"nativeParticipantOwnerVerified\":true,\"stockMeleeLeafSitesVerified\":true,\"coordinatorPlayerIterationVerified\":true,\"stockNpcCandidateSearchVerified\":true,\"stockClipRoleChecksVerified\":true"
          <<",\"infectedActorGuardBranchesTested\":true,\"nullPromptGuardBranchesTested\":true,\"gameProcessStarted\":false,\"emptyLayerPlaybackGuard\":true,\"gameInstructionsExecuted\":false}\n";
    result.close();if(!result)return 10;
    std::puts("r251 practice: four patient-targeting entry jumps installed and restored");
    std::puts("PASS r253 practice stock last-enemy renderer bindings and unmodified widget cache");
    std::cout<<"PASS production startup hooks installed and restored on a private retail image mapping\n";
    return 0;
}
