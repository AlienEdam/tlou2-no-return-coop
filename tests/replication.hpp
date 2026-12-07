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
    for(unsigned seat=0;seat<2;++seat){
        Stage stage{};stage.victim=1;stage.clips=kills[0];stage.target={5,10,13,1};
        stage.action=400;stage.stage=408;stage.ticket.allocation=408;stage.ticket.generation={7,8};
        stage.reference={{-68.22927f,.0427575f,134.62370f,1},{0,-.92007345f,0,.39174586f}};
        const Roots owner{{{{-68.67370f,.047011f,133.94496f,1},{0,.39196849f,0,.91997862f}},
                           {{-68.22588f,.044131f,134.63788f,1},{0,.91997868f,0,-.39196846f}}}};
        const auto peerId=seat?stage.target.host:stage.target.guest;
        Check(peerId&&SameTerminal(stage,stage),"each initiating seat retains the paired allocation");
        for(unsigned role=0;role<2;++role){
            Pose offset{},shown{};ClipRoot placement{};
            Check(pair_alignment::Relative(stage.reference,owner[role],offset),"owner role in signed reference");
            Check(placement.World(stage.reference,0,[&](float,Pose& out){out=offset;return true;},shown)&&
                  pair_alignment::SamePlayerPose(shown,owner[role],.000001f,.999999f),"independent role world solve on the signed reference");
        }
        auto grab=stage;grab.target.occurrence=3;
        Check(!SameTerminal(stage,grab),"overlapping grab cannot acquire the outgoing reference");
        ++stage.ticket.generation[1];Check(!SameTerminal(stage,grab),"reused victim cannot inherit a role");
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
    enemy_roots::StalkerDisplay display;
    const auto step=display.Place({prior->position,prior->rotation},{host.position,host.rotation},27744,392987703,false);
    Check(enemy_roots::Distance(step,{last.position,last.rotation})<.15f&&
          enemy_roots::Distance(step,{stock.position,stock.rotation})>9.f,"steady host resumes from the verified ordinary draw");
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
    Check(ended.victimReleased&&!ended.wait&&ended.endedMove==action.move,"one victim exit while the attacker still plays");
    NativeDeathDelays::Subjects pending{};Check(delays.PendingSubjects(pending)==1&&pending[0]==victim,"observe native death after release");
    int cancelled{},debited{};
    const auto read=[&]{return ClassifyNativeDeath(55,victim.generation,NativeDeathObservation{reallocated,2,false,true,true},
        [&](auto o){return std::optional{delays.Observe(victim,o,at+2126)};},[]{return true;});};
    auto settled=SettlePeerDeath({},read,[&](auto){++cancelled;return true;},[&]{++debited;return true;},[](bool){return true;});
    Check(settled.issued&&debited==1&&cancelled==0&&!delays.Observe(victim,{action,2},at+2200).endedMove,"no attacker cancellation or duplicate role end");
    NativeDeathDelays limited;
    limited.Observe(victim,{action,2,false,true},at);
    const auto timeout=limited.Observe(victim,{action,2,false,true},at+4000);
    Check(timeout.victimReleased&&timeout.limit,"a timed-out terminal hold never cancels the surviving attacker");
    delays.Forget(victim.id);Check(!delays.PendingSubjects(pending),"native death retires the credited generation");
    std::cout<<"PASS r271 credited terminal victim releases once and preserves the attacker\n";
}
}
