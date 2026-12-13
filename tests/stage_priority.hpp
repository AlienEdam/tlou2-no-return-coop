#pragma once
#include "../src/stage_priority_wire.hpp"
namespace stage_priority_tests {
namespace sp=standalone::stage_priority;
inline void Run(){
    using namespace sp;
    const auto check=[](bool ok){if(!ok)throw std::runtime_error("stage start priority regression");};
    constexpr Id room=301;
    check(HumanOpening(1010,1006,5)==Winner::Partner);
    check(HumanOpening(1010,1002,5)==Winner::Enemy);
    check(HumanOpening(1010,1004,5)==Winner::Unknown);
    check(HumanOpening(1010,1006,0)==Winner::Unknown);
    check(HumanOpening(6,1006,5)==Winner::Unknown);
    const Target target{77,0,21,31},other{77,1,22,32};
    nr_enemy::Link link{101,202,3,4,1000,true,true,true};
    births.Note(room,4000,11,1010);births.Note(room,4000,11,1050);
    check(births.At(room,4000,11)==1010&&births.At(room+1,4000,11)==0);
    births.Note(room,4000,12,1100);
    check(births.At(room,4000,12)==1100&&births.At(room,4010,12)==0);
    decisions.Route(room,true);
    decisions.Received(room,target,20,0,600,1050,28,5);
    decisions.Received(room,target,20,0,600,1085,0,5);
    Id wire=19;
    auto choose=[&](Id episode,Id phase,Id name,Id enemy){
        return decisions.Decide(room,target,++wire,episode,phase,name,99,700,enemy,1060);
    };
    auto first=choose(20,0,600,1021);
    check(first.partnerStart==1017&&first.winner()==Winner::Partner);
    decisions.Received(room,target,20,1,601,1052,16,5);
    check(choose(20,1,601,1021).winner()==Winner::Enemy);
    check(choose(20,1,601,1031).winner()==Winner::Enemy);
    check(decisions.Decide(room,other,23,20,1,601,98,700,1021,1060).winner()==Winner::Unknown);
    decisions.Received(room,target,21,0,605,1050,28,0);
    check(choose(21,0,605,1021).winner()==Winner::Unknown);
    first=choose(20,0,600,1021);
    check(first.winner()==Winner::Partner);
    check(decisions.Decide(room,target,20,20,0,600,99,700,1021,1060).winner()==Winner::Unknown);
    std::vector<std::uint8_t> packet;
    auto sign=[](Bytes b){std::array<std::uint8_t,32> tag{};for(auto c:b)tag[0]^=c;return tag;};
    auto verify=[&](Bytes b,Bytes tag){auto expected=sign(b);return std::equal(tag.begin(),tag.end(),expected.begin());};
    auto tx=[&](Bytes b){packet.assign(b.begin(),b.end());};
    Send(link,room,1061,sign,tx);
    check(packet.size()==Header+RowBytes+Mac);
    link.host=false;decisions.Route(room,false);
    check(Receive(packet,link,room,1063,verify));
    check(decisions.Find(room,false,21,1070).verdict==first);
    check(!decisions.Find(room,false,22,1070).through);
    check(!decisions.Find(room,false,21,1605).through);
    packet.back()^=1;check(!Receive(packet,link,room,1064,verify));
// Exercise the actual stage codec, including an older receiver and a retransmission.
    namespace melee=standalone::r97_melee;
    auto exchange=[&](bool negotiated){
        nr_enemy::Link host{101,202,3,4,1000,true,true,true};
        auto guest=host;guest.host=false;
        melee::Messages sender(melee::Stream::PlayerDodges),receiver(melee::Stream::PlayerDodges);
        auto toGuest=[&](Bytes b){return sender.Receive(b,guest,room,1000,verify);};
        auto toHost=[&](Bytes b){return receiver.Receive(b,host,room,1000,verify);};
        if(negotiated)receiver.Send<melee::PlayerCatalogue::IncludeEscapeRoots>(host,room,1000,sign,toGuest,true);
        else receiver.Send<melee::PlayerCatalogue::IncludeContactFrames>(host,room,1000,sign,toGuest,true);
        sender.Send<melee::PlayerCatalogue::IncludeEscapeRoots>(guest,room,1000,sign,toHost,true);
        check(sender.SupportsStagePriority(room)==negotiated);
        decisions.Route(0,false);decisions.Route(room,true);
        measuredTransitMs=5.;
        melee::Move move{};move.spawner=target.spawner;move.hostId=target.hostId;move.guestId=target.guestId;
        move.name=nr_runner::Sid("switchblade-low-cover-attack-left-enter-hit");move.witnessedPair=true;
        move.nativeStart=980;
        Id serial{};const auto episode=sender.Publish(room,1020,move,&serial);
        check(episode&&serial);
        auto save=[&](Bytes b){packet.assign(b.begin(),b.end());return true;};
        sender.Send(guest,room,1030,sign,save);
        // Lose the first datagram and service its retry 5 ms after the second send.
        sender.Send(guest,room,1070,sign,save);
        check(receiver.Receive(packet,host,room,1075,verify));
        melee::Move received{};check(receiver.Take(room,1075,received)&&received.name==move.name);
        const auto result=decisions.Decide(room,target,serial,episode,0,move.name,91,510,990,1075);
        check(negotiated?result.partnerStart==980&&result.winner()==Winner::Partner:
            result.winner()==Winner::Unknown);
        decisions.Route(0,false);measuredTransitMs=0.;
    };
    exchange(true);exchange(false);
    namespace vr=standalone::victim_roots;
    melee::Move npc{};npc.npcAttacks=true;npc.name=700;npc.humanAttackerClip=710;npc.humanVictimClip=711;
    npc.spawner=target.spawner;npc.hostId=target.hostId;npc.guestId=target.guestId;npc.episode=npc.serial=50;
    npc.contactFrames.emplace();npc.contactFrames->primary.rotation[3]=npc.contactFrames->secondary.rotation[3]=1;
    vr::HostRoot mirror;vr::Pair pair{};unsigned attempts{};
    const auto service=[&](bool verdict){
        mirror.Apply(room,npc,pair,[&]{
            if(!attempts++)mirror.physicalWaitSerial=npc.serial;
            return vr::Submission{};
        },[]{return std::optional<vr::Action>{};},[](auto){return vr::EndResult::Refused;},vr::Action{},1100,verdict);
    };
    service(false);service(false);check(attempts==1);
    service(true);service(true);check(attempts==2);
    decisions.Route(room+1,false);check(!decisions.Find(room+1,false,21,1070).through);
    decisions.Route(0,false);
    std::puts("PASS first-started signed stage on the paired host clock and authenticated guest verdict");
}
}

