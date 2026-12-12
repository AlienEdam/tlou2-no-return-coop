#pragma once
#include "../src/paired_phase_evidence.hpp"
#include "../src/bystander_native.hpp"

namespace finisher_draw_pass_tests {
inline void Run(){
    namespace by=standalone::bystander;
    namespace ev=by::evidence;
    by::Frame f{};auto& stage=f.move;
    stage.target={8410816843716098218ULL,8419401884045833479ULL,8419401884045833479ULL,8};
    stage.move=stage.enemyMove=397205379711215632ULL;
    stage.action=stage.stage=2091;stage.victim=1;
    stage.clips={2390677971123262123ULL,14277101488118004634ULL};
    stage.ticket.playerWire=212;f.sequence=2092;
    const ev::Bodies bodies{{{10,31,12,4},{20,stage.target.host,22,5}}};
    // The independent LAN and PC1 completed infected poses for occurrence eight.
    const standalone::tw_trace::Pose lan{{-124.575508f,4.74875402f,184.846771f},{0,.984379351f,0,-.176060334f}};
    const standalone::tw_trace::Pose pc1{{-124.691795f,4.65535307f,183.431091f},{0,.216200769f,0,.976348937f}};
    ev::Journal observer,owner;
    observer.Writer(15,100,f,false,bodies,"native","unverified",-1);
    owner.Writer(17,100,f,true,bodies,"owner","native",-1);
    auto read=[&](const ev::Body&,auto& pose){pose=lan;return true;};
    observer.After(15,101,43466,1,99,read,{15,2092,"wrong body"});
    observer.After(15,101,43466,1,20,[](const auto&,auto&){return false;},{15,2092,"unreadable draw"});
    Check(observer.Json().find("\"terminalDrawPass\":[null,null]")!=std::string::npos,"no outcome without the matching completed draw");
    observer.After(15,101,43466,1,20,read,{15,2092,"enemy slot busy"});
    owner.After(17,101,40987,1,20,[&](const auto&,auto& pose){pose=pc1;return true;},{15,2092,"foreign pass"});
    const auto entry=observer.Json();
    Check(entry.find("\"terminalDrawPass\":[null,{\"scope\":15,\"wire\":2092,\"result\":\"enemy slot busy\"}]")!=std::string::npos&&
          entry.find("43466")!=std::string::npos&&entry.find("-124.575")!=std::string::npos&&
          owner.Json().find("terminalDrawPass")==std::string::npos&&owner.Json().find("-124.691")!=std::string::npos,
          "the observer result belongs to the role and frame that actually drew, independently of the physical sample");
    f.released=true;f.sequence=2097;
    observer.Writer(15,150,f,false,bodies,"native","release",-1);
    observer.After(15,152,43469,0,10,read,{0,0,"no published terminal for this body"});
    observer.After(15,153,43469,1,20,read,{15,2097,"root written and read back"});
    const auto release=observer.Json();
    Check(release.find("no published terminal for this body")!=std::string::npos&&
          release.find("\"wire\":2097,\"result\":\"root written and read back\"")!=std::string::npos&&
          release.find("unreadable draw")==std::string::npos&&release.find("wrong body")==std::string::npos,
          "the first completed release draw keeps each role's own result");
    by::Frame measured{};
    measured.move=stage;measured.move.action=1269;measured.move.stage=1454;measured.move.solved=true;measured.move.ticket.playerWire=0;
    measured.move.ticket.allocation=1454;measured.move.ticket.generation={82312,82312};
    measured.sequence=1454;measured.terminalRoles.emplace();
    for(auto& root:measured.terminalRoles->world){root.position[3]=1.f;root.rotation[3]=1.f;}
    measured.terminalRoles->wire=1454;measured.terminalRoles->render=18934;
    Check(by::MeasuredTerminalEntry(measured),"two measured roles before the player wire");
    const by::TerminalStartWait waiting{8,1454};
    Check(waiting.Matches(8,1454,measured.move,false,119,measured.move.move,stage.target,by::MeasuredTerminalEntry(measured))&&
          !waiting.Matches(8,1454,measured.move,false,0,measured.move.move,stage.target,true)&&
          !waiting.Matches(8,1454,measured.move,false,119,measured.move.move+1,stage.target,true),
          "a measured entry joins a confirmed wire only for the same move and life");
    measured.move.ticket.playerWire=119;++measured.sequence;++measured.terminalRoles->wire;
    Check(!by::MeasuredTerminalEntry(measured),"linked stages use the confirmed route");
    auto end=measured;end.sequence=1456;end.released=true;end.terminalRoles.reset();
    auto rebound=measured;++rebound.move.ticket.generation[1];
    Check(!by::RetainFinisherEndpoint(end,rebound,16)&&!by::RetainFinisherEndpoint(end,measured,151)&&
          by::RetainFinisherEndpoint(end,measured,16)&&end.terminalRoles->wire==1455&&
          !by::RetainFinisherEndpoint(end,measured,16),"END retains the last exact role pair once with its original wire");
    stage=measured.move;
    const auto gatesBefore=by::native::captureGateCount;
    const by::native::CaptureGate gate{8,stage.move,82312,0,{},0,"fixture unsigned pair"};
    by::native::NoteCaptureGate(gate,{},100);
    Check(by::native::captureGateCount==gatesBefore,"unbound capture gate cannot assign a victim");
    std::puts("PASS r418 measured terminal entry and same-life signed release");
    std::puts("PASS r326 terminal writer results follow the matching observer role and completed entry or release draw");
}
}
