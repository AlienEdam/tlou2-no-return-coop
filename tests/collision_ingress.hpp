// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/tw_player_state.hpp"
#include <stdexcept>

namespace r267_collision_ingress_tests {
namespace wire=standalone::tw_state;
inline void Require(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}
inline void Run(){
    wire::Channel link;
    struct Release{wire::Channel& channel;~Release(){channel.Disconnect();wire::frames.collisionPeer.store(false);}} release{link};
    for(bool receiverGuest:{false,true})for(unsigned start:{0u,7u}){
        const native_join::Place place{3511,9443,start};const std::uint64_t ticket=1178,look=6152;
        const auto scene=start?native_join::Scene::Encounter:native_join::Scene::Hub;
        Require(native_join::SamePlace(scene,place,scene,place),"stock co-op must admit this room");
        wire::Identity owner{place,look,8};join_flow::Bytes32 key{};key[13]=37;
        wire::PingClock clock;clock.Reset();link.Disconnect();link.Bind(ticket,place,look);
        const auto checkClock=[&](bool newBuild,bool corrupt){
            auto h=wire::ClockHeader(wire::Kind::Ping);if(!newBuild)h.owner.place.sub=0;
            std::array<std::uint8_t,sizeof(double)> ping{};
            auto bytes=wire::Wrap(h,!receiverGuest,key,ping);if(corrupt)bytes.back()^=1;
            wire::Header parsed{};wire::Span body;if(wire::Open(bytes,receiverGuest,key,parsed,body))clock.ObserveHeader(parsed);
            link.collisionPeer.store(wire::frames.collisionPeer.load());
        };
        const auto state=[&](unsigned seq,unsigned life,float x,bool alive,bool corrupt=false,bool cached=false){
            wire::Frame f;f.ownerAlive=alive;f.lifeStartSeq=life;f.locator.position={x,0.f,0.f};
            const auto us=700000+std::uint64_t(seq)*16000;
            auto bytes=wire::Wrap({wire::Kind::State,owner,seq,us,cached},!receiverGuest,key,wire::Encode(f));
            if(corrupt)bytes.back()^=2;
            wire::Header parsed{};wire::Span body;
            return wire::Open(bytes,receiverGuest,key,parsed,body)&&link.Receive(parsed,body,ticket,3100+seq,double(3100+seq));
        };
        wire::Remote current;
        const auto pump=[&]{return link.PumpWith(ticket,place,look,[](auto,auto,auto){},[](double v){return v;},&current);};
        const auto live=[&](unsigned life){return link.CollisionLifeCurrent(ticket,place,look,owner.stream,life,current.sourceUs);};
        Require(state(1,1,1,true)&&state(2,1,2,true)&&pump(),"physical state must reach the game-thread pump");
        Require(current.ownerLocator.position[0]==2.f&&current.sourceUs==732000&&current.seq==2,"take exact sender frame before spectator interpolation");
        checkClock(false,false);Require(!live(1),"mixed builds keep the stock physical mover");
        checkClock(true,true);Require(!live(1),"unauthenticated capability cannot arm a body");
        checkClock(true,false);Require(live(1),"same signed current sockets negotiate physical collision");
        Require(!link.CollisionLifeCurrent(ticket+1,place,look,owner.stream,1,current.sourceUs)&&!link.CollisionLifeCurrent(ticket,place,look+1,owner.stream,1,current.sourceUs),"foreign ticket or appearance");
        Require(!state(3,1,8,true,true)&&!state(2,1,9,true),"forged and duplicate sender position");
        Require(state(3,1,2,true,false,true)&&!live(1)&&pump()&&current.cachedLocator,"retransmitted spectator pose cannot hold a physical obstacle");
        Require(state(4,1,4,true)&&!live(1)&&pump()&&!current.cachedLocator&&live(1),"incoming fresh frame cannot rearm the cached position before presentation pump");
        Require(state(5,5,9,false)&&!live(1)&&!live(5),"signed death retires the old collider before the next game-thread draw");
        Require(state(6,6,6,true)&&!live(1)&&pump()&&live(6)&&current.ownerLocator.position[0]==6.f,"new life places only its own capsule");
        Require(!state(2,1,2,true),"delayed old life cannot restore the body");
        link.Bind(ticket,{place.node,place.sub+1,0},look);
        Require(!live(6)&&!state(7,6,6,true),"scene replacement drops the old signed collision stream");
        clock.Reset();Require(!wire::frames.collisionPeer.load(),"socket restart clears the peer capability");
    }
}
}
