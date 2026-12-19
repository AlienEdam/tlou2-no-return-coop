#pragma once
#include "audio.hpp"
#include "audio_ground.hpp"
#include "ground_mix.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <iterator>
#include "lib/method6/enemy/contact_audio.hpp"
#include "lib/method6/enemy/combat_voice_cues.hpp"

namespace standalone::r15_audio::wire {
enum class Kind : std::uint8_t { Spatial=1, Effort, Impact, EnemyVoice };
struct Event {
    Kind kind{Kind::Spatial};
    std::uint8_t mode{};
    Id cue{},joint{},spawner{};
    std::uint16_t ordinal{};
    std::array<float,3> point{};
    ground_mix::Mix mix{};
};
struct Packet {
    Event event{};
    nr_enemy::Link link{};
    Id serial{};
    unsigned age{},debitDelay{};
};
constexpr unsigned Life=450,Payload=80,Bytes=Payload+32;
using Data=std::array<std::uint8_t,Payload>;
inline bool Measured(float before,float after){
    return std::isfinite(before)&&std::isfinite(after)&&before>0&&after>=0&&after<before;
}
inline bool Bounded(const std::array<float,3>& point){
    return std::all_of(point.begin(),point.end(),[](float value){return std::isfinite(value)&&std::fabs(value)<=100000.f;});
}
inline bool Generic(Id cue){
    return nr_audio::Allowed(cue)&&!nr_contact_audio::Known(cue)&&!nr_feedback::VoiceCue(cue)&&!nr_feedback::EnemyPainCue(cue);
}
inline bool Valid(const Packet& p){
    const auto& e=p.event;
    if(p.debitDelay&&(!nr_feedback::InfectedPain(e.cue)||p.debitDelay>600))return false;
    if(!p.serial||p.age>Life||!p.link.hostBoot||!p.link.joinBoot||p.link.hostBoot==p.link.joinBoot||!p.link.run||!p.link.encounter||!e.cue)return false;
    if(e.kind==Kind::Impact||e.kind==Kind::EnemyVoice){
        if(!p.link.host||!e.spawner||e.joint||!Bounded(e.point))return false;
        return e.kind==Kind::Impact ? e.mode==0&&nr_contact_audio::Known(e.cue)
                                   : e.mode<=2&&nr_feedback::EnemyPainCue(e.cue);
    }
    if(e.spawner||e.ordinal||e.point!=std::array<float,3>{})return false;
    if(e.kind==Kind::Spatial)return ((e.mode==2&&!e.joint)||(e.mode==3&&e.joint))&&Generic(e.cue);
    const auto* voice=nr_feedback::VoiceCue(e.cue);
    return e.kind==Kind::Effort&&voice&&!voice->pain&&!e.joint&&e.mode<=2;
}
inline bool Marker(Span b){return b.size()>=4&&b[0]=='N'&&b[1]=='S'&&b[2]=='A'&&b[3]=='1';}
inline Data Encode(const Packet& p){
    Data bytes{};unsigned at=0;
    auto put=[&](Id x,unsigned n){for(unsigned i=0;i<n;++i)bytes[at++]=static_cast<std::uint8_t>(x>>(8*i));};
    const auto& e=p.event;
    put(0x3141534e,4);put(static_cast<unsigned>(e.kind),1);put(p.link.host?1:2,1);put(e.mode,1);put(0,1);
    put(p.link.hostBoot,8);put(p.link.joinBoot,8);put(p.link.run,4);put(p.link.encounter,4);
    // Pain v2 retains all 450 ms of send age. The upper seven bits carry
    // the host debit-to-queue delay in 5 ms units, including delayed flinches.
    put(p.serial,8);put(p.age|(((p.debitDelay+2)/5)<<9),2);put(e.ordinal,2);put(e.cue,8);put(e.joint,8);put(e.spawner,8);
    for(const auto v:e.point)put(std::bit_cast<std::uint32_t>(v),4);
    return bytes;
}
inline bool Decode(Span bytes,Packet& p){
    if(bytes.size()!=Payload||!Marker(bytes)||bytes[7]||(bytes[5]!=1&&bytes[5]!=2))return false;
    unsigned at=4;
    auto get=[&](unsigned n){Id x=0;for(unsigned i=0;i<n;++i)x|=Id(bytes[at++])<<(8*i);return x;};
    p={};auto& e=p.event;
    e.kind=static_cast<Kind>(get(1));p.link.host=get(1)==1;e.mode=static_cast<std::uint8_t>(get(1));++at;
    p.link.hostBoot=get(8);p.link.joinBoot=get(8);p.link.run=static_cast<std::uint32_t>(get(4));p.link.encounter=static_cast<std::uint32_t>(get(4));
    p.serial=get(8);p.age=static_cast<unsigned>(get(2));e.ordinal=static_cast<std::uint16_t>(get(2));
    e.cue=get(8);e.joint=get(8);e.spawner=get(8);
    for(auto& v:e.point)v=std::bit_cast<float>(static_cast<std::uint32_t>(get(4)));
    if(nr_feedback::InfectedPain(e.cue)){p.debitDelay=(p.age>>9)*5;p.age&=511;}
    else p.debitDelay=0;
    return Valid(p);
}
inline bool Open(Span bytes,const Verify& verify,Packet& p){
    return bytes.size()==Bytes&&verify&&verify(bytes.first(Payload),bytes.last(32))&&Decode(bytes.first(Payload),p);
}
using MaterialData=std::array<std::uint8_t,Payload+ground_mix::encodedBytes>;
inline bool MaterialMarker(Span b){
    return b.size()>=4&&b[0]=='N'&&b[1]=='S'&&b[2]=='A'&&(b[3]=='2'||b[3]=='C'||b[3]=='Q'||b[3]=='P');
}
inline MaterialData EncodeMaterial(const Packet& p){
    MaterialData b{};const auto header=Encode(p);std::copy(header.begin(),header.end(),b.begin());b[3]='2';
    unsigned at=Payload;
    ground_mix::Write(p.event.mix,[&](Id value,unsigned n){
        for(unsigned i=0;i<n;++i)b[at++]=static_cast<std::uint8_t>(value>>(8*i));
    });
    return b;
}
inline bool OpenMaterial(Span bytes,const Verify& verify,Packet& p){
    if(bytes.size()!=MaterialData{}.size()+32||!MaterialMarker(bytes)||bytes[3]!='2'||!verify||
       !verify(bytes.first(MaterialData{}.size()),bytes.last(32)))return false;
    Data header{};std::copy_n(bytes.begin(),Payload,header.begin());header[3]='1';
    if(!Decode(header,p)||p.event.kind!=Kind::Spatial||!ground_mix::Eligible(p.event.cue,p.event.joint,p.event.mode))return false;
    unsigned at=Payload;
    return ground_mix::Read(p.event.mix,[&](unsigned n){
        Id value{};for(unsigned i=0;i<n;++i)value|=Id{bytes[at++]}<<(8*i);return value;
    });
}
inline Data Capability(const nr_enemy::Link& link){
    Packet p{};p.link=link;auto b=Encode(p);b[3]='C';b[4]=2;return b;
}
inline Data PainOffer(const nr_enemy::Link& link){
    auto bytes=Capability(link);bytes[3]='P';bytes[4]=2;return bytes;
}
inline bool SupportsPain(Span bytes,nr_enemy::Link local,Id now,const Verify& verify){
    if(bytes.size()!=Bytes||!local.Fresh(now)||!verify)return false;
    local.host=!local.host;const auto expected=PainOffer(local);
    return std::equal(expected.begin(),expected.end(),bytes.begin())&&verify(expected,bytes.last(32));
}
inline bool Compatible(const Event& e,bool pain){
    return !nr_feedback::InfectedPain(e.cue)||(pain&&e.kind==Kind::EnemyVoice);
}
inline bool SupportsMaterial(Span bytes,nr_enemy::Link local,Id now,const Verify& verify){
    if(bytes.size()!=Bytes||!local.Fresh(now)||!verify)return false;
    local.host=!local.host;const auto expected=Capability(local);
    return std::equal(expected.begin(),expected.end(),bytes.begin())&&verify(expected,bytes.last(32));
}
inline bool Accept(const Packet& p,const nr_enemy::Link& local,Id now){
    return local.Fresh(now)&&p.link.Same(local)&&p.link.host!=local.host;
}
// UDP may reorder successive contacts. Keep their individual serials through retries.
struct Window {
    Id highest{},seen{};
    bool Take(Id value){
        if(!value)return false;
        if(value>highest){
            const auto delta=value-highest;
            seen=delta>=64?Id{1}:(seen<<delta)|1;
            highest=value;return true;
        }
        const auto delta=highest-value;
        if(delta>=64||(seen&(Id{1}<<delta)))return false;
        seen|=Id{1}<<delta;return true;
    }
};
}
