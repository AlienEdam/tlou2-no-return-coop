#pragma once
#include "player_shot_events.hpp"
#include "audio_wire.hpp"

namespace standalone::r15_audio::hideout {
using player_shots::HideoutGroundScope;
using Data=std::array<std::uint8_t,32>;
using MaterialData=std::array<std::uint8_t,Data{}.size()+ground_mix::encodedBytes>;
constexpr unsigned Bytes=static_cast<unsigned>(Data{}.size())+32;
inline bool Marker(Span p){return p.size()>=4&&p[0]=='N'&&p[1]=='H'&&p[2]=='G'&&(p[3]=='1'||p[3]=='2'||p[3]=='C'||p[3]=='Q');}
inline bool Valid(const wire::Event& e){
    if(e.kind==wire::Kind::Line)return wire::LineEvent(e);
    return e.kind==wire::Kind::Spatial&&((e.mode==2&&!e.joint)||(e.mode==3&&e.joint))&&ground::Cue(e.cue)&&wire::Generic(e.cue)&&
           !e.spawner&&!e.ordinal&&e.point==std::array<float,3>{};
}
inline void Put(std::span<std::uint8_t> b,unsigned& at,Id value,unsigned n){
    for(unsigned i=0;i<n;++i)b[at++]=static_cast<std::uint8_t>(value>>(8*i));
}
inline Data Encode(const wire::Packet& p,bool host){
    Data b{'N','H','G','1'};unsigned at=4;
    Put(b,at,host?1:2,1);Put(b,at,p.event.mode,1);Put(b,at,p.age,2);Put(b,at,p.serial,8);
    Put(b,at,p.event.cue,8);Put(b,at,p.event.joint,8);return b;
}
inline MaterialData EncodeMaterial(const wire::Packet& p,bool host){
    MaterialData b{};const auto header=Encode(p,host);std::copy(header.begin(),header.end(),b.begin());
    b[3]='2';unsigned at=static_cast<unsigned>(Data{}.size());
    ground_mix::Write(p.event.mix,[&](Id v,unsigned n){Put(b,at,v,n);});
    return b;
}
// Both endpoints already hold the authenticated movement board, place, two
// looks and both current body incarnations. Bind those values to this MAC.
template<class DataView>
inline auto Authenticate(const DataView& data,const HideoutGroundScope& s,bool sending){
    constexpr auto size=decltype(std::span(data))::extent;
    static_assert(size==Data{}.size()||size==MaterialData{}.size());
    std::array<std::uint8_t,size+9*8+4+32> b{};
    std::copy(data.begin(),data.end(),b.begin());unsigned at=static_cast<unsigned>(data.size());const auto& c=s.context;
    for(const Id v:{c.link.hostBoot,c.link.joinBoot,c.place.node,c.place.sub,c.rules,
                    sending?c.localLook:c.remoteLook,sending?c.remoteLook:c.localLook,
                    sending?s.incarnation:c.peerIncarnation,sending?c.peerIncarnation:s.incarnation})Put(b,at,v,8);
    Put(b,at,c.place.start,4);std::copy(c.board.begin(),c.board.end(),b.begin()+at);return b;
}
inline Data Capability(bool host){
    Data b{'N','H','G','C'};b[4]=host?1:2;b[5]=2;return b;
}
inline bool SupportsMaterial(Span bytes,const HideoutGroundScope& s,Id now,const Verify& verify){
    if(bytes.size()!=Bytes||!s.Ready(now)||!verify)return false;
    const auto payload=Capability(!s.context.link.host);
    return std::equal(payload.begin(),payload.end(),bytes.begin())&&verify(Authenticate(payload,s,false),bytes.last(32));
}
inline bool Open(Span bytes,const HideoutGroundScope& s,Id now,const Verify& verify,wire::Packet& p){
    if(!Marker(bytes)||bytes[3]=='C'||bytes[3]=='Q'||!s.Ready(now)||!verify)return false;
    const bool material=bytes[3]=='2';
    if(bytes.size()!=(material?MaterialData{}.size()+32:Bytes)||bytes[4]!=(s.context.link.host?2:1))return false;
    if(material?!verify(Authenticate(bytes.first<MaterialData{}.size()>(),s,false),bytes.last(32)):
                !verify(Authenticate(bytes.first<Data{}.size()>(),s,false),bytes.last(32)))return false;
    unsigned at=5;const auto get=[&](unsigned n){Id v{};for(unsigned i=0;i<n;++i)v|=Id{bytes[at++]}<<(8*i);return v;};
    p={};p.event.mode=static_cast<std::uint8_t>(get(1));p.age=static_cast<unsigned>(get(2));p.serial=get(8);
    p.event.cue=get(8);p.event.joint=get(8);
    if(p.event.mode==voice_lines::Mode)p.event.kind=wire::Kind::Line; // This format has no kind field.
    if(material&&(!ground_mix::Eligible(p.event.cue,p.event.joint,p.event.mode)||!ground_mix::Read(p.event.mix,get)))return false;
    return p.serial&&p.age<=wire::Life&&Valid(p.event);
}
} // namespace standalone::r15_audio::hideout
