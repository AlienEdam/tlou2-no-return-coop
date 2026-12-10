#pragma once
#include "human_melee_load.hpp"

namespace combined_writer_tests {
using namespace human_melee_hook_tests;
namespace corpse=standalone::paired_corpse;
namespace render=standalone::rendered_native;
inline unsigned calls{};
inline U __fastcall StorePosition(U actor,const void* value){
    Check(GetLastError()==712,"transform forwards the caller's last error");
    ++calls;std::memcpy(reinterpret_cast<void*>(actor+0x130),value,12);
    SetLastError(913);return 0x6543;
}
inline void Run(bool human,const std::filesystem::path& output){
    auto f=std::make_unique<Fixture>();f->Link(false);f->Cast(0,0);
    hm::native::Configure(true);standalone::animation::fixtureBoundPose=&load::BoundPose;
    render::stockTransform[5]=StorePosition;
    const U actor=f->human.Address(),rig=f->rig[1].at(),scope=en::scopeVersion.load(),now=GetTickCount64();
    const auto view=en::book.TrialView(Spawn,0);
    const em::Room room{901,902,view.key.run,view.key.encounter};
    em::journal.SetRoom(room);
    const em::Actor watched{room,Spawn,view.peerId,view.key.id,0,f->human.handle.generation,
        human?em::Human:1u,false,actor,f->human.handle.slot,rig,f->model.at()};
    const corpse::Body victim{scope,711,view.key.id,actor,rig,watched.handle,watched.generation,false};
    // Deliberately enroll both fixtures here to exercise overlapping observers. In play
    // WatchPairedVictim enrolls infected, while the human trace checks its own family.
    corpse::journal.Arm(victim,now);
    const em::Point before{1,0,0},after{4,0,0};
    em::journal.Observe({watched,20,hm::native::Now(),before,{},1,true,true,before,before});
    corpse::journal.Draw(scope,actor,rig,watched.generation,20,now,true,{before,{0,0,0,1}});
    Put(f->manager.at()+0x48,U{21});
    const auto prior=em::journal.writerCalls[0].load();
    SetLastError(712);
    const auto returned=render::Transform<5>(actor,after.data());
    const auto error=GetLastError();
    Check(calls==1&&returned==0x6543&&error==913,"one stock transform preserves result and outgoing last error");
    Check(em::journal.writerCalls[0]==prior+1,"motion journal receives one transform");
    corpse::journal.Draw(scope,actor,rig,watched.generation,21,now+1,false,{after,{0,0,0,1}});
    em::journal.Observe({watched,21,hm::native::Now(),after,{},1,true,false,after,after},human);
    std::ofstream out(output);
    out<<"{\"stockCalls\":"<<calls<<",\"return\":"<<returned<<",\"lastError\":"<<error
       <<",\"corpse\":"<<corpse::journal.Json()<<",\"batches\":[";
    bool comma=false;em::journal.Drain([&](const std::string& batch){if(comma)out<<',';comma=true;out<<batch;return true;});
    out<<"]}";out.close();Check(out.good()&&comma,"serialize the independent observers");
}
}
