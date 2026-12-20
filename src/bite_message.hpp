// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "coop_revive_wire.hpp"
#include "deadly_bite.hpp"
#include <bit>

namespace standalone::coop_revive {
// This datagram cannot acknowledge, refresh or advance a rescue. A matching
// signed down on the ordinary channel is required before either role can run.
struct BiteMessage {
    grab_replay::Cue cue{};
    grab_replay::Bite plan{};
    Id serial{},received{},binding{};
    bool released{},urgent{}; // Only released goes on the wire.
    bool SameDecision(const BiteMessage& b)const{
        return binding==b.binding&&cue.episode==b.cue.episode&&cue.move==b.cue.move&&plan==b.plan;
    }
    static constexpr size_t Size=4+2+16+8+16+24+grab_replay::Extra+32+16+16+8+32+MacSize;
    using Wire=std::array<std::uint8_t,Size>;
    // Only stock identifiers and generations cross the link. Handles and
    // action instances on the PC that observed the grip stay local.
    Wire EncodeFor(const Packet& p)const{
        Wire b{};std::copy(BiteMagic.begin(),BiteMagic.end(),b.begin());
        size_t pos=4;
        auto put=[&](Id v,unsigned n){for(unsigned i=0;i<n;++i)b[pos++]=static_cast<std::uint8_t>(v>>(8*i));};
        put(p.host,1);put(released,1);put(p.hostBoot,8);put(p.guestBoot,8);put(p.run,4);put(p.encounter,4);
        for(auto v:p.bodies)put(v,8);
        put(p.binding,8);put(p.echoBinding,8);put(p.serial,8);
        grab_replay::Write(std::span(b).subspan(pos,grab_replay::Extra),cue);pos+=grab_replay::Extra;
        for(auto v:{plan.hold,plan.player,plan.hit,plan.at})put(v,8);
        for(auto v:{plan.patient,plan.holder,plan.patientAction,plan.holderAction})put(v,4);
        put(plan.lineage.id,8);put(plan.lineage.step,4);put(plan.lineage.context,4);
        for(auto v:plan.seconds)put(std::bit_cast<unsigned>(v),4);
        for(auto v:plan.reference.position)put(std::bit_cast<unsigned>(v),4);
        for(auto v:plan.reference.rotation)put(std::bit_cast<unsigned>(v),4);
        return b;
    }
    bool Read(Bytes b,const Room& room,Id sender,Id self,Id now){
        if(b.size()!=Size||!BiteMarker(b)||b[4]>1||b[5]>1||!sender||!self)return false;
        size_t pos=4;
        auto get=[&](unsigned n){Id v{};for(unsigned i=0;i<n;++i)v|=Id{b[pos++]}<<(8*i);return v;};
        auto word=[&]{return static_cast<unsigned>(get(4));};
        const auto& link=room.link;
        if(bool(get(1))==link.host)return false;
        released=get(1)!=0;
        if(get(8)!=link.hostBoot||get(8)!=link.joinBoot||word()!=link.run||word()!=link.encounter||
           get(8)!=room.bodies[0]||get(8)!=room.bodies[1]||get(8)!=sender||get(8)!=self)return false;
        serial=get(8);received=now;binding=sender;
        if(!serial||!grab_replay::Read(b.subspan(pos,grab_replay::Extra),cue)||!cue.Playing()||
           cue.elapsed>=cue.length||cue.move.action!=grab_replay::standingMove||cue.move.clips!=grab_replay::standingClips)return false;
        pos+=grab_replay::Extra;cue.standing=true;
        plan.hold=get(8);plan.player=get(8);plan.hit=get(8);plan.at=get(8);
        plan.patient=word();plan.holder=word();plan.patientAction=word();plan.holderAction=word();
        plan.lineage={get(8),word(),word()};
        for(auto& v:plan.seconds){v=std::bit_cast<float>(word());if(!(v>.2f&&v<30.f))return false;}
        for(auto& v:plan.reference.position){v=std::bit_cast<float>(word());if(!(std::abs(v)<100000.f))return false;}
        float length{};
        for(auto& v:plan.reference.rotation){v=std::bit_cast<float>(word());length+=v*v;}
        const auto* hold=deadly_bite::Definition(plan.hold);
        return pos+MacSize==Size&&hold&&hold->move==deadly_bite::standing&&plan.player&&plan.hit&&plan.at&&
            plan.patient&&plan.holder&&plan.patientAction&&plan.holderAction&&plan.lineage.Valid()&&
            plan.lineage.step!=UINT32_MAX&&plan.Length()==cue.length&&plan.reference.position[3]==1.f&&
            std::abs(length-1.f)<.01f;
    }
};
}
