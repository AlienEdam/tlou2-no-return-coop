// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "partner_animation_packets.hpp"
#include "stage_priority.hpp"
#include "lib/join-run/control.hpp"
#include "players.hpp"
#include "tw_movement.hpp"
#include "player_traversal_policy.hpp"
#include "ground_motion.hpp"
#include "partner_collision.hpp"
#include "placement_owner_clock.hpp"
#include <atomic>
#include <bit>
#include <deque>
#include <mutex>
#include <shared_mutex>
#include <vector>

namespace standalone::tw_state {
using native_join::Place;
using join_flow::Datagram;
using join_flow::Span;
using tw_movement::Locator;
using tw_movement::Vectors;
using Flags=std::array<std::uint8_t,13>; // PlayerNetState isAiming through aimSideLeft, inclusive.
enum class Kind:std::uint8_t {State=5,Animation=7,Ping=8,Pong=9,TraversalHello=10};
struct Identity {
    Place place{};
    std::uint64_t look{};
    std::uint32_t stream{};
    bool operator==(const Identity&) const=default;
};
struct Frame {
    Identity owner{};
    std::uint64_t ticket{},at{},sourceUs{},weapon{};
    std::uint32_t seq{},lifeStartSeq{};
    Locator locator{};
    Vectors spine{};
    Flags flags{};
    bool spineValid{},ownerAlive{},cachedLocator{};
    Datagram commands;
    partner_head::Pose head{};
    partner_hideout::Frame details{};
    partner_collision::Shape collisionShape{};
    std::uint64_t collisionEpoch{};
    player_traversal::Signal traversal{};
    std::uint64_t traversalEpoch{};
    partner_head::Selection target{}; // local only
    std::uint64_t spawnEpoch{}; // receiver only, never encoded
};
struct Header {Kind kind{};Identity owner{};std::uint32_t seq{};std::uint64_t sourceUs{};bool cachedLocator{};partner_collision::Shape collisionShape{};player_traversal::Signal traversal{};};
inline Header BenchHello(std::uint32_t stream){
    Header h{Kind::TraversalHello};h.seq=1;h.owner.stream=stream;
    h.owner.place.sub=bench::Capability;
    h.owner.place.start=bench::LampCapability;
    return h;
}
inline bool AcceptBenchHello(const Header& h,native_join::Control& control){
    const bool peer=h.kind==Kind::TraversalHello&&h.owner.place.sub==bench::Capability;
    control.BenchLamps(peer&&h.owner.place.start==bench::LampCapability);
    return peer;
}
constexpr std::size_t HeaderBytes=52,TagBytes=32,WeaponOffset=28+13,SpineOffset=WeaponOffset+8;
constexpr std::size_t SpineValidOffset=SpineOffset+80,LifeStartOffset=SpineValidOffset+1;
constexpr std::size_t StateBytes=LifeStartOffset+4+1,MaxCommands=4079;
constexpr std::size_t HeadBytes=40;
static_assert(sizeof(partner_head::Pose)==56&&offsetof(partner_head::Pose,rotation)==8);
constexpr std::uint32_t HeadVersion=0x31444850u; // "PHD1" in a signed clock header
constexpr std::uint64_t PartnerCollisionCapability=0x314c4f4352504eULL;
constexpr std::uint32_t CollisionShapeVersion=0x324c4f43; // COL2, clock packets only
inline Header ClockHeader(Kind kind){Header h{kind};h.seq=CollisionShapeVersion;h.owner.stream=HeadVersion;h.owner.look=partner_hideout::Capability;h.owner.place.node=partner_hideout::InventoryCapability;h.owner.place.sub=PartnerCollisionCapability;h.owner.place.start=partner_hideout::LegCapability;h.sourceUs=backpack_track::Capability;return h;}
constexpr std::size_t MaxDatagram=HeaderBytes+MaxCommands+TagBytes;
inline bool Marker(Span b){return b.size()>=4&&!std::memcmp(b.data(),"TWM1",4);}
inline bool CommandsValid(Span b){
    if(b.size()<11||b.size()>MaxCommands)return false;
    const auto bits=native_join::Get(b.data()+9,2);
    return bits>0&&b.size()==11+(bits+7)/8;
}
inline Datagram Wrap(const Header& h,bool guest,const join_flow::Bytes32& key,Span payload){
    Datagram wire(HeaderBytes+payload.size()+TagBytes);
    auto* p=wire.data();
    std::memcpy(p,"TWM1",4);p[4]=static_cast<std::uint8_t>(h.kind);p[5]=guest?1:0;p[6]=h.kind==Kind::State?static_cast<std::uint8_t>(h.traversal.Bits()|unsigned(h.cachedLocator)):0;
    p[7]=h.kind==Kind::State?h.collisionShape:0;
    native_join::Put(p+8,h.owner.stream,4);native_join::Put(p+12,h.seq,4);
    native_join::Put(p+16,h.owner.look,8);native_join::Put(p+24,h.owner.place.node,8);
    native_join::Put(p+32,h.owner.place.sub,8);native_join::Put(p+40,h.owner.place.start,4);
    // Paired enemy presentation also needs r97's independent owner microsecond clock.
    native_join::Put(p+44,h.sourceUs,8);
    std::copy(payload.begin(),payload.end(),wire.begin()+HeaderBytes);
    const auto tag=join_flow::Sha(key,{join_flow::Text("standalone-twelve-weeks-r46"),Span(p,wire.size()-TagBytes)});
    std::copy(tag.begin(),tag.end(),wire.end()-TagBytes);
    return wire;
}
inline bool StateParts(Span wire,Span& core,Span& inventory){
    if(wire.size()<StateBytes)return false;
    core=wire;inventory={};
    if(wire[StateBytes-1]&0x80){
        if(wire[StateBytes-1]!=0x81||wire.size()<StateBytes+3)return false;
        const auto size=static_cast<std::size_t>(native_join::Get(wire.data()+wire.size()-2,2));
        if(size<StateBytes||size>wire.size()-3)return false;
        core=wire.first(size);inventory=wire.subspan(size,wire.size()-size-2);
        if(inventory.size()<3||partner_hideout::InventoryShape(inventory[0],inventory[1],inventory[2])!=inventory.size())return false;
    }
    return core.size()==StateBytes||(core.size()>=StateBytes+HeadBytes&&partner_hideout::Shape(core.size()-StateBytes-HeadBytes));
}
inline bool Open(Span b,bool receiverGuest,const join_flow::Bytes32& key,Header& h,Span& payload){
    player_traversal::Signal traversal;
    if(!Marker(b)||b.size()<HeaderBytes+TagBytes||b.size()>MaxDatagram||
       b[5]!=(receiverGuest?0:1)||!player_traversal::Signal::Parse(b[6]&~1u,traversal)||((b[6]||b[7])&&b[4]!=static_cast<std::uint8_t>(Kind::State))||
       !partner_collision::ValidShape(b[7]))return false;
    h.kind=static_cast<Kind>(b[4]);
    payload=b.subspan(HeaderBytes,b.size()-HeaderBytes-TagBytes);
    Span stateCore,stateInventory;
    const bool shape=h.kind==Kind::State?StateParts(payload,stateCore,stateInventory):h.kind==Kind::Animation?CommandsValid(payload):
        h.kind==Kind::TraversalHello?payload.empty()&&native_join::Get(b.data()+12,4)==1:
        (h.kind==Kind::Ping||h.kind==Kind::Pong)&&payload.size()==sizeof(double);
    if(!shape)return false;
    join_flow::Bytes32 actual{};std::copy_n(b.end()-TagBytes,TagBytes,actual.begin());
    if(!join_flow::Same(actual,join_flow::Sha(key,{join_flow::Text("standalone-twelve-weeks-r46"),b.first(b.size()-TagBytes)})))return false;
    const auto read=[&](std::size_t pos,unsigned size){return native_join::Get(b.data()+pos,size);};
    h.owner={Place{read(24,8),read(32,8),static_cast<std::uint32_t>(read(40,4))},read(16,8),static_cast<std::uint32_t>(read(8,4))};
    h.seq=static_cast<std::uint32_t>(read(12,4));h.sourceUs=read(44,8);h.cachedLocator=(b[6]&1)!=0;h.collisionShape=b[7];h.traversal=traversal;
    return true;
}
inline Datagram Encode(const Frame& f,bool supportsHead=false,bool supportsDetails=false,bool supportsInventory=false,bool supportsLegs=false,bool supportsTrack=false){
    const bool withHead=supportsHead&&f.ownerAlive&&partner_head::Valid(f.head)&&partner_head::SpineValid(f.spine.data(),4);
    auto details=f.details;
    if(!supportsLegs)details.inventory.body.legs={};
    if(!supportsTrack)details.inventory.track={};
    if(details.pose.rig!=f.head.skeleton||details.pose.hierarchy!=f.head.hierarchy)details.pose={};
    const auto inventoryBytes=supportsInventory&&f.ownerAlive?partner_hideout::InventoryBytes(details.inventory):0;
    if(inventoryBytes)details.bag={};
    const auto extra=withHead&&supportsDetails?partner_hideout::Size(details):0;
    Datagram b(withHead?StateBytes+HeadBytes+extra:StateBytes);
    std::memcpy(b.data(),f.locator.position.data(),12);
    std::memcpy(b.data()+12,f.locator.rotation.data(),16);
    std::copy(f.flags.begin(),f.flags.end(),b.begin()+28);
    native_join::Put(b.data()+WeaponOffset,f.weapon,8);
    std::memcpy(b.data()+SpineOffset,f.spine.data(),80);b[SpineValidOffset]=(f.spineValid||withHead)?1:0;
    native_join::Put(b.data()+LifeStartOffset,f.lifeStartSeq,4);b[StateBytes-1]=f.ownerAlive?1:0;
    if(withHead){
        // A legacy peer expects five raw rows. A negotiated peer gets the
        // named neck here; Young Ellie's fifth raw row is a strap helper.
        std::memcpy(b.data()+SpineOffset+64,f.head.rotation[0].data(),16);
        native_join::Put(b.data()+StateBytes,f.head.skeleton,4);native_join::Put(b.data()+StateBytes+4,f.head.hierarchy,4);
        std::memcpy(b.data()+StateBytes+8,&f.head.rotation[1],32);
    }
    if(extra)partner_hideout::Write(b.data()+StateBytes+HeadBytes,details);
    if(inventoryBytes){
        const auto legacySize=b.size();b.resize(legacySize+inventoryBytes+2);b[StateBytes-1]|=0x80;
        partner_hideout::WriteInventory(b.data()+legacySize,details.inventory);
        native_join::Put(b.data()+b.size()-2,legacySize,2);
    }
    return b;
}
inline bool Decode(Span b,Frame& f){
    Span core,inventory;
    if(!StateParts(b,core,inventory))return false;
    b=core;
    const bool withHead=b.size()>=StateBytes+HeadBytes;
    if((!withHead&&b.size()!=StateBytes)||b[SpineValidOffset]>1||(b[StateBytes-1]&0x7f)>1)return false;
    for(std::size_t i=0;i<13;++i)if(i!=11&&b[28+i]>1)return false;
    std::memcpy(f.locator.position.data(),b.data(),12);std::memcpy(f.locator.rotation.data(),b.data()+12,16);
    std::copy_n(b.begin()+28,13,f.flags.begin());f.weapon=native_join::Get(b.data()+WeaponOffset,8);
    std::memcpy(f.spine.data(),b.data()+SpineOffset,80);f.spineValid=b[SpineValidOffset]!=0;
    f.lifeStartSeq=static_cast<std::uint32_t>(native_join::Get(b.data()+LifeStartOffset,4));f.ownerAlive=(b[StateBytes-1]&1)!=0;
    f.head={};f.details={};
    if(withHead){
        f.head.skeleton=static_cast<std::uint32_t>(native_join::Get(b.data()+StateBytes,4));
        f.head.hierarchy=static_cast<std::uint32_t>(native_join::Get(b.data()+StateBytes+4,4));
        std::copy_n(f.spine.begin()+16,4,f.head.rotation[0].begin());std::memcpy(&f.head.rotation[1],b.data()+StateBytes+8,32);
        if(!f.spineValid||!f.ownerAlive||!partner_head::Valid(f.head)||!partner_hideout::Read(b.subspan(StateBytes+HeadBytes),f.head,f.details))return false;
    }
    if(!inventory.empty()&&!partner_hideout::ReadInventory(inventory,f.details.inventory))return false;
    return tw_movement::detail::Finite(f.locator.position)&&tw_movement::detail::Finite(f.locator.rotation)&&
        (!f.spineValid||tw_movement::detail::Finite(f.spine));
}
inline HANDLE Published(){static const HANDLE event=CreateEventW(nullptr,FALSE,FALSE,nullptr);return event;}
struct Remote {
    Identity owner{};Flags flags{};std::uint32_t seq{};std::uint64_t sourceUs{},received{},weapon{};bool ownerAlive{};
    std::uint32_t lifeStartSeq{};
    partner_head::Pose head{};
    Flags shownFlags{};std::uint64_t shownWeapon{};bool handSample{};partner_hideout::Frame details{};
    Locator ownerLocator{};bool cachedLocator{};
    partner_collision::Shape collisionShape{};
    std::uint64_t collisionEpoch{},inventorySourceUs{};
    player_traversal::Signal traversal{};
    std::uint64_t traversalEpoch{};
    std::uint64_t continuity{},teleports{},lastBreak{},lastTeleport{};
    std::uint64_t lowerReceived{},upperReceived{};
    partner_head::SampleKey headSample{};
    // Preserve the inventory clock before a raw owner locator can replace the movement display.
    std::uint32_t inventorySeq{},inventoryLower{},inventoryUpper{};
    float inventoryFraction{};
    std::uint64_t spawnEpoch{};
};
class Channel {
    struct Arrival {Frame frame;Kind kind{};double atMs{};};
    struct OwnerStamp {std::uint32_t seq{};std::uint64_t us{};partner_head::Pose head{};Flags flags{};std::uint64_t weapon{};partner_hideout::Frame details{};std::uint64_t received{};Vectors spine{};};
    struct Sequence {
        std::uint32_t last{};
        bool initialized{};
        bool Accept(std::uint32_t seq){
            const auto delta=tw_movement::detail::Step(seq,last);
            if(initialized&&delta<=0&&delta>-1024)return false;
            last=seq;initialized=true;return true;
        }
    };
    // A stream change is exclusive with in-flight native decode. Normal receiving
    // can continue to append the next batch while the game thread decodes this one.
    std::shared_mutex lifetime_;
    std::mutex mutex_,render_;
    std::uint32_t generation_{},sequence_{},lastRemote_{};
    std::uint64_t ticket_{},lastTicket_{},remoteLook_{};
    Place place_{};
    Identity owner_{};
    Sequence stateSeq_,animationSeq_;
    Remote remote_{};
    bool renderedState_{};
    bool sentLifeKnown_{},sentAlive_{};
    std::uint32_t sentLifeStart_{},queuedLifeStart_{};
    std::array<OwnerStamp,64> stamps_{};
    std::size_t stampCount_{},stampNext_{};
    std::uint32_t highest_{},cutoff_{};
    bool haveHighest_{},cut_{},queuedPhysical_{};
    std::atomic<std::uint64_t> collisionEpoch_{1};
    std::atomic<std::uint64_t> spawnEpoch_{1};
    player_traversal::Signal queuedTraversal_{};
    std::deque<Frame> outbound_;
    std::deque<Arrival> inbound_;
    ground_motion::Samples footMotion_;
    placement_clock::Samples placementSamples_,finisherDraws_;
    void ClearReceiver(){
        const auto continuity=remote_.continuity+1,teleports=remote_.teleports;
        owner_={};stateSeq_={};animationSeq_={};remote_={};renderedState_=false;
        remote_.continuity=continuity;remote_.teleports=teleports;
        ++collisionEpoch_;++traversalEpoch;++spawnEpoch_;queuedTraversal_={};
        queuedLifeStart_=0;queuedPhysical_=false;stampCount_=stampNext_=0;inbound_.clear();
        footMotion_.Reset();placementSamples_={};finisherDraws_={};tw_movement::peer.Reset();
        r97_players::ResetFrames();
    }
    bool Matches(const Header& h,std::uint64_t ticket)const{
        return ticket&&ticket_==ticket&&place_==h.owner.place&&remoteLook_==h.owner.look&&h.owner.stream;
    }
    bool Queue(Arrival&& incoming){
        const auto seq=incoming.frame.seq;
        if(cut_&&tw_movement::detail::Step(seq,cutoff_)<=0)return false;
        const bool state=incoming.kind==Kind::State;
        auto& sequence=state?stateSeq_:animationSeq_;
        const auto interval=incoming.frame.lifeStartSeq;
        if(state&&sequence.initialized&&interval!=queuedLifeStart_){
            // Only a new signed life may retire the current one. In source order its
            // first frame follows our last accepted state and precedes or equals this packet.
            if(tw_movement::detail::Step(interval,sequence.last)<=0||tw_movement::detail::Step(seq,interval)<0)return false;
        }
        const bool restart=sequence.initialized&&tw_movement::detail::Step(seq,sequence.last)<=-1024;
        if(!sequence.Accept(seq))return false;
        auto& frame=incoming.frame;
        if(state){
            // Revoke the last published locator immediately, even before the
            // player frame drains a withdrawal or a new life.
            if(restart||interval!=queuedLifeStart_||!frame.ownerAlive||frame.cachedLocator)++spawnEpoch_;
            frame.spawnEpoch=spawnEpoch_.load();
            if(!traversalPeer.load()||frame.cachedLocator||!frame.ownerAlive)frame.traversal={};
            if(restart||frame.lifeStartSeq!=queuedLifeStart_||frame.traversal!=queuedTraversal_)++traversalEpoch;
            queuedTraversal_=frame.traversal;frame.traversalEpoch=frame.traversal?traversalEpoch.load():0;
            if(!frame.ownerAlive||interval!=queuedLifeStart_){placementSamples_={};finisherDraws_={};}
            const bool physical=frame.ownerAlive&&!frame.cachedLocator&&
                (frame.collisionShape==partner_collision::Legacy||partner_collision::HasWidth(frame.collisionShape));
            if(physical!=queuedPhysical_||queuedLifeStart_!=interval)++collisionEpoch_;
            queuedLifeStart_=interval;queuedPhysical_=physical;
            frame.collisionEpoch=physical?collisionEpoch_.load(std::memory_order_relaxed):0;
            if(!frame.owner.place.start&&frame.ownerAlive&&seq%partner_head::Stride==0)
                r97_players::ReceivedHead({frame.owner.look,frame.owner.stream,interval,seq,seq,0},frame.head);
            footMotion_.State(seq,frame.sourceUs,frame.at,interval,frame.ownerAlive,frame.locator.position,frame.locator.rotation,frame.flags);
        }else footMotion_.Animation(seq,frame.sourceUs,frame.at);
        if(!state||(frame.ownerAlive&&!frame.cachedLocator))finisherDraws_.Packet(seq,frame.sourceUs,incoming.atMs,state?&frame.locator:nullptr);
        if(!state||frame.ownerAlive)placementSamples_.Packet(seq,frame.sourceUs,incoming.atMs,state?&frame.locator:nullptr);
        if(!haveHighest_||tw_movement::detail::Step(seq,highest_)>0){highest_=seq;haveHighest_=true;}
        // Beyond eight seconds at 240 paired packets/s/channel, keep the newest
        // traffic. Normal draw and execution-hold servicing drain once per frame.
        if(inbound_.size()==4096){inbound_.pop_front();++dropped;}
        if(state)++stateReceived;else ++commandsReceived;
        inbound_.push_back(std::move(incoming));return true;
    }
    const OwnerStamp* Source(std::uint32_t seq)const{
        for(std::size_t i=0;i<stampCount_;++i){
            const auto& stamp=stamps_[(stampNext_+stamps_.size()-1-i)%stamps_.size()];
            if(stamp.seq==seq)return &stamp;
        }
        return nullptr;
    }
    // A bench swap can go straight from Holding to Worn. Don't let that
    // packet stow the prop ahead of the buffered hands. Only the bench
    // sends Holding with the inventory menu closed (flags[9] clear).
    bool BufferedBenchPickup(const OwnerStamp* hand)const{
        using Phase=partner_hideout::InventoryPhase;
        const auto& newest=remote_.details.inventory;
        if(newest.phase!=Phase::Worn||!hand||!partner_hideout::Track(hand->details.inventory.bag)||
           place_.start||native_join::IdentifyHub(place_.node,place_.sub)==native_join::Hub::Unknown)return false;
        // Walk this life's stamps back through one uninterrupted hand-back.
        // A cleared bench flag can leave a few loose Returning samples.
        bool loose=false,reached=false;
        for(std::size_t i=0;i<stampCount_;++i){
            const auto& s=stamps_[(stampNext_+stamps_.size()-1-i)%stamps_.size()];
            const auto& v=s.details.inventory;
            if(s.flags[9]||v.bag.art!=newest.bag.art)return false;
            if(!loose&&v.phase==Phase::Worn)continue;
            if(!v.bag.off||(v.phase!=Phase::Holding&&v.phase!=Phase::Returning))return false;
            loose=true;
            if(&s==hand)reached=true;
            if(reached&&v.phase==Phase::Holding)return partner_hideout::Track(v.bag);
        }
        return false;
    }
    bool Active(std::uint64_t ticket,Place place,std::uint64_t look)const{
        return ticket&&ticket_==ticket&&place_==place&&look&&owner_.look==look;
    }
    bool PresentRemote(double nowMs,double deltaMs,Remote& latest,tw_movement::Display& shown){
        latest=remote_;latest.details={};
        if(!renderedState_||!latest.ownerAlive){shown={};return false;}
        if(!tw_movement::peer.Draw(nowMs,oneWayMs.load(),shown,deltaMs))return false;
        const auto* a=Source(shown.sourceSeq);
        if(a)latest.lowerReceived=a->received;
        if(const auto* upper=Source(shown.upperSeq))latest.upperReceived=upper->received;
        if(shown.locatorValid&&a){
            latest.inventoryLower=shown.sourceSeq;latest.inventoryUpper=shown.upperSeq;latest.inventoryFraction=shown.fraction;
            const auto* hand=shown.fraction>=1.f?Source(shown.upperSeq):a;
            if(hand){latest.shownFlags=hand->flags;latest.shownWeapon=hand->weapon;latest.handSample=true;latest.details.bag=hand->details.bag;latest.details.inventory=hand->details.inventory;latest.inventorySourceUs=hand->us;latest.inventorySeq=hand->seq;}
            if(const auto* b=Source(shown.upperSeq))latest.details.inventory=partner_hideout::At(a->details.inventory,b->details.inventory,shown.fraction);
            if(!partner_hideout::Acting(remote_.details.inventory.phase)&&!BufferedBenchPickup(hand)){
                latest.details.inventory=remote_.details.inventory;latest.inventorySourceUs=remote_.sourceUs;latest.inventorySeq=remote_.seq;
            }
        }
        if(shown.locatorValid&&shown.vectorsValid&&a){
            const auto* b=Source(shown.upperSeq);
            if(b){
                latest.head=partner_head::At(a->head,b->head,shown.fraction);
                if(remote_.details.pose.rig)latest.details.pose=partner_hideout::At(a->details.pose,b->details.pose,shown.fraction);
                else latest.details.pose={};
                latest.details.bag=partner_hideout::At(a->details.bag,b->details.bag,shown.fraction);
            }
        }
        if(!remote_.owner.place.start&&shown.locatorValid){
            latest.headSample={remote_.owner.look,remote_.owner.stream,remote_.lifeStartSeq,
                               shown.sourceSeq,shown.upperSeq,shown.fraction};
            const auto* upper=Source(shown.upperSeq);
            if(a)latest.headSample.first=a->head;
            if(upper)latest.headSample.second=upper->head;
            const auto* endpoint=shown.fraction==1.f?upper:a;
            if(endpoint&&partner_head::RestoreEndpoint(shown,endpoint->head,endpoint->spine))latest.head=endpoint->head;
        }
        if(shown.locatorValid&&a&&a->us){
            latest.sourceUs=a->us;
            const auto* b=Source(shown.upperSeq);
            if(b&&b->us>=a->us)
                latest.sourceUs+=static_cast<std::uint64_t>(static_cast<double>(b->us-a->us)*shown.fraction);
        }
        return true;
    }
    template<class DecodeCommands,class DispatchTime,class Present>
    bool Service(std::uint64_t ticket,Place place,std::uint64_t look,DecodeCommands&& decode,DispatchTime&& stamp,Present&& present){
        std::shared_lock epoch(lifetime_);
        std::lock_guard render(render_);
        std::deque<Arrival> incoming;
        {
            std::lock_guard lock(mutex_);
            if(!Active(ticket,place,look))return false;
            incoming.swap(inbound_);
        }
        // The single LAN receive worker appends in recvfrom order. Two packets
        // may have identical clocks; the original insertion order breaks ties.
        for(auto& item:incoming){
            const auto& f=item.frame;
            const double arrival=stamp(item.atMs);
            if(item.kind==Kind::Animation){
                decode(f.seq,Span(f.commands),arrival);
                continue;
            }
            if(renderedState_&&(remote_.ownerAlive!=f.ownerAlive||remote_.lifeStartSeq!=f.lifeStartSeq)){
                // The sender repeats this interval's first sequence on every state:
                // a lost death packet or a whole drained burst still fences the old motion.
                tw_movement::peer.EndLocatorHistory();
                stampCount_=stampNext_=0;
            }
            auto continuity=remote_.continuity,teleports=remote_.teleports;
            auto lastBreak=remote_.lastBreak,lastTeleport=remote_.lastTeleport;
            decltype(tw_movement::peer)::StateEvidence movement{};
            if(f.ownerAlive){
                if(!tw_movement::peer.State(f.seq,f.locator,f.spineValid?&f.spine:nullptr,arrival,&movement))continue;
                if(renderedState_&&tw_movement::detail::Step(f.seq,remote_.seq)<=-1024)stampCount_=stampNext_=0;
                stamps_[stampNext_]={f.seq,f.sourceUs,f.head,f.flags,f.weapon,f.details,f.at,f.spine};
                stampNext_=(stampNext_+1)%stamps_.size();
                stampCount_=(std::min)(stampCount_+1,stamps_.size());
            }
            if(!movement.predecessor||!renderedState_||!f.ownerAlive||f.cachedLocator||f.owner.stream!=remote_.owner.stream||
               f.lifeStartSeq!=remote_.lifeStartSeq||f.at<remote_.received||f.at-remote_.received>native_join::ReplicaReportMs){
                ++continuity;lastBreak=f.at;
            }
            if(movement.teleported){++teleports;lastTeleport=f.at;}
            remote_={f.owner,f.flags,f.seq,f.sourceUs,f.at,f.weapon,f.ownerAlive,f.lifeStartSeq};remote_.details=f.details;remote_.ownerLocator=f.locator;remote_.cachedLocator=f.cachedLocator;
            remote_.continuity=continuity;remote_.teleports=teleports;remote_.lastBreak=lastBreak;remote_.lastTeleport=lastTeleport;
            remote_.collisionShape=f.collisionShape;remote_.collisionEpoch=f.collisionEpoch;
            remote_.spawnEpoch=f.spawnEpoch;
            remote_.traversal=f.traversal;remote_.traversalEpoch=f.traversalEpoch;
            renderedState_=true;
        }
        return present();
    }
public:
    bool SpawnCurrent(std::uint64_t epoch)const{return epoch&&epoch==spawnEpoch_.load();}
    // The receiver revokes old physical samples before the game thread drains a
    // withdrawal. An ordinary packet in the same life can arrive during a sweep.
    bool CollisionCurrent(std::uint64_t epoch)const{
        return epoch&&collisionPeer.load(std::memory_order_acquire)&&epoch==collisionEpoch_.load(std::memory_order_acquire);
    }
    // Called on the host movement and encounter callbacks. A busy receiver yields no proof.
    std::optional<placement_clock::Match> PlacementCopy(std::uint64_t ticket,Place place,std::uint64_t look,
            std::uint64_t lease,double now,const Locator& copy,bool compare){
        std::unique_lock lock(mutex_,std::try_to_lock);
        if(!lock||!Active(ticket,place,look))return {};
        placementSamples_.Observe(lease,now,copy);
        return compare?placementSamples_.At(lease,now,measuredTransitMs.load(std::memory_order_relaxed)):std::nullopt;
    }
    std::optional<placement_clock::Match> FinisherDraw(std::uint64_t ticket,Place place,std::uint64_t look,
            std::uint64_t action,double now,const Locator& drawn){
        std::unique_lock lock(mutex_,std::try_to_lock);
        if(!lock||!Active(ticket,place,look))return {};
        finisherDraws_.Observe(action,now,drawn);
        return finisherDraws_.At(action,now,measuredTransitMs.load(std::memory_order_relaxed));
    }
    std::atomic<double> measuredTransitMs{};
    std::atomic<bool> collisionPeer{},collisionShapePeer{},traversalPeer{};
    std::atomic<std::uint64_t> traversalEpoch{1};
    bool PlacementSampleCurrent(std::uint64_t ticket,Place place,std::uint64_t look,std::uint64_t lease,std::uint64_t sourceUs){
        std::unique_lock lock(mutex_,std::try_to_lock);
        return lock&&Active(ticket,place,look)&&placementSamples_.Contains(lease,sourceUs);
    }
    std::uint64_t FootMotionWitness(std::uint64_t ticket,Place place,std::uint64_t look,std::uint64_t now){
        std::unique_lock lock(mutex_,std::try_to_lock);
        return lock&&ticket&&ticket_==ticket&&owner_.place==place&&owner_.look==look&&owner_.stream?footMotion_.Witness(now):0;
    }
    std::atomic<std::uint64_t> submitted{},stateSent{},commandsSent{},stateReceived{},commandsReceived{},dropped{};
    std::atomic<double> oneWayMs{60.};
    void Bind(std::uint64_t ticket,Place place,std::uint64_t remoteLook){
        std::unique_lock epoch(lifetime_);
        std::lock_guard lock(mutex_);
        if(ticket&&lastTicket_&&ticket!=lastTicket_){
            lastRemote_=highest_=cutoff_=0;haveHighest_=cut_=false;
        }else{cutoff_=highest_;cut_=haveHighest_;}
        if(ticket)lastTicket_=ticket;
        ticket_=ticket;place_=place;remoteLook_=remoteLook;
        ++generation_;if(!generation_)++generation_;
        outbound_.clear();sentLifeKnown_=false;ClearReceiver();
    }
    void Disconnect(){
        std::unique_lock epoch(lifetime_);
        std::lock_guard lock(mutex_);
        ticket_=lastTicket_=0;collisionPeer.store(false,std::memory_order_release);collisionShapePeer=false;traversalPeer=false;place_={};remoteLook_=0;lastRemote_=highest_=cutoff_=0;haveHighest_=cut_=false;
        outbound_.clear();sentLifeKnown_=false;ClearReceiver();oneWayMs=60.;
    }
    bool Begin(Frame& f,std::uint64_t ticket,Place place,std::uint64_t look){
        std::lock_guard lock(mutex_);
        if(!ticket||ticket_!=ticket||place_!=place||!look)return false;
        f.ticket=ticket;f.owner={place,look,generation_};f.seq=++sequence_;return true;
    }
    void Publish(Frame f){
        {
            std::lock_guard lock(mutex_);
            if(ticket_!=f.ticket||generation_!=f.owner.stream)return;
            if(!sentLifeKnown_||f.ownerAlive!=sentAlive_){
                sentLifeKnown_=true;sentAlive_=f.ownerAlive;sentLifeStart_=f.seq;
            }
            f.lifeStartSeq=sentLifeStart_;
            if(outbound_.size()==64){outbound_.pop_front();++dropped;}
            outbound_.push_back(std::move(f));++submitted;
        }
        if(const auto event=Published())SetEvent(event);
    }
    std::deque<Frame> Take(){
        std::lock_guard lock(mutex_);std::deque<Frame> batch;batch.swap(outbound_);return batch;
    }
    bool Receive(const Header& h,Span payload,std::uint64_t ticket,std::uint64_t now,double arrival){
        if(!std::isfinite(arrival))return false;
        Arrival incoming{};
        incoming.kind=h.kind;incoming.atMs=arrival;
        auto& frame=incoming.frame;
        frame.owner=h.owner;frame.seq=h.seq;frame.at=now;frame.sourceUs=h.sourceUs;frame.cachedLocator=h.cachedLocator;
        frame.collisionShape=h.collisionShape;frame.traversal=h.traversal;
        if(h.kind==Kind::State){
            auto trace=partner_input::enabled?partner_input::Current():partner_input::Context{};
            const auto& id=trace.life;
            if(id.ticket!=ticket||id.look!=h.owner.look||id.node!=h.owner.place.node||id.sub!=h.owner.place.sub||
               id.run!=h.owner.place.start)trace={};
            trace.seq=h.seq;
            Span core,inventory;
            if(trace.life.actor&&StateParts(payload,core,inventory)){
                trace=partner_input::WireLife(trace,h.owner.stream,static_cast<unsigned>(native_join::Get(core.data()+LifeStartOffset,4)),h.seq);
                using enum partner_input::Stage;
                partner_input::Observe(trace,WireRoot,core.data(),7);
                if(core[SpineValidOffset])partner_input::Observe(trace,WireSpine,core.data()+SpineOffset,20);
                if(core.size()>=StateBytes+HeadBytes)partner_input::Observe(trace,WireHead,core.data()+StateBytes+8,8);
                if(inventory.size()>=3+backpack_track::WireBytes&&(inventory[0]&128))
                    partner_input::Observe(trace,WireTrack,inventory.data()+7,8);
            }
            const bool decoded=Decode(payload,frame);
            if(decoded){
                using enum partner_input::Stage;
                static_assert(sizeof(frame.locator)==7*sizeof(float));
                partner_input::Observe(trace,DecodedRoot,&frame.locator,7);
                if(frame.spineValid)partner_input::Observe(trace,DecodedSpine,frame.spine.data(),20);
                if(frame.head.skeleton)partner_input::Observe(trace,DecodedHead,frame.head.rotation.data(),12);
                const auto& track=frame.details.inventory.track;
                if(track.enabled){
                    partner_input::Observe(trace,DecodedTrack,track.relative.data(),3);
                    partner_input::Observe(trace,DecodedTrack,track.world.data(),3,1);
                    partner_input::Observe(trace,DecodedTrack,&track.height,1,2);
                    partner_input::Observe(trace,DecodedTrack,&track.seconds,1,3);
                }
            }
            if(!decoded)return false;
        }else if(h.kind==Kind::Animation){
            if(!CommandsValid(payload))return false;
            if(partner_input::enabled){
                auto c=partner_input::Current();const auto& id=c.life;
                if(id.ticket==ticket&&id.look==h.owner.look&&id.node==h.owner.place.node&&id.sub==h.owner.place.sub&&id.run==h.owner.place.start){
                    c.seq=h.seq;partner_input::PacketBefore(c,payload.data(),payload.size());
                }
            }
            frame.commands.assign(payload.begin(),payload.end());
        }else return false;
        {
            std::shared_lock epoch(lifetime_);
            std::lock_guard lock(mutex_);
            if(!Matches(h,ticket))return false;
            if(owner_==h.owner)return Queue(std::move(incoming));
        }
        std::unique_lock epoch(lifetime_);
        std::lock_guard lock(mutex_);
        if(!Matches(h,ticket))return false;
        if(owner_!=h.owner){
            if(lastRemote_&&h.owner.stream!=lastRemote_&&tw_movement::detail::Step(h.owner.stream,lastRemote_)<=0)return false;
            if(lastRemote_==h.owner.stream&&cut_&&tw_movement::detail::Step(h.seq,cutoff_)<=0)return false;
            if(lastRemote_!=h.owner.stream){cut_=haveHighest_=false;}
            ClearReceiver();owner_=h.owner;lastRemote_=h.owner.stream;
        }
        return Queue(std::move(incoming));
    }
    template<class DecodeCommands>
    bool DrawWith(std::uint64_t ticket,Place place,std::uint64_t look,double nowMs,double deltaMs,Remote& latest,
                  tw_movement::Display& shown,DecodeCommands&& decode){
        // A trace supplies original NetTick dispatch times for deterministic replay.
        return Service(ticket,place,look,decode,[](double recorded){return recorded;},
                       [&]{return PresentRemote(nowMs,deltaMs,latest,shown);});
    }
    bool DrawPrepared(std::uint64_t ticket,Place place,std::uint64_t look,double nowMs,double deltaMs,Remote& latest,
                      tw_movement::Display& shown,bool ownerLocator=false){
        std::shared_lock epoch(lifetime_);
        std::lock_guard render(render_);
        {
            std::lock_guard lock(mutex_);
            if(!Active(ticket,place,look))return false;
        }
        const bool drawn=PresentRemote(nowMs,deltaMs,latest,shown);
        if(!ownerLocator)return drawn;
        if(!renderedState_||!remote_.ownerAlive||remote_.cachedLocator||!remote_.seq)return false;
        // Animation keeps its buffered command clock. The raw world root has the
        // identity and timestamp of the most recently received physical frame.
        shown.locator=remote_.ownerLocator;shown.locatorValid=true;shown.sourceSeq=shown.upperSeq=remote_.seq;
        shown.fraction=0;shown.buffered=false;shown.sourceInterpolated=true;latest.sourceUs=remote_.sourceUs;
        latest.lowerReceived=latest.upperReceived=remote_.received;
        return true;
    }
    template<class DecodeCommands,class DispatchTime>
    bool PumpWith(std::uint64_t ticket,Place place,std::uint64_t look,DecodeCommands&& decode,DispatchTime&& stamp,Remote* latest=nullptr){
        return Service(ticket,place,look,decode,stamp,[&]{
            if(latest&&renderedState_)*latest=remote_;
            return renderedState_;
        });
    }
    bool Pump(std::uint64_t ticket,Place place,std::uint64_t look,std::uintptr_t actor,Remote* latest=nullptr){
        // In Twelve Weeks the receive pump is on the game frame. ns_on_state
        // and ns_on_anim each take QPC when that particular packet is dispatched.
        return PumpWith(ticket,place,look,[actor](auto seq,Span data,double arrival){
            return r97_players::IngestFrame(actor,seq,data,arrival);
        },[](double){return tw_movement::NowMs();},latest);
    }
    bool Draw(std::uint64_t ticket,Place place,std::uint64_t look,double nowMs,double deltaMs,Remote& latest,
              tw_movement::Display& shown,std::uintptr_t actor=0){
        Pump(ticket,place,look,actor);
        return DrawPrepared(ticket,place,look,(std::max)(nowMs,tw_movement::NowMs()),deltaMs,latest,shown);
    }
};
inline Channel frames;
class PingClock {
    double sent_{},rtt_{};
    bool pending_{};
    bool peerHead_{},peerDetails_{},peerInventory_{},peerLegs_{},peerBagTrack_{};
    std::atomic<unsigned> measuredOneWay_{};
public:
    bool HeadSupported()const{return peerHead_;}
    bool DetailsSupported()const{return peerDetails_;}
    bool InventorySupported()const{return peerInventory_;}
    bool InventoryLegsSupported()const{return peerLegs_;}
    bool BagTrackSupported()const{return peerBagTrack_;}
    void ObserveHeader(const Header& h){
        if(h.kind==Kind::TraversalHello&&h.seq==1)frames.traversalPeer=true;
        if((h.kind==Kind::Ping||h.kind==Kind::Pong)&&h.owner.stream==HeadVersion){
            peerHead_=true;peerDetails_=h.owner.look==partner_hideout::Capability;
            peerInventory_=peerDetails_&&h.owner.place.node==partner_hideout::InventoryCapability;
            peerLegs_=peerInventory_&&h.owner.place.start==partner_hideout::LegCapability;
            peerBagTrack_=peerInventory_&&h.sourceUs==backpack_track::Capability;
            frames.collisionPeer.store(h.owner.place.sub==PartnerCollisionCapability,std::memory_order_release);
            frames.collisionShapePeer.store(h.owner.place.sub==PartnerCollisionCapability&&h.seq==CollisionShapeVersion,std::memory_order_release);
        }
    }
    unsigned MeasuredOneWay() const{return measuredOneWay_.load(std::memory_order_relaxed);}
    void Reset(){sent_=rtt_=0.;pending_=peerHead_=peerDetails_=peerInventory_=peerLegs_=peerBagTrack_=false;frames.oneWayMs=60.;frames.measuredTransitMs=0.;stage_priority::measuredTransitMs=0.;frames.collisionPeer.store(false,std::memory_order_release);frames.collisionShapePeer=false;frames.traversalPeer=false;++frames.traversalEpoch;measuredOneWay_=0;}
    bool Due(double now){if(sent_&&now-sent_<2000.)return false;sent_=now;pending_=true;return true;}
    bool Pong(double echo,double now){
        const auto sample=now-echo;
        if(!pending_||echo!=sent_||!(sample>0.&&sample<3000.))return false;
        pending_=false;rtt_=rtt_?rtt_*.75+sample*.25:sample;frames.oneWayMs=rtt_*.5;
        frames.measuredTransitMs=rtt_*.5;stage_priority::measuredTransitMs=rtt_*.5;
        measuredOneWay_=std::max(1u,static_cast<unsigned>(rtt_*.5+.5));return true;
    }
};
}
