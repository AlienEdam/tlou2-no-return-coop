#pragma once
#include "enemy_ping_transport.hpp"
#include <cstdio>

namespace mark_lifetime_tests {
using namespace enemy_ping_tests;
constexpr Id RequestedMs=3000;

template<class Sign> void BothClocks(bool host,const Sign& sign){
    Seat<Sign> owner(host,sign),peer(!host,sign);
    constexpr Id local=10000,remote=81000;
    Require(owner.Publish(Runner,74,local),"publish three-second mark");
    const auto offer=owner.Send(local).at(0);
    Require(peer.Read(offer,remote),"offer on a different uptime clock");
    Require(owner.Read(peer.Send(remote).at(0),local),"probe returns to the marking player");
    const auto confirm=owner.Send(local).at(0);
    Require(peer.Read(confirm,remote),"confirmed shared mark");
    owner.Draw(local);peer.Draw(remote);
    for(const Id age:{Id{1},RequestedMs-1}){
        owner.Draw(local+age);peer.Draw(remote+age);
        Require(owner.drawn==std::vector<Id>{owner.roster.runner.key.id}&&
                peer.drawn==std::vector<Id>{peer.roster.runner.key.id}&&
                owner.ages.at(0)==age&&peer.ages.at(0)==age,"both local actors are marked through 2999 ms");
    }
    Require(!owner.Publish(Runner,74,local+RequestedMs-1),"an active mark cannot restart its own clock");
    owner.Draw(local+RequestedMs);peer.Draw(remote+RequestedMs);
    Require(owner.drawn.empty()&&peer.drawn.empty(),"both marks must end at exactly 3000 ms");
    Require(peer.Read(confirm,remote+RequestedMs+1),"a delivered confirmation may be replayed");
    peer.Draw(remote+RequestedMs+1);
    Require(peer.drawn.empty()&&owner.heard.size()==1&&peer.heard.size()==1,"retries after expiry cannot re-mark or replay the quote");
    Require(owner.Publish(Runner,75,local+RequestedMs),"a fresh press at 3000 ms starts a new mark");

    ping::Datagram message{};
    Require(ping::Decode(offer,message),"valid original offer");
    for(const unsigned age:{2999u,3000u,3001u,5999u}){
        message.age=age;
        const auto bytes=ping::Encode(message);
        ping::Datagram parsed{};
        Require(ping::Decode(bytes,parsed)==(age<RequestedMs),"late offers including six-second peers respect the three-second limit");
    }
}

template<class Sign> void LateDelivery(bool host,const Sign& sign){
    Seat<Sign> owner(host,sign),peer(!host,sign);
    constexpr Id birth=12000,arrival=53000;
    Require(owner.Publish(Clicker,81,birth),"owner starts mark before delayed delivery");
    Require(peer.Read(owner.Send(birth+2700).at(0),arrival),"late but valid offer");
    Require(owner.Read(peer.Send(arrival).at(0),birth+2720),"late probe");
    const auto confirm=owner.Send(birth+2730).at(0);
    Require(peer.Read(confirm,arrival+50),"accept an original mark with 220 ms remaining");
    peer.Draw(arrival+50);
    Require(peer.ages==std::vector<unsigned>{2780},"observer charges the reported age and the in-flight probe");
    Require(peer.Read(confirm,arrival+268),"duplicate near expiry");
    peer.Draw(arrival+269);
    Require(peer.ages==std::vector<unsigned>{2999},"last observable millisecond of late mark");
    peer.Draw(arrival+270);
    Require(peer.drawn.empty()&&peer.heard.size()==1,"late delivery only displays its remaining lifetime");
}

template<class Sign> void OverlappingOwners(bool host,const Sign& sign){
    Seat<Sign> first(host,sign),second(!host,sign);
    constexpr Id local=15000,remote=45000,renew=2900;
    const auto sendMark=[](auto& from,auto& to,Id sentAt,Id receivedAt,Id cue){
        Require(from.Publish(Runner,cue,sentAt),"the second player can also mark the same enemy");
        Require(to.Read(from.Send(sentAt).at(0),receivedAt),"overlapping offer");
        Require(from.Read(to.Send(receivedAt).at(0),sentAt),"overlapping probe");
        Require(to.Read(from.Send(sentAt).at(0),receivedAt),"overlapping confirmation");
    };
    sendMark(first,second,local,remote,81);
    first.Draw(local+1);second.Draw(remote+1);
    sendMark(second,first,remote+renew,local+renew,82);
    for(Id elapsed:{renew,RequestedMs-1,RequestedMs,renew+RequestedMs-1}){
        first.Draw(local+elapsed);second.Draw(remote+elapsed);
        Require(first.drawn.size()==1&&second.drawn.size()==1,"overlapping pings keep one marker through both owners' deadlines");
    }
    first.Draw(local+renew+RequestedMs);second.Draw(remote+renew+RequestedMs);
    Require(first.drawn.empty()&&second.drawn.empty()&&first.heard.size()==2&&second.heard.size()==2,
            "only the newest ping's deadline ends the marker and each player speaks once");
}

template<class Sign> void Run(const Sign& sign){
    for(bool host:{true,false}){BothClocks(host,sign);LateDelivery(host,sign);OverlappingOwners(host,sign);}
    std::puts("PASS r253 manual marks expire at three seconds on both roles through delay and replay");
}
}
