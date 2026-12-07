#pragma once
#include "world_loot.hpp"
#include "lib/run-join/encounter-join/join_net.hpp"
#include <cstring>
#include <mutex>

namespace standalone::world_resources {
inline constexpr unsigned WireMagic=0x3152574e; // NWR1
using Payload=std::array<Id,17>;
using Packet=std::array<std::uint8_t,sizeof(Payload)+encounter_join::MacBytes>;
static_assert(std::endian::native==std::endian::little);
inline bool ValidMessage(const Message& m){
    switch(m.op){
    case Op::Poll:return !m.number&&!m.ticket&&m.key==Key{};
    case Op::Claim:return m.number&&!m.ticket&&m.key.Valid()&&m.key.anchor.kind==Kind::Pickup;
    case Op::Release:case Op::Taken:
        return m.number&&m.ticket&&m.ticket<m.number&&m.key.Valid()&&m.key.anchor.kind==Kind::Pickup;
    case Op::Open:return m.number&&!m.ticket&&m.key.Valid()&&m.key.anchor.kind==Kind::Container;
    case Op::Reply:return !m.cursor&&m.number&&m.ticket<=1&&m.key.Valid();
    case Op::Entry:return !m.cursor&&m.number&&!m.ticket&&m.key.Valid();
    default:return false;
    }
}
inline Packet Encode(const encounter_join::Signer& signer,Room room,Pair pair,const Message& m){
    auto& k=m.key;auto& a=k.anchor;
    Payload fields{WireMagic|(Id(m.op)<<32),pair.host,pair.guest,room.seed,room.node,room.sub,room.start,
        m.number,m.ticket,m.cursor,a.level,a.spawner,a.item,Id(a.kind),k.occurrence,
        a.position[0]|(Id(a.position[1])<<32),a.position[2]};
    Packet out{};
    std::memcpy(out.data(),fields.data(),sizeof(fields));
    auto mac=signer.ExtensionMac(std::span(out).first(sizeof(fields)));
    std::copy(mac.begin(),mac.end(),out.begin()+sizeof(fields));return out;
}
inline bool Marker(std::span<const std::uint8_t> bytes){
    return bytes.size()>=4&&std::memcmp(bytes.data(),"NWR1",4)==0;
}
inline bool Decode(const encounter_join::Signer& signer,std::span<const std::uint8_t> bytes,Room room,Pair pair,Message& m){
    if(!room||!room.start||!pair||bytes.size()!=sizeof(Packet)||!Marker(bytes))return false;
    Payload f{};std::memcpy(f.data(),bytes.data(),sizeof(f));
    if(f[1]!=pair.host||f[2]!=pair.guest||f[3]!=room.seed||f[4]!=room.node||f[5]!=room.sub||
       f[6]!=room.start||f[13]>UINT32_MAX||f[14]>UINT32_MAX||f[16]>UINT32_MAX)return false;
    auto mac=signer.ExtensionMac(bytes.first(sizeof(f)));
    unsigned difference{};for(unsigned i=0;i<mac.size();++i)difference|=mac[i]^bytes[sizeof(f)+i];
    if(difference)return false;
    const Anchor a{f[10],f[11],f[12],{std::uint32_t(f[15]),std::uint32_t(f[15]>>32),std::uint32_t(f[16])},Kind(f[13])};
    m={Op(f[0]>>32),f[7],f[8],f[9],{a,std::uint32_t(f[14])}};return ValidMessage(m);
}
inline Ledger book;
namespace loot {
inline Catalog catalog;
inline std::set<Key> requestedSources,missingSources;
inline Key lastSourceRequest;
}
inline std::mutex mutex;
inline bool activeRoom{};
inline void Link(Room room,Pair pair,bool host,bool capable,bool connected,bool outside,bool lootLinked=false){
    std::lock_guard lock(mutex);
    activeRoom=bool(room);
    // A loading frame or a missing Hello suspends work. A hub or a new signed
    // encounter discards the previous world's ownership and receipts.
    const auto previous=book.World();
    if(!room&&!outside)room=previous;
    else if(previous.Signs(room)){room=previous;connected=false;}
    if(!pair)pair=book.Peers();
    if((previous!=room&&!room.Signs(previous))||pair!=book.Peers()||host!=book.Host()){
        loot::requestedSources.clear();loot::missingSources.clear();loot::lastSourceRequest={};
    }
    book.Link(room,pair,host,capable,connected&&activeRoom);
    loot::catalog.Link(room,pair,host,lootLinked);
}
inline bool Receive(const encounter_join::Signer& signer,std::span<const std::uint8_t> bytes){
    if(!Marker(bytes))return false;
    Room world;Pair peers;
    {std::lock_guard lock(mutex);if(!book.Online())return true;world=book.World();peers=book.Peers();}
    Message m;
    if(Decode(signer,bytes,world,peers,m)){
        std::lock_guard lock(mutex);
        if(book.World()==world&&book.Peers()==peers)book.Receive(m);
    }
    return true;
}
template<class Send> void SendDue(const encounter_join::Signer& signer,Id now,Id& previous,Send send){
    if(previous&&now-previous<65)return;
    Room world;Pair peers;std::vector<Message> outgoing;
    {std::lock_guard lock(mutex);if(!book.Online())return;
     world=book.World();peers=book.Peers();outgoing=book.Outgoing();}
    previous=now;
    for(const auto& m:outgoing)send(Encode(signer,world,peers,m));
}
}
