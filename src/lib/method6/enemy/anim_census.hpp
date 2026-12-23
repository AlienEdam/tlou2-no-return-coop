#pragma once
#include "../../../pin_match.hpp"
#include "../../../backpack_job.hpp"
#include "../../../gunshot_draw_tap.hpp"
// r43 observe-only animation-command census of synced enemies (both PCs; role 1 = P1's originals, 0 = P2's copies).
// One hook on AnimControl::CreateAnimCmds (0x14427a0, Twelve Weeks' capture point): the original runs first and is never
// changed; for an AnimControl that belongs to a mapped enemy the commands it appended are copied and translated with the
// Twelve Weeks sender rules (anim_census_core.hpp) to measure what an AnimCmdList stream would carry. Every 500 ms per
// enemy one translated (or, when skipped, raw) list is kept for offline analysis (tools/method6/census_report.py).
// Nothing is sent, replayed or written into the game. AnimCensus=0 turns off enemy census and replay.
// Animation jobs run this: no locks, no allocation, no game calls, guarded reads only.
// r44: the same hook carries the replay prototype (anim_replay.hpp): P1 publishes each original's translated list, and on
// P2 a permitted copy draws P1's list instead of running its own CreateAnimCmds (then this frame is not counted here).
#include "anim_census_core.hpp"
#include "anim_replay.hpp"
#include "../../../infected_binding_native.hpp"
#include "../../../infected_matcher_program.hpp"
#include "../../join-run/native_read_bytes.hpp"
#include "player_reload_bridge.hpp"
#include "../../../third_party/minhook/include/MinHook.h"
#include <Windows.h>
#include <array>
#include <atomic>
#include <cstdio>
#include <string>

