#pragma once
#include "human_ground.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace nr_practice {
struct Point {float x{},y{},z{};};
inline float Gap(Point a,Point b){const float x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;return x*x+y*y+z*z;}
inline bool Finite(Point p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
inline bool Supported(Point root,Point floor){
    using namespace nr_enemy::segmented::ground;
    return Valid(Measure({root.x,root.y,root.z,1},{floor.x,floor.y,floor.z,1}));
}

struct GroundWindow {
    std::uint64_t first{},last{};
    float low{},high{};
    unsigned samples{};
    bool Observe(std::uint64_t time,float y,bool supported){
        if(!supported||!time||!std::isfinite(y)){*this={};return false;}
        if(!samples||time<last||time-last>300||(std::max)(high,y)-(std::min)(low,y)>.25f){
            first=last=time;low=high=y;samples=1;return false;
        }
        if(time-last>=50){last=time;low=(std::min)(low,y);high=(std::max)(high,y);++samples;}
        return samples>=4&&last-first>=500;
    }
};

enum class PlacementAction {Wait, Ready, ReturnHome, Recover};
struct RunnerPlacement {
    std::uint64_t session{},id{},firstObservation{},previousTime{},retryAt{};
    unsigned generation{},turn{},moves{};
    Point home{},destination{};
    float highest{};
    bool haveHome{},arrived{},usedRecovery{};
    unsigned rescues{};
    GroundWindow ground{};

    PlacementAction Next(std::uint64_t token,std::uint64_t actor,unsigned gen,unsigned requested,
                         bool host,bool followingHost,std::uint64_t time,Point root,bool supported,Point rescue){
        if(!token||!actor||!requested||!time||!Finite(root))return PlacementAction::Wait;
        if(session!=token||id!=actor||generation!=gen){
            *this={};session=token;id=actor;generation=gen;
        }
        if(turn!=requested){
            turn=requested;moves=rescues=0;firstObservation=0;previousTime=0;usedRecovery=false;
        }
        if(!firstObservation||time<previousTime){
            firstObservation=time;highest=root.y;ground={};retryAt=time+2000;
        }
        previousTime=time;
        if(!host&&!followingHost){ground={};return PlacementAction::Wait;}
        highest=(std::max)(highest,root.y);
        if(moves&&!arrived&&Gap(root,destination)<=4.f)arrived=true;
        const bool falling=highest-root.y>3.f && time-firstObservation>=350;
        const bool returnHome=host&&haveHome&&turn>1&&!moves;
        const bool retry=moves&&time>=retryAt&&(!arrived||falling||!supported);
        if(host&&(returnHome||(!moves&&falling)||retry)){
            destination=returnHome?home:rescue;
            arrived=false;usedRecovery=!returnHome;highest=root.y;retryAt=time+2000;
            firstObservation=time;ground={};++moves;
            if(!returnHome)++rescues;
            return returnHome?PlacementAction::ReturnHome:PlacementAction::Recover;
        }
        return ground.Observe(time,root.y,supported&&(!moves||arrived))?PlacementAction::Ready:PlacementAction::Wait;
    }
    void AcceptHost(Point root){if(!haveHome||usedRecovery){home=root;haveHome=true;}}
};
}
