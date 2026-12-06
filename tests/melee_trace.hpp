#pragma once
#include "bystander_routes.hpp"
#include "../src/melee_trace_client.hpp"
#include <cstdlib>
#include <filesystem>

namespace r225_tests {
namespace mt=standalone::melee_trace;
namespace by=standalone::bystander;
using mt::U;
inline void Pins(const wchar_t* file){
    HANDLE f=CreateFileW(file,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    Check(f!=INVALID_HANDLE_VALUE,"archived trace image");
    HANDLE map=CreateFileMappingW(f,nullptr,PAGE_READONLY|SEC_IMAGE,0,0,nullptr);Check(map!=nullptr,"trace image mapping");
    auto address=MapViewOfFile(map,FILE_MAP_READ,0,0,0);Check(address!=nullptr,"trace retail view");
    constexpr U all=(U{1}<<mt::TapCount)-1;
    Check(mt::VerifyPins(mt::Word(address),"5bab2dccf313b1b89f41957aab679a618be8a135e65cff9bfd40ce0069ec8d31")==all,"every trace RVA full pin");
    Check(!mt::VerifyPins(mt::Word(address),"wrong image"),"refuse other game");
    for(unsigned i=0;i<mt::TapCount;++i){auto wrong=mt::pins[i].bytes;wrong.back()^=1;
        Check(!mt::MatchPin(static_cast<mt::Tap>(i),wrong.data()),"mismatched final byte disables individual tap");}
    UnmapViewOfFile(address);CloseHandle(map);CloseHandle(f);
}
inline void Routes(){
    r195_tests::Observer o;by::AttackRoutes routes;routes.Reset(o.scope);
    auto move=o.Opening(20,nr_runner::Sid("switchblade-light-attack-1"));r224_tests::Performers(move);
    routes.episodes.Begin(11,12,1);
    Check(routes.Receive(o.scope,move,{},true,true).NativePair(),"first P2 episode native");
    auto follow=r195_tests::Next(move,move.name);r224_tests::Performers(follow);
    Check(routes.Receive(o.scope,follow,{},true,true).NativePair(),"chain holds its signed route");
    ++follow.serial;follow.ended=true;follow.performers.reset();
    Check(routes.Receive(o.scope,follow,{},true,true).NativePair(),"END holds route without performers");
    move.episode=move.serial=40;r224_tests::Performers(move,true);
    Check(routes.Receive(o.scope,move,{},false,true).Bystander(),"infected-led grab bypasses alternator");
    move.episode=move.serial=50;r224_tests::Performers(move);
    Check(routes.Receive(o.scope,move,{},false,true).Bystander(),"second P2 episode bystander");
    move.episode=move.serial=60;Check(routes.Receive(o.scope,move,{},true,true).NativePair(),"third P2 episode native");
    move.episode=move.serial=70;Check(routes.Receive(o.scope,move,{},false,true).Bystander(),"fourth P2 episode bystander");
    routes.episodes.Begin(11,12,2);move.episode=move.serial=90;
    Check(routes.Receive(o.scope,move,{},true,true).NativePair(),"new run starts with native");
    move.episode=move.serial=92;Check(routes.Receive(o.scope,move,{},false,false).NativePair(),"manual mode 0");
    move.episode=move.serial=94;Check(routes.Receive(o.scope,move,{},true,false).Bystander(),"manual mode 1");
}
inline void Run(){
    wchar_t retail[MAX_PATH]{};if(GetEnvironmentVariableW(L"NR_R225_RETAIL",retail,MAX_PATH))Pins(retail);
    Routes();mt::Ring ring{};mt::EdgeSlot slots[4]{};Check(mt::Own(ring,77)&&!mt::Own(ring,78),"ring has one producer");
    for(U i=1;i<=7;++i)mt::Write(ring,slots,mt::EdgeSlot{{0,0,1,0,i},0,0,i});
    Check(ring.write==7&&ring.high==4&&ring.drops==3&&ring.lostFirst==1&&ring.lostLast==3&&slots[2].p.seq==7,"wrap counts and lost interval");
    auto s=std::make_unique<mt::Store>();LARGE_INTEGER freq{};QueryPerformanceFrequency(&freq);
    s->h.magic=mt::Magic;s->h.version=mt::Schema;s->h.size=sizeof(mt::Header);s->h.frequency=freq.QuadPart;s->h.pid=GetCurrentProcessId();
    s->h.birth=standalone::freeze::Birth(GetCurrentProcess());s->h.enabled=(U{1}<<mt::TapCount)-1;s->h.verified=s->h.requested=s->h.enabled;
    std::memset(s->h.plugin,'a',64);std::memset(s->h.image,'b',64);
    mt::memory.store(s.get());mt::PosePair p{};p.parts[0].p.kind=p.parts[1].p.kind=mt::Geometry;
    p.parts[1].p.flags=1;p.parts[0].v[0]=p.parts[1].v[0]=77;p.parts[0].v[1]=p.parts[1].v[1]=2;
    p.parts[0].p.qpc=p.parts[1].p.qpc=mt::Now();
    mt::SubmitPose(p);mt::Frame();
    Check(s->h.rings[8].write==2&&s->poses[0].p.check==mt::Check(s->poses[0])&&s->poses[1].v[0]==77,"multi-slot native round trip");
    mt::Budget b;Check(mt::Reserve(b,64,s->h.frequency)&&!mt::Reserve(b,1,s->h.frequency),"64 record limit");
    b.records=0;b.ticks=s->h.frequency/4000;Check(!mt::Reserve(b,1,s->h.frequency),"250 us stop");
    mt::workerThread=UINT32_MAX;mt::currentScope=1;
    struct DummyActor {unsigned char prefix[0x94]{};unsigned generation{2};} actor;
    mt::Track(0,mt::Word(&actor),99,2);
    std::array<U,1000> costs{};
    for(auto& us:costs){
        U begin=mt::Now();
        for(unsigned i=0;i<8;++i){mt::Call edge(mt::Intent,mt::Word(&actor),i,0,0,nullptr);edge.Result(i);}
        mt::SubmitPose(p);mt::Frame();us=(mt::Now()-begin)*1000000/s->h.frequency;
    }
    mt::RoomState(19,false,21,22,1,2);mt::Frame();
    const mt::Key key{19,6,6,15,23,31,32,0,1,81,6,12};
    const mt::View view{key,mt::Word(&actor),99,2,0,0,0,0,mt::Last,1150,1000};
    mt::windows[0].Put(view);
    struct TestPose {std::array<float,3> position{};std::array<float,4> rotation{0,0,0,1};} rig;
    mt::OrdinaryTarget(0,19,mt::Word(&actor),2,1000,mt::Label("world pose"),100,rig);
    const auto firstSlot=s->h.rings[8].write;
    for(U render=100;render<=103;++render)mt::ExistingDraw(0,19,mt::Word(&actor),99,2,render,rig,1000+render-100);
    mt::Frame();
    Check(s->h.rings[8].write==firstSlot+6,"first ordinary draw and exactly two consecutive successors");
    Check(s->poses[firstSlot%mt::PoseCount].v[17]==mt::OrdinaryDraw&&s->poses[(firstSlot+2)%mt::PoseCount].v[17]==mt::Following,
          "hand-back masks use native render IDs");
    std::sort(costs.begin(),costs.end());
    std::cout<<"r225 trace benchmark us 1000 frames, 8 entry/exit pairs and one two-slot sample: p50="<<costs[499]<<" p99="<<costs[989]<<" max="<<costs.back()<<"\n";
    char destination[MAX_PATH]{};
    if(GetEnvironmentVariableA("NR_R225_FIXTURE",destination,MAX_PATH)){
        std::ofstream out(destination,std::ios::binary);out.write(reinterpret_cast<const char*>(s.get()),sizeof(*s));Check(bool(out),"C++ encoded trace fixture");
    }
    mt::memory=nullptr;mt::currentScope=0;mt::workerThread=0;
    std::cout<<"PASS r225 melee trace rings, retail pins, frame budget and alternating signed episodes\n";
}
}
