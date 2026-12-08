#pragma once
#include "../src/paired_phase_evidence.hpp"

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
    std::puts("PASS r326 terminal writer results follow the matching observer role and completed entry or release draw");
}
}
