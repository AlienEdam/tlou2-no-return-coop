#include "player_progress.hpp"
#include "partner_navigation.hpp"
#include "retail_pins.hpp"
#include "third_party/minhook/include/MinHook.h"

namespace standalone::player_progress {
namespace pins=retail::player_progress;
static_assert(std::atomic<ActorAddress>::is_always_lock_free && sizeof(std::atomic<ActorAddress>)==8);
static const std::atomic<ActorAddress> emptyConstruction{};
Restore stockRestore{};
CurrentPlayer stockCurrentPlayer{};
extern "C" {
    const std::atomic<ActorAddress>* NrProgressConstructing=&emptyConstruction;
    void* NrProgressStockReset{};
    void* NrProgressAfterReset{};
    void NR_SelectPinnedProgressReset(const void*);
}

static bool ReplicaComponent(ActorAddress component){
    const auto error=GetLastError();
    const bool replica=component>pins::ActorComponent && navigation::IsPartner(component-pins::ActorComponent);
    SetLastError(error);
    return replica;
}

void __fastcall RestoreForPlayer(ActorAddress component,const char* file,unsigned line,const char* event,const void* record){
    if(!ReplicaComponent(component))stockRestore(component,file,line,event,record);
}

ActorAddress __fastcall CheckpointPlayer(){
    const auto context=stockCurrentPlayer();
    const auto error=GetLastError();
    // Choose the physical player before stock selects the destination row and collects inventory.
    // Both checkpoint callers already omit the player record if no live player is available.
    const auto owner=navigation::IsPartner(context)?native_join::native::Player(0):context;
    SetLastError(error);
    return owner;
}

bool Prepare(ActorAddress base,const std::atomic<ActorAddress>& constructing){
    for(const auto& pin:pins::Pins)if(!pin_match::Matches(base,pin))return false;
    NrProgressConstructing=&constructing;
    NrProgressAfterReset=reinterpret_cast<void*>(base+pins::AfterReset);
    auto* reset=reinterpret_cast<void*>(base+pins::ResetStore);
    NR_SelectPinnedProgressReset(reset);
    const auto installed=MH_CreateHook(reset,reinterpret_cast<void*>(&NrProgressResetGate),&NrProgressStockReset);
    NR_SelectPinnedProgressReset(nullptr);
    if(installed!=MH_OK)return false;

    stockRestore=reinterpret_cast<Restore>(base+pins::RestoreState.rva);
    stockCurrentPlayer=reinterpret_cast<CurrentPlayer>(base+pins::ContextPlayer.rva);
    for(const auto call:{pins::InitRestoreCall,pins::SwapRestoreCall}){
        if(MH_CreateCallHook(reinterpret_cast<void*>(base+call),reinterpret_cast<void*>(stockRestore),
                             reinterpret_cast<void*>(&RestoreForPlayer))!=MH_OK)return false;
    }
    for(const auto call:{pins::RememberPlayer.rva,pins::RefreshPlayer.rva}){
        if(MH_CreateCallHook(reinterpret_cast<void*>(base+call),reinterpret_cast<void*>(stockCurrentPlayer),
                             reinterpret_cast<void*>(&CheckpointPlayer))!=MH_OK)return false;
    }
    return true;
}
}
