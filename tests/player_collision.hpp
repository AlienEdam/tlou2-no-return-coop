// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/partner_collision.hpp"
#include <array>
#include <cstdio>
#include <stdexcept>
namespace r267_player_collision_tests {
using namespace standalone::partner_collision;
inline void Check(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}
inline bool CloseTo(float x,double y){return std::abs(double(x)-y)<.0002;}
inline Motion At(Vec point,Id now=1000){Motion m{};m.Update({1,50000,now,point});return m;}
inline void Run(){
    constexpr double dt=.016;
    for(float side:{-1.f,1.f}){
        Vec local{side*2,0,0};
        auto peer=At({});
        const Vec through{-side*4,0,0};
        Check((local.x+through.x)*side<0,"baseline motion must cross the other player");
        auto contact=Limit(local,through,.4f,.4f,peer,1000,dt);
        Check(contact.clipped&&CloseTo(local.x+contact.step.x,side*.8),"fast head-on move must stop at the combined radii");
        const auto sprint=Limit({side*5,0,0},{-side*12,0,0},.4f,.4f,peer,1000,.2);
        Check(sprint.clipped&&CloseTo(side*5+sprint.step.x,side*.8),"long ordinary step cannot tunnel through a stationary partner");
        auto touching=Add(local,contact.step);
        Check(!Limit(touching,{side*.23f,0,0},.4f,.4f,peer,1000,dt).clipped,"must leave immediately");
        Check(!Limit(touching,{0,0,.27f},.4f,.4f,peer,1000,dt).clipped,"must allow tangential walking");
        Check(!Limit(touching,{},.4f,.4f,peer,1000,dt).clipped,"a partner cannot drag a resting player");
        const auto toWall=Limit({side*.8f,0,0},{-side*.23f,.03f,.37f},.4f,.4f,peer,1000,dt);
        Check(toWall.clipped&&CloseTo(toWall.step.x,0)&&CloseTo(toWall.step.z,.37)&&CloseTo(toWall.step.y,.03),"clip only inward motion");
        Check(!Limit({side*2,1.25f,0},through,.4f,.4f,peer,1000,dt).clipped,"different floors");
        Check(!Limit({side*.35f,0,0},{side*.10f,0,0},.4f,.4f,peer,1000,dt).clipped,"spawn overlap allows outward escape");
        Check(!Limit({},through,.4f,.4f,peer,1000,dt).clipped,"coincident spawn must allow separation");
        Check(!Limit(local,through,.4f,.4f,peer,1181,dt).clipped,"a lost peer must expire");
        Check(!Limit(local,through,.4f,.4f,peer,999,dt).clipped,"clock predates signed position");
        const auto narrow=Limit(local,through,.23f,.31f,peer,1000,dt);
        Check(narrow.clipped&&CloseTo(local.x+narrow.step.x,side*.54),"each controller supplies its own collision radius");
        auto crossing=At({0,0,-.7f});crossing.Update({2,75000,1025,{0,0,-.45f}});
        const auto future=Limit({side*.99f,0,0},{-side*.36f,0,0},.4f,.4f,crossing,1045,.04);
        Check(future.clipped&&std::abs(future.step.x)<.36f,"moving cross traffic");
        auto lead=At({side*.5f,0,0});lead.Update({2,150000,1100,{side,0,0}});
        Check(!Limit({}, {side*.5f,0,0},.4f,.4f,lead,1100,.1).clipped,"same-speed companions can walk in file");
        Check(!Limit({}, {side*.2f,0,0},.4f,.4f,lead,1100,.1).clipped,"a departing companion leaves the route open");
        const auto overtake=Limit({}, {side,0,0},.4f,.4f,lead,1100,.1);
        Check(overtake.clipped&&CloseTo(overtake.step.x,side*.7),"a faster follower keeps the distance the leader actually gave them");
        lead.Update({1,50000,1101,{side*.5f,0,0}});
        Check(lead.last.seq==2&&CloseTo(lead.velocity.x,side*5.),"delayed earlier source cannot move the collider backward");
        crossing.Update({3,100000,1050,{0,0,7}});
        Check(CloseTo(crossing.velocity.z,0)&&!Limit(local,through,.4f,.4f,crossing,1050,dt).clipped,"teleport creates no swept wall");
    }
    // Advance each owning player independently while the two spectators consume
    // signed samples at different render rates. Positions never feed back from an observer.
    for(int delay:{0,1,2,3,4,6}){
        Vec a{-2,0,0},b{2,0,0};Motion seenA{},seenB{};
        std::array<Vec,128> aHistory{},bHistory{};
        for(unsigned frame=0;frame<110;++frame){
            aHistory[frame]=a;bHistory[frame]=b;
            const unsigned previous=frame>unsigned(delay)?frame-unsigned(delay):0;
            if(frame%2==0||!seenB.last.seq){
                const Id sent=1000000+Id(previous)*16000,now=1000+Id(frame)*16;
                seenA.Update({previous+1,sent,now,aHistory[previous],double(delay*16)});
                seenB.Update({previous+1,sent,now,bHistory[previous],double(delay*16)});
            }
            const Id time=1000+Id(frame)*16;
            auto stepA=Limit(a,{.08f,0,0},.4f,.4f,seenB,time,dt);
            auto stepB=Limit(b,{-.08f,0,0},.4f,.4f,seenA,time,dt);
            a=Add(a,stepA.step);b=Add(b,stepB.step);
            Check(a.x<b.x,"opposite owners must never exchange sides");
        }
        Check(b.x-a.x>.73f&&b.x-a.x<.86f,"both owners should settle at contact");
    }
    std::puts("PASS r267 physical players block and slide in both directions with scoped live capsules and stock world movement");
    auto still=At({});
    still.Update({2,66000,1016,{}});
    const Vec start{-1,0,0},crossing{2,0,0};
    Check(Limit(start,crossing,.4f,.4f,still,1466,0.).clipped,"a measured stationary body bridges a short pause without a simulation clock");
    Check(Limit(start,crossing,.4f,.4f,still,1467,dt).reason==Reason::Stale,"stationary body expires at its original receipt deadline");
    still.Update({2,66000,1460,{}});
    Check(!still.Fresh(1467),"rendering a duplicate cannot renew the obstacle");
    still.Update({3,82000,1032,{.08f,0,0},40.});
    Check(still.Fresh(1242)&&!still.Fresh(1243),"moving body age includes the measured transit");
    still.Update({4,98000,1048,{10,0,0}});
    Check(!still.Fresh(1229),"a jump in the signed locator loses its extended lifetime");
    std::puts("PASS r298 moving and stationary collision sample deadlines, transit, teleport and missing frame clock");
}
}

