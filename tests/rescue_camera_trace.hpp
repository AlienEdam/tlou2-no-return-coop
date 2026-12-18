// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/rescue_camera_trace.hpp"

namespace rescue_camera_tests {
using namespace standalone::rescue_camera_trace;
inline void Run(){
    History<16> h;
    const Key helper{13,7,1,false},victim{13,8,1,true};
    auto render=[&](Id tick,Id scope=13){
        standalone::rescue_camera_trace::Sample r{};r.tick=tick;r.event="render";r.table=0x2c12978;r.matches=true;
        r.values={0.f,1.f,0.f,0.f};h.Put(scope,r);
    };
    render(12);h.Begin(helper,100);h.Begin(helper,101);
    render(99);render(102,14);render(102);
    h.End(victim,120,"wrong");h.End(helper,140,"owner-end");
    h.End(helper,160,"duplicate");render(3140);render(3141);
    const auto a=h.Read();
    Check(a.rows.size()==4&&a.rows[1].key==helper&&a.rows[3].tick==3140&&!a.gaps,
          "only matching handback starts one three-second tail");
    h.Begin(victim,3200);render(3199);render(3250);h.Stop(3260,"route-or-pause");
    render(6260);render(6261);
    const auto b=h.Read();
    Check(b.rows.size()==8&&b.rows.back().key==victim&&b.rows.back().matches,
          "victim and helper with the same press stay separate");
    std::ostringstream out;h.Json(out);
    Check(out.str().find("1065353216")!=std::string::npos&&out.str().find("route-or-pause")!=std::string::npos,
          "camera orientation and release survive status serialization");
    std::cout<<"PASS r606 rescue camera both roles, stale scope, duplicate END, abort and three-second tail\n";
    History<4> boundedHistory;
    boundedHistory.Begin(helper,10);boundedHistory.Begin(victim,20);boundedHistory.Stop(25,"scope-end");
    standalone::rescue_camera_trace::Sample r{};r.event="input";r.tick=26;boundedHistory.Put(13,r);r.tick=3026;boundedHistory.Put(13,r);
    const auto c=boundedHistory.Read();
    Check(c.total==5&&c.rows.size()==4&&c.rows.front().serial==2&&c.rows.back().key==victim&&
        std::string_view(c.rows.front().event)=="superseded"&&!c.gaps,"bounded ordered rotation");
    using S=standalone::impact::Site;
    Check(Relevant(S::Reset)&&Relevant(S::Lock)&&Relevant(S::Input)&&Relevant(S::Direct)&&
          Relevant(S::Animated)&&Relevant(S::Render)&&Relevant(S::Set)&&!Relevant(S::BeforeMix),
          "camera events independent of unrelated partner impacts");
    std::cout<<"PASS r606 supersession, disconnect, ordered rotation and camera event selection\n";
}
}
