#pragma once
#include <atomic>
#include <cstdint>

namespace standalone::player_progress {
using ActorAddress=std::uintptr_t;
using Restore=void(__fastcall*)(ActorAddress,const char*,unsigned,const char*,const void*);
using CurrentPlayer=ActorAddress(__fastcall*)();
extern Restore stockRestore;
extern CurrentPlayer stockCurrentPlayer;
void __fastcall RestoreForPlayer(ActorAddress component,const char* file,unsigned line,const char* event,const void* record);
ActorAddress __fastcall CheckpointPlayer();
bool Prepare(ActorAddress base,const std::atomic<ActorAddress>& constructing);

// The reset occurs inside Player::Init, before it publishes the second seat's handle.
extern "C" {
    extern const std::atomic<ActorAddress>* NrProgressConstructing;
    extern void* NrProgressStockReset;
    extern void* NrProgressAfterReset;
    void NrProgressResetGate();
}
}
