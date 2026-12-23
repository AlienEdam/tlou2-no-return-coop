#pragma once
#include "encounter_scoreboard.hpp"
#include "lib/run-join/encounter-join/join_net.hpp"
#include <cstring>

namespace standalone::scoreboard {
// Independent signed extension. The existing v7 Hello rejects capability
// values above Verdict::Busy, so its last three bits cannot be extended.
inline constexpr unsigned Payload=8+24+8+2*24+4*4+4+2*4,Mac=32;
using Wire=std::array<std::uint8_t,Payload+Mac>;
using Bytes=std::span<const std::uint8_t>;
inline bool Marker(Bytes b){return b.size()>=4&&std::memcmp(b.data(),"NCS2",4)==0;}
inline bool Valid(const Packet& p){
    if(!p.room||!p.seq||Index(p.sender)>1)return false;
    if(p.kind==Kind::Offer)return !p.ended&&p.board==Board{};
    if(p.kind!=Kind::Board&&p.kind!=Kind::Personal)return false;
    if((p.kind==Kind::Board)!=(p.sender==Seat::Host))return false;
    for(auto count:p.board.accuracy)if(!ValidAccuracy(count)||(!p.ended&&count!=UnknownAccuracy))return false;
    if(p.kind==Kind::Personal&&(p.board.player[0]!=Personal{}||p.board.accuracy[0]!=UnknownAccuracy||
       p.board.kills!=std::array<unsigned,2>{}||p.board.grabs!=std::array<unsigned,2>{}))return false;
    for(auto v:p.board.player)if(v.head>v.hit||v.hit>1000000||v.fired>1000000||v.restored>1000000)return false;
    for(auto v:p.board.kills)if(v>1000000)return false;
    for(auto v:p.board.grabs)if(v>1000000)return false;
    return true;
}
inline Wire Encode(const encounter_join::Signer& signer,const Packet& p){
    Wire b{'N','C','S','2',std::uint8_t(p.kind),std::uint8_t(p.sender),std::uint8_t(p.ended),0};
    unsigned at=8;
    auto put=[&](Id v,unsigned n){for(unsigned i=0;i<n;++i)b[at++]=std::uint8_t(v>>(8*i));};
    put(p.room.host,8);put(p.room.guest,8);put(p.room.start,4);put(p.room.encounter,4);put(p.seq,8);
    for(auto v:p.board.player){put(v.look,8);put(v.fired,4);put(v.hit,4);put(v.head,4);put(v.restored,4);}
    for(auto v:p.board.kills)put(v,4);
    for(auto v:p.board.grabs)put(v,4);
    put(p.boardIndex,4);
    for(auto value:p.board.accuracy)put(value,4);
    const auto mac=signer.ExtensionMac(Bytes(b).first(Payload));
    std::copy(mac.begin(),mac.end(),b.begin()+Payload);return b;
}
inline bool Decode(const encounter_join::Signer& signer,Bytes b,Packet& result){
    if(b.size()!=sizeof(Wire)||!Marker(b)||b[5]>1||b[6]>1||b[7])return false;
    auto mac=signer.ExtensionMac(b.first(Payload));
    unsigned diff{};for(unsigned i=0;i<Mac;++i)diff|=mac[i]^b[Payload+i];
    if(diff)return false;
    Packet p{Kind(b[4]),Seat(b[5])};p.ended=b[6]!=0;unsigned at=8;
    auto get=[&](unsigned n){Id v{};for(unsigned i=0;i<n;++i)v|=Id(b[at++])<<(8*i);return v;};
    p.room={get(8),get(8),unsigned(get(4)),unsigned(get(4))};p.seq=get(8);
    for(auto& v:p.board.player)v={get(8),unsigned(get(4)),unsigned(get(4)),unsigned(get(4)),unsigned(get(4))};
    for(auto& v:p.board.kills)v=unsigned(get(4));
    for(auto& v:p.board.grabs)v=unsigned(get(4));
    p.boardIndex=unsigned(get(4));
    for(auto& value:p.board.accuracy)value=unsigned(get(4));
    if(at!=Payload||!Valid(p))return false;
    result=p;return true;
}
}
