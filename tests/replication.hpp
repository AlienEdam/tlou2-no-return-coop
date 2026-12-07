#pragma once
#include "../src/terminal_tracks.hpp"
#include "../src/bystander_pair.hpp"
#include "../src/ordinary_locator.hpp"
#include "../src/enemy_root_follow.hpp"
#include "../src/lib/run-join/encounter-join/peer_death_melee.hpp"

namespace replication_tests {
inline void Run(){
    using namespace standalone;
    using namespace bystander;
    const std::array<terminal_tracks::Pair,3> kills{{
        {7387224604796272716ULL,4653507054518988033ULL},
        {12314095297156887647ULL,1557043613579379574ULL},
        {2390677971123262123ULL,14277101488118004634ULL}}};
    for(const auto& clips:kills)Check(terminal_tracks::Matches(clips),"both authored killing tracks agree");
    Check(!terminal_tracks::Matches({kills[0][0],kills[2][1]})&&
          !terminal_tracks::Matches({4553070546922064356ULL,3705708952127952457ULL}),"different victim and successor grab preserve their own stage");
    Check(!terminal_tracks::Matches({kills[0][1],kills[0][0]}),"reversing the registered tracks changes the signed roles");
    FinalRoleDraws exits;
    exits.Observe(1,110,1.f);exits.Observe(0,110,.7f);
    Check(!exits.Passed(1,110)&&exits.Passed(1,111)&&!exits.Passed(0,111),"victim receives its final draw while attacker continues");
    exits.Observe(0,114,1.f);
    Check(!exits.Passed(0,114)&&exits.Passed(0,115),"attacker remains owned through its own last evaluated draw");
    // Separate owner entry and last-placement samples from the r268 signed stages.
    struct Capture {Id ticket;unsigned occurrence;Pose reference;Roots entry,exit;};
    const std::array<Capture,3> captures{{
        {408,1,Pose{{-68.2292709f,0.04275753f,134.623703f,1},{0.0f,-0.92007345f,0.0f,0.39174587f}},
         {Pose{{-68.6736984f,0.04701101f,133.944962f,1},{0.0f,0.39196849f,0.0f,0.91997862f}},
          Pose{{-68.2258759f,0.04413079f,134.637878f,1},{0.0f,0.91997868f,0.0f,-0.39196846f}}},
         {Pose{{-68.6736984f,0.04701101f,133.944962f,1},{0.0f,0.39196849f,0.0f,0.91997862f}},
          Pose{{-68.2297211f,0.0470088f,134.633957f,1},{0.0f,0.91997868f,0.0f,-0.3919684f}}}},
        {1699,3,Pose{{-68.3760529f,0.04058832f,137.817825f,1},{0.0f,-0.9682858f,0.0f,0.2498451f}},
         {Pose{{-68.6953735f,0.04498272f,137.236938f,1},{0.0f,0.35189146f,0.0f,0.93604082f}},
          Pose{{-68.3516159f,0.04168816f,137.833267f,1},{0.0f,0.93604082f,0.0f,-0.35189149f}}},
         {Pose{{-68.6953735f,0.04498272f,137.236938f,1},{0.0f,0.35189146f,0.0f,0.93604082f}},
          Pose{{-68.3607407f,0.04523493f,137.828079f,1},{0.0f,0.93604082f,0.0f,-0.35189149f}}}},
        {2278,0,Pose{{-66.1009827f,0.04732597f,136.330933f,1},{0.0f,-0.99741101f,0.0f,-0.0719116f}},
         {Pose{{-65.9469681f,0.07375767f,135.70372f,1},{0.0f,0.16189f,0.0f,0.98680878f}},
          Pose{{-66.0700302f,0.04732597f,136.374695f,1},{0.0f,0.98680878f,0.0f,-0.16189005f}}},
         {Pose{{-65.9052353f,0.0719359f,135.731522f,1},{0.0f,0.16189f,0.0f,0.98680878f}},
          Pose{{-66.0700302f,0.04732597f,136.374695f,1},{0.0f,0.98680878f,0.0f,-0.16189005f}}}},
    }};
    for(unsigned seat=0;seat<2;++seat)for(size_t j=0;j<captures.size();++j){
        const auto& record=captures[j];
        bystander::Stage stage{};stage.victim=1;stage.clips=kills[j];
        stage.target={5,10,13,static_cast<std::uint16_t>(record.occurrence)};
        stage.stage=record.ticket;stage.action=record.ticket-1;stage.ticket.allocation=record.ticket;
        stage.ticket.generation={7,8};stage.reference=record.reference;
        const auto localId=seat?stage.target.host:stage.target.guest;
        Check(localId==static_cast<Id>(seat?10:13)&&SameTerminal(stage,stage),"each initiating seat selects its own occurrence");
        for(unsigned role=0;role<2;++role){
            Pose offset{},shown{};ClipRoot placement{};
            Check(pair_alignment::Relative(stage.reference,record.entry[role],offset),"owner role in signed reference");
            const auto aligned=[&](float,Pose& out){out=offset;return true;};
            Check(placement.World(stage.reference,0,aligned,shown)&&
                  pair_alignment::SamePlayerPose(shown,record.entry[role],.000001f,.999999f),"signed entry world solve");
            Check(placement.World(stage.reference,1,aligned,shown)&&
                  pair_alignment::SamePlayerPose(shown,record.exit[role],.09f,.99144486f),"stationary role fixture fits independent last placement");
        }
        auto grab=stage;grab.target.occurrence=static_cast<std::uint16_t>(record.occurrence+1);
        Check(!SameTerminal(stage,grab),"overlapping grab cannot acquire the outgoing reference");
        auto recycled=stage;++recycled.ticket.generation[1];
        Check(!SameTerminal(stage,recycled),"reused victim cannot inherit a role");
    }
    std::cout<<"PASS r271 signed terminal roles retain their reference and release independently\n";

    using ordinary_locator::StalkerDrawHistory;
    StalkerDrawHistory draws;
    const Pose last{{-65.163f,.194f,147.966f,1},{0,0,0,1}};
    const Pose stock{{-72.155f,-.115f,154.400f,1},{0,0,0,1}};
    const Pose host{{-65.058f,.194f,147.868f,1},{0,0,0,1}};
    draws.Observe(27743,last);draws.Observe(27744,stock);
    const auto* prior=draws.Prior(27744);
    Check(prior&&*prior==last&&!draws.Prior(27747),"displaced same-frame rig is not the previous drawn origin");
    enemy_roots::OrdinaryDisplay display;
    const auto step=display.Place({prior->position,prior->rotation},{host.position,host.rotation},27744,392987703,false);
    Check(enemy_roots::Distance(step,{last.position,last.rotation})<.15f&&
          enemy_roots::Distance(step,{stock.position,stock.rotation})>9.f,"steady host resumes from the verified ordinary draw");
    using Performer=enemies::ClickerPerformer;
    Check(!enemies::MayPresentOrdinary(true,Performer::Committed)&&!enemies::MayPresentOrdinary(true,Performer::Unknown)&&
          enemies::MayPresentOrdinary(true,Performer::Free),"native performer retains the rig until a verified free draw");
    ordinary_transition::GapWriters writes;writes.afterFrame=27743;
    ordinary_transition::WriterSample writer{"body locator",17,123,0,392987703,27744};
    writer.rigBefore=writer.rigAfter=ordinary_transition::XYZ{0,0,0};writes.Observe(writer);
    writer.name="first measured rig write";writer.rigAfter=ordinary_transition::XYZ{.14f,0,0};writes.Observe(writer);
    writer.name="larger later write";writer.rigAfter=ordinary_transition::XYZ{1,0,0};writes.Observe(writer);
    Check(writes.firstRigChange.caller==17&&std::string_view(writes.firstRigChange.name)=="first measured rig write",
          "first moving draw remains distinct from the largest later write");
    auto journal=std::make_unique<ordinary_transition::Journal>();
    enemy_animation::Map mapped{};mapped.id=103;mapped.scope=18;mapped.spawner=5;mapped.generation=100984;
    journal->Recovery(mapped,27744,392987703,1,27744,392987701,0,{14,162,15,163},"prior drawn root toward host");
    const auto records=journal->RecoveriesJson();
    Check(records.find("\"copyExpiry\":163")!=std::string::npos&&records.find("\"generation\":100984")!=std::string::npos&&
          records.find("\"firstRigWriter\":\"unobserved\"")!=std::string::npos,"unsigned recovery records preserve unknown writer and both signed clocks");
    std::cout<<"PASS r271 ordinary recovery carries the preceding displayed stalker root\n";

    using namespace encounter_join;
    NativeDeathDelays delays;
    NativeDeathDelays::Subject victim{103,203,100961,3};NativeMeleeAction action{0x1234,51,9};
    const auto at=294319921ULL;
    auto started=delays.Observe(victim,{action,2,false,true},at);
    Check(started.wait&&started.startedOn==2,"first held role is bound to the credited victim");
    auto reallocated=action;++reallocated.generation;
    Check(delays.Observe(victim,{reallocated,2,false,true},at+100).wait,"the same evaluated victim track can continue on a new allocation");
    auto other=victim;++other.generation;
    Check(!delays.Observe(other,{{},0},at+200).victimReleased&&delays.Holding(victim.id),"a reused generation cannot release the victim");
    auto ended=delays.Observe(victim,{reallocated,2,false,true,true},at+2125);
    Check(ended.victimReleased&&!ended.wait&&ended.endedMove==action.move&&std::string_view(ended.roleExit)=="evaluated victim end","one victim exit while the attacker still plays");
    NativeDeathDelays::Subjects pending{};Check(delays.PendingSubjects(pending)==1&&pending[0]==victim,"observe native death after release");
    int cancelled{},debited{};
    const auto read=[&]{return ClassifyNativeDeath(55,victim.generation,NativeDeathObservation{reallocated,2,false,true,true},
        [&](auto o){return std::optional{delays.Observe(victim,o,at+2126)};},[]{return true;});};
    auto settled=SettlePeerDeath({},read,[&](auto){++cancelled;return true;},[&]{++debited;return true;},[](bool){return true;});
    Check(settled.issued&&debited==1&&cancelled==0&&!delays.Observe(victim,{action,2},at+2200).endedMove,"no attacker cancellation or duplicate role end");
    NativeDeathDelays split;
    Check(split.Observe(victim,{action,0,false,true,false,55,2},at).startedOn==2,"two registered allocations hold only the matching victim");
    const auto departed=split.Observe(victim,{{},0},at+220);
    Check(departed.victimReleased&&std::string_view(departed.roleExit)=="victim controller changed","controller exit remains distinct from a measured final phase");
    NativeDeathDelays limited;
    limited.Observe(victim,{action,2,false,true},at);
    const auto timeout=limited.Observe(victim,{action,2,false,true},at+4000);
    Check(timeout.victimReleased&&timeout.limit&&std::string_view(timeout.roleExit)=="hold limit","a timed-out terminal hold never cancels the surviving attacker");
    delays.Forget(victim.id);Check(!delays.PendingSubjects(pending),"native death retires the credited generation");
    std::cout<<"PASS r271 credited terminal victim releases once and preserves the attacker\n";
}
}
