#pragma once
#include "runner_trace.hpp"
#include "hit_types.hpp"
#include "melee.hpp"
#include "lib/enemy/types.hpp"
#include "lib/enemy/pose_wire.hpp"
#include <mutex>
#include <sstream>

namespace standalone::paired_melee {
namespace pose=nr_enemy::pose;
using Clock=std::uint64_t;
constexpr Clock Life=200,ObservationLife=125,Interval=50;
constexpr unsigned MaxRotations=64,Header=72,Tag=32,MaxBytes=Header+16*MaxRotations+Tag;
static_assert(MaxBytes<=pose::DatagramBytes);
using Scope=hits::Scope;
inline Scope From(const nr_enemy::Link& l){return {l.hostBoot,l.joinBoot,l.run,l.encounter};}
struct Pair {
    std::uint64_t spawner{},guestId{},hostId{},move{};std::uint16_t ordinal{};bool npcAttacker{};
    bool operator==(const Pair&)const=default;
    explicit operator bool()const{return spawner&&guestId&&hostId&&move;}
};
struct Local {
    Scope scope{};Pair pair{};std::uint64_t version{};std::uintptr_t actor{};std::uint32_t generation{};
    std::uint64_t hostContactA{},hostContactB{};Clock at{};bool host{},observed{};std::uint64_t episode{};
    bool Live(Clock now)const{return observed&&bool(scope)&&version&&at&&now>=at&&now-at<=ObservationLife;}
};
// A normal guest hit still reports damage and flinch. Only the matched native pair owns the victim's pose.
inline bool GuestPairMatches(const Local& local,const r97_melee::VisualPhase& phase,std::uintptr_t player,std::uint64_t playerId,std::uint32_t generation){
    const auto& p=local.pair;
    return !local.host&&bool(p)&&phase.episode&&!phase.host&&phase.scope==local.version&&
        phase.name==p.move&&phase.spawner==p.spawner&&phase.ordinal==p.ordinal&&phase.guestId==p.guestId&&phase.hostId==p.hostId&&
        phase.enemyActor==local.actor&&phase.enemyGeneration==local.generation&&phase.playerActor==player&&phase.playerId==playerId&&
        phase.playerGeneration==generation;
}
inline bool SameVictim(const Local& a,const Local& b){return a.episode==b.episode&&a.scope==b.scope&&a.version==b.version&&a.pair==b.pair&&a.actor==b.actor&&a.generation==b.generation;}
struct Joint {std::uint64_t name{};pose::Quat q{};};
struct Sample {Scope scope{};Pair pair{};std::uint64_t serial{};unsigned count{},age{};std::array<Joint,MaxRotations> joints{};};
struct NativeVictim {std::uintptr_t actor{};std::uint32_t generation{};bool operator==(const NativeVictim&)const=default;};
inline bool Marker(std::span<const std::uint8_t> bytes){return bytes.size()>=4&&bytes[0]=='N'&&bytes[1]=='R'&&bytes[2]=='V'&&bytes[3]=='1';}
template<class Sign> std::vector<std::uint8_t> Encode(const Sample& s,Sign&& sign){
    if(!s.scope||!s.pair||!s.serial||s.count>MaxRotations||s.age>=Life)return {};
    pose::Out out;out.bytes.reserve(Header+16*s.count+Tag);out.Put(0x3156524e,4);out.Put(s.count|(s.pair.npcAttacker?128u:0u),1);out.Put(s.age,1);out.Put(s.pair.ordinal,2);
    out.Put(s.scope.hostBoot,8);out.Put(s.scope.guestBoot,8);out.Put(s.scope.run,4);out.Put(s.scope.encounter,4);
    out.Put(s.pair.spawner,8);out.Put(s.pair.guestId,8);out.Put(s.pair.hostId,8);out.Put(s.pair.move,8);out.Put(s.serial,8);
    for(unsigned i=0;i<s.count;++i){const auto& j=s.joints[i];if(!j.name||!pose::Unit(j.q))return {};
        out.Put(j.name,8);for(float value:j.q)out.I16(pose::Q16(value,32767.f));}
    const auto mac=sign(out.bytes);out.bytes.insert(out.bytes.end(),mac.begin(),mac.end());return out.bytes;
}
template<class Verify> bool Decode(std::span<const std::uint8_t> bytes,Sample& out,Verify&& verify){
    if(!Marker(bytes)||bytes.size()<Header+Tag||bytes.size()>MaxBytes||(bytes[4]&127u)>MaxRotations||
       bytes.size()!=Header+Tag+16u*(bytes[4]&127u)||bytes[5]>=Life||!verify(bytes.first(bytes.size()-Tag),bytes.last(Tag)))return false;
    pose::In in{bytes.first(bytes.size()-Tag)};in.Get(4);Sample s;
    const auto flags=in.Get(1);s.count=static_cast<unsigned>(flags&127u);s.pair.npcAttacker=(flags&128u)!=0;
    s.age=static_cast<unsigned>(in.Get(1));s.pair.ordinal=static_cast<std::uint16_t>(in.Get(2));
    s.scope={in.Get(8),in.Get(8),static_cast<std::uint32_t>(in.Get(4)),static_cast<std::uint32_t>(in.Get(4))};
    s.pair.spawner=in.Get(8);s.pair.guestId=in.Get(8);s.pair.hostId=in.Get(8);s.pair.move=in.Get(8);s.serial=in.Get(8);
    if(!s.scope||!s.pair||!s.serial)return false;
    for(unsigned i=0;i<s.count;++i){auto& j=s.joints[i];j.name=in.Get(8);for(float& value:j.q)value=in.I16(32767.f);
        if(!j.name||!pose::Unit(j.q))return false;
        for(unsigned k=0;k<i;++k)if(s.joints[k].name==j.name)return false;}
    if(!in.ok||in.at!=in.bytes.size())return false;out=s;return true;
}
// The render callback owns a local actor+generation and the paired enemy book
// supplies independent process IDs. These local pointers never enter packets.
struct Confirmation {
    r97_melee::VisualPhase phase{};
    bool defending{};
};
template<class Map> bool Protects(const Local& who,const Map& m,Clock now,Confirmation* proof=nullptr){
    if(!who.Live(now)||who.host||!who.pair||who.version!=m.scope||who.actor!=m.actor||who.generation!=m.generation||
       who.pair.guestId!=m.id||who.pair.hostId!=m.peerId||who.pair.spawner!=m.spawner||who.pair.ordinal!=m.occurrence)return false;
    if(!who.episode){
        if(proof)*proof={};
        return true; // The joint-based playback path has no command episode.
    }
    const auto& window=who.pair.npcAttacker?r97_melee::defense:r97_melee::visual;
    r97_melee::VisualPhase phase{};
    if(!window.MayOwn(m.actor)||!window.Read(false,m.scope,now,phase)||phase.episode!=who.episode||
       phase.enemyActor!=m.actor||phase.enemyGeneration!=m.generation||phase.name!=who.pair.move||
       phase.spawner!=m.spawner||phase.ordinal!=m.occurrence||phase.guestId!=m.id||phase.hostId!=m.peerId)return false;
    if(proof)*proof={phase,who.pair.npcAttacker};
    return true;
}
template<class Map> bool RemoteTarget(const Local& owner,const Sample& s,const Map& m,Clock now){
    return s.count&&s.pair&&owner.Live(now)&&owner.host&&owner.scope==s.scope&&owner.version==m.scope&&m.actor&&m.generation&&
           s.pair.hostId==m.id&&s.pair.guestId==m.peerId&&s.pair.spawner==m.spawner&&s.pair.ordinal==m.occurrence&&
           owner.hostContactA!=m.id&&owner.hostContactB!=m.id;
}
class Channel {
    struct Receipt {Scope scope{};Pair pair{};};
    std::mutex lock_;
    Local local_{},captureOwner_{};Sample capture_{},received_{},previous_{};
    Receipt lastCapture_{},lastPresentation_{};
    NativeVictim receiver_{};std::atomic<bool> hostSample_{};std::atomic<std::uintptr_t> guestActor_{},hostActor_{};
    // The sender serial increases for its entire process lifetime, through map
    // changes and reconnects. Retain its high-water mark when render leases clear.
    std::uint64_t seenHostBoot_{},seenGuestBoot_{},seenSerial_{};
    Clock capturedAt_{},receivedAt_{},sentAt_{};std::uint64_t serial_{},receivedVersion_{},revision_{},captureRevision_{};
    unsigned ends_{};
public:
    std::atomic<std::uint64_t> captures{},sent{},accepted{},ended{},protectedFrames{},hostFrames{};
    void (*jointOpened)(const Local&){};
    void (*jointReleased)(const Local&){};
    void Observe(const Local& state){
        std::unique_lock guard(lock_);
        const bool changed=!SameVictim(state,local_)||state.observed!=local_.observed||state.host!=local_.host;
        if(changed&&jointReleased&&local_.observed&&local_.pair)jointReleased(local_);
        if(changed)++revision_;
        if(state.observed)knee_reaction::OwnershipScan::Arrival(
            {state.version,state.pair.spawner,state.pair.ordinal,state.pair.hostId,state.pair.guestId});
        local_=state;guestActor_=state.observed&&!state.host&&state.pair?state.actor:0;
        // Command pairs already report their visual edge. Never take the
        // movement lock while holding the confirmation lock.
        if(changed&&jointOpened&&!state.host&&state.observed&&state.pair&&!state.episode){
            guard.unlock();jointOpened(state);
        }
    }
    void Reset(){
        std::lock_guard guard(lock_);
        if(jointReleased&&local_.observed&&local_.pair)jointReleased(local_);
        local_={};captureOwner_={};received_={};previous_={};receiver_={};
        capturedAt_=receivedAt_=sentAt_=receivedVersion_=0;ends_=0;++revision_;guestActor_=0;hostSample_=false;hostActor_=0;
    }
    Local Current(){std::lock_guard guard(lock_);return local_;}
    bool MayCapture(std::uintptr_t actor)const{return actor&&guestActor_.load(std::memory_order_relaxed)==actor;}
    bool MayShow(std::uintptr_t actor)const{return actor&&hostActor_.load(std::memory_order_relaxed)==actor;}
    template<class Map> bool Protect(const Map& m,Clock now,Clock* revision=nullptr,Confirmation* proof=nullptr){
        if(!MayCapture(m.actor))return false;
        std::lock_guard guard(lock_);
        if(!Protects(local_,m,now,proof))return false;
        if(revision)*revision=revision_;
        return true;
    }
    template<class Map> void Capture(const Local& local,const Map& m,const Sample& sample,Clock now){
        if(!sample.count)return;std::lock_guard guard(lock_);
        if(!SameVictim(local_,local)||!Protects(local_,m,now))return;
        captureOwner_=local_;capture_=sample;captureRevision_=revision_;capturedAt_=now;lastCapture_={local_.scope,local_.pair};++captures;
        if(runner_trace::Runner(local_.pair.guestId))runner_trace::Push(runner_trace::Kind::Melee,2u|(local_.pair.npcAttacker?4u:0u),
            local_.pair.move,local_.pair.guestId,local_.pair.hostId);
    }
    void Presented(const Sample& sample){
        std::lock_guard guard(lock_);lastPresentation_={sample.scope,sample.pair};++hostFrames;
        if(runner_trace::Runner(sample.pair.hostId))runner_trace::Push(runner_trace::Kind::Melee,3u|(sample.pair.npcAttacker?4u:0u),
            sample.pair.move,sample.pair.guestId,sample.pair.hostId);
    }
    std::string Status(){
        Receipt captured,presented;
        {std::lock_guard guard(lock_);captured=lastCapture_;presented=lastPresentation_;}
        std::ostringstream out;
        const auto receipt=[&](const Receipt& r){if(!r.pair){out<<"null";return;}
            out<<"{\"run\":"<<r.scope.run<<",\"encounter\":"<<r.scope.encounter<<",\"moveSid\":\""<<std::hex<<std::uppercase<<r.pair.move
               <<"\",\"spawner\":\""<<r.pair.spawner<<std::dec<<"\",\"ordinal\":"<<r.pair.ordinal<<",\"guestEnemyId\":"<<r.pair.guestId
               <<",\"hostEnemyId\":"<<r.pair.hostId<<",\"participantOrder\":\""<<(r.pair.npcAttacker?"npc-attacks-guest":"guest-attacks-npc")<<"\"}";};
        out<<"{\"captures\":"<<captures.load()<<",\"sent\":"<<sent.load()<<",\"accepted\":"<<accepted.load()<<",\"ended\":"<<ended.load()
           <<",\"protectedFrames\":"<<protectedFrames.load()<<",\"hostFrames\":"<<hostFrames.load()<<",\"lastCapture\":";
        receipt(captured);out<<",\"lastPresentation\":";receipt(presented);out<<'}';return out.str();
    }
    template<class Sign,class Transmit> void Send(const nr_enemy::Link& link,std::uint64_t version,Clock now,Sign&& sign,Transmit&& transmit){
        if(link.host||!link.Fresh(now))return;Sample packet;
        {
            std::lock_guard guard(lock_);if(sentAt_&&now>=sentAt_&&now-sentAt_<Interval)return;
            const auto scope=From(link);
            const bool current=capturedAt_&&now>=capturedAt_&&now-capturedAt_<Life&&local_.Live(now)&&!local_.host&&local_.version==version&&
                local_.scope==scope&&captureOwner_.at&&now>=captureOwner_.at&&now-captureOwner_.at<Life&&
                captureRevision_==revision_&&SameVictim(local_,captureOwner_);
            if(current){packet=capture_;packet.scope=scope;packet.pair=local_.pair;
                const auto proofAt=(std::min)(captureOwner_.at,capturedAt_);if(now<proofAt||now-proofAt>=Life)return;
                packet.age=static_cast<unsigned>(now-proofAt);previous_.scope=scope;previous_.pair=packet.pair;ends_=3;
            }else if(ends_&&previous_.scope==scope){packet.scope=scope;packet.pair=previous_.pair;--ends_;}
            else return;
            if(serial_==UINT64_MAX)return;packet.serial=++serial_;sentAt_=now;
        }
        auto bytes=Encode(packet,sign);if(!bytes.empty()&&transmit(bytes)){++sent;if(!packet.count)++ended;}
    }
    template<class Verify,class Resolve> bool Receive(std::span<const std::uint8_t> bytes,const nr_enemy::Link& link,std::uint64_t version,Clock now,Verify&& verify,Resolve&& resolve){
        if(!Marker(bytes))return false;Sample s;
        if(!version||!link.host||!link.Fresh(now)||!Decode(bytes,s,verify)||s.scope!=From(link))return true;
        const auto victim=s.count?resolve(s.pair):NativeVictim{};if(s.count&&(!victim.actor||!victim.generation))return true;
        std::lock_guard guard(lock_);
        if(seenHostBoot_==s.scope.hostBoot&&seenGuestBoot_==s.scope.guestBoot&&s.serial<=seenSerial_)return true;
        if(!s.count&&(s.scope!=received_.scope||version!=receivedVersion_||s.pair!=received_.pair))return true;
        seenHostBoot_=s.scope.hostBoot;seenGuestBoot_=s.scope.guestBoot;seenSerial_=s.serial;
        received_=s;receivedVersion_=version;receivedAt_=now;receiver_=victim;hostSample_=s.count!=0;hostActor_=victim.actor;++accepted;
        knee_reaction::OwnershipScan::Arrival({version,s.pair.spawner,s.pair.ordinal,s.pair.hostId,s.pair.guestId});
        return true;
    }
    bool WoundConflict(Clock version,Clock serviceTick,const hits::Target& t,bool* busy=nullptr){
        std::unique_lock guard(lock_,std::try_to_lock);
        if(!guard){if(busy)*busy=true;return true;}
        const auto match=[&](const Pair& p){return p.spawner==t.spawner&&p.ordinal==t.occurrence&&p.hostId==t.hostId&&p.guestId==t.guestId;};
        return (local_.version==version&&local_.observed&&match(local_.pair)&&
                    (serviceTick<local_.at||local_.Live(serviceTick)))||
               (receivedVersion_==version&&received_.count&&match(received_.pair)&&
                    (serviceTick<receivedAt_||serviceTick-receivedAt_<Life-received_.age));
    }
    bool NeedHostProbe(std::uint64_t version,Clock now){
        if(!hostSample_.load(std::memory_order_relaxed))return false;std::lock_guard guard(lock_);
        if(receivedVersion_!=version||!receivedAt_||(now>=receivedAt_&&now-receivedAt_>=Life-received_.age)){
            hostSample_=false;hostActor_=0;return false;}
        return now>=receivedAt_;
    }
    template<class Map> bool ForHost(const Map& m,Clock now,Sample* out=nullptr,std::uint64_t expected=0){
        if(!MayShow(m.actor))return false;
        std::lock_guard guard(lock_);
        if((expected&&received_.serial!=expected)||receiver_!=NativeVictim{m.actor,m.generation}||receivedVersion_!=m.scope||!receivedAt_||now<receivedAt_||
           now-receivedAt_>=Life-received_.age||!RemoteTarget(local_,received_,m,now))return false;
        if(out)*out=received_;return true;
    }
};
inline Channel channel;
}
