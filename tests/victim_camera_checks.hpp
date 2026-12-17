// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/victim_camera_view.hpp"

namespace victim_camera_tests {
namespace vc=standalone::victim_camera;
namespace cam=standalone::coop_death_camera;
using vc::Id;
using vc::Kind;
using r21_enemy_evaluation_fixture::Store;
inline void Bounds(){
    vc::Journal<8,2> small;
    vc::Row r{};r.seat={21,56,7};r.tick=100;r.kind=Kind::Set;small.Put(r);
    r.tick=500;r.kind=Kind::Lock;small.Put(r);
    r.tick=525;r.kind=Kind::Detected;r.pair.allocation=8;small.Put(r);
    auto s=small.Read();
    Check(s.count==2&&s.rows.front().kind==Kind::Lock,"only the physical pre-roll within 350 ms");
    r.kind=Kind::Render;r.view.valid=true;
    for(unsigned i=0;i<100;++i){r.tick=525+i;small.Put(r);}
    s=small.Read();
    Check(s.window.samples==7&&s.window.renders==100,"bounded frame sampling");
    r.view.head.table=0x2c12978;small.Put(r);
    r.view.head.table=0x2c0e610;small.Put(r);
    s=small.Read();
    Check(s.window.samples==9&&s.overwritten==3&&s.rows.size()==8&&s.rows[1].kind==Kind::Detected&&
        s.rows.back().view.head.table==0x2c0e610,"retain first, transitions and latest");
    for(unsigned i=0;i<50;++i){r.view.head.table=1+i;small.Put(r);}
    Check(small.Read().window.samples==10,"cap rapid controller changes");
    r.kind=Kind::Protected;r.binding=41;r.episode=2;r.tick=700;small.Put(r);
    r.kind=Kind::FirstDown;small.Put(r);
    r.kind=Kind::Playback;r.tick=825;small.Put(r);
    r.kind=Kind::FirstDown;r.tick=30700;small.Put(r);
    const auto n=small.Read().count;
    r.tick=30900;small.Put(r);
    r.seat.generation++;r.kind=Kind::Render;small.Put(r);
    Check(small.Read().count==n&&small.Live(32200)&&!small.Live(32201),"same first down and tail, replacement rejected");
    r.seat.generation--;r.tick=33000;r.kind=Kind::Protected;small.Put(r);
    Check(!small.Live(r.tick),"repeat cannot restart the episode");
    r.episode=3;small.Put(r);Check(small.Read().count==1,"new episode owns a separate window");
    r.kind=Kind::Playback;small.Put(r);r.tick+=vc::WindowMs+1;small.Put(r);
    Check(!small.Live(r.tick),"hard bound without a release");
    small.enabled=false;r.kind=Kind::Zero;r.seat.generation++;small.Put(r);
    Check(small.Read().count==2,"disabled observer does nothing");
    std::puts("PASS victim camera bounded ring, pre-roll, transition sampling, handback, identity and expiry");
}
inline unsigned built{};
inline void* expectedOutput{};
inline const void* expectedInput{};
inline void __fastcall Build(void* output,const void* input,float a,float b,float c,float d){
    Check(output==expectedOutput&&input==expectedInput&&a==1&&b==2&&c==3&&d==4&&GetLastError()==163,
          "unchanged stock projection arguments and entry error");
    ++built;SetLastError(291);
}
struct Object {
    alignas(16) std::array<unsigned char,0x5600> bytes{};
    alignas(16) std::array<Id,2> slots{};
    Id address=reinterpret_cast<Id>(bytes.data());
    vc::mem::Handle handle{reinterpret_cast<Id>(slots.data()),31,0};
    Object(){
        slots[1]=address;Store(address+0x80,handle.slot);Store(address+0x94,handle.generation);
    }
};
inline void Render(){
    struct Space {
        void* memory=VirtualAlloc(nullptr,0x9300000,MEM_RESERVE,PAGE_NOACCESS);
        ~Space(){if(memory)VirtualFree(memory,0,MEM_RELEASE);}
    } space;
    const Id base=reinterpret_cast<Id>(space.memory);
    Check(base!=0,"camera fixture reserve");
    for(auto offset:{0x41227b0u,0x92b6c10u})
        Check(VirtualAlloc(reinterpret_cast<void*>(base+offset),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,"fixture page");
    const auto original=vc::mem::game;vc::mem::game=base;
    auto objects=std::make_unique<std::array<Object,4>>();
    auto& [player,manager,control,other]=*objects;
    const auto actor=standalone::r21_enemy_evaluation::PlayerId;
    Store(player.address+0xc0,actor);Store(base+0x41227b0,player.handle);
    Store(base+standalone::melee_camera_events::CameraHandles,manager.handle);
    const Id destination=manager.address+0x130;
    const Id node=manager.address+0x1400,sentinel=manager.address+0x1500;
    Store(manager.address+0x108,sentinel);Store(sentinel+8,node);Store(node+8,sentinel);
    Store(node+0x10,control.handle);Store(control.address,base+0x2c12978);
    Store(manager.address+0xb80,base+0x358abf0);Store(manager.address+0xf18,59u);
    Store(manager.address+0xf20,base+0x2b54b90);
    const vc::Vec xyz{1,2,3};const std::array<float,4> rotation{0,0,0,1};
    Store(destination,xyz);Store(destination+16,rotation);Store(destination+48,72.f);
    Store(control.address+0x2f0,xyz);Store(control.address+0x300,rotation);
    const auto saved=cam::build;cam::build=&Build;
    const auto previous=vc::rendered;vc::rendered=&vc::Render;vc::layout=true;
    const auto before=manager.bytes;
    const auto call=[&](Id output,bool primary){
        expectedOutput=reinterpret_cast<void*>(output);expectedInput=other.bytes.data();
        SetLastError(163);
        if(primary)cam::View<0x130>(expectedOutput,expectedInput,1,2,3,4);
        else cam::View<0x550>(expectedOutput,expectedInput,1,2,3,4);
        Check(GetLastError()==291,"stock projection exit error");
    };
    vc::journal.enabled=false;call(destination,true);
    vc::journal.enabled=true;
    standalone::paired_kill::Row zero{};zero.kind=standalone::paired_kill::Kind::Zero;
    zero.extra=1;zero.subject=player.address+0x5300;Store(player.address+0x610,zero.subject);
    vc::Health(zero,standalone::paired_kill::Match::Pool,21);
    call(destination,true);call(destination,false);call(other.address,true);
    auto s=vc::journal.Read();
    Check(s.window.renders==1&&s.rows.size()==2&&s.rows.front().kind==Kind::Zero&&built==4&&manager.bytes==before,
          "solo zero, exactly one primary view and no additional write");
    const auto v=s.rows.back().view;
    Check(v.valid&&v.position==xyz&&v.forward==vc::Vec{0,0,1}&&v.fov==72&&v.head.matches&&
          v.head.table==0x2c12978&&v.pending==0x358abf0,"death request cannot replace active melee evidence");
    Store(control.address,base+0x2c0e610);call(destination,true);
    Store(control.address+0x94,32u);call(destination,true);
    s=vc::journal.Read();
    Check(!s.rows.back().view.stack&&s.rows[s.rows.size()-2].view.head.table==0x2c0e610,"handoff and stale controller");
    Store(manager.address+0xb80,base+0x358c350);
    vc::BeforeSet(manager.address);vc::BeforeSet(manager.address);
    vc::Row pair{};pair.kind=Kind::Pair;pair.seat=s.window.seat;pair.tick=GetTickCount64();
    const Id word=0x33f800000ULL,selector=base+0x358bd20;
    std::array<unsigned,16> blend{};blend[13]=123;
    pair.pair.refs[1]=reinterpret_cast<Id>(&word);pair.pair.info[1]=word;
    pair.pair.phases={.4f,.5f};pair.pair.registered=pair.pair.contributing=true;
    vc::journal.Put(pair);
    const auto oldTap=vc::tap;vc::tap=&vc::Tap;
    SetLastError(277);
    vc::Request(Kind::Set,actor,31,81,base+32,72,&selector,&blend,&word,true);
    vc::Request(Kind::Lock,actor,31,82,0,14,nullptr,nullptr,nullptr,true);
    vc::Request(Kind::Lock,actor,32,83);
    Check(GetLastError()==277,"request probe preserved the stock error");
    vc::tap=oldTap;
    auto detailed=vc::journal.Read();
    const auto& set=detailed.rows[detailed.rows.size()-2];
    Check(detailed.count==s.count+4&&detailed.rows[s.count].kind==Kind::Manager&&
          detailed.rows[s.count].view.pending==0x358c350&&set.kind==Kind::Set&&set.infoRef==2&&
          set.selector==0x358bd20&&set.hasBlend&&set.blend[1]==123&&set.hasStart&&set.start==word&&
          set.pair.phases==pair.pair.phases&&detailed.rows.back().kind==Kind::Lock,
          "manager change, physical set, exact camera reference and look lock only");
    std::ostringstream out;vc::Json(out,detailed,true);
    Check(out.str().find("explosion-death")!=std::string::npos,"death selector in status");
    std::cout<<"CAMERA "<<out.str()<<'\n';
    cam::build=saved;vc::rendered=previous;vc::mem::game=original;vc::layout=false;
    std::puts("PASS victim camera solo stock projection, selector versus active control, stale handle and unchanged output");
}
inline void Run(bool on){
    Bounds();Render();
    const auto previous=vc::tap;
    // The failed-board fixture uses monotonic encounter tokens 1 and 2.
    // Run each mode in its own process so both start with unused tokens.
    vc::journal.enabled=on;vc::tap=&vc::Tap;
    R26MeleeCameraTests();finisher_camera_tests::Run();failed_encounter_camera_tests::Run();
    partner_melee_camera_tests::Run();
    vc::tap=previous;
    std::printf("PASS victim camera logging %s preserves stock arguments, errors, local look locks and partner filtering\n",on?"on":"off");
}
}
