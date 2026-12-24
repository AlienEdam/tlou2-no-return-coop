#pragma once
#include "standalone_version.hpp"
#include "../../melee_trace.hpp"
#include "body.hpp"
#include "../../equipment_state.hpp"
#include "../../equipment_carry.hpp"
#include "../../equipment_inventory.hpp"
#include "../../partner_flashlight.hpp"
#include "../../partner_bench.hpp"
#include "../combined/join_handshake.hpp"

namespace native_join {
// Leave the low two mode bits, path flags and practice bit independent.
constexpr std::uint32_t ReleaseBuild(std::string_view build){
    std::uint32_t n{};
    for(char c:build.substr(build.find_last_of('r')+1)){
        if(c<'0'||c>'9')break;
        n=n*10+unsigned(c-'0');
    }
    return 0x4e000000u|((n&0x3fffu)<<2)|((n>>14)<<19);
}
inline constexpr std::uint32_t HandshakeBuild=ReleaseBuild(NR_STANDALONE_BUILD);
inline std::atomic<bool> practiceProfile{};
inline std::uint32_t ActiveHandshakeBuild(){return HandshakeBuild^(practiceProfile.load()?0x80000000u:0u);}
inline constexpr std::uint64_t HeartbeatMs=50,PeerTimeoutMs=5000;
inline constexpr std::uint32_t UnknownElapsed=UINT32_MAX;
inline constexpr std::uint64_t ReplicaReportMs=350;
enum class ControlKind : std::uint8_t { State=1, Leave=2, LeaveAck=3, CancelArrival=4 };
enum class Hub : std::uint8_t { Unknown, Theater, Aquarium };
constexpr std::uint64_t HubNode=0x79188f61df79a70aULL,TheaterTask=0x8b579f47592e5421ULL,AquariumTask=0x453772acdc7e118fULL;
constexpr Hub IdentifyHub(std::uint64_t node,std::uint64_t sub){
    if(node!=HubNode)return Hub::Unknown;
    return sub==TheaterTask?Hub::Theater:sub==AquariumTask?Hub::Aquarium:Hub::Unknown;
}
constexpr std::uint64_t HostTask(Hub host,std::uint64_t node,std::uint64_t sub){
    if(IdentifyHub(node,sub)==Hub::Unknown)return sub;
    return host==Hub::Theater?TheaterTask:host==Hub::Aquarium?AquariumTask:sub;
}
inline constexpr unsigned PresencePayloadSize=152,PresenceWireSize=PresencePayloadSize+32;
struct PresenceScope {
    Scene scene{};Place place{};std::uint64_t look{},incarnation{},rules{};std::uint32_t character{};
    join_flow::Bytes32 board{};bool boardKnown{};
    bool operator==(const PresenceScope&)const=default;
};
struct Presence {
    Hub hub=Hub::Unknown;
    Scene scene=Scene::Menu;
    bool client{},canJoin{},spawned{},boardKnown{};
    std::uint64_t look{},rules{},fxIncarnation{};
    std::uint32_t character{},mode{},readyStart{};
    join_flow::Bytes32 board{};
    Place place{};
    Body body{};
    bool bodyReady{};
    std::uint32_t replicaReadyStart{},partnerSeenStart{},clockStart{},entryElapsedMs=UnknownElapsed;
    std::uint64_t replicaReadyAt{}; // Local render confirmation; only its signed start is sent.
    standalone::equipment::Held held{};
    std::uint64_t heldAt{}; // Sender's local sample time, never sent as a peer clock.
    std::uint16_t heldAge{}; // Age at signing, combined with the receiver's independent clock.
    standalone::equipment::Carry carry{};
    std::uint64_t carryAt{},carryUntil{};
    standalone::equipment::Inventory inventory{};
    std::uint64_t inventoryAt{},inventoryUntil{};
    standalone::partner_flashlight::State flashlight{};
    std::uint64_t flashlightAt{},flashlightUntil{};
    standalone::bench::Sample bench{}; // sample time locally, expiry on the peer
    PresenceScope benchScope{}; // captured locally, never serialized
    std::uint64_t benchSession{};
    PresenceScope Context()const{
        if(!bodyReady||!ValidBody(body)||!look||!SamePlace(scene,place,scene,place))return {};
        return {scene,place,look,fxIncarnation,rules,character,board,boardKnown};
    }
    void CaptureBench(standalone::bench::Sample sample){
        bench=sample;benchScope=sample.at?Context():PresenceScope{};
    }
};
struct ControlMessage {
    ControlKind kind=ControlKind::State;std::uint64_t sequence{};Presence presence;
    bool Leaving()const{return kind==ControlKind::Leave||kind==ControlKind::CancelArrival;}
};
inline bool WaitingForLevel(const Presence& local,const Presence& peer,std::uint32_t pendingStart){
    if(local.scene==Scene::Loading||peer.scene==Scene::Loading)return true;
    // A stalled loader's last packet can still describe the hideout. Both PCs
    // explicitly confirmed this departure before the engine began streaming.
    return pendingStart&&local.readyStart==pendingStart&&peer.readyStart==pendingStart;
}
// Gameplay still uses Fresh() while the control session waits for recovery.
inline std::uint64_t DisconnectTimeout(bool joined,const Presence& local,const Presence& peer,std::uint32_t pendingStart){
    if(joined&&(WaitingForLevel(local,peer,pendingStart)||
       (local.scene==Scene::Encounter&&peer.scene==Scene::Encounter)))return 90000;
    return PeerTimeoutMs;
}
inline void Put(std::uint8_t* out,std::uint64_t value,unsigned bytes) {for(unsigned i=0;i<bytes;++i)out[i]=static_cast<std::uint8_t>(value>>(8*i));}
inline std::uint64_t Get(const std::uint8_t* in,unsigned bytes) {std::uint64_t v=0;for(unsigned i=0;i<bytes;++i)v|=static_cast<std::uint64_t>(in[i])<<(8*i);return v;}
// A nonce-scoped availability hint. This never creates keys, pairs a session or
// authorizes an actor; the authenticated handshake still follows character choice.
struct Availability {bool reply{},available{};std::uint32_t build{};std::uint64_t nonce{};};
inline join_flow::Datagram ProbeWire(Availability p) {
    join_flow::Datagram out(32,0);std::memcpy(out.data(),"NJA2",4);out[4]=p.reply?2:1;out[5]=p.available?1:0;
    Put(out.data()+8,p.build,4);Put(out.data()+16,p.nonce,8);return out;
}
inline bool ReadProbe(join_flow::Span wire,Availability& p) {
    if(wire.size()!=32||std::memcmp(wire.data(),"NJA2",4)||wire[4]<1||wire[4]>2||wire[5]>1||wire[6]||wire[7])return false;
    for(unsigned i=12;i<16;++i)if(wire[i])return false;
    for(unsigned i=24;i<32;++i)if(wire[i])return false;
    p={wire[4]==2,wire[5]!=0,static_cast<std::uint32_t>(Get(wire.data()+8,4)),Get(wire.data()+16,8)};
    return p.nonce&&(!p.available||p.reply);
}
#include "inventory_control.inl"
#include "flashlight_control.inl"
#include "bench_control.inl"
class Control {
    InventoryControl inventory_{};
    FlashlightControl flashlight_{};
    BenchControl bench_{};
    std::uint64_t benchSession_{};
    join_flow::Bytes32 key_{};
    std::uint64_t sent_{},received_{},seenAt_{};
    bool client_{},active_{},arrivalReturn_{};
    Presence peer_{};
    struct CarryPage {
        standalone::equipment::Carry layout{};
        Scene scene{};Place place{};
        std::uint64_t sequence{},look{},hand{},until{};
    } wearable_{};
    standalone::equipment::Carry lastSentCarry_{};
    std::uint64_t carrySentAt_{},lastSentCarryHand_{};
    void LinkCarry(std::uint64_t now){
        peer_.carry={};peer_.carryUntil=0;
        if(!wearable_.sequence||wearable_.sequence>received_||now>=wearable_.until||!peer_.held.valid||
           wearable_.look!=peer_.look||wearable_.scene!=peer_.scene||wearable_.place!=peer_.place||
           wearable_.hand!=peer_.held.id)return;
        peer_.carry=wearable_.layout;peer_.carryUntil=wearable_.until;
    }
public:
    void Start(const join_flow::Bytes32& key,bool client,bool arrivalReturn=false) {
        Clear();key_=key;client_=client;arrivalReturn_=arrivalReturn;active_=true;++benchSession_;
    }
    std::uint64_t BenchSession()const{return benchSession_;}
    void Clear() {SecureZeroMemory(key_.data(),key_.size());sent_=received_=seenAt_=0;active_=arrivalReturn_=false;peer_={};
        inventory_={};flashlight_={};bench_={};wearable_={};lastSentCarry_={};carrySentAt_=lastSentCarryHand_=0;}
    ~Control() {Clear();}
    bool Active()const{return active_;}
    bool Fresh(std::uint64_t now)const{return received_&&now>=seenAt_&&now-seenAt_<PeerTimeoutMs;}
    std::uint64_t SeenAt()const{return seenAt_;}
    const Presence& Peer()const{return peer_;}
    void BenchLamps(bool supported){bench_.Lamps(supported);}
    join_flow::Datagram EncodeBench(const Presence& p,std::uint64_t now){
        return active_&&p.benchSession==benchSession_?bench_.Encode(p,sent_,now,client_,key_):join_flow::Datagram{};
    }
    bool ReceiveBench(join_flow::Span wire,std::uint64_t now){
        return active_&&bench_.Receive(wire,now,client_,key_,peer_);
    }
    join_flow::Datagram EncodeFlashlight(const Presence& p,std::uint64_t now){
        return active_?flashlight_.Encode(p,now,client_,key_):join_flow::Datagram{};
    }
    join_flow::Datagram EncodeFlashlightOrigin(const Presence& p,std::uint64_t now){
        return active_?flashlight_.EncodeOrigin(p,now,client_,key_):join_flow::Datagram{};
    }
    bool ReceiveFlashlight(join_flow::Span wire,std::uint64_t now){
        return active_&&flashlight_.Receive(wire,now,client_,key_,peer_);
    }
    join_flow::Datagram EncodeInventory(const Presence& p,std::uint64_t now){
        return active_?inventory_.Encode(p,now,client_,key_):join_flow::Datagram{};
    }
    bool ReceiveInventory(join_flow::Span wire,std::uint64_t now){
        return active_&&inventory_.Receive(wire,now,client_,key_,peer_);
    }
    join_flow::Datagram EncodeCarry(const Presence& p,std::uint64_t now){
        using namespace standalone::equipment;
        if(!active_||!sent_||!p.look||!p.bodyReady||!p.held.Known()||!standalone::equipment::Fresh(p.carryAt,now)||
           !standalone::equipment::Fresh(p.heldAt,now)||!SamePlace(p.scene,p.place,p.scene,p.place)||!p.carry.Sane())return {};
        if(carrySentAt_&&now>=carrySentAt_&&now-carrySentAt_<125&&
           lastSentCarry_==p.carry&&lastSentCarryHand_==p.held.id)return {};
        const auto size=88u+16u*p.carry.count;
        join_flow::Datagram out(size+32,0);
        auto* b=out.data();std::memcpy(b,"NRG1",4);b[4]=1;b[5]=client_;b[6]=p.carry.slotMask;b[7]=p.carry.count;
        Put(b+8,sent_,8);Put(b+16,p.look,8);Put(b+24,p.place.node,8);Put(b+32,p.place.sub,8);
        Put(b+40,p.place.start,4);Put(b+44,now-p.carryAt,2);b[46]=static_cast<std::uint8_t>(p.scene);
        Put(b+48,p.held.id,8);
        for(unsigned i=0;i<HolsterSlots;++i)Put(b+56+i*8,p.carry.holsters[i],8);
        for(unsigned i=0;i<p.carry.count;++i){
            Put(b+88+i*16,p.carry.worn[i].weapon,8);Put(b+96+i*16,p.carry.worn[i].socket,8);
        }
        const auto mac=join_flow::Sha(key_,{join_flow::Text("standalone-owner-worn-gear-r256"),{b,size}});
        std::copy(mac.begin(),mac.end(),out.begin()+size);lastSentCarry_=p.carry;
        carrySentAt_=now;lastSentCarryHand_=p.held.id;return out;
    }
    bool ReceiveCarry(join_flow::Span wire,std::uint64_t now){
        using namespace standalone::equipment;
        if(!active_||wire.size()<120||std::memcmp(wire.data(),"NRG1",4)||wire[4]!=1||
           wire[5]>1||wire[5]==static_cast<unsigned>(client_)||wire[47]||
           wire[7]>CarryLimit||wire.size()!=120u+16u*wire[7])return false;
        const auto size=wire.size()-32;
        join_flow::Bytes32 tag{};std::copy_n(wire.data()+size,32,tag.begin());
        if(!join_flow::Same(tag,join_flow::Sha(key_,{join_flow::Text("standalone-owner-worn-gear-r256"),wire.first(size)})))return false;
        const auto* b=wire.data();
        CarryPage page;
        page.sequence=Get(b+8,8);page.look=Get(b+16,8);page.place={Get(b+24,8),Get(b+32,8),static_cast<std::uint32_t>(Get(b+40,4))};
        page.scene=static_cast<Scene>(b[46]);page.hand=Get(b+48,8);
        const auto age=Get(b+44,2);
        if(!page.sequence||page.sequence<=wearable_.sequence||!page.look||age>=FreshMs||
           !Held{true,page.hand}.Known()||!SamePlace(page.scene,page.place,page.scene,page.place))return false;
        page.until=now+(FreshMs-age);page.layout.valid=true;page.layout.slotMask=b[6];page.layout.count=b[7];
        for(unsigned i=0;i<HolsterSlots;++i)page.layout.holsters[i]=Get(b+56+8*i,8);
        for(unsigned i=0;i<page.layout.count;++i)page.layout.worn[i]={Get(b+88+16*i,8),Get(b+96+16*i,8)};
        if(!page.layout.Sane())return false;
        wearable_=page;LinkCarry(now);return true;
    }
    join_flow::Bytes32 BoardMac(join_flow::Span bytes) const {
        return join_flow::Sha(key_,{join_flow::Text("standalone-no-return-board-r14"),bytes});
    }
    join_flow::Datagram Encode(ControlKind kind,Presence p,std::uint64_t now=GetTickCount64()) {
        if(!active_)return {};
        if(kind==ControlKind::CancelArrival&&(!client_||!arrivalReturn_))return {};
        p.client=client_;
        join_flow::Datagram out(PresenceWireSize,0);
        std::memcpy(out.data(),"NR14",4);out[4]=1;out[5]=static_cast<std::uint8_t>(kind);
        Put(out.data()+8,++sent_,8);out[16]=client_?1:0;out[17]=static_cast<std::uint8_t>(p.scene);
        out[18]=static_cast<std::uint8_t>((p.canJoin?1:0)|(p.spawned?2:0)|(p.boardKnown?4:0));
        Put(out.data()+24,p.look,8);Put(out.data()+32,p.character,4);Put(out.data()+36,p.mode,4);Put(out.data()+40,p.rules,8);
        out[19]=static_cast<std::uint8_t>(p.hub);
        Put(out.data()+20,p.place.start,4);
        Put(out.data()+48,p.place.node,8); Put(out.data()+56,p.place.sub,8);
        std::copy(p.board.begin(),p.board.end(),out.begin()+64);
        if(p.bodyReady && ValidBody(p.body)) {
            out[18]|=8;
            for(unsigned i=0;i<8;++i) Put(out.data()+96+4*i,std::bit_cast<std::uint32_t>(p.body.v[i]),4);
        }
        Put(out.data()+128,p.readyStart,4);
        const bool encounter=p.scene==Scene::Encounter&&p.place.start&&p.place.node&&p.place.sub;
        if(encounter&&p.replicaReadyStart==p.place.start&&p.spawned&&(out[18]&8u)){
            out[18]|=16;
            if(p.partnerSeenStart==p.place.start)out[18]|=32;
        }
        Put(out.data()+132,encounter&&p.clockStart==p.place.start?p.entryElapsedMs:UnknownElapsed,4);
        if(kind==ControlKind::State&&p.look&&(out[18]&8u)&&SamePlace(p.scene,p.place,p.scene,p.place)&&
           p.held.Known()&&standalone::equipment::Fresh(p.heldAt,now)){
            out[18]|=64u;Put(out.data()+6,now-p.heldAt,2);Put(out.data()+136,p.held.id,8);
        }
        if(kind==ControlKind::State&&p.look&&(out[18]&8u)&&SamePlace(p.scene,p.place,p.scene,p.place))
            Put(out.data()+144,p.fxIncarnation,8);
        const auto mac=join_flow::Sha(key_,{join_flow::Text("standalone-no-return-control-r14"),{out.data(),PresencePayloadSize}});
        std::copy(mac.begin(),mac.end(),out.begin()+PresencePayloadSize);
        flashlight_.SentState(p,sent_,kind==ControlKind::State);
        inventory_.SentState(p,sent_,kind==ControlKind::State);return out;
    }
    bool Receive(join_flow::Span wire,std::uint64_t now,ControlMessage& out,bool retired=false) {
        namespace mt=standalone::melee_trace;
        const auto reject=[&](unsigned reason){
            if(mt::memory.load()&&wire.size()>=4&&!std::memcmp(wire.data(),"NR14",4))
                mt::Control(reason==5?mt::ControlDuplicate:mt::ControlReject,static_cast<mt::H>(reason|(retired?256:0)),
                    wire.size()>=16?Get(wire.data()+8,8):0,seenAt_,wire.size());
            return false;
        };
        if(!active_||wire.size()!=PresenceWireSize||std::memcmp(wire.data(),"NR14",4)||wire[4]!=1||wire[5]<1)return reject(1);
        if(wire[5]>3&&(client_||!arrivalReturn_||wire[5]!=static_cast<unsigned>(ControlKind::CancelArrival)))return reject(1);
        if(wire[16]>1||wire[16]==static_cast<unsigned>(client_)||wire[17]>static_cast<unsigned>(Scene::Other)||(wire[18]&~127u))return reject(2);
        if(wire[19]>static_cast<unsigned>(Hub::Aquarium))return reject(3);
        join_flow::Bytes32 actual{};std::memcpy(actual.data(),wire.data()+PresencePayloadSize,32);
        if(!join_flow::Same(actual,join_flow::Sha(key_,{join_flow::Text("standalone-no-return-control-r14"),wire.first(PresencePayloadSize)})))return reject(4);
        const auto seq=Get(wire.data()+8,8);if(!seq||seq<=received_)return reject(5);
        Presence p;p.hub=static_cast<Hub>(wire[19]);p.client=wire[16]!=0;p.scene=static_cast<Scene>(wire[17]);p.canJoin=(wire[18]&1)!=0;p.spawned=(wire[18]&2)!=0;p.boardKnown=(wire[18]&4)!=0;
        p.look=Get(wire.data()+24,8);p.character=static_cast<std::uint32_t>(Get(wire.data()+32,4));p.mode=static_cast<std::uint32_t>(Get(wire.data()+36,4));p.rules=Get(wire.data()+40,8);
        p.place={Get(wire.data()+48,8),Get(wire.data()+56,8),static_cast<std::uint32_t>(Get(wire.data()+20,4))};
        p.bodyReady=(wire[18]&8u)!=0;
        p.fxIncarnation=Get(wire.data()+144,8);
        if(p.fxIncarnation&&(wire[5]!=static_cast<unsigned>(ControlKind::State)||!p.look||!p.bodyReady||
           !SamePlace(p.scene,p.place,p.scene,p.place)))return reject(6);
        p.held={(wire[18]&64u)!=0,Get(wire.data()+136,8)};
        p.heldAge=static_cast<std::uint16_t>(Get(wire.data()+6,2));
        if(p.held.valid){
            if(wire[5]!=static_cast<unsigned>(ControlKind::State)||!p.look||!p.bodyReady||
               !SamePlace(p.scene,p.place,p.scene,p.place)||!p.held.Known()||p.heldAge>standalone::equipment::FreshMs)return reject(7);
        }else if(p.held.id||p.heldAge)return reject(8);
        p.readyStart=static_cast<std::uint32_t>(Get(wire.data()+128,4));
        const bool encounter=p.scene==Scene::Encounter&&p.place.start&&p.place.node&&p.place.sub;
        if(wire[18]&16u){
            if(!encounter||!p.spawned||!p.bodyReady)return reject(9);
            p.replicaReadyStart=p.place.start;
        }
        if(wire[18]&32u){
            if(!p.replicaReadyStart)return reject(10);
            p.partnerSeenStart=p.place.start;
        }
        p.entryElapsedMs=static_cast<std::uint32_t>(Get(wire.data()+132,4));
        if(p.entryElapsedMs!=UnknownElapsed){
            if(!encounter)return reject(11);
            p.clockStart=p.place.start;
        }
        for(unsigned i=0;i<8;++i) p.body.v[i]=std::bit_cast<float>(static_cast<std::uint32_t>(Get(wire.data()+96+4*i,4)));
        if(p.character>11||p.mode>2||(p.bodyReady&&(!p.place.node||!p.place.sub||!ValidBody(p.body))))return reject(12);
        std::copy(wire.begin()+64,wire.begin()+96,p.board.begin());
        received_=seq;seenAt_=now;peer_=p;LinkCarry(now);
        bench_.Anchor(peer_,seq,now,wire[5]==static_cast<unsigned>(ControlKind::State));
        flashlight_.AcceptedState(peer_,seq,now,wire[5]==static_cast<unsigned>(ControlKind::State));
        inventory_.AcceptedState(peer_,seq,now,wire[5]==static_cast<unsigned>(ControlKind::State));
        out={static_cast<ControlKind>(wire[5]),seq,peer_};
        mt::Control(mt::ControlAccept,static_cast<mt::H>(wire[5]|(retired?256:0)),seq,seenAt_,mt::Pack(wire[17],wire[18]));return true;
    }
};
}
