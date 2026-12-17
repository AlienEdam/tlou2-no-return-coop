// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "victim_camera.hpp"

namespace standalone::victim_camera {
inline const char* Selector(Id ref){
    switch(ref){
    case 0x358bd20:return "melee";
    case 0x358bdd0:return "brute-throw";
    case 0x358cda0:return "strafe";
    case 0x358abf0:return "explosion-death";
    case 0x358c350:return "network-death";
    case 0x358d800:return "vehicle-death";
    default:return "unknown";
    }
}
inline void Json(std::ostream& o,const Journal<>::Snapshot& s,bool verified){
    const auto& w=s.window;
    o<<"{\"layoutVerified\":"<<verified<<",\"window\":"<<s.epoch<<",\"actor\":"<<w.seat.actor
     <<",\"generation\":"<<w.seat.generation<<",\"start\":"<<w.start<<",\"until\":"<<w.until
     <<",\"binding\":"<<w.binding<<",\"episode\":"<<w.episode<<",\"renders\":"<<w.renders
     <<",\"samples\":"<<w.samples<<",\"contentionDrops\":"<<s.drops<<",\"overwritten\":"<<s.overwritten
     <<",\"snapshotGaps\":"<<s.gaps<<",\"rows\":[";
    const auto number=[&](float x){if(std::isfinite(x))o<<x;else o<<"null";};
    const auto array=[&](const auto& a){
        o<<'[';bool comma=false;
        for(auto v:a){if(comma)o<<',';comma=true;
            if constexpr(std::is_floating_point_v<decltype(v)>)number(v);else o<<v;}
        o<<']';
    };
    const auto control=[&](const Control& c){
        if(!c.table){o<<"null";return;}
        o<<"{\"tableRva\":"<<c.table<<",\"generation\":"<<c.generation<<",\"type\":\""
         <<(c.table==0x2c12978?"melee":c.table==0x2c0e610?"explosion-death":Selector(c.selector))
         <<"\",\"selectorRva\":"<<c.selector<<",\"samePose\":"<<c.matches<<",\"blendSample\":";
        number(c.blend);o<<",\"secondSample\":";number(c.phase);o<<'}';
    };
    bool comma=false;
    for(const auto& r:s.rows){
        if(comma)o<<',';
        comma=true;const auto& p=r.pair;const auto& v=r.view;
        o<<"{\"seq\":"<<r.serial<<",\"tick\":"<<r.tick<<",\"us\":"<<r.us<<",\"frame\":"<<r.frame
         <<",\"render\":"<<r.render<<",\"event\":\""<<Names[static_cast<unsigned>(r.kind)]<<"\",\"episode\":"<<r.episode;
        if(r.kind==Kind::Pair||r.kind==Kind::Detected){
            o<<",\"attacker\":"<<p.enemy<<",\"attackerGeneration\":"<<p.generation
             <<",\"action\":"<<p.action<<",\"allocation\":"<<p.allocation<<",\"attackerAction\":"<<p.otherAction
             <<",\"attackerAllocation\":"<<p.otherAllocation<<",\"finisher\":"<<p.finisher
             <<",\"registered\":"<<p.registered<<",\"twoSamplers\":"<<p.contributing<<",\"clips\":";array(p.clips);
            o<<",\"cameraInfoWords\":";array(p.info);
            if(p.roots){o<<",\"victimRoot\":";array(p.victim);o<<",\"attackerRoot\":";array(p.attacker);}
        }
        if(r.kind==Kind::Render||r.kind==Kind::Pair||r.kind<=Kind::Animated){
            o<<",\"layers\":"<<r.layers<<",\"pair\":\""<<(p.registered?(p.contributing?"registered-sampled":"registered"):
                !p.readable?"unknown":r.layers?"layers-only":"absent")<<"\",\"rolePhases\":";array(p.phases);
        }
        if(r.kind<=Kind::Animated){
            if(r.kind==Kind::Command)o<<",\"commandCount\":"<<r.line;
            o<<",\"beginTick\":"<<(r.begin?r.begin:r.tick)<<(r.kind==Kind::Command?",\"commandRva\":":",\"callerRva\":")<<r.caller<<",\"functionRva\":"<<r.source<<",\"line\":"<<r.line
             <<",\"selectorRva\":"<<r.selector<<",\"selector\":\""<<Selector(r.selector)<<"\",\"clip\":"<<r.clip
             <<",\"stock\":"<<r.passed<<",\"returned\":";
            if(r.known)o<<r.returned;else o<<"null";
            o<<",\"blendWords\":";if(r.hasBlend)array(r.blend);else o<<"null";
            o<<",\"startWord\":";if(r.hasStart)o<<r.start;else o<<"null";
            o<<",\"cameraInfoSlot\":";if(r.infoRef)o<<r.infoRef-1;else o<<"null";
        }else if(r.kind>=Kind::Zero&&r.kind<=Kind::Kill){
            o<<",\"callerRva\":"<<r.caller<<",\"journal\":"<<r.subject<<",\"value\":"<<r.value;
        }
        if(r.kind==Kind::Render){
            o<<",\"viewport\":"<<v.index<<",\"managerGeneration\":"<<v.managerGeneration<<",\"valid\":"<<v.valid;
            if(v.valid){
                o<<",\"position\":";array(v.position);o<<",\"forward\":";array(v.forward);
                o<<",\"xyzw\":";array(v.rotation);o<<",\"fov\":";number(v.fov);
                if(p.roots){
                    const float dx=p.attacker[0]-p.victim[0],dz=p.attacker[2]-p.victim[2];
                    const float side=dz*(v.position[0]-p.victim[0])-dx*(v.position[2]-p.victim[2]);
                    o<<",\"pairSide\":";number(side);
                }
            }
            o<<",\"stackRead\":"<<v.stack<<",\"head\":";control(v.head);o<<",\"next\":";control(v.next);
        }
        if(v.request)o<<",\"managerRequest\":{\"selectorRva\":"<<v.pending<<",\"selector\":\""
            <<Selector(v.pending)<<"\",\"fileRva\":"<<v.source<<",\"line\":"<<v.line<<",\"functionRva\":"<<v.function<<'}';
        o<<'}';
    }
    o<<"]}";
}
}
