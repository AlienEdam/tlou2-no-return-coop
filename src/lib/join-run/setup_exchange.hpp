#pragma once
#include "control.hpp"
#include "join_observation.hpp"
#include "session_code.hpp"

namespace native_join::setup {
// The build discriminator stays in the existing signed handshake transcript.
// A typed address is a separate, local-only capability, never a public fallback.
// The lobby exchanges messages the plain flow does not know, so the two never pair.
inline constexpr std::uint32_t LobbyBuild=0x00000400u;
inline std::uint32_t Build(bool typed){
    return ActiveHandshakeBuild()^(typed?0x00530302u:0x00530301u)^(lobby?LobbyBuild:0u);
}
inline constexpr Tick AddressMs=2200,RetryMs=250,BeatMs=125;
// All advertised destinations start in the same pump. Only a successful
// handshake can set the port that will later be used for gameplay.
// Joins through the invite servers can take nine seconds when one of them is down.
inline constexpr Tick RaceMs=15000;
struct Targets {
    Invite invite;
    Endpoint target{},verifiedPeer{};
    Tick until{},confirmBy{};
    bool direct{};
    void Begin(const Invite& value,Tick now){
        invite=value;
        target=value.outside.port?value.outside:value.inside;
        until=now+(value.observed.port||value.MenuExchange()?RaceMs:value.outside.port&&value.inside.port?2*AddressMs:AddressMs);
    }
    Endpoint Destination(unsigned path)const{
        if(path==3)return verifiedPeer;
        const auto e=path==1?invite.outside:invite.inside;
        return e.port?e.ControlEndpoint():Endpoint{};
    }
    bool Outside()const{return direct||(target.port&&target==invite.outside);}
};
struct Settings {
    std::uint32_t mode{};
    std::uint64_t rules{};
    Bytes32 board{};
    bool operator==(const Settings&)const=default;
    bool Matches(const Presence& p)const{
        return rules&&p.boardKnown&&mode==p.mode&&rules==p.rules&&board==p.board;
    }
};
// What a guest needs to start loading before the host's run exists.
struct Departure {
    Hub hub=Hub::Unknown;
    std::uint32_t mode{};
    std::array<std::int32_t,6> difficulty{}; // lobby_difficulty::Values order
    bool operator==(const Departure&)const=default;
    bool Valid()const{
        if((hub!=Hub::Theater&&hub!=Hub::Aquarium)||mode>1||difficulty[0]<0||difficulty[0]>6)return false;
        for(unsigned i=1;i<6;++i)if(difficulty[i]<0||difficulty[i]>5||(difficulty[0]!=6&&difficulty[i]!=difficulty[0]))return false;
        return true;
    }
    Settings Pack()const{
        Settings s;s.mode=mode;s.board[0]=static_cast<std::uint8_t>(hub);
        for(unsigned i=0;i<6;++i)s.board[i+1]=static_cast<std::uint8_t>(difficulty[i]);
        return s;
    }
    static Departure Unpack(const Settings& s){
        Departure d;d.hub=static_cast<Hub>(s.board[0]);d.mode=s.mode;
        for(unsigned i=0;i<6;++i)d.difficulty[i]=s.board[i+1];
        return d.Valid()&&d.Pack()==s?d:Departure{};
    }
};
enum class Kind : std::uint8_t { Here=1,Ready,Start,Ack,Cancel,Unsupported,Offer,Confirmed,ParallelLoad,ArrivalReturn,Go,Lobby };
// What one player shows in the lobby. The host has no ready button: it is ready
// once it has a character. Its two extra states tell the guest that it left the
// lobby for the run settings, and that the game has started loading.
struct Seat {
    std::uint32_t character=UINT32_MAX;
    std::uint64_t look{};
    bool ready{},starting{},launched{};
    bool operator==(const Seat&)const=default;
    bool Chosen()const{return character<=11;}
    std::uint32_t Flags()const{return (ready?1u:0u)|(starting?2u:0u)|(launched?4u:0u);}
    static bool Valid(std::uint32_t character,std::uint64_t look,std::uint32_t flags,bool guest){
        const bool chosen=character<=11;
        return (chosen||(character==UINT32_MAX&&!look&&!flags))&&flags<=(guest?1u:7u)&&
            (!(flags&4)||(flags&2))&&(!(flags&2)||(flags&1));
    }
};
struct Message {
    Kind kind=Kind::Here;
    bool guest{};
    Tick sequence{};
    std::uint32_t character=UINT32_MAX;
    std::uint64_t look{};
    Settings settings;
    bool Valid()const{
        if(!sequence)return false;
        switch(kind){
        case Kind::Go:
            return !guest&&character==UINT32_MAX&&!look&&Departure::Unpack(settings).Valid();
        case Kind::ParallelLoad:
            return guest&&character==UINT32_MAX&&!look&&settings==Settings{};
        case Kind::ArrivalReturn:
        case Kind::Confirmed:case Kind::Offer:
            return guest==(kind==Kind::Confirmed)&&character==UINT32_MAX&&!look&&settings==Settings{};
        case Kind::Here:case Kind::Cancel:case Kind::Unsupported:
            return (kind!=Kind::Unsupported||!guest)&&character==UINT32_MAX&&!look&&settings==Settings{};
        case Kind::Ready:return guest&&character<=11&&settings==Settings{};
        case Kind::Lobby:{
            Settings plain;plain.mode=settings.mode;
            return settings==plain&&Seat::Valid(character,look,settings.mode,guest);
        }
        case Kind::Start:case Kind::Ack:
            return guest==(kind==Kind::Ack)&&character<=11&&settings.mode<=1&&settings.rules;
        default:return false;
        }
    }
};
// Always resend a whole snapshot. Authentication covers the role, version,
// monotonically increasing counter and the exact rules and board being accepted.
inline constexpr std::size_t Payload=72;
inline auto Tag(const Bytes32& key,Span data){
    return join_flow::Sha(key,{join_flow::Text("no-return-setup-v2"),data});
}
inline Datagram Encode(const Bytes32& key,const Message& m){
    if(!m.Valid())return {};
    Datagram bytes(Payload+32);
    auto* p=bytes.data();std::memcpy(p,"NRJS",4);
    p[4]=2;p[5]=static_cast<std::uint8_t>(m.kind);p[6]=m.guest?1:0;
    Put(p+8,m.sequence,8);Put(p+16,m.character,4);Put(p+20,m.settings.mode,4);
    Put(p+24,m.look,8);Put(p+32,m.settings.rules,8);
    std::copy(m.settings.board.begin(),m.settings.board.end(),p+40);
    const auto tag=Tag(key,{p,Payload});
    std::copy(tag.begin(),tag.end(),p+Payload);
    return bytes;
}
inline bool Decode(const Bytes32& key,Span bytes,bool localGuest,Tick last,Message& m){
    if(bytes.size()!=Payload+32||std::memcmp(bytes.data(),"NRJS",4))return false;
    const auto* p=bytes.data();
    if(p[4]!=2||p[6]!=(localGuest?0:1)||p[7]||Get(p+8,8)<=last)return false;
    Bytes32 tag{};std::copy_n(p+Payload,32,tag.begin());
    if(!join_flow::Same(tag,Tag(key,bytes.first(Payload))))return false;
    m.kind=static_cast<Kind>(p[5]);m.guest=p[6]!=0;m.sequence=Get(p+8,8);
    m.character=static_cast<std::uint32_t>(Get(p+16,4));m.settings.mode=static_cast<std::uint32_t>(Get(p+20,4));
    m.look=Get(p+24,8);m.settings.rules=Get(p+32,8);
    std::copy_n(p+40,32,m.settings.board.begin());return m.Valid();
}
struct Exchange {
    bool guest{},verified{},ready{},started{},promoted{},finished{},parallelLoad{},arrivalReturn{},punched{};
    join_observation::Route route=join_observation::Control;
    Endpoint peer{};
    std::uint16_t port{};
    Bytes32 key{};
    Tick sent{},received{},seen{},next{};
    std::uint32_t character=UINT32_MAX;
    std::uint64_t look{};
    Settings settings;
    Departure departure; // The host's own start, or the one it sent to this guest.
    Message other;
    Seat mine,theirs; // Lobby only.
    bool Bound()const{return peer.port!=0;}
    void Bind(bool client,Endpoint from,std::uint16_t bridge,const Bytes32& session,Tick now){
        guest=client;peer=from;port=bridge;key=session;seen=now;
    }
    void Choose(std::uint32_t choice,std::uint64_t appearance){
        character=choice;look=appearance;ready=true;next=0;
    }
    Message Snapshot(Kind kind){
        Message m;m.sequence=++sent;m.guest=guest;m.kind=kind;
        if(kind==Kind::Go)m.settings=departure.Pack();
        if(kind==Kind::Lobby){
            m.character=mine.character;m.look=mine.look;m.settings.mode=mine.Flags();
        }
        if(kind==Kind::Ready||kind==Kind::Ack||kind==Kind::Start){
            m.character=character;m.look=look;
            if(kind!=Kind::Ready)m.settings=settings;
        }
        return m;
    }
    Kind Current()const{
        const auto waiting=lobby&&verified?Kind::Lobby:guest&&verified?Kind::Confirmed:Kind::Here;
        if(guest)return settings.rules?Kind::Ack:ready?Kind::Ready:waiting;
        return settings.rules?Kind::Start:waiting;
    }
    Failure Receive(Endpoint from,Span wire,Tick now,join_observation::SetupTraffic* traffic=nullptr){
        const auto drop=[&](const char* reason){
            join_observation::Drop(route,reason,from.ip,from.port);
            return Failure::None;
        };
        if(!Bound()||from!=peer||finished)return drop("drop_finished_or_source");
        Message m;
        if(!Decode(key,wire,guest,received,m))
            return drop(wire.size()!=Payload+32?"drop_setup_size":wire[4]!=2||wire[6]!=(guest?0:1)||wire[7]?
                        "drop_setup_header":Get(wire.data()+8,8)<=received?"drop_replay":"drop_setup_tag_or_body");
        if(traffic)++traffic->setupAuthenticated;
        // Older peers ignore these hints. Neither substitutes for the
        // following snapshot, advances readiness or refreshes the heartbeat.
        if(m.kind==Kind::ParallelLoad){parallelLoad=true;return Failure::None;}
        if(m.kind==Kind::Go){
            if(ready&&!settings.rules&&!departure.Valid())departure=Departure::Unpack(m.settings);
            return Failure::None;
        }
        if(m.kind==Kind::ArrivalReturn){
            if(!promoted)arrivalReturn=true; // Control already fixed its options at promotion.
            return Failure::None;
        }
        if(m.kind==Kind::Offer){
            if(!verified){received=m.sequence;seen=now;next=0;}
            return Failure::None;
        }
        if(m.kind==Kind::Lobby&&!lobby)return drop("drop_lobby");
        if(m.kind==Kind::Cancel)return Failure::SetupCancelled;
        if(m.kind==Kind::Unsupported)return Failure::UnsupportedRun;
        if(m.kind==Kind::Start){
            if(!ready||(settings.rules&&settings!=m.settings))return Failure::Incompatible;
            if(!settings.rules){settings=m.settings;next=0;}
        }
        if(m.kind==Kind::Ack&&(!settings.rules||settings!=m.settings||m.character!=other.character||m.look!=other.look))
            return Failure::Incompatible;
        if((other.kind==Kind::Ready||other.kind==Kind::Ack)&&(m.kind==Kind::Here||m.kind==Kind::Confirmed||m.kind==Kind::Lobby))return Failure::Incompatible;
        if(m.kind==Kind::Lobby)theirs={m.character,m.look,(m.settings.mode&1)!=0,(m.settings.mode&2)!=0,(m.settings.mode&4)!=0};
        else if(m.kind==Kind::Ready)theirs={m.character,m.look,true};
        received=m.sequence;seen=now;verified=true;other=m;
        return Failure::None;
    }
    bool Handoff()const{
        return verified&&!promoted&&settings.rules&&(guest?other.kind==Kind::Start:other.kind==Kind::Ack);
    }
    void Forget(){SecureZeroMemory(key.data(),key.size());*this={};}
};
}
