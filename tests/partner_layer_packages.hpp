#pragma once
#include "../src/partner_layer_packages.hpp"
#include "../src/finisher_handback.hpp"
#include "tw_player_animation.hpp"

namespace partner_layer_tests {
// A complete snapshot-restore program is readable by the diagnostic walker,
// while the legacy handback classifier leaves its contribution unknown.
inline std::uintptr_t __fastcall SnapshotProgram(std::uintptr_t,std::uintptr_t,std::uintptr_t list){
    using namespace tw_player_animation_tests;
    const std::array<unsigned,8> program{0x20003,1,0x40021,0,0,0,0x20004,0};
    const auto base=Read<std::uintptr_t>(list);
    std::memcpy(reinterpret_cast<void*>(base),program.data(),sizeof(program));
    Put(list+12,static_cast<unsigned>(program.size()));
    return base+4;
}
extern "C" std::uintptr_t __fastcall NR_TestCompletedPass(std::uintptr_t,std::uintptr_t);
extern "C" const unsigned char NR_TestEndReturn;
inline void HandbackLatch(){
    using namespace tw_player_animation_tests;
    namespace p=standalone::partner_packages;
    namespace d=standalone::player_draw;
    tw_player_animation_tests::Body replica(73,source);
    const auto actor=Address(replica.object);
    std::array<d::Id,10> manager{};
    manager[9]=900;
    const auto managerPtr=Address(manager);
    players::ResetFrames();
    players::InstallFrames(Address(managerPtr)-(0x4250bb0+sizeof(void*)));
    players::BindFrameSeats(nullptr);
    players::ApplyFrame(actor,nullptr,0);
    const auto guarded=standalone::finisher_presentation::noEmptyPose.exchange(true);
    const auto tail=players::knifeReturn.load();
    const auto watch=d::watches[1].load(),ownerWatch=d::ownerPartnerWatch.exchange({});
    const auto graph=d::graphs[1].load();
    const auto oldEnd=d::NR_ProgramEnd[1].load(),oldSerial=d::NR_ProgramSerial[1].load(),oldDone=d::NR_CompletedProgram[1].load();
    const auto stock=d::NR_StockProgramEnd;
    const auto caller=d::NR_ProgramCaller.exchange(Address(NR_TestEndReturn));
    d::NR_StockProgramEnd=+[](std::uintptr_t a,std::uintptr_t b){return a==b?std::uintptr_t{1}:0;};
    std::array<std::uint16_t,4> block{5,0,0,0};
    std::array<d::Id,5> context{};
    context[4]=Address(block);
    CommandList list;
    const auto end=Address(list.words[6]);
    auto draw=[&](bool pending,bool observed,bool watching){
        p::monitor.Detach();
        if(watching){
            p::monitor.Bind(811,actor,73);
            const auto token=p::monitor.Token(actor,73);
            p::monitor.LookupResult(token,0x1520e229e6fefa31ull,0x4f0cc758,source,false,1,p::ExactPackage);
            Check(p::monitor.Watching(token),"partner package monitor armed");
        }
        const auto now=GetTickCount64();
        players::KnifeReturn state{};
        if(pending){state.actor=actor;state.control=Address(replica.control);state.at=now-1;state.programSerial=72;}
        players::knifeReturn.store(state);
        d::watches[1].store(observed?d::Watch{1,2,3,4,now+10000}:d::Watch{});
        d::NR_ProgramSerial[1]=72;d::NR_CompletedProgram[1]=71;d::NR_ProgramEnd[1]=end+32;
        d::graphs[1].store({});p::graph.store({});
        list.Clear();
        Check(players::CreateFrame(true,actor,Address(replica.control),Address(replica.ctx),Address(list.descriptor),SnapshotProgram)
              ==Address(list.words[1]),"fixture produced the stock terminal program");
        const bool published=observed&&!pending;
        Check(d::NR_ProgramEnd[1]==(published?end:0)&&d::NR_ProgramSerial[1]==(published?73u:72u)&&
              d::NR_CompletedProgram[1]==71,"r396 latch values immediately after the draw");
        Check(!observed||d::graphs[1].load().frame==manager[9],"fixture reached observed publication decision");
        Check(NR_TestCompletedPass(Address(context),end)==1&&d::NR_CompletedProgram[1]==(published?73u:71u),
              "only the r396 published terminal can complete");
        Check(p::graph.load().Completed()==(published&&watching),"package evidence follows the gameplay publication");
    };
    for(bool watching:{false,true}){
        draw(true,true,watching);
        draw(false,false,watching);
        draw(false,true,watching);
    }
    p::monitor.Detach();p::graph.store({});players::knifeReturn.store(tail);
    d::watches[1].store(watch);d::ownerPartnerWatch.store(ownerWatch);d::graphs[1].store(graph);
    d::NR_ProgramEnd[1]=oldEnd;d::NR_ProgramSerial[1]=oldSerial;d::NR_CompletedProgram[1]=oldDone;
    d::NR_StockProgramEnd=stock;d::NR_ProgramCaller=caller;
    standalone::finisher_presentation::noEmptyPose=guarded;
    players::ResetFrames();players::InstallFrames(0);
    std::puts("PASS partner package monitor preserves pending handback completion latches");
}
inline void Run(){
    HandbackLatch();
    namespace p=standalone::partner_packages;
    using F=standalone::player_draw::Fact;
    struct Backend {
        bool loaded{};unsigned wants{},queries{};
        int LoadedNamed(const char*){++queries;return loaded;}
        int WantNamed(const char*){++wants;return 1;}
    } backend;
    constexpr p::Id braid=0x1520e229e6fefa31ull;
    constexpr unsigned source=0x4f0cc758,rig=0xc2770ea0;
    auto exact=p::ExactPackage(braid,source);
    Check(exact.name&&std::string_view(exact.name)=="anim-abby-player-braid-collider"&&
        !p::ExactPackage(braid,source+1).name,"package source must match the clip");
    for(auto name:{"anim-abby-player-gestures","anim-abby-player-hands","anim-ellie-player-throw","anim-shared-player-rope"})
        Check(p::Allowed(name),"catalogued player family");
    for(auto name:{"anim-melee-abby-t2","anim-ellie-player-facial","hacked-player","level-player-room"})
        Check(!p::Allowed(name),"unrelated package refused");
    p::Monitor tracker;
    tracker.Bind(1,100,7);
    auto token=tracker.Token(100,7);
    tracker.LookupResult(token,braid,source,rig,false,10,p::ExactPackage);
    tracker.Held(token,11);tracker.Render(token,1,11,0,true);
    tracker.Poll(token,12,backend,false);
    Check(!backend.queries&&!backend.wants,"off leaves the stock backend alone");
    tracker.Poll(token,120,backend,true);
    tracker.Poll(token,240,backend,true);
    Check(backend.wants==1,"one stock want while pending");
    backend.loaded=true;tracker.Poll(token,340,backend,true);
    tracker.LookupResult(token,braid,source,rig,true,350,p::ExactPackage);
    p::Monitor::Targets target;
    Check(tracker.TargetsFor(token,target)&&target.Match(braid,source,rig)==1&&!target.Match(braid,source,rig+1),"resolved target matches both rigs");
    tracker.Held(token,360);tracker.Render(token,2,360,0,true);tracker.Render(token,3,361,1,false);tracker.Render(token,3,361,1,false);
    tracker.Detach();tracker.Render(token,4,370,1,false);
    auto state=tracker.Snapshot();auto bank=state.banks[0];
    Check(!tracker.Token(100,7)&&bank.requested==120&&bank.resident==340&&bank.held[0]==1&&bank.held[1]==1&&
        bank.empty[0]==1&&bank.empty[1]==1&&state.clips[0].firstResolved==350&&state.clips[0].draws==1,"teardown, distinct render and phase counts");
    tracker.Bind(2,200,8);auto next=tracker.Token(200,8);
    tracker.LookupResult(token,braid,source,rig,false,380,p::ExactPackage);
    Check(!tracker.Watching(next),"stale job cannot arm new run");
    tracker.LookupResult(next,braid,source,rig,false,390,p::ExactPackage);
    backend.loaded=false;tracker.Poll(next,400,backend,true);
    Check(backend.wants==1&&tracker.Snapshot().banks[0].retained,"bounded process retain survives partner teardown");
    Check(p::Blend(8,1,0.5f,false,{F::Yes,1},{F::Yes,2}).clips==3&&
        p::Blend(9,1,1.f,false,{F::Yes,1},{F::Yes,2}).clips==0&&
        p::Blend(8,1,0.f,false,{F::Yes,1},{F::Yes,2}).clips==1,"only proven output contributions");
    std::cout<<"PASS r399 partner body packages use exact bounded stock wants and trace completed draws\n";
}
}
