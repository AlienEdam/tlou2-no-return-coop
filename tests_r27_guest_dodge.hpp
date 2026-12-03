#pragma once
#include "src/r27_guest_dodge.hpp"
#include <limits>
#include "src/r97_melee.hpp"

namespace r27_guest_dodge_fixture {
namespace d=standalone::guest_dodge;
namespace m=standalone::r97_melee;
using Read=standalone::melee_query::Reading;
using Id=std::uint64_t;
constexpr Id Open=0x031d2fe2481e67b1ULL,Context=0x0b08f5e35113af4dULL,Counter=0x8d7a2565d221755cULL;
constexpr Id P2=0x1020304050607080ULL,Runner=0x2030405060708090ULL;
constexpr Id Windup=0x4f0fbf524eb5cc69ULL,Swing=0xdfa2ba6576015fd1ULL;
inline void OwnerAndStage(){
    const Read idle{0,0,0,true},open{Open,P2,0,true},contextual{Context,P2,0,true};
    Check(!d::PlayerBusy(idle,P2,Runner,true,false)&&d::SoloDodge(open,P2)&&d::SoloDodge(contextual,P2),
        "r89 open and contextual dodge observations are genuine solo player actions");
    for(const auto& read:{open,contextual}){
        Check(!d::PlayerBusy(read,P2,Runner,true,false)&&m::CanEnter(true,Windup,0,false,false,true),
            "a real P2 dodge can coexist with an independent signed ordinary runner windup");
        Check(d::PlayerBusy(read,P2,Runner,false,false),"a dodge cannot admit a new paired grab or player action");
    }
    for(const auto& read:{Read{Counter,P2,0,true},Read{Open,P2,Runner,true},Read{Open,88,P2,true},
                          Read{0x123,P2,0,true},Read{Open,P2,0,false},Read{Open,88,77,true}}){
        Check(!d::SoloDodge(read,P2)&&d::PlayerBusy(read,P2,Runner,true,false),
            "counter, own punch, opponent-bound animation, unreadable identity and another fight keep local ownership");
    }
    Check(d::PlayerBusy({0x710,Runner,P2,true},P2,Runner,true,true)&&
        !d::PlayerBusy({Swing,Runner,P2,true},P2,Runner,true,false),
        "a proved paired struggle remains occupied while the runner's own ordinary strike can continue");
    Check(m::OrdinaryNpcAttack(Windup)&&m::OrdinaryNpcAttack(Swing)&&m::NativeWindupFor(Windup,Swing)&&
        !m::NativeWindupFor(Swing,Windup)&&!m::NativeWindupFor(0,Swing)&&!m::OrdinaryNpcAttack(Counter),
        "only the authored forward continuation can carry a real native windup through the signed strike transition");
    Check(d::DifferentNpcParticipants({Swing,Runner,77,true},Runner,P2)&&
        d::DifferentNpcParticipants({Swing,77,P2,true},Runner,P2)&&
        !d::DifferentNpcParticipants({Windup,Runner,0,true},Runner,P2)&&
        !d::DifferentNpcParticipants({Swing,Runner,P2,true},Runner,P2),
        "a contradictory current NPC participant vetoes even a stale matching P2-side action");
    const Read windup{Windup,Runner,0,true};
    Check(d::TargetsLocal(windup,Runner,P2,P2,false)&&!d::TargetsLocal(windup,Runner,P2,0,false)&&
        !d::TargetsLocal({Windup,Runner,170,true},Runner,P2,P2,false)&&
        !d::TargetsLocal({Windup,P2,0,true},Runner,P2,P2,false)&&
        d::TargetsLocal({Windup,Runner,P2,true},Runner,P2,0,false),
        "a native phase requires the actual local defender or the NPC's own current target for a solo windup");
}
inline void Geometry(){
    constexpr float pi=3.14159265359f;
    const std::array<float,3> player{40,2,-260};
    const auto close=[](float a,float b){return std::fabs(a-b)<.0001f;};
    Check(close(d::TowardAttacker({42,3,-260},player,0),pi*.5f)&&
        close(d::TowardAttacker({38,1,-260},player,0),-pi*.5f)&&
        close(std::fabs(d::TowardAttacker({40,14,-262},player,0)),pi)&&
        close(d::TowardAttacker({40,18,-258},player,-pi*.5f),0),
        "a moving defender faces the physical incoming source from every XZ direction independently of its starting yaw or height");
    Check(close(d::TowardAttacker({40.01f,-18,-260},player,.72f),.72f)&&
        close(d::TowardAttacker({std::numeric_limits<float>::quiet_NaN(),0,8},player,.72f),.72f),
        "coincident and nonfinite bearings retain the validated native fallback");
    Check(d::FitsDefender({40.75f,2,-260},player,.75f)&&!d::FitsDefender({40.8f,2,-260},player,.75f)&&
        !d::FitsDefender({40,4,-260},player,.75f),"a source-side authored reference must still fit the actual local defender");
}
inline void Arrival(){
    nr_enemy::Link host{77,88,12,1,2000,true,true,true};auto guest=host;guest.host=false;
    auto sign=[](std::span<const std::uint8_t>){return std::array<std::uint8_t,32>{};};
    auto verify=[](std::span<const std::uint8_t>,std::span<const std::uint8_t>){return true;};
    auto reject=[](std::span<const std::uint8_t>,std::span<const std::uint8_t>){return false;};
    std::vector<std::uint8_t> packet;
    auto tx=[&](std::span<const std::uint8_t> bytes){packet.assign(bytes.begin(),bytes.end());return true;};
    m::Messages source,destination;
    m::Move incoming{};incoming.spawner=37;incoming.hostId=Runner;incoming.guestId=55;incoming.name=Windup;
    incoming.npcAttacks=incoming.partnerTarget=true;
    incoming.episode=source.Publish(3,2000,incoming);source.Send(host,3,2000,sign,tx);
    destination.Receive(packet,guest,8,2001,reject);
    Check(!destination.TakeDefenseArrival(),"a rejected attack cannot schedule early guest script work");
    destination.Receive(packet,guest,8,2002,verify);destination.Receive(packet,guest,8,2003,verify);
    m::Move seen{};
    Check(destination.TakeDefenseArrival()&&!destination.TakeDefenseArrival()&&destination.Take(8,2003,seen)&&
        seen.episode==incoming.episode&&!destination.Take(8,2003,seen),"one signed opening schedules one early pass across retransmission");
    destination.Send(guest,8,2004,sign,tx);source.Receive(packet,host,3,2004,verify);
    source.Publish(3,2100,incoming);source.Send(host,3,2100,sign,tx);destination.Receive(packet,guest,8,2101,verify);
    Check(!destination.TakeDefenseArrival()&&destination.Take(8,2101,seen),"ordinary heartbeat maintains the phase on normal cadence");
    destination.Send(guest,8,2101,sign,tx);source.Receive(packet,host,3,2101,verify);
    incoming.ended=true;source.Publish(3,2102,incoming);source.Send(host,3,2102,sign,tx);destination.Receive(packet,guest,8,2103,verify);
    Check(destination.TakeDefenseArrival()&&destination.Take(8,2103,seen)&&seen.ended,"the owner end releases the guest on its next admitted callback");
    m::Messages other,recv;incoming.episode=0;incoming.ended=false;incoming.partnerTarget=false;
    other.Publish(3,2106,incoming);other.Send(host,3,2106,sign,tx);recv.Receive(packet,guest,8,2107,verify);
    Check(!recv.TakeDefenseArrival(),"attacks against P1 cannot wake the P2 defensive path");
    std::array<float,8> lanes{};d::Split(0xfedcba9876543210ULL,lanes,0);d::Split(Runner,lanes,4);
    auto unpack=[&](unsigned begin){Id n{};for(unsigned i=0;i<4;++i)n|=static_cast<Id>(lanes[begin+i])<<(16*i);return n;};
    Check(unpack(0)==0xfedcba9876543210ULL&&unpack(4)==Runner,"local player moves and NPC participants survive the existing trace's exact float lanes");
}
}
inline void R27GuestDodgeTests(){
    r27_guest_dodge_fixture::OwnerAndStage();r27_guest_dodge_fixture::Geometry();r27_guest_dodge_fixture::Arrival();
}
