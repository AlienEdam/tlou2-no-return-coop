#pragma once
#include "infected_body_archive.hpp"

namespace infected_render_tests {
inline void Run(){
    namespace hm=standalone::host_motion;
    namespace wave=standalone::wave_spawns;
    using namespace body_archive;
    auto ledger=std::make_unique<wave::Ledger>();
    for(const auto& life:Lives){
        const wave::Scope room{life.hostBoot,life.guestBoot,life.run,life.encounter};
        ledger->Link({},false);ledger->Link(room,false);
        const auto lane=Id{99};
        if(life.early){
            Check(life.binding>=life.constructor&&ledger->Wait(room,life.constructor,lane,life.spawner,true,15000),
                  "an early VM request yields before committing its random body");
            Check(ledger->Wait(room,life.binding,lane,life.spawner,true,60000),"pending host recipe keeps the same coroutine open");
        }
        Check(!ledger->Wait(room,life.binding,lane,life.spawner,false,60000),"complete reservation releases the coroutine");
    }
    const wave::Scope room{11,22,1,1};ledger->Link(room,false);
    Check(ledger->Wait(room,100,1,54,true,15000)&&ledger->Wait(room,15099,1,54,true,15000)&&
          !ledger->Wait(room,15100,1,54,true,15000),"bounded no-birth fallback");
    body_archive::Playback();
    hm::History stream;hm::Render render;
    Check(stream.Push(r347_tests::Source(1,100000,0))&&stream.Push(r347_tests::Source(2,130000,1)),"two authenticated roots");
    const auto first=render.Select(stream,8,hm::Owner::Ordinary,140000,140000);
    Check(stream.Push(r347_tests::Source(3,141000,.9f)),"mid-render packet");
    for(unsigned i=0;i<10;++i){
        const auto next=render.Select(stream,8,hm::Owner::Ordinary,142000+i,142000+i);
        Check(next.pose.position==first.pose.position&&next.pose.rotation==first.pose.rotation&&next.upper.sequence==first.upper.sequence,
              "all ordinary spatial submissions select one complete pose");
    }
    // A newer waypoint, a reset in the input history, or the freshness deadline
    // arriving between two native submissions must not split one ordinary render.
    stream.Reset(3);Check(stream.Push(r347_tests::Source(4,142100,12)),"new authenticated location");
    Check(render.Select(stream,8,hm::Owner::Ordinary,142200,290000).pose==first.pose,"latched render survives input reset and age boundary");
    for(auto who:{hm::Owner::Signed,hm::Owner::Physics,hm::Owner::Attached}){
        Check(!render.Select(stream,8,who,290500,290500).Ready(),"immediate physical takeover inside render");
        const auto release=render.Select(stream,8,hm::Owner::Ordinary,291000,291000);
        Check(release.pose.position[0]==12.f&&release.upper.sequence==4,"instant handback to latest authenticated pose");
    }
    std::puts("PASS r353 one ordinary pose per render, no extrapolation and immediate signed handback");
}
}
