#pragma once
#include "melee_trace.hpp"
#include "../src/wave_test.hpp"
#include <thread>

namespace r226_tests {
namespace mt=standalone::melee_trace;
namespace melee=standalone::r97_melee;
using mt::U;
inline void FiveMinutes(const std::filesystem::path& input,bool host){
    auto store=std::make_unique<mt::Store>();auto& h=store->h;LARGE_INTEGER f{};QueryPerformanceFrequency(&f);
    h.magic=mt::Magic;h.version=mt::Schema;h.size=sizeof(mt::Header);h.frequency=f.QuadPart;h.pid=host?2261:2262;h.birth=1;
    std::memset(h.plugin,'a',64);std::memset(h.image,'b',64);
    mt::memory=store.get();mt::drainCursor=0;mt::poseLedgerCursor=0;mt::workerThread=GetCurrentThreadId();
    std::ifstream in(input);U run{},enc{},player{},issuedByHost{},ended{},root{},prev{},phase{},occ{},n{};
    melee::Move m{};
    while(in>>run>>enc>>player>>issuedByHost>>m.spawner>>occ>>m.hostId>>m.guestId>>m.episode>>m.serial>>phase>>m.name>>ended>>root>>prev){
        const U scope=run*100+enc,ms=n*300000/1054;n++;const auto first=h.rings[0].write;
        mt::RoomState(scope,host,11,22,run,enc);
        m.phase={root,prev,static_cast<unsigned>(phase)};m.ended=ended;m.ordinal=static_cast<unsigned short>(occ);
        melee::RecordSignedTrace(m,ms,host==bool(issuedByHost),scope,player,!player);
        mt::Control(mt::BracketReceive,static_cast<mt::H>(player),m.serial,scope,issuedByHost);
        for(unsigned k=0;k<17;++k)mt::Control(mt::ControlAccept,0,n*17+k,ms,scope);
        for(U i=first;i<h.rings[0].write;++i){auto& slot=store->essential[i];slot.p.qpc=1+ms*h.frequency/1000;slot.p.check=mt::Check(slot);}
    }
    Check(n==1055&&!h.rings[0].drops&&!store->uncounted,"five-minute signed stage intake");
    std::vector<std::thread> jobs;for(unsigned j=0;j<24;++j)jobs.emplace_back([j]{
        for(unsigned i=0;i<32;++i){mt::Control(mt::Movement,0,j,i,0);mt::Edge(mt::Decision,0,0,0,{0,0,0,j,i},101);}
    });
    for(auto& job:jobs)job.join();
    while(mt::drainCursor<h.rings[0].write)mt::DrainProtected();
    Check(h.rings[9].write>=n+768&&!h.excess&&!h.rings[0].drops,"all 24 producer jobs retained");
    mt::Finish();std::ofstream out(input.parent_path()/(host?"trace226-host.bin":"trace226-guest.bin"),std::ios::binary);
    out.write(reinterpret_cast<const char*>(store.get()),sizeof(*store));Check(bool(out),"five minute trace persisted");
    mt::memory=nullptr;mt::currentScope=0;mt::workerThread=0;
}
inline void SoloWire(bool host){
    using namespace runner_strike_frame_tests;
    Fixture f;NativeLease lease(f,!host);auto observer=lease.link,owner=observer;owner.host=host;
    auto at=owner.at;const U scope=f.scope;
    melee::Messages tx(true),rx(true);
    auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
    auto verify=[&](auto bytes,auto tag){const auto expected=sign(bytes);return std::equal(tag.begin(),tag.end(),expected.begin(),expected.end());};
    auto advertise=[&](auto& a,auto& b,auto from,auto to){
        auto send=[&](auto bytes){return b.Receive(bytes,to,scope,at,verify);};
        a.Send(from,scope,at,sign,send,true,true,true,true,true,true,true,true,true,true,true);
    };
    melee::Move move{};move.spawner=123;move.hostId=81;move.guestId=82;move.npcAttacks=true;move.episode=1;
    move.name=777;move.phase={456,456,1};move.solo=melee::SoloStrike{46,at,35,1,7,4,5,6,false};
    Check(!tx.Publish(scope,at,move),"legacy receiver excludes a solo successor");
    advertise(tx,rx,owner,observer);advertise(rx,tx,observer,owner);
    Check(tx.SupportsSolo(scope)&&rx.SupportsSolo(scope),"bidirectional solo negotiation");
    auto bad=move;bad.solo->bodyGeneration=0;Check(!tx.Publish(scope,at,bad),"missing actor generation refused");
    bad=move;bad.phase.previous=888;Check(!tx.Publish(scope,at,bad),"wrong first predecessor refused");
    for(bool ended:{false,true}){
        move.ended=ended;Check(tx.Publish(scope,++at,move)!=0,"solo successor or END published");
        std::vector<std::uint8_t> packet;
        auto save=[&](auto bytes){if(bytes.size()==144+melee::SoloStrike::Bytes)packet.assign(bytes.begin(),bytes.end());return true;};
        tx.Send(owner,scope,at,sign,save);
        Check(!packet.empty(),"signed solo wire produced");auto corrupt=packet;corrupt.back()^=1;
        melee::Move got{};rx.Receive(corrupt,observer,scope,at,verify);Check(!rx.Take(scope,at,got),"damaged solo signature rejected");
        rx.Receive(packet,observer,scope,at,verify);rx.Receive(packet,observer,scope,at,verify);
        Check(rx.Take(scope,at,got)&&got.solo==move.solo&&got.ended==ended&&got.phase==move.phase&&!rx.Take(scope,at,got),
              "one signed observed solo stage on observer");
        auto ack=[&](auto bytes){return tx.Receive(bytes,owner,scope,at,verify);};rx.Send(observer,scope,at,sign,ack);
    }
}
inline void Run(){
    SoloWire(false);SoloWire(true);
    using namespace standalone;wave_test::Selection filter{};wave_spawns::Scope scope{7,8,1,2};
    wave_test::Counts counts{0,2,1,0,0};filter={scope,counts};
    Check(filter.MemberCount(scope,1,counts,encounter_start::Sid("npc-infected-stalker"))==3&&
          filter.MemberCount(scope,1,counts,encounter_start::Sid("npc-infected-stalker"))==1&&
          filter.MemberCount(scope,1,counts,encounter_start::Sid("npc-infected-clicker-armored"))==2&&
          filter.MemberCount(scope,1,counts,1)==1&&filter.MemberCount(scope,2,counts,1)==0&&
          filter.MemberCount(scope,1,{},1)==0,"wave-one filtering, multiplicity, and stock bypass");
    infected_archetype::Registry recipes;recipes.Begin(2);recipes.Observe(2,123,encounter_start::Sid("infected-stalker"));
    Check(recipes.Find(123)==infected_archetype::Kind::Stalker,"observed arbitrary recipe");
    recipes.Observe(2,123,encounter_start::Sid("infected-clicker"));Check(recipes.Find(123)==infected_archetype::Kind::Ambiguous,"mixed recipe");
    bystander::Roots roots{};for(auto& p:roots){p.position[3]=1;p.rotation[3]=1;}auto goals=roots;
    goals[1].position[0]=.29f;Check(bystander::WithinGrabEntrance(roots,goals),"aligned grab");
    goals[1].position[0]=3.9f;Check(!bystander::WithinGrabEntrance(roots,goals),"unresolved grab entry");
    ordinary_locator::Return glide;ordinary_locator::Pose displayed=roots[0],navigationGoal=displayed,out{};
    navigationGoal.position[0]+=5.005f;bool armed{};
    Check(ordinary_locator::GuardJump(glide,displayed,navigationGoal,false,1000,out,&armed,true)&&armed&&
          ordinary_locator::Metres(displayed,out)<.001f,"verified five-metre ordinary handoff starts at the drawn rig");
    Check(!ordinary_locator::GuardJump(glide,displayed,navigationGoal,true,1016,out,&armed,true)&&!glide.armed,
          "deliberate relocation immediately releases the continuity correction");
    player_dodge::TailProgress tail;player_dodge::Action a{};a.instance=1;a.generation=2;
    Check(tail.Advances(1,2,a,3,.4f,10)&&tail.Advances(1,2,a,3,.5f,150)&&!tail.Advances(1,2,a,3,.5f,330)&&
          !tail.Advances(1,2,a,3,1.f,340),"advancing survivor and stale tail release");
    char path[MAX_PATH]{};if(GetEnvironmentVariableA("NR_R226_INPUT",path,MAX_PATH)){FiveMinutes(path,true);FiveMinutes(path,false);}
    std::cout<<"PASS r226 wave quotas, native grab entry, live performer tail and protected five-minute signed trace\n";
}
}
