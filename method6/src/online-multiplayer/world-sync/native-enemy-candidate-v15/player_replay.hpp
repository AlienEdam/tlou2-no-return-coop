#pragma once
// The owner sends portable player animation commands on signed NPLR v2. The receiver resolves
// clips and masks on the matching character and evaluates the list at the body playback time.
// A sequence is echoed after the final root writer accepts that drawing. The sender continues
// sending solved poses until the current action has a recent, matching confirmation.
#include "anim_census.hpp"
#include "../../pose_lossless.hpp"
#include <windows.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <span>
#include <string>
#include <vector>

namespace nr_player_replay {

inline constexpr unsigned LocalSlot=nr_census::PlayerSlotFirst,PeerSlot=nr_census::PlayerSlotFirst+1;
static_assert(PeerSlot<nr_census::Slots&&PeerSlot<nr_replay::Slots,"the player slots follow the enemy slots");
inline constexpr std::size_t HeaderBytes=4+1+8+4+4+2+8+8+4+4,MacBytes=32,DatagramBytes=1200;
inline constexpr std::uint64_t FreshMs=500;
inline constexpr std::int64_t MinBufferUs=50000,MaxBufferUs=150000;

inline std::atomic<bool> on{};
inline std::atomic<std::uintptr_t> localActor{},peerActor{};
inline std::uint64_t boot{};

struct Counters {
    std::atomic<std::uint64_t> binds{},unbinds{},sent{},sentBytes{},sentNative{},sendFailed{},tooLong{},
        received{},rxBad{},rxMac{},rxRejected{},rxUnbound{},stored{},peerRestarts{},clockResets{},permitted{},denied{};
};
inline Counters counters;
struct SentAction {std::uint32_t sequence{};std::uint64_t action{},at{};};
inline std::array<SentAction,64> sentActions{}; // network thread
inline std::uint64_t sessionTag{};inline std::uint32_t lastWire{},lastAck{};
inline std::atomic<std::uint64_t> confirmedAction{},confirmedUntil{},confirmations{},presentations{};
inline constexpr std::uint64_t AckHoldMs=150,MaxRoundTripMs=500;
using MovementSessionFn=std::uint64_t(__fastcall*)();
inline std::atomic<MovementSessionFn> movementSession{};
inline std::atomic<bool> sessionActive{};
template<class Pair> std::uint64_t SessionTag(const Pair& pair,std::uint64_t now){
    if(!pair.PeerPresent(now)||pair.SameRole())return 0;
    const auto get=movementSession.load(std::memory_order_acquire);
    const auto movement=get?get():0;
    const auto a=pair.Boot(),b=pair.PeerBoot();
    if(!movement||!a||!b||a==b)return 0;
    std::uint64_t tag=14695981039346656037ull;
    for(std::uint64_t v:std::array<std::uint64_t,3>{(std::min)(a,b),(std::max)(a,b),movement})
        for(unsigned i=0;i<8;++i){tag=(tag^static_cast<std::uint8_t>(v))*1099511628211ull;v>>=8;}
    return tag?tag:1;
}
inline void InvalidateProof(){
    confirmedAction.store(0,std::memory_order_release);confirmedUntil.store(0,std::memory_order_release);
    nr_replay::presentedSequence.store(0);nr_replay::drawSequence.store(0);
}
inline void Acknowledge(std::uint64_t echo,std::uint32_t seq,std::uint64_t now){
    if(echo!=boot||!seq){confirmedAction.store(0,std::memory_order_release);return;}
    if(lastAck&&static_cast<std::int32_t>(seq-lastAck)<=0)return;
    const auto& item=sentActions[seq%sentActions.size()];
    if(item.sequence!=seq||!item.action||item.action!=nr_replay::ownerAction.load(std::memory_order_acquire)
        ||now<item.at||now-item.at>MaxRoundTripMs){confirmedAction.store(0,std::memory_order_release);return;}
    lastAck=seq;confirmedUntil.store((std::min)(now+AckHoldMs,item.at+MaxRoundTripMs),std::memory_order_relaxed);
    confirmedAction.store(item.action,std::memory_order_release);++confirmations;
}
// Called at the authoritative body writer. A draw only earns an echo after the post-animation
// writer actually keeps it and applies the owner's root. A recycled actor cannot use the lease.
inline std::uint32_t Body(unsigned op,std::uintptr_t actor,std::uint32_t generation,std::uintptr_t resource,std::uint32_t ticket,std::uint32_t expected=0){
    const bool source=op==0||op==3||op==4;const auto slot=source?LocalSlot:PeerSlot;const auto& s=nr_census::slots[slot];
    const auto epoch=nr_replay::humanEpochs[slot].load(std::memory_order_acquire);
    std::uintptr_t instance{},skel{};
    if(!on.load()||!epoch||s.humanActor.load()!=actor||s.humanGeneration.load()!=generation||s.epoch.load()!=epoch
        ||!nr_player_assets::Rig(actor,instance,skel)||resource!=skel)return 0;
    if(op==3)return 1;
    const auto now=GetTickCount64();
    if(op==0||op==4){
        const auto action=nr_replay::ownerAction.load(std::memory_order_acquire),at=nr_replay::ownerJobAt.load();
        if(!action||nr_replay::ownerJobResource.load()!=resource||nr_replay::ownerJobEpoch.load()!=epoch||now<at||now-at>100)return 0;
        return op==4||(confirmedAction.load(std::memory_order_acquire)==action&&now<=confirmedUntil.load())?static_cast<std::uint32_t>(action):0;
    }
    if(!nr_replay::DrawingHuman(slot,epoch,now))return 0;
    const auto seq=nr_replay::drawSequence.load(std::memory_order_acquire);const auto at=nr_replay::drawJobAt.load();
    if(!seq||!expected||nr_replay::drawResource.load()!=resource||nr_replay::drawAction.load()!=expected||now<at||now-at>50)return 0;
    if(op==1)return seq;
    if(op==2&&seq==ticket){nr_replay::presentedSequence.store(seq,std::memory_order_release);++presentations;return seq;}
    return 0;
}

inline bool IsDatagram(std::span<const std::uint8_t> w){return w.size()>=4&&w[0]=='N'&&w[1]=='P'&&w[2]=='L'&&w[3]=='R';}
inline void Configure(bool enabled){
    LARGE_INTEGER q{};QueryPerformanceCounter(&q);
    boot=(static_cast<std::uint64_t>(q.QuadPart)*0x9e3779b97f4a7c15ULL)^(static_cast<std::uint64_t>(GetCurrentProcessId())<<32)^GetTickCount64();
    if(!boot)boot=1;
    on.store(enabled,std::memory_order_release);
}
// Game thread (the Join player poll that also feeds the r50 reload bridge): this PC's player and the other player's character.
inline void Bind(std::uintptr_t local,std::uintptr_t peer){
    const auto copy=peer!=local?peer:0;
    localActor.store(local,std::memory_order_release);peerActor.store(copy,std::memory_order_release);
    nr_replay::playerCopyActor.store(copy,std::memory_order_release);
    if(!nr_replay::playerRootTime.load()||!movementSession.load()){
        if(const auto module=GetModuleHandleW(L"NoReturnOnline.asi")){
            nr_replay::playerRootTime.store(reinterpret_cast<nr_replay::RootTimeFn>(reinterpret_cast<void*>(GetProcAddress(module,"NoReturnPlayerBodyClock"))));
            nr_replay::playerGapTime.store(reinterpret_cast<nr_replay::RootTimeFn>(reinterpret_cast<void*>(GetProcAddress(module,"NoReturnPlayerAnimationGapClock"))));
            movementSession.store(reinterpret_cast<MovementSessionFn>(reinterpret_cast<void*>(GetProcAddress(module,"NoReturnPlayerReplaySession"))));
        }
    }
    nr_player_assets::Service(copy);
    const auto now=GetTickCount64();
    for(unsigned i=0;i<nr_replay::Slots;++i){
        const auto& p=nr_replay::permission[i];if(!p.until.load()||p.until.load()<now)continue;
        const auto actor=p.actor.load();
        nr_pose_snap::Service(i,actor,p.hierarchy.load(),p.binding.load());
        if(i<nr_replay::OwnerPlayerSlot)nr_player_assets::Service(actor,i);
    }
}

// ---------------------------------------------------------------- playback clock (network thread)
struct Clock {
    bool have{};std::uint32_t lastUs{};std::int64_t lastT{};
    struct Arrival {std::uint64_t atMs{};std::int64_t offset{};};
    std::array<Arrival,32> arrivals{};unsigned next{};std::int64_t bufferUs{MinBufferUs};
    // P1-style capture time (u32 us) -> int64 on the owner's timeline; play = -(fastest + buffer) like Stream::PlayOffsetUs.
    std::int64_t Push(std::uint32_t us,std::uint64_t nowMs,std::uint64_t nowUs,std::int64_t& play){
        std::int64_t t{};
        if(have){const auto step=static_cast<std::int32_t>(us-lastUs);
            if(step>2000000||step<-2000000)have=false;
            else{t=lastT+step;if(step>0){lastUs=us;lastT=t;}}}
        if(!have){*this=Clock{};have=true;lastUs=us;t=lastT=static_cast<std::int64_t>(us)+(1LL<<32);}
        arrivals[next++%arrivals.size()]={nowMs,static_cast<std::int64_t>(nowUs)-t};
        std::int64_t fastest=INT64_MAX;
        for(const auto& a:arrivals)if(a.atMs&&nowMs>=a.atMs&&nowMs-a.atMs<=2000)fastest=(std::min)(fastest,a.offset);
        std::array<std::int64_t,32> jitter{};unsigned n{};
        for(const auto& a:arrivals)if(a.atMs&&nowMs>=a.atMs&&nowMs-a.atMs<=2000&&a.offset-fastest<=200000)jitter[n++]=a.offset-fastest;
        std::sort(jitter.begin(),jitter.begin()+n);
        bufferUs=std::clamp<std::int64_t>((n?jitter[(n-1)*9/10]:0)+40000,MinBufferUs,MaxBufferUs);
        play=-(fastest+bufferUs);
        return t;
    }
};
inline Clock playClock;                               // network thread only
inline std::uint64_t peerBoot{};                      // network thread only
inline std::atomic<bool> resetClock{},clockReady{};
inline std::atomic<std::int64_t> playOffsetUs{};
inline std::atomic<std::uint32_t> bufferMs{};
inline std::atomic<std::uint64_t> lastStoreMs{};

// ---------------------------------------------------------------- binding (Join loop)
struct Binding {std::uintptr_t actor{};std::uint32_t generation{};std::uint64_t epoch{};};
inline std::array<Binding,2> bound{};                 // [0] this PC's player, [1] the other player's character
inline std::uint16_t epochCounter{};
inline bool Alive(std::uintptr_t actor,std::uint32_t& generation){
    std::uint32_t flags{};return actor&&nr_census::ReadU32(actor+0xc,flags)&&!(flags&1)&&nr_census::ReadU32(actor+0x94,generation)&&generation;
}
inline void Unbind(unsigned slot,Binding& b){
    if(b.epoch){InvalidateProof();nr_replay::humanEpochs[slot].store(0,std::memory_order_release);nr_replay::Deny(slot);++counters.unbinds;
        if(slot==PeerSlot)nr_player_frames::Event(nr_player_frames::Session,5,0,static_cast<std::int64_t>(b.actor),b.epoch);}
    b={};
}
// Player character moves (r61 recorder, 2026-11-21): the engine moves a player character in memory (same id at +0x94 through
// the same player-slot handle, new address). That is the same character: keep its epoch, stream, clock and clip table and
// move the addresses held for it (nr_census::MovePlayer). The old address fails Alive at once while the polled pointer may
// still name it for a Join loop, so the slot handle is asked directly, and a slot that resolves to nothing keeps its
// binding for MoveGraceMs before it is released (r61: an unbind then a bind 21-41 ms later).
inline constexpr std::uint64_t MoveGraceMs=200;
inline std::array<std::uint64_t,2> lostSince{};       // Join loop
inline std::atomic<std::uint64_t> moves{},moveGraces{};
inline std::atomic<bool> followMoves{true};             // PlayerFollowMoves=0 in NoReturnEncounterJoin.ini: r61 behaviour
// r66: lists sent from the Join loop's idle wait (as published) and the other player's lists read there (as they arrive).
inline std::atomic<std::uint64_t> fastSent{},fastReceived{};
inline std::uint64_t BindSlot(unsigned slot,Binding& b,std::uintptr_t actor,int role,std::uint64_t now){
    std::uint32_t generation{};auto& lost=lostSince[slot==LocalSlot?0:1];
    const bool follow=followMoves.load(std::memory_order_relaxed);
    if(follow&&b.epoch&&(actor!=b.actor||!Alive(actor,generation))){
        const auto resolve=nr_census::playerSlotActor.load(std::memory_order_acquire);
        const auto here=resolve?resolve(slot==LocalSlot?0u:1u):0;std::uint32_t id{};
        if(here&&Alive(here,id)&&id==b.generation){actor=here;generation=id;}
    }
    if(!Alive(actor,generation)){
        if(follow&&b.epoch&&now){if(!lost){lost=now;++moveGraces;}if(now-lost<=MoveGraceMs)return b.epoch;}
        lost=0;Unbind(slot,b);return 0;
    }
    lost=0;
    if(follow&&b.epoch&&actor!=b.actor&&generation==b.generation){ // moved in memory: the same character
        const auto from=b.actor;b.actor=actor;++moves;nr_census::MovePlayer(slot,from,actor);
        if(slot==PeerSlot)nr_player_frames::Event(nr_player_frames::Session,6,0,static_cast<std::int64_t>(actor),from,static_cast<std::int32_t>(generation));
    }
    if(actor!=b.actor||generation!=b.generation||!b.epoch){
        if(b.epoch)Unbind(slot,b);
        b.actor=actor;b.generation=generation;b.epoch=0x5052000000000000ULL|(static_cast<std::uint64_t>(generation)<<16)|++epochCounter;
        nr_replay::humanEpochs[slot].store(b.epoch,std::memory_order_release);++counters.binds;
        if(slot==PeerSlot)nr_player_frames::Event(nr_player_frames::Session,4,0,static_cast<std::int64_t>(actor),b.epoch,static_cast<std::int32_t>(generation));
        if(role==0){clockReady.store(false,std::memory_order_relaxed);resetClock.store(true,std::memory_order_release);lastStoreMs.store(0);}
    }
    nr_census::Note(slot,role,actor,0,static_cast<std::uint16_t>(slot),true,now,b.epoch,generation);
    return b.epoch;
}
// Join loop (~20 ms): census slots, epochs and the other character's replay permission.
inline void Refresh(std::uint64_t now){
    if(!on.load(std::memory_order_relaxed)||!nr_replay::on.load(std::memory_order_relaxed)||!nr_replay::humans.load(std::memory_order_relaxed)){
        Unbind(LocalSlot,bound[0]);Unbind(PeerSlot,bound[1]);return;}
    BindSlot(LocalSlot,bound[0],localActor.load(std::memory_order_acquire),1,now);
    const auto epoch=BindSlot(PeerSlot,bound[1],peerActor.load(std::memory_order_acquire),0,now);
    const auto at=lastStoreMs.load(std::memory_order_relaxed);
    const bool ready=clockReady.load(std::memory_order_acquire),fresh=at&&now>=at&&now-at<=FreshMs,permit=epoch&&ready&&fresh;
    if(permit){nr_replay::Permit(PeerSlot,bound[1].actor,playOffsetUs.load(std::memory_order_relaxed),true,now,epoch);++counters.permitted;}
    else{nr_replay::Deny(PeerSlot);++counters.denied;}
    // r61 recorder: permission changes only (the loop runs every ~20 ms), with what decided them.
    static int recorded=-1;const int state=permit?1:2;
    if(state!=recorded){recorded=state;
        nr_player_frames::Event(nr_player_frames::Permit,static_cast<std::uint8_t>(state),static_cast<std::uint16_t>((epoch?1:0)|(ready?2:0)|(fresh?4:0)),
            at&&now>=at?static_cast<std::int64_t>(now-at):-1,static_cast<std::uint64_t>(playOffsetUs.load(std::memory_order_relaxed)));}
}

// ---------------------------------------------------------------- wire (network thread)
inline std::vector<std::uint8_t> payload_,datagram_,unpacked_;
inline constexpr std::size_t MaxPlayerPayload=8192;
inline nr_pose_transport::Codec commandPacking;
inline bool Fit(std::vector<std::uint8_t>& payload,nr_pose_transport::Codec& codec){
    constexpr auto room=DatagramBytes-HeaderBytes-MacBytes;
    if(payload.size()<=room)return true;
    auto packed=codec.Pack(payload,MaxPlayerPayload);if(packed.empty()||packed.size()>room)return false;
    payload.swap(packed);return true;
}
inline bool Expand(std::span<const std::uint8_t>& payload,nr_pose_transport::Codec& codec,std::vector<std::uint8_t>& storage){
    if(payload.size()<4||nr_pose_transport::Get32(payload.data())!=nr_pose_transport::Magic)return true;
    if(!codec.Unpack(payload,MaxPlayerPayload,storage)||storage.empty()||storage.front()!=nr_replay::human::Frame)return false;
    payload=storage;return true;
}
template<class T> inline void Put(std::vector<std::uint8_t>& o,std::size_t at,T v){std::memcpy(o.data()+at,&v,sizeof v);}
// r60: the Online movement session reads 0 for a moment whenever its peer sample blinks (r59 live: an empty packet once a
// second from a stale worker clock) or the other PC is briefly not armed. r59 wiped the player stream on that 0 (proof,
// clock, receive queue), so the copy fell back to its own animation until the clock refilled. A 0 now keeps the current
// stream for up to SessionGraceMs (Twelve Weeks kAnimStaleMs); a different tag, or a 0 that lasts longer, resets as before.
inline constexpr std::uint64_t SessionGraceMs=1500;
inline std::uint64_t sessionZeroSince{};                     // network thread
inline std::atomic<std::uint64_t> sessionBlinks{},sessionGraceExpired{};
inline void Session(std::uint64_t tag,std::uint64_t nowMs=0){
    if(tag==sessionTag){sessionZeroSince=0;return;}
    std::uint8_t why=3; // r61 recorder: 1 = a 0 tag starts its grace, 2 = the grace ran out, 3 = a different tag
    if(!tag&&sessionTag&&nowMs){
        if(!sessionZeroSince||nowMs<sessionZeroSince){sessionZeroSince=nowMs;++sessionBlinks;
            nr_player_frames::Event(nr_player_frames::Session,1,0,static_cast<std::int64_t>(sessionTag),0);}
        if(nowMs-sessionZeroSince<=SessionGraceMs)return;
        ++sessionGraceExpired;why=2;
    }
    nr_player_frames::Event(nr_player_frames::Session,why,0,static_cast<std::int64_t>(tag),sessionTag);
    sessionZeroSince=0;
    sessionTag=tag;sessionActive.store(tag!=0);InvalidateProof();sentActions={};lastWire=lastAck=0;peerBoot=0;
    resetClock.store(true);clockReady.store(false);lastStoreMs.store(0);
    nr_replay::tx[LocalSlot]={};
    AcquireSRWLockExclusive(&nr_replay::humanRxLocks[PeerSlot]);
    auto& q=nr_replay::humanRx[PeerSlot];for(auto& e:q.e)nr_replay::Invalidate(e);
    q.lastSeq=0;q.rig={};q.epoch=0;q.table={};q.next=0;
    ReleaseSRWLockExclusive(&nr_replay::humanRxLocks[PeerSlot]);
}
template<class Mac,class Transmit> void Send(Mac&& mac,Transmit&& transmit,std::uint64_t tag=1){
    Session(tag,GetTickCount64());if(!tag)return;
    if(!on.load(std::memory_order_relaxed)||!nr_replay::on.load(std::memory_order_relaxed)||!nr_replay::humans.load(std::memory_order_relaxed))return;
    const auto epoch=nr_replay::humanEpochs[LocalSlot].load(std::memory_order_acquire);if(!epoch)return;
    std::uint32_t seq{},us{};
    if(!nr_replay::NextPayload(LocalSlot,0,static_cast<std::uint16_t>(LocalSlot),nr_replay::NowUs(),payload_,seq,us,epoch))return;
    if(!Fit(payload_,commandPacking)){payload_.assign(1,nr_replay::human::Native);nr_replay::tx[LocalSlot].sinceChange=0;++counters.tooLong;}
    datagram_.assign(HeaderBytes,0);datagram_[0]='N';datagram_[1]='P';datagram_[2]='L';datagram_[3]='R';datagram_[4]=3;
    Put(datagram_,5,boot);Put(datagram_,13,seq);Put(datagram_,17,us);Put(datagram_,21,static_cast<std::uint16_t>(payload_.size()));
    Put(datagram_,23,tag);
    const auto peerEpoch=nr_replay::humanEpochs[PeerSlot].load();
    const auto shown=nr_replay::presentedSequence.load(std::memory_order_acquire);
    const bool visible=shown&&nr_replay::drawBoot.load()==peerBoot&&nr_replay::DrawingHuman(PeerSlot,peerEpoch,GetTickCount64());
    Put(datagram_,31,peerBoot);Put(datagram_,39,visible?shown:std::uint32_t{});
    Put(datagram_,43,payload_.size()==1?0u:static_cast<std::uint32_t>(nr_replay::tx[LocalSlot].action));
    datagram_.insert(datagram_.end(),payload_.begin(),payload_.end());
    const auto signature=mac(std::span<const std::uint8_t>(datagram_));datagram_.insert(datagram_.end(),signature.begin(),signature.end());
    const bool sentOk=transmit(std::span<const std::uint8_t>(datagram_));
    if(sentOk){
        const bool native=payload_.size()==1;
        sentActions[seq%sentActions.size()]={seq,native?0:nr_replay::tx[LocalSlot].action,GetTickCount64()};
        if(native)confirmedAction.store(0,std::memory_order_release);
        ++counters.sent;counters.sentBytes+=datagram_.size();if(payload_.size()==1&&payload_[0]==nr_replay::human::Native)++counters.sentNative;}
    else ++counters.sendFailed;
    nr_player_frames::Event(nr_player_frames::Tx,sentOk?0:1,0,static_cast<std::int64_t>(us),0,static_cast<std::int32_t>(seq),
        static_cast<std::int32_t>(datagram_.size()),nr_replay::tx[LocalSlot].sinceTable==0?1:0,payload_.size()==1?1:0);
}
// verify(part, mac) checks the pairing MAC; allowed = the peer is present and plays the other role.
template<class Verify> bool Receive(std::span<const std::uint8_t> wire,Verify&& verify,std::uint64_t nowMs,bool allowed,std::uint64_t tag=1){
    if(!IsDatagram(wire))return false;
    ++counters.received;
    if(wire.size()<HeaderBytes+MacBytes||wire.size()>DatagramBytes||wire[4]!=3){++counters.rxBad;return true;}
    if(!verify(wire.first(wire.size()-MacBytes),wire.last(MacBytes))){++counters.rxMac;return true;}
    if(!on.load(std::memory_order_relaxed)||!allowed||!nr_replay::on.load(std::memory_order_relaxed)||!nr_replay::humans.load(std::memory_order_relaxed)){
        ++counters.rxRejected;return true;}
    std::uint64_t sender{};std::uint32_t seq{},us{};std::uint16_t length{};
    std::memcpy(&sender,wire.data()+5,8);std::memcpy(&seq,wire.data()+13,4);std::memcpy(&us,wire.data()+17,4);std::memcpy(&length,wire.data()+21,2);
    if(HeaderBytes+length+MacBytes!=wire.size()){++counters.rxBad;return true;}
    std::uint64_t context{},echo{};std::uint32_t receipt{},action{};
    std::memcpy(&context,wire.data()+23,8);std::memcpy(&echo,wire.data()+31,8);std::memcpy(&receipt,wire.data()+39,4);std::memcpy(&action,wire.data()+43,4);
    if(!length||(length==1)!=(action==0)){++counters.rxBad;return true;}
    // r61 recorder: path 0 stored, 1 wrong session, 2 old, 3 bad payload, 4 no bound copy, 5 refused by the store;
    // flags 1 = sender restarted, 2 = playback clock reset.
    const auto note=[&](std::uint8_t path,std::uint16_t flags,std::int64_t t){
        nr_player_frames::Event(nr_player_frames::Rx,path,flags,t,static_cast<std::uint64_t>(playOffsetUs.load(std::memory_order_relaxed)),
            static_cast<std::int32_t>(seq),static_cast<std::int32_t>(us),static_cast<std::int32_t>(bufferMs.load(std::memory_order_relaxed)),
            static_cast<std::int32_t>(length),action,lastWire);};
    if(!sender||!seq||!tag||context!=tag){++counters.rxRejected;note(1,0,0);return true;}Session(tag,nowMs);
    const bool restarted=sender!=peerBoot;
    if(restarted){lastWire=lastAck=0;InvalidateProof();}
    if(lastWire&&static_cast<std::int32_t>(seq-lastWire)<=0){++nr_replay::counters.rxOld;note(2,restarted?1:0,0);return true;}
    std::span<const std::uint8_t> payload=wire.subspan(HeaderBytes,length);
    if(!Expand(payload,commandPacking,unpacked_)){++counters.rxBad;note(3,restarted?1:0,0);return true;}
    lastWire=seq;Acknowledge(echo,receipt,nowMs);
    if(restarted){peerBoot=sender;++counters.peerRestarts;}
    const bool reset=resetClock.exchange(false,std::memory_order_acq_rel)||restarted;
    if(reset){playClock=Clock{};++counters.clockResets;}
    const std::uint16_t flags=static_cast<std::uint16_t>((restarted?1:0)|(reset?2:0));
    const auto epoch=nr_replay::humanEpochs[PeerSlot].load(std::memory_order_acquire);
    if(!epoch){++counters.rxUnbound;note(4,flags,0);return true;}
    std::int64_t play{};const auto t=playClock.Push(us,nowMs,nr_replay::NowUs(),play);
    playOffsetUs.store(play,std::memory_order_relaxed);bufferMs.store(static_cast<std::uint32_t>(playClock.bufferUs/1000),std::memory_order_relaxed);
    clockReady.store(true,std::memory_order_release);
    if(nr_replay::Store(PeerSlot,sender,static_cast<std::uint16_t>(LocalSlot),seq,t,payload.data(),payload.size(),epoch,action)){
        lastStoreMs.store(nowMs,std::memory_order_relaxed);++counters.stored;note(0,flags,t);
    }else note(5,flags,t);
    return true;
}

inline std::string Json(std::uint64_t now){
    const auto n=[](const std::atomic<std::uint64_t>& v){return std::to_string(v.load(std::memory_order_relaxed));};
    const auto peerEpoch=nr_replay::humanEpochs[PeerSlot].load(std::memory_order_relaxed);
    return std::string("{\"build\":\"r72\",\"sessionActive\":")+(sessionActive.load()?"true":"false")+",\"on\":"+(on.load()?"true":"false")+",\"localBound\":"+(bound[0].epoch?"true":"false")
        +",\"peerBound\":"+(peerEpoch?"true":"false")+",\"drawing\":"+(peerEpoch&&nr_replay::DrawingHuman(PeerSlot,peerEpoch,now)?"true":"false")
        +",\"clockReady\":"+(clockReady.load()?"true":"false")+",\"playDelayMs\":"+std::to_string(-playOffsetUs.load()/1000)+",\"bufferMs\":"+std::to_string(bufferMs.load())
        +",\"binds\":"+n(counters.binds)+",\"unbinds\":"+n(counters.unbinds)+",\"sent\":"+n(counters.sent)+",\"sentBytes\":"+n(counters.sentBytes)
        +",\"packedCommands\":"+n(commandPacking.packed)+",\"drawConfirmations\":"+n(confirmations)+",\"presentations\":"+n(presentations)
        +",\"tableClips\":"+n(nr_player_assets::clipResolved)+",\"masksPrepared\":"+n(nr_player_assets::maskPrepared)
        +",\"masksPlayed\":"+n(nr_player_assets::maskDrawn)+",\"masksPending\":"+n(nr_player_assets::maskMisses)
        +",\"sentNative\":"+n(counters.sentNative)+",\"sendFailed\":"+n(counters.sendFailed)+",\"tooLong\":"+n(counters.tooLong)
        +",\"received\":"+n(counters.received)+",\"rxBad\":"+n(counters.rxBad)+",\"rxMac\":"+n(counters.rxMac)+",\"rxRejected\":"+n(counters.rxRejected)
        +",\"rxUnbound\":"+n(counters.rxUnbound)+",\"stored\":"+n(counters.stored)+",\"peerRestarts\":"+n(counters.peerRestarts)
        +",\"clockResets\":"+n(counters.clockResets)+",\"sessionBlinks\":"+n(sessionBlinks)+",\"sessionGraceExpired\":"+n(sessionGraceExpired)+",\"permitted\":"+n(counters.permitted)+",\"denied\":"+n(counters.denied)
        // animation jobs on the two player slots (anim_census.hpp PlayerHook): lists seen, copy lists replaced by the owner's,
        // own lists published / sent as "native", reload bridge calls
        +",\"jobs\":{\"lists\":"+n(nr_census::playerLists)+",\"replayed\":"+n(nr_census::playerReplayed)+",\"published\":"+n(nr_census::playerPublished)
        +",\"native\":"+n(nr_census::playerNative)+",\"reloadBridge\":"+n(nr_census::playerBridge)+"}"
        // r56: missing clips of this copy (with their game packages), the per-clip fallback and the packages requested here
        +",\"clips\":"+nr_replay::PlayerClipsJson()+",\"missingClips\":"+nr_clip_miss::Json(static_cast<int>(nr_clip_miss::Kind::Player))
        +",\"everyFrame\":{\"fastSent\":"+n(fastSent)+",\"fastReceived\":"+n(fastReceived)+"}"
        +",\"moves\":{\"follow\":"+std::string(followMoves.load()?"true":"false")+",\"joinLoop\":"+n(moves)+",\"inFrame\":"+n(nr_census::playerMovesInFrame)+",\"graces\":"+n(moveGraces)+"}"
        +",\"frameRecorder\":"+nr_player_frames::Json()+"}"; // r61: NoReturnPlayerFrames-<pid>.bin
}

} // namespace nr_player_replay
