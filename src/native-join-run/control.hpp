#pragma once
#include "body.hpp"
#include "../equipment_state.hpp"
#include "../world-sync/native-combined-candidate-v16/join_handshake.hpp"

namespace native_join {
inline constexpr std::uint32_t HandshakeBuild=0x3254464e; // Authenticated owner throw, impact pose and host burn authority.
inline std::atomic<bool> practiceProfile{};
inline std::uint32_t ActiveHandshakeBuild(){return HandshakeBuild^(practiceProfile.load()?0x80000000u:0u);}
inline constexpr std::uint64_t HeartbeatMs=50,PeerTimeoutMs=5000;
inline constexpr std::uint32_t UnknownElapsed=UINT32_MAX;
inline constexpr std::uint64_t ReplicaReportMs=350;
enum class ControlKind : std::uint8_t { State=1, Leave=2, LeaveAck=3 };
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
};
struct ControlMessage {ControlKind kind=ControlKind::State;std::uint64_t sequence{};Presence presence;};
inline bool WaitingForLevel(const Presence& local,const Presence& peer,std::uint32_t pendingStart){
    if(local.scene==Scene::Loading||peer.scene==Scene::Loading)return true;
    // A stalled loader's last packet can still describe the hideout. Both PCs
    // explicitly confirmed this departure before the engine began streaming.
    return pendingStart&&local.readyStart==pendingStart&&peer.readyStart==pendingStart;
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
class Control {
    join_flow::Bytes32 key_{};
    std::uint64_t sent_{},received_{},seenAt_{};
    bool client_{},active_{};
    Presence peer_{};
public:
    void Start(const join_flow::Bytes32& key,bool client) {Clear();key_=key;client_=client;active_=true;}
    void Clear() {SecureZeroMemory(key_.data(),key_.size());sent_=received_=seenAt_=0;active_=false;peer_={};}
    ~Control() {Clear();}
    bool Active()const{return active_;}
    bool Fresh(std::uint64_t now)const{return received_&&now>=seenAt_&&now-seenAt_<PeerTimeoutMs;}
    std::uint64_t SeenAt()const{return seenAt_;}
    const Presence& Peer()const{return peer_;}
    join_flow::Bytes32 BoardMac(join_flow::Span bytes) const {
        return join_flow::Sha(key_,{join_flow::Text("standalone-no-return-board-r14"),bytes});
    }
    join_flow::Datagram Encode(ControlKind kind,Presence p,std::uint64_t now=GetTickCount64()) {
        if(!active_)return {};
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
        std::copy(mac.begin(),mac.end(),out.begin()+PresencePayloadSize);return out;
    }
    bool Receive(join_flow::Span wire,std::uint64_t now,ControlMessage& out) {
        if(!active_||wire.size()!=PresenceWireSize||std::memcmp(wire.data(),"NR14",4)||wire[4]!=1||wire[5]<1||wire[5]>3)return false;
        if(wire[16]>1||wire[16]==static_cast<unsigned>(client_)||wire[17]>static_cast<unsigned>(Scene::Other)||(wire[18]&~127u))return false;
        if(wire[19]>static_cast<unsigned>(Hub::Aquarium))return false;
        join_flow::Bytes32 actual{};std::memcpy(actual.data(),wire.data()+PresencePayloadSize,32);
        if(!join_flow::Same(actual,join_flow::Sha(key_,{join_flow::Text("standalone-no-return-control-r14"),wire.first(PresencePayloadSize)})))return false;
        const auto seq=Get(wire.data()+8,8);if(!seq||seq<=received_)return false;
        Presence p;p.hub=static_cast<Hub>(wire[19]);p.client=wire[16]!=0;p.scene=static_cast<Scene>(wire[17]);p.canJoin=(wire[18]&1)!=0;p.spawned=(wire[18]&2)!=0;p.boardKnown=(wire[18]&4)!=0;
        p.look=Get(wire.data()+24,8);p.character=static_cast<std::uint32_t>(Get(wire.data()+32,4));p.mode=static_cast<std::uint32_t>(Get(wire.data()+36,4));p.rules=Get(wire.data()+40,8);
        p.place={Get(wire.data()+48,8),Get(wire.data()+56,8),static_cast<std::uint32_t>(Get(wire.data()+20,4))};
        p.bodyReady=(wire[18]&8u)!=0;
        p.fxIncarnation=Get(wire.data()+144,8);
        if(p.fxIncarnation&&(wire[5]!=static_cast<unsigned>(ControlKind::State)||!p.look||!p.bodyReady||
           !SamePlace(p.scene,p.place,p.scene,p.place)))return false;
        p.held={(wire[18]&64u)!=0,Get(wire.data()+136,8)};
        p.heldAge=static_cast<std::uint16_t>(Get(wire.data()+6,2));
        if(p.held.valid){
            if(wire[5]!=static_cast<unsigned>(ControlKind::State)||!p.look||!p.bodyReady||
               !SamePlace(p.scene,p.place,p.scene,p.place)||!p.held.Known()||p.heldAge>standalone::equipment::FreshMs)return false;
        }else if(p.held.id||p.heldAge)return false;
        p.readyStart=static_cast<std::uint32_t>(Get(wire.data()+128,4));
        const bool encounter=p.scene==Scene::Encounter&&p.place.start&&p.place.node&&p.place.sub;
        if(wire[18]&16u){
            if(!encounter||!p.spawned||!p.bodyReady)return false;
            p.replicaReadyStart=p.place.start;
        }
        if(wire[18]&32u){
            if(!p.replicaReadyStart)return false;
            p.partnerSeenStart=p.place.start;
        }
        p.entryElapsedMs=static_cast<std::uint32_t>(Get(wire.data()+132,4));
        if(p.entryElapsedMs!=UnknownElapsed){
            if(!encounter)return false;
            p.clockStart=p.place.start;
        }
        for(unsigned i=0;i<8;++i) p.body.v[i]=std::bit_cast<float>(static_cast<std::uint32_t>(Get(wire.data()+96+4*i,4)));
        if(p.character>11||p.mode>2||(p.bodyReady&&(!p.place.node||!p.place.sub||!ValidBody(p.body))))return false;
        std::copy(wire.begin()+64,wire.begin()+96,p.board.begin());
        received_=seq;seenAt_=now;peer_=p;out={static_cast<ControlKind>(wire[5]),seq,p};return true;
    }
};
}
