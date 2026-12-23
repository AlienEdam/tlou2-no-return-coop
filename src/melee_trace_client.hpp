#pragma once
#include "coop_profile.hpp"
#include "pin_match.hpp"
#include "retail_pins.hpp"
#include "wound_observation.hpp"
#include "evaluated_pose_runs.hpp"
#include "melee_trace_calls.hpp"
#include "stun_inputs.hpp"
#include "rescue_damage.hpp"
#include "rescue_fit_history.hpp"
#include "trace_checkpoint.hpp"
#include "clicker_outcome.hpp"
#include "bystander_attack_option.hpp"
#include "freeze_client.hpp"
#include "third_party/minhook/include/MinHook.h"
#include <filesystem>
#include <sstream>
#include <string_view>

namespace standalone::melee_trace {
inline bool MatchPin(Tap tap,const void* address){
    const auto& pin=pins[tap];
    return address && pin_match::Matches(reinterpret_cast<std::uintptr_t>(address)-pin.rva,
                                         {pin.name,pin.rva,32,pin_match::Hash(pin.bytes)});
}
inline U VerifyPins(U base,std::string_view image){
    if(!base||image!="5bab2dccf313b1b89f41957aab679a618be8a135e65cff9bfd40ce0069ec8d31")return 0;
    U mask{};for(unsigned i=0;i<TapCount;++i)
        if(MatchPin(static_cast<Tap>(i),reinterpret_cast<const void*>(base+pins[i].rva)))mask|=U{1}<<i;
    return mask;
}
inline void Start(const std::filesystem::path& folder,U base,std::string_view image,std::string_view plugin){
    const auto ini=coop_profile::ReadPath(folder);
    if(!GetPrivateProfileIntW(coop_profile::Section(ini.c_str()),L"MeleeTrace",1,ini.c_str()))return;
    const U pid=GetCurrentProcessId(),birth=freeze::Birth(GetCurrentProcess());
    const auto path=folder/(L"NoReturnCoop.trace."+std::to_wstring(pid)+L"."+std::to_wstring(birth)+L".bin");
    auto file=CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file==INVALID_HANDLE_VALUE){initError=GetLastError();return;}
    auto mapping=CreateFileMappingW(file,nullptr,PAGE_READWRITE,0,sizeof(Store),nullptr);
    if(!mapping){initError=GetLastError();CloseHandle(file);return;}
    auto* view=MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(Store));
    if(!view)initError=GetLastError();
    CloseHandle(mapping);CloseHandle(file);if(!view)return;
    auto* s=::new(view) Store;auto& h=s->h;LARGE_INTEGER freq;QueryPerformanceFrequency(&freq);
    h.version=Schema;h.size=sizeof(Header);h.pid=pid;h.birth=birth;h.frequency=freq.QuadPart;h.base=base;
    if(image.size()==64)std::memcpy(h.image,image.data(),64);
    if(plugin.size()==64)std::memcpy(h.plugin,plugin.data(),64);
    for(unsigned i=0;i<TapCount;++i){
        std::wstring key=L"MeleeTraceTap_";for(const char* p=pins[i].name;*p;++p)key.push_back(static_cast<wchar_t>(*p));
        if(GetPrivateProfileIntW(coop_profile::Section(ini.c_str()),key.c_str(),1,ini.c_str()))h.requested|=U{1}<<i;
    }
    mappedPath=path;
    h.magic=Magic;memory.store(s,std::memory_order_release);
}
inline U prepared{};
template<Tap T,class Fn> void InstallOne(U base,Fn replacement,bool call=false){
    const auto bit=U{1}<<T;if(!(prepared&bit))return;
    auto at=reinterpret_cast<void*>(base+pins[T].rva);
    MH_STATUS status{};
    if(call){
        original<T> = reinterpret_cast<void*>(base+0xe41b10);
        status=MH_CreateCallHook(at,original<T>,reinterpret_cast<void*>(replacement));
    }else status=MH_CreateHook(at,reinterpret_cast<void*>(replacement),&original<T>);
    if(status!=MH_OK)prepared&=~bit;
}
inline void Prepare(U base,bool practice,std::string_view image){
    auto* s=memory.load();if(!s&&practice)return;
    const auto verified=VerifyPins(base,image);if(s)Set(s->h.verified,verified);
    constexpr U woundTaps=(U{1}<<TakeHit)|(U{1}<<Reaction);
    prepared=practice?0:(verified&(woundTaps|(s?Load(s->h.requested):0)));
    if(!practice)prepared|=verified&(U{1}<<AttackFind);
    InstallOne<Intent>(base,&IntentHook);InstallOne<AttackFind>(base,&PhysicalFind<AttackFind>,true);
    InstallOne<ReactionFind>(base,&PhysicalFind<ReactionFind>,true);InstallOne<ManualFind>(base,&PhysicalFind<ManualFind>,true);
    if(!practice&&human_melee_trace::enabled.load(std::memory_order_relaxed)){
        prepared|=verified&((U{1}<<AnimBegin)|(U{1}<<ControllerStart)|(U{1}<<ControllerEnd)|(U{1}<<ChannelLocator));
        InstallOne<ChannelLocator>(base,&HumanChannelHook);
        // Observe existing Twelve Weeks ABI lookups, only while stock begins a selected role.
        const auto attach=[&](unsigned rva,U hash,auto hook,auto& trampoline){
            if(image!="5bab2dccf313b1b89f41957aab679a618be8a135e65cff9bfd40ce0069ec8d31"||
               !pin_match::Matches(base,{"stock clip lookup",rva,32,hash})||
               MH_CreateHook(reinterpret_cast<void*>(base+rva),reinterpret_cast<void*>(hook),
                             reinterpret_cast<void**>(&trampoline))!=MH_OK)human_melee_trace::journal.Lost(human_melee_trace::BindingLost,human_melee_trace::ActionEvidence,{},0,0,human_melee_trace::Forever);
        };
        attach(0x1351a30u,0x4d7700a15bf6ccb2ULL,&ExactLookupHook,exactLookup);
        attach(0x167e1f0u,0xae0f282fa4b62756ULL,&TableLookupHook,tableLookup);
        const auto observeCall=[&](auto call,auto callee,auto replacement,auto& stock){
            stock=reinterpret_cast<decltype(replacement)>(base+callee.rva);
            if(image!="5bab2dccf313b1b89f41957aab679a618be8a135e65cff9bfd40ce0069ec8d31"||
               !pin_match::Matches(base,call)||!pin_match::Matches(base,callee)||
               MH_CreateCallHook(reinterpret_cast<void*>(base+call.rva),reinterpret_cast<void*>(stock),
                                 reinterpret_cast<void*>(replacement))!=MH_OK)
                human_melee_trace::journal.Lost(human_melee_trace::BindingLost,human_melee_trace::ActionEvidence,{},0,0,human_melee_trace::Forever);
        };
        namespace pins=retail::human_melee;
        observeCall(pins::BeginAssetCall,pins::ActorAsset,&RoleLookupHook,roleLookup);
        observeCall(pins::PlayerPublished,pins::Definition,&PlayerBoundDefinitionHook,playerBoundDefinition);
    }
    InstallOne<AnimBegin>(base,&BeginHook);InstallOne<ControllerStart>(base,&StartHook);InstallOne<ControllerEnd>(base,&EndHook);
    InstallOne<Radius>(base,&RadiusHook);InstallOne<TakeHit>(base,&HitHook);InstallOne<Reaction>(base,&SelectHook);InstallOne<Mash>(base,&MashHook);
}
inline void Enabled(){if(auto* s=memory.load())Set(s->h.enabled,prepared);}
inline std::string Status(){
    std::ostringstream out;
    std::ostringstream presses;
    const auto wounds=clicker_reaction::ledger.Json([&](const auto& rows){stun_inputs::Json(presses,rows);});
    out<<"{\"combatDecisions\":{\"enabled\":"<<interactions::enabled<<",\"stunInputs\":"<<presses.str()
       <<",\"rescueDamage\":";rescue_damage::Json(out);
    out<<",\"wallFit\":";rescue_fit::Json(out);
    out<<"},\"clickerNativeDeaths\":"<<clicker_outcome::history.Json()<<",\"clickerWoundReactions\":"<<wounds<<",\"woundObservations\":"<<wound_observation::journal.Json()<<",\"evaluatedPoseRuns\":"<<evaluated_pose_runs::journal.Json()<<",\"traceRouteEpisodes\":{\"native\":"<<bystander::traceNativeEpisodes.load()<<",\"bystander\":"<<bystander::traceBystanderEpisodes.load()
       <<"},\"alternate\":"<<alternate.load()<<",\"mappingError\":"<<initError.load();
    out<<",\"humanMeleeHookCounts\":";human_melee_trace::WriteProbes(out);
    out<<",\"checkpoint\":";checkpoint.Write(out);
    out<<",\"grabEntries\":"<<grab_record::journal.Json();
    out<<",\"watchedParticipantHookCounts\":";human_melee_trace::WriteProbes(out,true);
    if(auto* s=memory.load()){
        out<<",\"limitedFrames\":"<<Load(s->h.limited)<<",\"excessProducer\":"<<Load(s->h.excess)<<",\"pendingLost\":"<<Load(s->h.pendingLost);
        out<<",\"disabledTaps\":[";bool comma=false;
        for(unsigned i=0;i<TapCount;++i)if(!(Load(s->h.enabled)&(U{1}<<i))){if(comma)out<<',';comma=true;out<<'"'<<pins[i].name<<'"';}
        out<<"],\"rings\":[";comma=false;
        for(const auto& r:s->h.rings){if(comma)out<<',';comma=true;out<<"{\"records\":"<<Load(r.write)<<",\"highWater\":"<<Load(r.high)<<",\"drops\":"<<Load(r.drops)<<'}';}
        out<<']';
        for(unsigned active=0;active<2;++active){
            U total{},n{},p50{},p99{};for(const auto& h:histogram[active])total+=h.load();
            for(unsigned i=0;i<252;++i){const auto last=n;n+=histogram[active][i].load();
                if(last<(total+1)/2&&n>=(total+1)/2)p50=i;
                if(last<(total*99+99)/100&&n>=(total*99+99)/100)p99=i;}
            out<<(active?",\"activeFrameUs\":" : ",\"idleFrameUs\":")<<"{\"frames\":"<<total<<",\"p50\":"<<p50<<",\"p99\":"<<p99<<",\"max\":"<<maxUs[active].load()<<'}';
        }
    }
    out<<'}';return out.str();
}
}
