#pragma once
#include "../src/host_motion_timing.hpp"
#include <fstream>
#include <iomanip>
#include <stdexcept>

namespace host_timing_tests {
namespace hm=standalone::host_motion;
namespace ht=standalone::host_timing;
inline void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
inline hm::Source Source(hm::Time sequence,hm::Time now,unsigned stamp,float x){
    hm::Source s{};s.sequence=sequence;s.captured=stamp;s.received=now;s.pose.position[0]=x;return s;
}
inline void Run(){
    hm::History history;ht::Playback playback;
    const auto packet=[&](unsigned seq,hm::Time now,unsigned stamp,float x){
        auto s=Source(seq,now,stamp,x);if(!history.Push(s))return false;
        playback.clock.Packet(s);return true;
    };
    const unsigned origin=0xffff0000u;
    Check(packet(1,1000000,origin,0),"seed authenticated track");
    Check(playback.clock.delay==42000,"start 42 ms behind");
    playback.clock.Clip(1,1,origin);
    Check(packet(2,1030000,origin+30000,.3f)&&packet(4,1091000,origin+90000,.9f),"lost packet and wrapped capture");
    Check(!packet(3,1092000,origin+60000,20),"reordered and duplicate cannot rewind the track");
    playback.clock.Clip(1,1,origin+45000);
    auto first=playback.Select(history,1,1091000,1091000);
    Check(first.Ready()&&first.capture==origin+45000&&std::abs(first.pose.position[0]-.45f)<.00001f,"body clamps to the already received animation edge");
    playback.clock.Clip(1,1,origin+90000);
    const auto second=playback.Select(history,2,1107000,1107000);
    Check(second.capture-origin>=45000&&second.capture-origin<=63000,"causal forward clock has bounded slew");
    const auto after=playback.Select(history,3,1180000,1180000);
    Check(after.pose.position[0]<=.90001f,"pause holds at the received endpoint");
    Check(!playback.Select(history,4,1250000,1250000).Ready(),"paused host expires");
    history.Reset();playback.Reset();
    Check(!playback.clock.latest&&!playback.clock.HaveClips()&&!playback.handback.drawFrame,"reconnect clears both timelines and the prior rig");
    Check(packet(1,2000000,7,77),"recycled enemy accepts its new first sequence");
    const auto recycled=playback.Select(history,1,2000000,2000000);
    Check(recycled.Ready()&&recycled.pose.position[0]==77,"recycled enemy starts at its own position");
    ht::Playback independent;
    Check(!independent.clock.latest&&!independent.handback.active,"separate clock per enemy");
}
inline void BlendControls(){
    ht::Handback h;hm::Pose drawn{},target{};drawn.rotation={0,0,0,1};target.position={.27f,0,0};
    target.rotation={0,.19866933f,0,.98006658f};hm::Pose result{};
    h.Draw(10,1000000,drawn);h.pending=true;
    Check(h.Apply(11,1016000,target,result)&&result==drawn&&h.started==1,"first handback is exactly the last displayed transform");
    auto prev=result;
    for(unsigned i=1;i<=5;++i){
        Check(h.Apply(11+i,1016000+16000*i,target,result),"bounded blend follows target");
        Check(ht::Distance(prev,result)<=.0961&&ht::Angle(prev,result)<=.1281,"linear and angular speed bounded");prev=result;
    }
    Check(!h.active&&h.finished==1&&result==target,"short blend finishes");
    h.Draw(18,1110000,drawn);h.pending=true;h.Apply(19,1126000,target,result);h.Stop();
    Check(!h.active&&h.cut==1,"attack during blend revokes the pose immediately");
    h.Draw(20,1142000,drawn);h.pending=true;target.position[0]=2;
    Check(!h.Apply(21,1158000,target,result)&&h.large==1&&!h.active,"large gap explicitly requests ordinary correction");
    h.pending=true;Check(!h.Apply(26,1180000,target,result)&&h.missing==1,"stale or missing final draw cannot seed a blend");
}
inline void Controls(){
    Run();BlendControls();
    std::puts("PASS r363 causal shared infected clock and bounded drawn-pose handback");
}
// One actor per reset. Media observations and draws are fed in receiver-time
// order by the archive adapter. The measured host track never enters this file.
inline void Replay(const char* source,const char* destination){
    std::ifstream in(source);std::ofstream out(destination);
    Check(in.good()&&out.good(),"open infected timing replay");out<<std::setprecision(10);
    hm::History history;ht::Playback playback;char op{};hm::Time previous{};
    while(in>>op){
        if(op=='R'){history.Reset();playback={};previous=0;continue;}
        hm::Time now{};in>>now;Check(now>=previous,"stream in arrival order");previous=now;
        if(op=='P'){
            hm::Source s{};s.received=now;in>>s.sequence>>s.captured>>s.age;
            for(auto& v:s.pose.position)in>>v;
            for(auto& v:s.pose.rotation)in>>v;
            if(history.Push(s))playback.clock.Packet(s);
        }else if(op=='A'){
            unsigned stamp{};in>>stamp;playback.clock.Clip(1,1,stamp);
        }else if(op=='D'){
            hm::Time frame{};unsigned ordinary{};hm::Pose drawn{};
            in>>frame>>ordinary;for(auto& v:drawn.position)in>>v;for(auto& v:drawn.rotation)in>>v;
            hm::Choice c{};
            if(ordinary)c=playback.Select(history,frame,now,now);else playback.Yield(true);
            const auto actual=c.Ready()?c.pose:drawn;
            playback.handback.Draw(frame,now,actual);
            const auto& h=playback.handback;
            out<<c.Ready()<<' '<<c.capture<<' '<<playback.clock.DelayAt(now,c.capture);
            for(float v:actual.position)out<<' '<<v;
            for(float v:actual.rotation)out<<' '<<v;
            out<<' '<<h.started<<' '<<h.finished<<' '<<h.cut<<' '<<h.large<<'\n';
        }else throw std::runtime_error("unknown timing replay event");
        Check(in.good(),"complete timing event");
    }
    Check(in.eof()&&out.good(),"complete infected timing replay");
}
}
