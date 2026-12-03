#pragma once
#include "../../run-join/native-world-import/world_target.hpp"
#include "practice_placement.hpp"
#include <atomic>
#include <cmath>
#include <mutex>

namespace nr_practice {
using Id=std::uint64_t;
constexpr Id MapId=0xc1b4574fe7b02e1bull, Task=0xebce53de89c1ebe5ull;
constexpr Id Map=boundary_graph::Sid("t2r-capitol-hill-assault");
constexpr Id Runner=boundary_graph::Sid("npc-infected-runner-1");
constexpr Id RunnerSchema=boundary_graph::Sid("npc-infected-runner");
static_assert(RunnerSchema==0x378bfd638a044048ull);

// Stock Capitol Hill Assault. Layout 2 loads the gas station and bookstore.
// Both encounter seeds come from the same recorded stock node.
inline bool Gas(const world_import::Node& n) {
    return n.values[0]==MapId && n.values[1]==0 && n.values[4]==2 && n.values[5]==3
        && n.values[6]==Task && n.values[8]==Map && !n.modifierCount;
}
inline bool SetBoard(world_import::Target& world) {
    if(!world_import::Valid(world))return false;
    auto& n=world.encounters[0];
    n.values[0]=MapId;n.values[1]=0;n.values[2]=0;n.values[3]=3583425208u;
    n.values[4]=2;n.values[5]=3;n.values[6]=Task;n.values[7]=1839294067u;n.values[8]=Map;
    n.modifierCount=0;n.modifiers={};
    return world_import::Valid(world);
}

// The script reads an array header, then 16-byte NPC schema rows. These objects
// have static lifetime because the stock spawn coroutine can yield between reads.
struct Npc {Id schema,options;};
struct Roster {const Npc* rows;std::uint32_t count,pad;};
inline constexpr Npc runnerRow{RunnerSchema,0};
inline const Roster one{&runnerRow,1,0},empty{&runnerRow,0,0};
inline const Roster* const oneSlot=&one;
inline const Roster* const emptySlot=&empty;
static_assert(sizeof(Npc)==16 && offsetof(Roster,count)==8);

inline float SafeDamage(float amount,int health) {
    if(!(amount>0) || health<=1)return 0;
    return (std::min)(amount,static_cast<float>(health-1));
}

// Worker and callback exchange only session-scoped values. Enemy IDs and
// placements are cleared on every new board and on leaving the encounter.
struct State {
    std::atomic<Id> token{},structure{},peerOffer{},peerReady{},actorId{},healAt{};
    std::atomic<unsigned> reset{},placed{},waves{},hits{},clamps{},refills{},lastBefore{},lastAfter{};
    std::atomic<unsigned> requests{},changed{},refused{},peerResults{},hostOriginResults{},waveMismatch{},locationRefused{};
    std::atomic<Id> reactionLayer{},reactionAt{};
    std::atomic<unsigned> swings{},reactionRequests{},reactionTracks{},heldCompletions{};
    std::atomic<bool> seenLive{},host{},started{},inRoom{},rosterIssued{},roomSeen{},pairedHub{};
    std::atomic<bool> hostOption{},mapOption{};
    std::mutex lifecycle;
    std::atomic<unsigned> nativeReturns{},fallRecoveries{},groundPolls{};
    void ClearLocked() {
        token=0;inRoom=false;seenLive=false;started=false;roomSeen=false;rosterIssued=false;actorId=0;structure=0;
        reset=0;placed=0;healAt=0;waves=0;hits=0;clamps=0;refills=0;requests=0;changed=0;
        reactionLayer=0;reactionAt=0;swings=0;reactionRequests=0;reactionTracks=0;heldCompletions=0;
        refused=0;peerResults=0;hostOriginResults=0;waveMismatch=0;locationRefused=0;lastBefore=0;lastAfter=0;
        nativeReturns=0;fallRecoveries=0;groundPolls=0;
    }
    void Clear() {std::lock_guard guard(lifecycle);ClearLocked();}
    void Bind(Id run,Id generation,bool isHost) {
        std::lock_guard guard(lifecycle);ClearLocked();if(!run||!generation)return;
        structure=run;host=isHost;reset=isHost?1u:0u;token=generation;
    }
    bool Complete(Id run,Id actor,unsigned turn){
        std::lock_guard guard(lifecycle);
        if(!run||!actor||!turn||token!=run||actorId!=actor||!inRoom||reset!=turn||placed>=turn)return false;
        placed=turn;healAt=0;reactionLayer=0;return true;
    }
    void RequestReset(){
        std::lock_guard guard(lifecycle);
        const auto current=placed.load();
        if(host&&inRoom&&token&&current&&reset==current&&current!=UINT32_MAX)reset=current+1;
    }
    bool Matches(Id run)const{return token.load()!=0 && run && structure.load()==run;}
    bool StartOnce(){bool expected=false;return token && started.compare_exchange_strong(expected,true);}
    bool Room(Id run) const {return inRoom && Matches(run);}
    Id Wave() {
        ++waves;
        const bool first=!rosterIssued.exchange(true);
        return reinterpret_cast<Id>(first?&oneSlot:&emptySlot);
    }
    void PeerReset(Id generation,unsigned value) {
        if(!value||value<=reset.load())return;
        std::lock_guard guard(lifecycle);
        if(!host&&generation&&token==generation&&value>reset)reset=value;
    }
};
inline State state;
}
