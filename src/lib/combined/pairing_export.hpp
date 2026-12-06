#pragma once
// Combined dev16: what the join ASI (NoReturnEncounterJoin.asi) tells the movement bridge (NoReturnOnline.asi) about
// the pairing, in the game process only (exported as NoReturnJoinPairing; never written to disk). Sequence lock: the
// writer makes `sequence` odd, writes, then even again; a reader retries while it is odd or has moved.
// The bridge answers a run request through the two result words, outside the sequence lock.
#include <windows.h>
#include <intrin.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>

namespace join_flow {
inline constexpr std::uint32_t ExportVersion=1;
enum class RunResult:LONG {None=0,Pushed=1,NotInMenu=2,Expired=3,Refused=4,Faulted=5};
struct PairingExport {
    volatile LONG sequence;
    std::uint32_t version;          // ExportVersion once the join is running
    std::uint32_t windowPairing;    // 1: pairing comes from the Host/Join window; 0: fixed INI pairing (old behaviour)
    std::uint32_t epoch;            // +1 on every pairing change; 0 until the first one
    std::uint32_t paired;           // 1 while a friend is set
    std::uint32_t peerIp;           // the friend's IPv4, host byte order
    std::uint32_t peerBridgePort;   // the friend's bridge port (the join channel is the next port)
    std::uint8_t key[32];           // session key from the code handshake: the pairing key for both ASIs
    std::uint8_t tag[16];           // bridge encounter tag derived from the key
    std::uint32_t friendPresent;    // the join channel hears the friend now
    std::uint64_t friendChangedAt;  // GetTickCount64 of the last present/absent change
    std::uint32_t leaveInEncounter; // 1: remove the friend's copy mid-encounter too (solo-checked); 0: at the next load
    std::uint32_t runRequest;       // +1 for each "Create the run" press on P2's PC
    std::uint32_t runType;          // P1's run type for that request: 0 Standard, 1 Custom
    volatile LONG runResultFor;     // written by the bridge: the request it answered
    volatile LONG runResult;        // written by the bridge: RunResult
};
struct PairingView {
    bool valid=false,windowPairing=false,paired=false,friendPresent=false,leaveInEncounter=true;
    std::uint32_t epoch=0,peerIp=0,peerBridgePort=0,runRequest=0,runType=0;
    std::array<std::uint8_t,32> key{};
    std::array<std::uint8_t,16> tag{};
    std::uint64_t friendChangedAt=0;
};
inline bool ReadPairing(const PairingExport* e,PairingView& out) {
    if(!e) return false;
    for(int attempt=0;attempt<64;++attempt) {
        const LONG before=e->sequence;
        if(before&1) {YieldProcessor();continue;}
        std::atomic_thread_fence(std::memory_order_acquire);
        PairingView v;
        v.valid=e->version==ExportVersion;v.windowPairing=e->windowPairing!=0;v.epoch=e->epoch;v.paired=e->paired!=0;
        v.peerIp=e->peerIp;v.peerBridgePort=e->peerBridgePort;std::memcpy(v.key.data(),e->key,v.key.size());
        std::memcpy(v.tag.data(),e->tag,v.tag.size());v.friendPresent=e->friendPresent!=0;v.friendChangedAt=e->friendChangedAt;
        v.leaveInEncounter=e->leaveInEncounter!=0;v.runRequest=e->runRequest;v.runType=e->runType;
        std::atomic_thread_fence(std::memory_order_acquire);
        if(e->sequence==before) {out=v;SecureZeroMemory(v.key.data(),v.key.size());return true;}
    }
    return false;
}
// Writer side; callers serialise writers with their own lock.
template<class Change> void WritePairing(PairingExport& e,Change&& change) {
    InterlockedIncrement(&e.sequence);
    change(e);
    InterlockedIncrement(&e.sequence);
}
}
