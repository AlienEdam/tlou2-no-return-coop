#pragma once
#include "commands.hpp"
#include "command_delivery.hpp"
#include "pair_alignment.hpp"
#include "lib/enemy/types.hpp"
#include <cstring>
#include <type_traits>

namespace standalone::command_wire {
constexpr std::size_t Header=56,VictimHeader=124,MacBytes=32,MaxPayload=1100;
static_assert(VictimHeader+MacBytes+MaxPayload<=1280);
inline bool RelativeVictim(std::span<const std::uint8_t> b){return b.size()>=4&&std::memcmp(b.data(),"NRPR",4)==0;}
inline bool Victim(std::span<const std::uint8_t> b){return b.size()>=4&&(std::memcmp(b.data(),"NRPV",4)==0||RelativeVictim(b));}
inline bool Marker(std::span<const std::uint8_t> b){return Victim(b)||(b.size()>=4&&std::memcmp(b.data(),"NRAC",4)==0);}
template<class T> void Put(std::span<std::uint8_t> b,std::size_t at,T value){std::memcpy(b.data()+at,&value,sizeof(value));}
template<class T> T Get(std::span<const std::uint8_t> b,std::size_t at){T value{};std::memcpy(&value,b.data()+at,sizeof(value));return value;}
inline std::atomic<std::uint64_t> sent{},received{},refused{};
inline bool Valid(const r97_commands::Record& r,bool victim){
    if(!r.spawner||!r.sequence||r.ordinal>=128||!pair_alignment::ValidRecord(r))return false;
    return !victim||(r.episode&&r.name&&r.hostId&&r.guestId&&r.completed<r.episode&&
                    r97_commands::CloseTimestamps(r.captureUs,r.rootUs)&&r97_commands::ValidRoot(r.root));
}
template<class Sign,class Transmit> command_delivery::Result TryEmit(const r97_commands::Record& r,const nr_enemy::Link& l,Sign& sign,Transmit& transmit){
    const bool victim=r.episode!=0;
    if(victim==l.host||!Valid(r,victim)||r.payload.empty()||r.payload.size()>MaxPayload)return command_delivery::Result::Invalid;
    std::array<std::uint8_t,VictimHeader+MaxPayload+MacBytes> storage{};
    const auto header=victim?VictimHeader:Header;
    auto bytes=std::span(storage);std::memcpy(bytes.data(),r.playerRelative?"NRPR":victim?"NRPV":"NRAC",4);
    Put(bytes,4,l.hostBoot);Put(bytes,12,l.joinBoot);Put(bytes,20,l.run);Put(bytes,24,l.encounter);
    Put(bytes,28,r.spawner);Put(bytes,36,r.ordinal);Put(bytes,38,static_cast<std::uint16_t>(r.payload.size()));
    Put(bytes,40,r.sequence);Put(bytes,44,r.captureUs);Put(bytes,48,r.completed);
    if(victim){
        Put(bytes,56,r.episode);Put(bytes,64,r.name);Put(bytes,72,r.hostId);Put(bytes,80,r.guestId);
        Put(bytes,88,r.rootUs);Put(bytes,92,r.root.position);Put(bytes,108,r.root.rotation);
    }
    std::memcpy(bytes.data()+header,r.payload.data(),r.payload.size());
    const auto end=header+r.payload.size();const auto mac=sign(bytes.first(end));std::memcpy(bytes.data()+end,mac.data(),MacBytes);
    if(!transmit(bytes.first(end+MacBytes)))return command_delivery::Result::SocketFailure;
    ++sent;return command_delivery::Result::Sent;
}
template<class Sign,class Transmit> bool Emit(const r97_commands::Record& r,const nr_enemy::Link& l,Sign& sign,Transmit& transmit){
    return TryEmit(r,l,sign,transmit)==command_delivery::Result::Sent;
}
template<class Verify,class Store,class Invalid=std::nullptr_t> bool Read(std::span<const std::uint8_t> bytes,const nr_enemy::Link& link,std::uint64_t now,Verify& verify,Store&& store,Invalid invalid=nullptr){
    if(!Marker(bytes))return false;
    const bool victim=Victim(bytes);const auto header=victim?VictimHeader:Header;
    if(bytes.size()<=header+MacBytes||bytes.size()>header+MaxPayload+MacBytes||!link.Fresh(now)||victim!=link.host){++refused;return true;}
    const auto length=Get<std::uint16_t>(bytes,38);const auto end=header+length;
    if(!length||bytes.size()!=end+MacBytes||!verify(bytes.first(end),bytes.last(MacBytes))||
       Get<std::uint64_t>(bytes,4)!=link.hostBoot||Get<std::uint64_t>(bytes,12)!=link.joinBoot||
       Get<std::uint32_t>(bytes,20)!=link.run||Get<std::uint32_t>(bytes,24)!=link.encounter){++refused;return true;}
    r97_commands::Record r;r.spawner=Get<std::uint64_t>(bytes,28);r.ordinal=Get<std::uint16_t>(bytes,36);
    r.sequence=Get<std::uint32_t>(bytes,40);r.captureUs=Get<std::uint32_t>(bytes,44);r.completed=Get<std::uint64_t>(bytes,48);
    if(victim){
        r.episode=Get<std::uint64_t>(bytes,56);r.name=Get<std::uint64_t>(bytes,64);r.hostId=Get<std::uint64_t>(bytes,72);
        r.guestId=Get<std::uint64_t>(bytes,80);r.rootUs=Get<std::uint32_t>(bytes,88);
        r.root.position=Get<std::array<float,4>>(bytes,92);r.root.rotation=Get<std::array<float,4>>(bytes,108);
        r.playerRelative=RelativeVictim(bytes);
    }
    if(!Valid(r,victim)){
        if constexpr(!std::is_same_v<Invalid,std::nullptr_t>){if(!victim)invalid(r);}
        ++refused;return true;
    }
    r.payload.assign(bytes.begin()+header,bytes.begin()+end);
    if(store(r))++received;else ++refused;
    return true;
}
}