namespace nr_census {
inline constexpr std::uintptr_t CreateAnimCmdsRva=0x14427a0;inline constexpr std::uint64_t CreateAnimCmdsFnv40=0xa91b066e89c22c92ULL;
inline constexpr std::uintptr_t AnimControlOffset=nr_replay::ReceiverControlOffset; // actor -> AnimControl (Twelve Weeks GO_ANIMCONTROL; probe::Container)
inline constexpr unsigned Slots=34,RingSize=128,MaxPlugins=64,MaxUnknown=16,ClipTable=8192; // ring: 2 samples/s x 32 enemies, drained ~1/s
inline constexpr std::uint64_t SampleMs=500,SlotFreshMs=1000,FileCap=32ULL*1024*1024;
// r52: enemies keep slots 0-31; 32 = this PC's player (role 1, publish), 33 = the other player's character (role 0, replay).
inline constexpr unsigned PlayerSlotFirst=32;
static_assert(PlayerSlotFirst+2==Slots,"two player slots after the enemy slots");
using CreateAnimCmds=std::uintptr_t(__fastcall*)(std::uintptr_t,std::uintptr_t,std::uintptr_t);

inline bool ReadU32(std::uintptr_t at,std::uint32_t& v){if(at<0x10000)return false;__try{v=*reinterpret_cast<const std::uint32_t*>(at);return true;}__except(NR_FREEZE_FILTER(1, EXCEPTION_EXECUTE_HANDLER)){return false;}}
inline bool ReadPtr(std::uintptr_t at,std::uintptr_t& v){if(at<0x10000)return false;__try{v=*reinterpret_cast<const std::uintptr_t*>(at);return true;}__except(NR_FREEZE_FILTER(2, EXCEPTION_EXECUTE_HANDLER)){return false;}}
inline bool CopyDwords(std::uintptr_t at,std::uint32_t* to,std::uint32_t n){if(at<0x10000)return false;__try{std::memcpy(to,reinterpret_cast<const void*>(at),n*4ull);return true;}__except(NR_FREEZE_FILTER(3, EXCEPTION_EXECUTE_HANDLER)){return false;}}
inline bool ReadClip(std::uint64_t pointer,std::uint64_t& nameId,std::uint32_t& skelId){
    if(pointer<0x10000||pointer>0x7fffffffffffULL)return false;
    __try{nameId=*reinterpret_cast<const std::uint64_t*>(pointer+ClipNameId);skelId=*reinterpret_cast<const std::uint32_t*>(pointer+ClipSkelId);return true;}
    __except(NR_FREEZE_FILTER(4, EXCEPTION_EXECUTE_HANDLER)){return false;}
}

struct SlotRef {std::atomic<std::uintptr_t> ac{},humanActor{};std::atomic<std::uint64_t> spawner{},at{},sampledAt{},epoch{};std::atomic<std::uint32_t> occurrence{},humanGeneration{};std::atomic<int> role{-1};std::atomic<bool> human{};};
struct RoleStats {
    std::atomic<std::uint64_t> lists{},translated{},rawDwords{},rawMax{},outDwords{},outMax{},slotsMax{},clips{},clipsMax{},unnamedClips{},feathers{},
        jointPose{},rawPointer{},markers{},pluginsCarried{},pluginsDropped{},framesWithDrop{},blends{},opOther{},readFailed{};
    std::array<std::atomic<std::uint64_t>,SkipKinds> skips{};std::array<std::atomic<std::uint64_t>,64> ops{};
};
struct Plugin {std::atomic<std::uint64_t> sid{};std::atomic<std::uint32_t> size{};std::atomic<bool> carried{};std::array<std::atomic<std::uint64_t>,2> frames{};};
struct Unknown {std::atomic<std::uint32_t> op{};std::array<std::atomic<std::uint64_t>,2> frames{};};
#pragma pack(push,1)
struct RecordHeader { // little endian; data dwords follow
    char magic[4];std::uint32_t bytes;std::uint64_t tick,spawner;std::uint32_t occurrence,slot;std::uint8_t role,human,skip,translated;
    std::uint32_t rawDwords,dataDwords,unknownOp,poseSlots,clips,unnamedClips,feathers,pluginsDropped,pluginsCarried;
};
#pragma pack(pop)
static_assert(sizeof(RecordHeader)==72,"census record header");
struct Sample {std::atomic<int> state{};RecordHeader header{};std::array<std::uint32_t,MaxDwords> data{};};

inline CreateAnimCmds original{};
inline std::atomic<bool> armed{};inline const char* reason="not_installed";
inline std::array<SlotRef,Slots> slots{};inline std::array<RoleStats,2> stats{};
inline std::array<Plugin,MaxPlugins> plugins{};inline std::array<Unknown,MaxUnknown> unknown{};
inline std::array<std::atomic<std::uint64_t>,ClipTable> clipSeen{};inline std::atomic<std::uint64_t> distinctClips{},clipTableFull{};
inline std::array<Sample,RingSize> ring{};inline std::atomic<unsigned> ringCursor{};
inline std::atomic<std::uint64_t> calls{},matched{},notes{},noteFailed{},samplesTaken{},ringFull{},samplesWritten{},bytesWritten{},pluginTableFull{},unknownTableFull{};

// Mover hook (segmented_pose.hpp LocationAfter) for every mapped enemy: remember its AnimControl. Compared only, never read.
inline void Note(unsigned slot,int role,std::uintptr_t actor,std::uint64_t spawner,std::uint16_t occurrence,bool human,std::uint64_t now,std::uint64_t epoch=0,std::uint32_t generation=0){
    if(slot>=Slots||role<0||role>1||!armed.load(std::memory_order_relaxed))return;
    std::uintptr_t ac{};if(!ReadPtr(actor+AnimControlOffset,ac)||ac<0x10000){++noteFailed;return;}
    auto& s=slots[slot];s.role.store(role,std::memory_order_relaxed);s.spawner.store(spawner,std::memory_order_relaxed);
    s.occurrence.store(occurrence,std::memory_order_relaxed);s.human.store(human,std::memory_order_relaxed);
    s.humanActor.store(human?actor:0,std::memory_order_relaxed);s.humanGeneration.store(generation,std::memory_order_relaxed);
    s.epoch.store(epoch,std::memory_order_release);
    s.ac.store(ac,std::memory_order_release);s.at.store(now,std::memory_order_release);++notes;
}
// A signed ordinary publisher survives movement of its native body. Only the
// socket thread changes the descriptor. A job checks the capture epoch on both
// sides of stock evaluation, including when its AnimControl missed the cache.
struct Publisher {
    std::atomic<std::uint64_t> epoch{},id{},look{};
    std::atomic<std::uintptr_t> handle{};
    std::atomic<unsigned> generation{};
};
inline std::array<Publisher,PlayerSlotFirst> publishers{};
inline void BindPublisher(unsigned slot,std::uint64_t epoch,std::uintptr_t handle,std::uint64_t id,
                          std::uint64_t look,unsigned generation){
    auto& p=publishers[slot];
    if(p.epoch.load()==epoch)return;
    p.epoch.store(0);
    if(epoch){p.handle=handle;p.id=id;p.look=look;p.generation=generation;p.epoch.store(epoch);}
}
namespace ib=::standalone::infected_binding;
inline std::uintptr_t LivePublisher(std::uintptr_t handle,std::uint64_t id,std::uint64_t look,unsigned generation,
                                    std::uintptr_t ac=0){
    std::uintptr_t body{},back{},liveId{},liveLook{},control{},again{};
    unsigned flags{},gen{};
    if(!id||!look||!generation||handle<0x10000||!ib::Test(ib::Observed(ReadPtr(handle+8,body),ib::VerifyHandle),ib::HandleRead)||body<0x10000||
       !ib::Test(ib::Observed(ReadPtr(body+0x80,back),ib::BackPointer),ib::BackRead)||ib::Refuses(back!=handle,ib::Back)||!ib::Test(ib::Observed(ReadU32(body+0x94,gen),ib::Gen),ib::GenRead)||ib::Refuses(gen!=generation,ib::Generation)||
       !ib::Test(ib::Observed(ReadU32(body+0xc,flags),ib::Flags),ib::FlagsRead)||ib::Refuses((flags&1),ib::Removed)||!ib::Test(ib::Observed(ReadPtr(body+0xc0,liveId),ib::BodyId),ib::IdRead)||ib::Refuses(liveId!=id,ib::Identity)||
       !ib::Test(ib::Observed(ReadPtr(body+0x180,liveLook),ib::Appearance),ib::LookRead)||ib::Refuses(liveLook!=look,ib::Look)||
       (ac&&(!ib::Test(ib::Observed(ReadPtr(body+AnimControlOffset,control),ib::Control),ib::Read)||ib::Refuses(control!=ac,ib::Controller)))||
       !ib::Test(ib::Observed(ReadPtr(handle+8,again),ib::VerifyAgain),ib::HandleRead)||ib::Refuses(again!=body,ib::Occupant))return 0;
    return body;
}
inline std::uintptr_t PublisherBody(unsigned slot,std::uintptr_t ac,std::uint64_t token){
    const auto& p=publishers[slot];
    if(!token||p.epoch.load()!=token)return 0;
    ib::Scope publisherOnly(nullptr);
    const auto body=LivePublisher(p.handle,p.id,p.look,p.generation,ac);
    return p.epoch.load()==token&&nr_replay::captureBindings[slot].load()==token?body:0;
}
inline int MovedPublisher(std::uintptr_t ac,std::uint64_t now){
    for(unsigned i=0;i<PlayerSlotFirst;++i){
        const auto token=publishers[i].epoch.load();
        if(!token)continue;
        const auto at=slots[i].at.load();
        if(at&&now>=at&&now-at<=SlotFreshMs&&PublisherBody(i,ac,token))return static_cast<int>(i);
    }
    return -1;
}
inline nr_replay::ReceiverMove MovedReceiver(unsigned slot,std::uintptr_t ac,std::uint64_t now){
    const auto& permit=nr_replay::permission[slot];
    const auto binding=permit.binding.load(std::memory_order_acquire);
    if(!binding||slots[slot].role.load()!=0||permit.until.load()<now)return {};
    const bool human=slots[slot].human.load();
    if(human&&(slots[slot].epoch.load()!=binding||permit.epoch.load()!=binding||
       nr_replay::humanEpochs[slot].load()!=binding||!nr_replay::humans.load()))return {};
    const auto& receiver=nr_replay::twinReceivers[slot];
    const auto handle=receiver.handle.load();
    const auto registered=permit.actor.load();
    std::uintptr_t body{},control{};
    if(!registered||nr_replay::ordinaryTwinActors[slot].load()!=registered||receiver.binding.load()!=binding||
       !handle||!ib::Search(ReadPtr(handle+8,body),slot,binding,ib::SearchHandle)||!body||body==registered||
       !ib::Search(ReadPtr(body+AnimControlOffset,control),slot,binding,ib::SearchControl)||control!=ac)return {};
    ib::Scope candidate(!human&&ib::active&&ib::active->draw&&ib::active->requestedControl==ac?ib::active:nullptr);
    if(ib::active)ib::Begin(*ib::active,slot,binding,now);
    const auto ticket=receiver.Admission();
    if(ib::Refuses((ticket.gate&&::standalone::ordinary_binding::Gate::State(ticket.Read())!=::standalone::ordinary_binding::Mode::Ready),ib::Lease)||
       ib::Refuses((!human&&receiver.input.load()!=nr_replay::RigInput::Ready),ib::Rig)||!receiver.Live(body,binding)||
       ib::Refuses(LivePublisher(handle,receiver.id,receiver.look,receiver.generation,ac)!=body,ib::Occupant)||
       ib::Refuses(nr_replay::HierarchyOf(body)!=permit.hierarchy.load(),ib::Hierarchy)||nr_replay::captureBindings[slot].load()!=binding){
        ib::Fail(ib::Job);
        return {};
    }
    return {body,ac,binding};
}
inline int Match(std::uintptr_t ac,std::uint64_t now){
    for(unsigned i=0;i<Slots;++i)if(slots[i].ac.load(std::memory_order_acquire)==ac){
        const auto at=slots[i].at.load(std::memory_order_acquire);if(at&&now>=at&&now-at<=SlotFreshMs)return static_cast<int>(i);}
    return -1;
}
inline void Max(std::atomic<std::uint64_t>& m,std::uint64_t v){auto old=m.load(std::memory_order_relaxed);while(old<v&&!m.compare_exchange_weak(old,v,std::memory_order_relaxed)){}}
inline void NoteClip(std::uint64_t nameId){
    if(!nameId)return;std::uint64_t h=nameId*0x9E3779B97F4A7C15ULL;
    for(unsigned probe=0;probe<16;++probe){auto& cell=clipSeen[((h>>51)+probe)&(ClipTable-1)];std::uint64_t cur=cell.load(std::memory_order_relaxed);
        if(cur==nameId)return;if(!cur){if(cell.compare_exchange_strong(cur,nameId,std::memory_order_relaxed)){++distinctClips;return;}if(cur==nameId)return;}}
    ++clipTableFull;
}
inline void NotePlugins(const Result& r,int role){
    for(std::uint32_t k=0;k<r.pluginKinds;++k){bool placed=false;
        for(auto& p:plugins){std::uint64_t cur=p.sid.load(std::memory_order_relaxed);
            if(!cur&&p.sid.compare_exchange_strong(cur,r.plugins[k],std::memory_order_relaxed)){p.size.store(r.pluginSize[k]);p.carried.store(r.pluginCarried[k]!=0);cur=r.plugins[k];}
            if(cur==r.plugins[k]){++p.frames[role];placed=true;break;}}
        if(!placed)++pluginTableFull;}
}
inline void NoteUnknown(std::uint32_t op,int role){
    for(auto& u:unknown){std::uint32_t cur=u.op.load(std::memory_order_relaxed);
        if(!cur&&u.op.compare_exchange_strong(cur,op+1,std::memory_order_relaxed))cur=op+1;
        if(cur==op+1){++u.frames[role];return;}}
    ++unknownTableFull;
}
inline void Keep(unsigned slot,const SlotRef& s,int role,const Result& r,const std::uint32_t* raw,std::uint32_t n,const std::uint32_t* out,std::uint64_t now){
    const bool ok=r.skip==Skip::None;const std::uint32_t count=ok?r.outDwords:(n<MaxDwords?n:MaxDwords);
    for(unsigned tries=0;tries<RingSize;++tries){auto& e=ring[ringCursor.fetch_add(1,std::memory_order_relaxed)%RingSize];int expected=0;
        if(!e.state.compare_exchange_strong(expected,1,std::memory_order_acquire))continue;
        auto& h=e.header;std::memcpy(h.magic,"NRC1",4);h.bytes=static_cast<std::uint32_t>(sizeof(RecordHeader)+count*4ull);h.tick=now;
        h.spawner=s.spawner.load(std::memory_order_relaxed);h.occurrence=s.occurrence.load(std::memory_order_relaxed);h.slot=slot;
        h.role=static_cast<std::uint8_t>(role);h.human=s.human.load(std::memory_order_relaxed)?1:0;h.skip=static_cast<std::uint8_t>(r.skip);h.translated=ok?1:0;
        h.rawDwords=n;h.dataDwords=count;h.unknownOp=r.unknownOp;h.poseSlots=r.slots;h.clips=r.clips;h.unnamedClips=r.unnamedClips;h.feathers=r.feathers;
        h.pluginsDropped=r.pluginsDropped;h.pluginsCarried=r.pluginsCarried;
        std::memcpy(e.data.data(),ok?out:raw,count*4ull);e.state.store(2,std::memory_order_release);++samplesTaken;return;}
    ++ringFull;
}
inline bool PortableHumanList(const Result& r){
    return r.skip==Skip::None && r.clips;
}
// Player lists can carry leg-fix-ik and named feathers. The player codec checks individual opcodes and slots.
// r57 Twelve Weeks capture rule (anim-tx.cpp CaptureLocalList): every list Translate re-encoded is sent. Translate already
// substitutes in place exactly as they do (unnameable clip / raw-pointer op -> empty pose, joint pose -> the fallback clip,
// non-whitelisted plugins dropped as in-place modifiers); only a skipped list (malformed, unknown op, too long) is not sent.
// r52-r56 refused unnamed clips, joint poses, raw pointers and dropped plugins and sent a full skeleton pose instead.
inline bool PortablePlayerList(const Result& r){
    return r.skip==Skip::None && r.clips;
}
// r57 Twelve Weeks overlay remap (anim-tx.cpp OverlayRemap, game 0x15ba320): the post-overlay anim is what actually plays, so
// its identity is the one to send. It walks a game system list from this animation thread, which ND does from the game
// thread, so Twelve Weeks ships it OFF behind a toggle; here too (PlayerOverlayRemap=1 in NoReturnEncounterJoin.ini).
inline constexpr std::uintptr_t OverlayRemapRva=0x15ba320;inline constexpr std::uint64_t OverlayRemapPin=0x72463ff2b854f1eaull;
using nr_replay::overlayRemap;using nr_replay::overlayRemapped;using nr_replay::overlayFaults;
inline bool ConfigureOverlayRemap(std::uintptr_t game,bool enabled){
    overlayRemap.store(0);if(!enabled||!game)return false;
    std::array<std::uint8_t,40> bytes{};__try{std::memcpy(bytes.data(),reinterpret_cast<const void*>(game+OverlayRemapRva),bytes.size());}
    __except(NR_FREEZE_FILTER(5, EXCEPTION_EXECUTE_HANDLER)){return false;}
    std::uint64_t h=14695981039346656037ull;for(auto b:bytes)h=(h^b)*1099511628211ull;
    if(h!=OverlayRemapPin)return false;overlayRemap.store(game+OverlayRemapRva);return true;
}
inline std::uint64_t OverlayRemap(std::uint64_t anim){
    const auto fn=overlayRemap.load(std::memory_order_relaxed);if(!fn||anim<0x10000)return anim;
    std::uintptr_t r{};__try{r=reinterpret_cast<std::uintptr_t(__fastcall*)(std::uintptr_t)>(fn)(static_cast<std::uintptr_t>(anim));}
    __except(NR_FREEZE_FILTER(6, EXCEPTION_EXECUTE_HANDLER)){++overlayFaults;return anim;}
    if(r>=0x10000&&r!=anim){++overlayRemapped;return r;}return anim; // ND's rule: keep the original pointer when the remap gives 0
}
inline bool HumanJobCurrent(unsigned slot,std::uintptr_t ac,std::uint64_t epoch){
    auto& s=slots[slot];
    if(s.epoch.load(std::memory_order_acquire)!=epoch||nr_replay::humanEpochs[slot].load(std::memory_order_acquire)!=epoch||s.ac.load(std::memory_order_acquire)!=ac)return false;
    if(!epoch)return !s.human.load(std::memory_order_relaxed);
    const auto actor=s.humanActor.load(std::memory_order_relaxed);std::uint32_t flags{},generation{};std::uintptr_t control{};
    return actor&&ReadU32(actor+0xc,flags)&&!(flags&1)&&ReadU32(actor+0x94,generation)&&generation
        &&generation==s.humanGeneration.load(std::memory_order_relaxed)&&ReadPtr(actor+AnimControlOffset,control)&&control==ac;
}
// ---- Player character moves (r61 recorder, 2026-11-21): the engine moves a player character in memory now and then (same
// process id at +0x94 through the same player-slot handle, new address, new AnimControl; P2 5x in 67 s, often 0.4-0.6 s
// apart). Treating the new address as a new character dropped the other player's stream for 90-466 ms each time (the copy
// played its own animation, then snapped back). A move now keeps the stream: the addresses held for the slot follow it.
// playerSlotActor = the Join runtime's PlayerSlot (0 = this PC's player, 1 = the other player's character).
inline std::atomic<std::uintptr_t(*)(unsigned)> playerSlotActor{};
inline std::atomic<std::uint64_t> playerMovesInFrame{};
// Re-key everything held by address for a player slot (any thread; each step only replaces `from` by `to`).
inline void MovePlayer(unsigned slot,std::uintptr_t from,std::uintptr_t to){
    if(slot<PlayerSlotFirst||slot>=Slots||!from||!to||from==to)return;
    auto expected=from;nr_replay::permission[slot].actor.compare_exchange_strong(expected,to,std::memory_order_acq_rel);
    if(slot==PlayerSlotFirst+1){expected=from;nr_replay::playerCopyActor.compare_exchange_strong(expected,to,std::memory_order_acq_rel);}
    if(auto* n=nr_pose_snap::nodes[slot].load(std::memory_order_acquire);n&&n->actor==from)
        n->actor.store(to,std::memory_order_release);
    auto& m=nr_player_assets::maskBindings[slot];std::uintptr_t instance{},skel{};
    if(nr_player_assets::Rig(to,instance,skel)){
        AcquireSRWLockExclusive(&m.maskLock);
        if(m.boundActor==from&&m.boundSkel==skel){m.boundActor=to;m.boundInstance=instance;}
        ReleaseSRWLockExclusive(&m.maskLock);
    }
}
// r68: an infected copy the engine moved in memory (segmented_pose.hpp FollowMovedCopy: same id at +0xc0, same mapping; r67
// play: 27 moves of the practice runner in 32 s). Its census slot follows at the mover's Note; what the replay holds by
// address is re-keyed here (mover thread; each step only replaces `from` by `to`).
inline std::atomic<std::uint64_t> enemyMoves{},enemyMoveGoodBusy{};
inline void MoveEnemy(unsigned slot,std::uintptr_t from,std::uintptr_t to){
    if(slot>=PlayerSlotFirst||!from||!to||from==to)return;
    auto expected=from;nr_replay::permission[slot].actor.compare_exchange_strong(expected,to,std::memory_order_acq_rel);
    if(auto* n=nr_pose_snap::nodes[slot].load(std::memory_order_acquire);n&&n->actor==from)
        n->actor.store(to,std::memory_order_release);
    auto& good=nr_replay::enemyLastGood[slot];bool moved=false;
    for(int tries=0;tries<64&&!moved;++tries){
        if(!good.busy.exchange(true,std::memory_order_acquire)){if(good.actor==from)good.actor=to;good.busy.store(false,std::memory_order_release);moved=true;}
        else YieldProcessor();}
    if(!moved)++enemyMoveGoodBusy;
    auto& m=nr_player_assets::maskBindings[slot];std::uintptr_t instance{},skel{};
    if(nr_player_assets::Rig(to,instance,skel)){
        AcquireSRWLockExclusive(&m.maskLock);
        if(m.boundActor==from&&m.boundSkel==skel){m.boundActor=to;m.boundInstance=instance;}
        ReleaseSRWLockExclusive(&m.maskLock);
    }
    ++enemyMoves;
}
// Animation job: an AnimControl no census slot names (or a slot whose actor no longer validates) may be a player that just
// moved. Ask the player-slot handle where that player is now; same id and this AnimControl = follow it in this frame.
inline int FollowMovedPlayer(std::uintptr_t ac,std::uint64_t now){
    const auto resolve=playerSlotActor.load(std::memory_order_acquire);if(!resolve)return -1;
    for(unsigned k=0;k<2;++k){
        const unsigned i=PlayerSlotFirst+k;auto& s=slots[i];
        if(!s.epoch.load(std::memory_order_acquire)||!s.human.load(std::memory_order_relaxed))continue;
        const auto at=s.at.load(std::memory_order_acquire);if(!at||now<at||now-at>SlotFreshMs)continue;
        const auto before=s.humanActor.load(std::memory_order_relaxed);
        std::uintptr_t actor{};__try{actor=resolve(k);}__except(NR_FREEZE_FILTER(7, EXCEPTION_EXECUTE_HANDLER)){actor=0;}
        if(!actor||actor==before)continue;
        std::uint32_t flags{},generation{};std::uintptr_t control{};
        if(!ReadU32(actor+0xc,flags)||(flags&1)||!ReadU32(actor+0x94,generation)||generation!=s.humanGeneration.load(std::memory_order_relaxed)
            ||!ReadPtr(actor+AnimControlOffset,control)||control!=ac)continue;
        s.humanActor.store(actor,std::memory_order_relaxed);s.ac.store(ac,std::memory_order_release);
        MovePlayer(i,before,actor);++playerMovesInFrame;
        return static_cast<int>(i);
    }
    return -1;
}
inline std::atomic<std::uint64_t> enemySnapshotExports[2]{}; // infected, human
inline bool Observe(unsigned slot,std::uintptr_t list,std::uint32_t cursorIn,std::uint64_t now,std::uintptr_t ctx,std::uint64_t epoch,std::uintptr_t publisher=0){
    auto& s=slots[slot];const int role=s.role.load(std::memory_order_relaxed);if(role<0||role>1)return false;auto& st=stats[role];bool published=false;
    const bool originalEnemy=role==1&&slot<PlayerSlotFirst&&!epoch;
    const auto decision=[&](unsigned value){if(originalEnemy)nr_replay::originalDecision[slot].store(value,std::memory_order_relaxed);};
    if(originalEnemy)nr_replay::originalJobs[slot].fetch_add(1,std::memory_order_relaxed);
    const auto twin=publisher?publisher:(role==1&&slot<PlayerSlotFirst?nr_replay::ordinaryTwinActors[slot].load(std::memory_order_acquire):0);
    const auto canine=standalone::dog::Registered(slot,nr_replay::currentCapture.binding);
    if(canine&&(!twin||!standalone::dog::Live(canine,twin)))return false;
    const auto twinRig=twin?nr_replay::JobRig(ctx):nr_replay::human::Rig{};
    if(twin&&(!twinRig||twinRig.skeleton!=nr_replay::TwinSkeleton(twin))){
        decision(2);
        if(canine){++standalone::dog::refused;return false;}
        nr_replay::Publish(slot,nullptr,0,static_cast<std::uint32_t>(nr_replay::NowUs()),{epoch,{}});
        return true;
    }
    std::uint32_t cursorOut{};std::uintptr_t buffer{};
    if(!ReadU32(list+12,cursorOut)||!ReadPtr(list,buffer)||!buffer){decision(3);++st.readFailed;return false;}
    ++st.lists;
    if(cursorOut<=cursorIn){decision(4);++st.skips[static_cast<unsigned>(Skip::Empty)];return false;}
    const std::uint32_t n=cursorOut-cursorIn;
    if(n>MaxDwords){decision(5);++st.skips[static_cast<unsigned>(Skip::TooLong)];Max(st.rawMax,n);return false;}
    std::uint32_t raw[MaxDwords];std::uint32_t out[MaxDwords];
    if(!CopyDwords(buffer+4ull*cursorIn,raw,n)){decision(3);++st.readFailed;return false;}
    const bool remap=role==1&&slot>=PlayerSlotFirst&&overlayRemap.load(std::memory_order_relaxed); // r57, default off
    nr_infected_pose::Issue issue{};
    const auto r=Translate(raw,n,out,[&](std::uint64_t pointer,std::uint64_t& nameId,std::uint32_t& skelId){
        if(!ReadClip(remap?OverlayRemap(pointer):pointer,nameId,skelId))return false;
        if(twin&&!canine&&!epoch&&!issue&&nr_infected_clips::Index(skelId)!=nr_infected_clips::Count){
            std::uintptr_t data{};std::uint32_t authored{};
            if(ReadPtr(pointer+nr_replay::ClipData,data)&&data&&ReadU32(data+nr_replay::HierarchyId,authored)&&authored&&authored!=twinRig.hierarchy)
                issue={twinRig.skeleton,twinRig.hierarchy,authored,nameId};
        }
        return true;},slot<PlayerSlotFirst?Subject::Enemy:Subject::Player);
    decision(r.skip==Skip::None?6u:16u+static_cast<unsigned>(r.skip));
    if(canine){
        if(r.skip!=Skip::None||!r.clips||r.unnamedClips||r.jointPose||r.rawPointer||r.pluginsDropped||
           r.pluginsCarried||r.ops[Op22]||!standalone::dog::Live(canine,twin)){
            ++standalone::dog::refused;return false;
        }
        auto count=r.outDwords;
        if(r.feathers&&!nr_player_assets::NameMasks(out,count,twinRig.skeleton)){
            ++standalone::dog::refused;return false;
        }
        nr_replay::Publish(slot,out,count,static_cast<std::uint32_t>(nr_replay::NowUs()),{0,twinRig});
        ++standalone::dog::captures;
        return true;
    }
    if(twin&&!epoch)nr_infected_pose::Observe(slot,{twin,nr_replay::currentCapture.binding,now,issue,true});
    if(role==1&&slot<PlayerSlotFirst&&r.skip==Skip::None&&r.ops[Op22])
        enemySnapshotExports[epoch?1:0].fetch_add(r.ops[Op22],std::memory_order_relaxed);
    st.rawDwords+=n;Max(st.rawMax,n);for(unsigned i=0;i<64;++i)if(r.ops[i])st.ops[i]+=r.ops[i];if(r.opOther)st.opOther+=r.opOther;
    st.clips+=r.clips;Max(st.clipsMax,r.clips);st.unnamedClips+=r.unnamedClips;st.feathers+=r.feathers;st.jointPose+=r.jointPose;st.rawPointer+=r.rawPointer;
    st.markers+=r.markers;st.pluginsCarried+=r.pluginsCarried;st.pluginsDropped+=r.pluginsDropped;st.blends+=r.blends;if(r.pluginsDropped)++st.framesWithDrop;
    Max(st.slotsMax,r.slots);NotePlugins(r,role);
    if(r.skip==Skip::None){++st.translated;st.outDwords+=r.outDwords;Max(st.outMax,r.outDwords);
        if(role==1&&!epoch){
            const auto rig=twin?twinRig:nr_replay::JobRig(ctx);
            if(rig&&r.feathers){
                std::array<std::uint32_t,MaxDwords> named;std::memcpy(named.data(),out,r.outDwords*4ull);
                auto count=r.outDwords;
                if(!nr_player_assets::NameMasks(named.data(),count,rig.skeleton))
                    nr_replay::counters.featherDowngrades+=nr_replay::DowngradeFeathers(named.data(),count);
                nr_replay::Publish(slot,named.data(),count,static_cast<std::uint32_t>(nr_replay::NowUs()),{0,rig});
            }else nr_replay::Publish(slot,out,r.outDwords,static_cast<std::uint32_t>(nr_replay::NowUs()),{0,rig});
        }
        if(role==1&&epoch&&nr_replay::humans.load(std::memory_order_relaxed)&&(slot>=PlayerSlotFirst?PortablePlayerList(r):PortableHumanList(r))){
            std::uintptr_t resource{},hierarchy{};
            const auto rig=twin?twinRig:(ReadPtr(ctx,resource)&&ReadPtr(resource+nr_replay::SkelHierarchy,hierarchy)?nr_replay::BodyRig(resource,hierarchy):nr_replay::human::Rig{});
            if(rig&&(!r.feathers||nr_player_assets::NameMasks(out,r.outDwords,rig.skeleton))){nr_replay::Publish(slot,out,r.outDwords,static_cast<std::uint32_t>(nr_replay::NowUs()),{epoch,rig},resource);published=true;}}
        for(std::uint32_t i=0;i<r.outDwords;){const auto sz=CmdSize(out[i]);if(!sz)break;
            if(CmdOp(out[i])==OpClip&&sz>=4){std::uint64_t id{};std::memcpy(&id,out+i+2,8);NoteClip(id);}i+=sz;}}
    else{++st.skips[static_cast<unsigned>(r.skip)];if(r.skip==Skip::UnknownOp||r.skip==Skip::Retarget)NoteUnknown(r.unknownOp,role);}
    auto last=s.sampledAt.load(std::memory_order_relaxed);
    if((!last||now<last||now-last>=SampleMs)&&s.sampledAt.compare_exchange_strong(last,now,std::memory_order_relaxed))Keep(slot,s,role,r,raw,n,out,now);
    return published;
}
inline std::uintptr_t PlayerOrNative(std::uintptr_t ac,std::uintptr_t ctx,std::uintptr_t list){
    const int seat=nr_player_reload_bridge::Seat(ac);
    if(seat<0||!list)return original(ac,ctx,list);
    const auto incoming=GetLastError();std::uint32_t begin{};const bool have=ReadU32(list+12,begin);
    SetLastError(incoming);const auto answer=original(ac,ctx,list);const auto error=GetLastError();
    if(const auto notify=nr_player_reload_bridge::job.load(std::memory_order_acquire);have&&notify)
        notify(static_cast<unsigned>(seat),ac,ctx,list,begin);
    SetLastError(error);return answer;
}
// r52 player slots (nr_player_replay): this PC's player publishes its translated list (role 1); the other player's character
// draws the owner's list over its own native span (role 0, the r49 human path: rig check, epoch, native span). The r50 reload
// bridge still sees both lists (NoReturnOnline reads the owner's reload graph and retimes the copy's native reload); a copy
// list replaced by the owner's own list already carries the owner's reload, so the copy's retime is skipped then.
// r57 Twelve Weeks order (anim-hooks.cpp hk_CreateAnimCmds): the other player's character draws the owner's list INSTEAD of
// running its own CreateAnimCmds, written at the list's start cursor, so the owner's list is not limited to the span the copy's
// own list happened to use (r56 live: 49-78% of draws refused for that). The copy's own builder runs only when nothing can be
// drawn (no permission, no list, released). PlayerReplaceNative=0 in NoReturnEncounterJoin.ini restores the r52-r56 order.
using nr_replay::playerReplaceNative;using nr_replay::playerNativeSkipped;
inline std::atomic<std::uint64_t> playerLists{},playerReplayed{},playerPublished{},playerNative{},playerBridge{};
// Standalone can bind its native player command generator here. The upstream
// Method6 suites and the enemy seats continue to use their own native jobs.
using StandalonePlayerCreate=std::uintptr_t(__fastcall*)(bool,std::uintptr_t,std::uintptr_t,std::uintptr_t,std::uintptr_t,CreateAnimCmds);
inline std::atomic<StandalonePlayerCreate> standalonePlayerCreate{};
using VictimCreate=std::uintptr_t(*)(std::uintptr_t,std::uintptr_t,std::uintptr_t);
inline std::atomic<VictimCreate> finisherVictimCreate{};
enum class EnemyJob {Before,Replayed,Native,BeforeMoved,NativeFallback};
using StandaloneEnemyFrame=bool(*)(unsigned,std::uintptr_t,std::uint64_t,std::uint64_t,EnemyJob);
inline std::atomic<StandaloneEnemyFrame> standaloneEnemyFrame{};
using StandaloneFrameRole=int(__fastcall*)(std::uintptr_t,std::uintptr_t&);
inline std::atomic<StandaloneFrameRole> standaloneFrameRole{};
inline std::uintptr_t PlayerHook(unsigned index,std::uintptr_t ac,std::uintptr_t ctx,std::uintptr_t list,std::uint64_t now,std::uint64_t epoch){
    auto& ref=slots[index];++playerLists;
    const auto incoming=GetLastError();std::uint32_t cursorIn{};const bool haveIn=ReadU32(list+12,cursorIn);
    // A player moved in memory with its AnimControl in place: the slot's actor no longer validates until it follows the move.
    const bool job=HumanJobCurrent(index,ac,epoch)||(epoch&&FollowMovedPlayer(ac,now)==static_cast<int>(index)&&HumanJobCurrent(index,ac,epoch));
    const bool current=job&&epoch&&haveIn&&nr_replay::humans.load(std::memory_order_relaxed);
    const int role=ref.role.load(std::memory_order_relaxed);
    if(const auto generate=standalonePlayerCreate.load(std::memory_order_acquire)){
        SetLastError(incoming);
        if(job&&epoch&&haveIn&&(role==0||role==1))
            return generate(role==0,ref.humanActor.load(std::memory_order_acquire),ac,ctx,list,original);
        return original(ac,ctx,list);
    }
    const bool replace=current&&role==0&&playerReplaceNative.load(std::memory_order_relaxed);
    std::uintptr_t replayed{},answer{};DWORD error=incoming;
    nr_player_frames::DrawScope frame(role==0); // r61: one record per animation job of the other player's character
    if(replace){frame.Attach();replayed=nr_replay::TryReplay(index,ctx,list,now,epoch,cursorIn,&nr_replay::LookupExact,true);frame.Detach();
        if(replayed){++playerReplayed;++playerNativeSkipped;}else{nr_replay::drawSequence.store(0);nr_replay::presentedSequence.store(0);}}
    if(!replayed){SetLastError(incoming);answer=original(ac,ctx,list);error=GetLastError();}
    if(current&&!replace){
        if(role==0){frame.Attach();replayed=nr_replay::TryReplay(index,ctx,list,now,epoch,cursorIn);frame.Detach();
            if(replayed)++playerReplayed;else{nr_replay::drawSequence.store(0);nr_replay::presentedSequence.store(0);}}
    }
    frame.Result(replayed!=0);
    if(current&&!replayed){++matched;const bool published=Observe(index,list,cursorIn,now,ctx,epoch);
        if(role==1){if(published)++playerPublished;
            else{++playerNative;nr_replay::Publish(index,nullptr,0,static_cast<std::uint32_t>(nr_replay::NowUs()),{epoch,{}});}}}
    const int seat=nr_player_reload_bridge::Seat(ac);
    if(const auto notify=nr_player_reload_bridge::job.load(std::memory_order_acquire);seat>=0&&haveIn&&notify&&!(replayed&&seat==0)){
        ++playerBridge;notify(static_cast<unsigned>(seat),ac,ctx,list,cursorIn);}
    SetLastError(error);return replayed?replayed:answer;
}
inline auto ReadMatcherState=[](auto at,auto& value){return native_join::native::ReadBytes(at,&value,sizeof(value));};
inline standalone::infected_matcher::Clip MatcherOutput(std::uintptr_t list,unsigned start,unsigned& end,
        std::uintptr_t ac=0,std::uintptr_t ctx=0,bool returned=true,bool haveStart=true){
    namespace m=::standalone::infected_matcher;
    m::Clip clip{};m::Track track{};m::TrackEvidence evidence{};
    const bool verified=ac&&m::ReadTrack(ac,ctx,track,ReadMatcherState,nullptr,&evidence);
    std::uintptr_t data{};unsigned capacity{};
    if(returned){
        clip.proof=m::BuildProof::Unreadable;
        if(haveStart&&ReadU32(list+12,end)&&ReadPtr(list,data)&&data&&ReadU32(list+8,capacity)&&
           end>start&&end<=capacity&&data<=UINTPTR_MAX-4ull*capacity&&end-start<=4096){
            thread_local std::array<std::uint32_t,4096> words{};
            if(native_join::native::ReadBytes(data+4ull*start,words.data(),4ull*(end-start))){
                const std::span built{words.data(),end-start};
                clip=m::Output(built,&nr_replay::ReadQ);
                // A selected asset may bypass the name table only when the stock
                // job consists entirely of that verified direct motion sample.
                if(clip.proof==m::BuildProof::Unlisted&&verified&&m::SingleMotion(track)){
                    const auto candidate=m::MakeProgram(track);
                    if(std::ranges::equal(built,candidate.Words())){
                        clip.gait=m::Gait::Selected;clip.proof=m::BuildProof::Selected;
                    }else clip.proof=m::BuildProof::DifferentProgram;
                }
            }
        }
    }
    clip.track=evidence;return clip;
}
// The engine layer walker can retain its writer. Only a completed, read-only
// ordinary matcher program or the existing replay may claim this entry cursor.
template<class Admit>
inline std::uintptr_t MatcherJob(std::uintptr_t ac,std::uintptr_t ctx,std::uintptr_t list,unsigned start,
                                 Admit admit,standalone::infected_matcher::TrackEvidence* trace=nullptr,
                                 standalone::infected_matcher::Step* stage=nullptr,bool exact=false){
    namespace m=::standalone::infected_matcher;
    m::Track chosen{},live{};
    const auto refused=[&](m::Step why)->std::uintptr_t{if(stage)*stage=why;m::Note(why);return 0;};
    m::Step detail{};
    if(!m::ReadTrack(ac,ctx,chosen,ReadMatcherState,&detail,trace)){m::Note(detail);return refused(m::Step::GuestOutputTrackUnavailable);}
    const auto program=m::MakeProgram(chosen);
    if(!program.count)return refused(m::Step::GuestOutputProgramUnavailable);
    auto clip=m::Output(program.Words(),&nr_replay::ReadQ);
    if(exact&&m::SingleMotion(chosen)&&clip.sid==chosen.samples[0].sid&&clip.phase==chosen.samples[0].frame)
        clip.gait=m::Gait::Selected;
    if(clip.gait==m::Gait::Unknown)return refused(m::Step::GuestOutputGaitOrPhase);
    if(!m::ReadTrack(ac,ctx,live,ReadMatcherState)||live!=chosen)return refused(m::Step::GuestOutputTrackChanged);
    std::uintptr_t buffer{},open{};
    unsigned capacity{},cursor{},openSlots{};
    if(!ReadPtr(list,buffer)||!buffer||!ReadU32(list+8,capacity)||!ReadU32(list+12,cursor)||cursor!=start||
       cursor>capacity||buffer>UINTPTR_MAX-4ull*capacity||program.count>capacity-cursor||!ReadPtr(list+16,open)||open||!ReadU32(list+24,openSlots)||openSlots)return refused(m::Step::GuestOutputListUnavailable);
    if(!admit(clip,chosen.skeleton))return 0;
    unsigned current{},limit{},temporarySlots{};std::uintptr_t destination{},temporary{};
    if(!ReadPtr(list,destination)||destination!=buffer||!ReadU32(list+8,limit)||limit!=capacity||
       !ReadPtr(list+16,temporary)||temporary||!ReadU32(list+24,temporarySlots)||temporarySlots||
       !ReadU32(list+12,current)||current!=cursor)return refused(m::Step::GuestOutputListUnavailable);
    const auto dest=buffer+4ull*cursor;
    const unsigned next=cursor+program.count;
    if(!nr_replay::WriteBytes(dest,program.words.data(),program.count*sizeof(unsigned))||
       !nr_replay::WriteBytes(list+12,&next,sizeof(next)))return refused(m::Step::GuestOutputListUnavailable);
    return dest+sizeof(unsigned);
}
template<class Lookup,auto Clock=nr_replay::NowUs>inline std::uintptr_t BuildJob(std::uintptr_t ac,std::uintptr_t ctx,std::uintptr_t list,Lookup lookup,
                                                     bool preferNative=false,bool* usedPeer=nullptr){
    if(!armed.load(std::memory_order_relaxed)||!ac||!list)return PlayerOrNative(ac,ctx,list);
    if(const auto build=finisherVictimCreate.load(std::memory_order_acquire)){
        const auto error=GetLastError();
        const auto result=build(ac,ctx,list);
        SetLastError(error);
        if(result){if(usedPeer)*usedPeer=true;return result;}
    }
    if(const auto role=standaloneFrameRole.load(std::memory_order_acquire)){
        std::uintptr_t actor{};
        const auto seat=role(ac,actor);
        if(seat>=0)if(const auto generate=standalonePlayerCreate.load(std::memory_order_acquire))
            return generate(seat==1,actor,ac,ctx,list,original);
    }
    ++calls;const auto now=GetTickCount64();int slot=Match(ac,now);
    if(slot<0)slot=FollowMovedPlayer(ac,now); // a player that the engine just moved in memory
    if(slot<0)slot=MovedPublisher(ac,now);
    ib::Draw trace(ac,now);
    nr_replay::ReceiverMove move{};
    if(slot<0){
        for(unsigned i=0;i<PlayerSlotFirst;++i){
            move=MovedReceiver(i,ac,now);
            if(move.body){slot=static_cast<int>(i);break;}
        }
    }else if(static_cast<unsigned>(slot)<PlayerSlotFirst){
        move=MovedReceiver(static_cast<unsigned>(slot),ac,now);
    }
    namespace hcj=::standalone::continuity;
    auto* observed=::standalone::human_layers::DecisionForJob();
    if(observed)observed->check=hcj::Unmatched;
    if(slot<0){
        trace.UnmatchedJob();
        return trace.StockResult(PlayerOrNative(ac,ctx,list));
    }
    const auto index=static_cast<unsigned>(slot);auto& ref=slots[index];const auto epoch=ref.epoch.load(std::memory_order_acquire);
    if(index>=PlayerSlotFirst)return PlayerHook(index,ac,ctx,list,now,epoch); // r52 the two players
    // Keep a verified enemy's r49 path when an old player AnimControl address is recycled.
    nr_replay::CaptureJob capture(index);
    const auto token=nr_replay::currentCapture.binding;
    const auto dogJob=standalone::dog::ForJob(index,token);
    const auto canine=dogJob.token;
    if(canine)standalone::dog::ObserveJob(dogJob,standalone::dog::Of(nr_replay::JobRig(ctx)));
    if(observed){observed->Sample(index,epoch);observed->check=hcj::Registration;}
    const bool signedPublisher=publishers[index].epoch.load()!=0;
    const auto publisher=signedPublisher?PublisherBody(index,ac,token):0;
    if(!epoch&&!signedPublisher&&ref.role.load()==0)trace.Identify(index);
    if(move.body&&(signedPublisher||token!=move.binding||(epoch&&epoch!=move.binding))){trace.e.Fail(ib::Job);return trace.StockResult(PlayerOrNative(ac,ctx,list));}
    if(!move.body&&(signedPublisher?!publisher:!HumanJobCurrent(index,ac,epoch))){trace.e.Fail(ib::Job);return trace.StockResult(PlayerOrNative(ac,ctx,list));}
    std::uint32_t cursorIn{};const bool haveIn=ReadU32(list+12,cursorIn);
    namespace lr=::standalone::limb_record;
    std::optional<lr::Job> captureJob;
    unsigned nativeReason{};
    std::uintptr_t nativeActor{};
    std::uintptr_t fireActor=publisher;
    const auto finish=[&](std::uintptr_t result,bool peer=false){
        const auto saved=GetLastError();
        const auto watch=lr::Find(0,ac);
        if(lr::Live(watch,now)){
            if(!captureJob){
                auto& stock=captureJob.emplace();
                stock.reason=nativeReason;stock.watch.actor=nativeActor;
                stock.through=watch.ref;stock.cursor=cursorIn;stock.valid=haveIn;
                stock.capture=unsigned(nr_replay::NowUs());
            }
            auto& j=*captureJob;
            if(watch.ref<=j.through&&(!j.watch.actor||j.watch.actor==watch.actor)){
                j.watch=watch;
                lr::Built(j,ctx,list,result!=0);
            }
        }
        if(::standalone::continuous_fire::Watching(now)){
            const auto subject=fireActor?fireActor:ref.humanActor.load(std::memory_order_relaxed);
            lr::fire_tail::Built(now,index,subject,ac,list,cursorIn,haveIn&&result,peer);
        }
        SetLastError(saved);return result;
    };
    namespace matcher=::standalone::infected_matcher;

    matcher::Draw pendingDecision{};bool recordStock=false;
    matcher::TrackEvidence guestTrack{};
    const auto recordGuest=[&](const matcher::Draw& d,matcher::Route route,bool returned){
        unsigned end{};auto actual=MatcherOutput(list,cursorIn,end,0,0,returned);
        if(route==matcher::Route::Native&&d.gait==matcher::Gait::Selected&&actual.sid==d.expectedClip)
            actual.proof=matcher::BuildProof::Selected;
        matcher::RecordBuild(false,d,route,actual,guestTrack);
        matcher::Record(d,route);
    };
    StandaloneEnemyFrame deathFrame{};std::uint64_t deathBinding{};std::uintptr_t deathActor{};bool fallback{};
    if(observed)observed->check=haveIn?hcj::Route:hcj::Cursor;
    if(haveIn&&ref.role.load()==0&&nr_replay::on.load()&&(!epoch||nr_replay::humans.load())){
        const auto error=GetLastError();
        nr_player_frames::DrawScope frame(nr_player_frames::EnemiesOn()); // r67: one record per animation job of an enemy copy
        frame.AsEnemy(index,epoch!=0,ref.spawner.load(std::memory_order_relaxed));
        const auto registered=nr_replay::permission[index].actor.load(std::memory_order_acquire);
        const auto copy=move.body?move.body:registered;
        fireActor=copy;
        std::uintptr_t control{};std::uint32_t flags{};
        const bool current=copy&&ib::Test(ib::Observed(ReadU32(copy+0xc,flags),ib::Flags),ib::FlagsRead)&&ib::Test(!(flags&1),ib::Removed)&&ib::Test(ib::Observed(ReadPtr(copy+AnimControlOffset,control),ib::Control),ib::Read)&&ib::Test(control==ac,ib::Controller);
        deathFrame=standaloneEnemyFrame.load(std::memory_order_acquire);
        deathBinding=nr_replay::permission[index].binding.load(std::memory_order_acquire);deathActor=copy;
        const bool localDeath=current&&deathFrame&&deathFrame(index,copy,deathBinding,now,move.body?EnemyJob::BeforeMoved:EnemyJob::Before);
        if(localDeath){trace.e.Fail(ib::Death);trace.e.result=ib::DeathRefusal;}
        const auto stream=nr_replay::streamRevision[index].load(std::memory_order_acquire);
        nr_infected_pose::Issue issue{};
        const bool ordinaryWound=preferNative&&!epoch&&registered&&nr_replay::ordinaryTwinActors[index].load(std::memory_order_acquire)==registered;
        matcher::Draw decision{};
        const bool consider=!canine&&!epoch&&matcher::enabled.load(std::memory_order_relaxed)&&matcher::probe&&current;
        std::uintptr_t matcherJob{};
        bool nativeOwner=false;
        if(consider){
            const bool fed=matcher::probe(copy,decision,nullptr);
            nativeOwner=nr_replay::NativeMeleeJob(index,copy,deathBinding,now);
            if(localDeath||ordinaryWound||nativeOwner||decision.reason==matcher::Reason::Protected){
                decision.reason=matcher::Reason::Protected;
            }else if(fed){
                const auto input=decision;
                const auto ticket=nr_replay::twinReceivers[index].Admission();
                const auto admission=ticket.Read();
                matcherJob=MatcherJob(ac,ctx,list,cursorIn,[&](matcher::Clip clip,unsigned skeleton){
                    const auto& permit=nr_replay::permission[index];
                    const auto& receiver=nr_replay::twinReceivers[index];
                    if((ticket.gate&&(!admission||ticket.Read()!=admission||
                           ::standalone::ordinary_binding::Gate::State(admission)!=::standalone::ordinary_binding::Mode::Ready))||
                       permit.binding.load()!=deathBinding||permit.actor.load()!=registered||
                       nr_replay::streamRevision[index].load()!=stream||!ib::Observed(ReadPtr(copy+AnimControlOffset,control),ib::Control)||control!=ac||
                       !ib::Observed(ReadU32(copy+0xc,flags),ib::Flags)||(flags&1)||nr_replay::TwinSkeleton(copy)!=skeleton||
                       !receiver.Live(copy,deathBinding)||receiver.input.load()!=nr_replay::RigInput::Ready||
                       nr_replay::ordinaryTwinActors[index].load()!=registered||
                       nr_replay::captureBindings[index].load()!=deathBinding||permit.until.load()<now||
                       nr_replay::HierarchyOf(copy)!=permit.hierarchy.load()||
                       (move.body&&MovedReceiver(index,ac,now).body!=copy)){
                        trace.e.Fail(ib::Matcher);
                        decision.reason=matcher::Reason::Identity;return false;
                    }
                    const bool outputMatches=matcher::probe(copy,decision,&clip);
                    nativeOwner=nr_replay::NativeMeleeJob(index,copy,deathBinding,now);
                    if(nativeOwner){decision.reason=matcher::Reason::Protected;return false;}
                    return outputMatches&&decision.frame==input.frame&&decision.epoch==input.epoch&&decision.sequence==input.sequence;
                },&guestTrack,&decision.step,input.gait==matcher::Gait::Selected);
                if(!matcherJob&&decision.reason==matcher::Reason::Admitted)decision.reason=matcher::Reason::Output;
            }else{
                // Preserve the local layer evidence even when input or binding stopped admission.
                matcher::Track snapshot{};
                matcher::ReadTrack(ac,ctx,snapshot,ReadMatcherState,nullptr,&guestTrack);
            }
            if(decision.timingUnknown&&!localDeath&&!ordinaryWound&&!nativeOwner&&move.Carried(index,stream))decision.reason=matcher::Reason::Identity;
            if(decision.reason==matcher::Reason::Protected&&matcher::protectedDraw)matcher::protectedDraw(copy);
        }
        if(consider&&decision.reason==matcher::Reason::Identity)trace.e.Fail(ib::Matcher);
        if(!localDeath&&(ordinaryWound||nativeOwner))trace.e.result=ib::Protected;
        if(observed)observed->check=!current?hcj::Controller:localDeath?hcj::Death:
            (ordinaryWound||nativeOwner)?hcj::Participant:hcj::Unknown;
        if(!current||localDeath||ordinaryWound||nativeOwner){
            nativeActor=copy;
            nativeReason=!current?hcj::Controller:localDeath?hcj::Death:hcj::Participant;
        }
        frame.Attach();const auto replayed=!matcherJob&&current&&!localDeath&&!ordinaryWound&&!nativeOwner?
            nr_replay::TryReplay<Lookup,Clock>(index,ctx,list,now,epoch,cursorIn,lookup,true,&issue,{},move,
                decision.reason==matcher::Reason::Protected,&captureJob):0;frame.Detach();
        if(consider){
            if(matcherJob)recordGuest(decision,matcher::Route::Native,true);
            else if(replayed)recordGuest(decision,decision.reason==matcher::Reason::Protected?matcher::Route::Protected:matcher::Route::Host,true);
            else{pendingDecision=decision;recordStock=true;}
        }
        if(canine&&!replayed)++standalone::dog::fallback;
        if(!canine&&current&&!epoch&&nr_replay::ordinaryTwinActors[index].load(std::memory_order_acquire)==registered&&
           nr_replay::streamRevision[index].load(std::memory_order_acquire)==stream){
            if(matcherJob){
                nr_infected_pose::LocalDraw(index,copy,deathBinding,stream,now);
                auto prior=nr_replay::drawnAt[index].load(std::memory_order_acquire);
                if(prior&&prior<=now)nr_replay::drawnAt[index].compare_exchange_strong(prior,0);
            }
            else nr_infected_pose::Observe(index,{copy,deathBinding,now,issue,false,stream});
        }
        if(replayed&&deathFrame)deathFrame(index,copy,deathBinding,now,EnemyJob::Replayed);
        fallback=!localDeath;
        if(fallback&&(!current||epoch||!registered||nr_replay::ordinaryTwinActors[index].load()!=registered))deathFrame=nullptr;
        frame.Result(replayed!=0);
        if(current&&!replayed&&(!epoch||nr_replay::ordinaryTwinActors[index].load(std::memory_order_acquire)==copy)){
            auto& p=nr_replay::permission[index];
            AcquireSRWLockExclusive(&p.displayLock);
            if(p.display.at<=now&&(matcherJob?
                (p.binding.load()==deathBinding&&nr_replay::streamRevision[index].load()==stream&&
                 p.display.binding==deathBinding&&p.display.stream==stream&&(p.display.actor==copy||p.display.actor==registered)):
                p.display.actor==copy))p.display={};
            ReleaseSRWLockExclusive(&p.displayLock);
        }
        if(matcherJob){
            if(deathFrame)deathFrame(index,copy,deathBinding,now,EnemyJob::NativeFallback);
            trace.e.result=ib::Matched;
            SetLastError(error);return finish(matcherJob);
        }
        if(replayed&&observed)observed->check=hcj::HostProgram;
        if(replayed&&trace.e.result!=ib::Held)trace.e.result=ib::Host;
        SetLastError(error);if(replayed){if(usedPeer)*usedPeer=true;return finish(replayed,true);}
    }
    const auto answer=original(ac,ctx,list);const auto error=GetLastError();
    if(recordStock)recordGuest(pendingDecision,!answer?matcher::Route::Unavailable:
        pendingDecision.reason==matcher::Reason::Protected?matcher::Route::Protected:matcher::Route::Stock,answer!=0);
    if(auto* t=::standalone::human_layers::tracing.Get();t&&t->samples.count)t->stockReturn=answer;
    if(answer&&deathFrame)deathFrame(index,deathActor,deathBinding,now,fallback?EnemyJob::NativeFallback:EnemyJob::Native);
    if(signedPublisher?PublisherBody(index,ac,token)==publisher:HumanJobCurrent(index,ac,epoch)){
        bool published=false;
        if(!canine&&publisher&&!epoch&&ref.role.load()==1&&matcher::enabled.load(std::memory_order_relaxed)&&matcher::publish){
            unsigned end{};matcher::publish(publisher,MatcherOutput(list,cursorIn,end,ac,ctx,answer!=0,haveIn));
        }
        if(haveIn){++matched;published=Observe(index,list,cursorIn,now,ctx,epoch,publisher);}
        if(epoch&&!published&&ref.role.load()==1&&nr_replay::humans.load(std::memory_order_relaxed))
            nr_replay::Publish(index,nullptr,0,static_cast<std::uint32_t>(nr_replay::NowUs()),{epoch,{}});
    }
    trace.StockResult(answer);
    SetLastError(error);return finish(answer);
}
template<auto Lookup,auto Clock>
inline std::uintptr_t BuildSelected(std::uintptr_t ac,std::uintptr_t ctx,std::uintptr_t list){
    namespace draw=::standalone::gunshot_draw;
    if(draw::activeMask.load(std::memory_order_relaxed)||draw::deathMask.load(std::memory_order_relaxed)||draw::runnerFinisher.load(std::memory_order_relaxed))if(const auto inspect=draw::inspectCommands.load()){
        return inspect(ac,ctx,list,+[](std::uintptr_t a,std::uintptr_t c,std::uintptr_t l,bool native,bool& peer){
            return BuildJob<decltype(Lookup),Clock>(a,c,l,Lookup,native,&peer);
        });
    }
    return BuildJob<decltype(Lookup),Clock>(ac,ctx,list,Lookup);
}
template<auto Lookup=&nr_replay::LookupExact,auto Clock=nr_replay::NowUs>
inline std::uintptr_t __fastcall Hook(std::uintptr_t ac,std::uintptr_t ctx,std::uintptr_t list){
    namespace layers=::standalone::human_layers;
    namespace bag=::standalone::backpack_job;
    return bag::Observe(ac,ctx,list,[&]{
        if(layers::active.load(std::memory_order_relaxed)&&layers::inspect)
            return layers::inspect(ac,ctx,list,BuildSelected<Lookup,Clock>);
        return BuildSelected<Lookup,Clock>(ac,ctx,list);
    });
}
// Before MH_EnableHook(MH_ALL_HOOKS). A pin mismatch (another build, or another mod already hooked it) only leaves the census out.
inline bool Install(std::uintptr_t game,bool wanted){
    // Player actions and enemy census share one native callback. Each has its own gate.
    if(!::standalone::pin_match::Matches(game,{"create animation commands",CreateAnimCmdsRva,40,CreateAnimCmdsFnv40})){reason="pin_mismatch";return false;}
    if(MH_CreateHook(reinterpret_cast<void*>(game+CreateAnimCmdsRva),reinterpret_cast<void*>(&Hook<>),reinterpret_cast<void**>(&original))!=MH_OK){reason="hook_refused";return false;}
    reason=wanted?"installed":"off";armed.store(wanted,std::memory_order_release);return true;
}
// Status thread: the kept samples as binary records (RecordHeader + dwords), appended up to FileCap.
inline std::string Drain(){
    std::string bytes;
    for(auto& e:ring){if(e.state.load(std::memory_order_acquire)!=2)continue;
        const auto size=e.header.bytes;const auto at=bytes.size();bytes.resize(at+size);
        std::memcpy(bytes.data()+at,&e.header,sizeof(RecordHeader));std::memcpy(bytes.data()+at+sizeof(RecordHeader),e.data.data(),size-sizeof(RecordHeader));
        e.state.store(0,std::memory_order_release);++samplesWritten;}
    bytesWritten+=bytes.size();return bytes;
}
inline std::string Hex(std::uint64_t v){char b[24]{};std::snprintf(b,sizeof b,"0x%016llx",static_cast<unsigned long long>(v));return b;}
inline std::string RoleJson(const RoleStats& s){
    const auto n=[](const std::atomic<std::uint64_t>& v){return std::to_string(v.load());};
    std::string skips;for(unsigned i=0;i<SkipKinds;++i){if(i)skips+=',';skips+="\""+std::string(SkipName(static_cast<Skip>(i)))+"\":"+n(s.skips[i]);}
    std::string ops;char b[16]{};for(unsigned i=0;i<64;++i)if(s.ops[i]){if(!ops.empty())ops+=',';std::snprintf(b,sizeof b,"0x%02x",i);ops+="\""+std::string(b)+"\":"+n(s.ops[i]);}
    return "{\"lists\":"+n(s.lists)+",\"translated\":"+n(s.translated)+",\"skips\":{"+skips+"},\"rawDwords\":"+n(s.rawDwords)+",\"rawMax\":"+n(s.rawMax)
        +",\"outDwords\":"+n(s.outDwords)+",\"outMax\":"+n(s.outMax)+",\"poseSlotsMax\":"+n(s.slotsMax)+",\"clips\":"+n(s.clips)+",\"clipsMax\":"+n(s.clipsMax)
        +",\"unnamedClips\":"+n(s.unnamedClips)+",\"feathers\":"+n(s.feathers)+",\"blends\":"+n(s.blends)+",\"jointPose\":"+n(s.jointPose)+",\"rawPointer\":"+n(s.rawPointer)
        +",\"markers\":"+n(s.markers)+",\"pluginsCarried\":"+n(s.pluginsCarried)+",\"pluginsDropped\":"+n(s.pluginsDropped)+",\"framesWithDroppedPlugin\":"+n(s.framesWithDrop)
        +",\"opOther\":"+n(s.opOther)+",\"readFailed\":"+n(s.readFailed)+",\"ops\":{"+ops+"}}";
}
inline std::string Json(){
    const auto n=[](const std::atomic<std::uint64_t>& v){return std::to_string(v.load());};
    std::string pl;for(const auto& p:plugins){const auto sid=p.sid.load();if(!sid)continue;if(!pl.empty())pl+=',';
        pl+="{\"sid\":\""+Hex(sid)+"\",\"size\":"+std::to_string(p.size.load())+",\"carried\":"+(p.carried.load()?"true":"false")+",\"framesP1\":"+n(p.frames[1])+",\"framesP2\":"+n(p.frames[0])+"}";}
    std::string un;for(const auto& u:unknown){const auto op=u.op.load();if(!op)continue;if(!un.empty())un+=',';
        un+="{\"op\":"+std::to_string(op-1)+",\"framesP1\":"+n(u.frames[1])+",\"framesP2\":"+n(u.frames[0])+"}";}
    return "{\"build\":\"r44\",\"source\":\"Twelve Weeks anim-tx.cpp rules (GPL-3.0)\",\"reason\":\""+std::string(reason)+"\",\"armed\":"+(armed.load()?"true":"false")
        +",\"calls\":"+n(calls)+",\"matched\":"+n(matched)+",\"notes\":"+n(notes)+",\"noteFailed\":"+n(noteFailed)
        +",\"originals\":"+RoleJson(stats[1])+",\"copies\":"+RoleJson(stats[0])+",\"plugins\":["+pl+"],\"pluginTableFull\":"+n(pluginTableFull)
        +",\"unknownOps\":["+un+"],\"unknownTableFull\":"+n(unknownTableFull)+",\"distinctClips\":"+n(distinctClips)+",\"clipTableFull\":"+n(clipTableFull)
        +",\"samplesTaken\":"+n(samplesTaken)+",\"samplesWritten\":"+n(samplesWritten)+",\"ringFull\":"+n(ringFull)+",\"bytesWritten\":"+n(bytesWritten)+"}";
}
}
