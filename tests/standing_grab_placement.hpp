#pragma once
#include "standing_reference.hpp"

namespace standing_grab_placement_tests {
using namespace standalone::bystander;

inline Frame Standing(){
    auto f=r232_tests::Example();
    f.move.move=f.move.enemyMove=standalone::r97_melee::StandingFrontEntry;
    f.move.target.spawner=standalone::infected_navigation::ClickerSpawner;
    return f;
}

inline void Controls(bool host){
    const auto f=r232_tests::Exchange(Standing(),host).frame;
    const Roots owner{*f.grabbedPlayer,f.infected};
    Roots shown=owner;
    shown[1].position[0]+=2.f;
    shown[0].rotation=r207_tests::Root(0,0,0,-44.f).rotation;
    Roots local=shown,target=owner;
    Check(!GrabEntrance(f,true,true,true,shown,local,target)&&local==shown&&target==owner,
          "two fresh signed standing roles can acquire a displaced copy");
    target=shown;
    Check(!GrabEntrance(f,true,true,false,shown,local,target)&&target==owner,
          "the measured two-role entrance also works while clip alignment is unavailable");
    for(bool stale:{false,true}){
        auto incomplete=f;
        if(!stale)incomplete.grabbedPlayer.reset();
        target=owner;local=shown;
        Check(GrabEntrance(incomplete,!stale,true,true,shown,local,target)!=nullptr&&
              GrabEntrance(incomplete,!stale,true,false,shown,local,target)!=nullptr,
              "a legacy or expired packet cannot bypass the standing reference gate");
        local=owner;
        Check(!GrabEntrance(incomplete,!stale,true,true,owner,local,target),"matching authored roots remain usable");
    }
    local=shown;target=owner;
    Check(GrabEntrance(f,true,false,true,shown,local,target)!=nullptr,"other archetypes retain the standing reference test");
    auto ended=f;ended.released=true;
    Check(GrabEntrance(ended,true,true,true,shown,local,target)!=nullptr,"an END cannot reacquire either role");
    auto changed=f;changed.move.ticket.generation[1]=0;
    Check(GrabEntrance(changed,true,true,true,shown,local,target)!=nullptr,"both performer generations are required");

    GrabPlacement placement;
    for(unsigned i=0;i<2;++i){
        const auto first=placement.Draw(i,f,true,true,shown[i],shown[i]);
        Check(first==owner[i],"each role acquires its own measured root");
        auto clip=shown[i];clip.position[1]+=.08f;
        const auto advance=placement.Draw(i,f,false,true,clip,shown[i]);
        Check(advance&&std::abs(advance->position[1]-owner[i].position[1]-.08f)<.001f,
              "a repeated wire advances the acquired role by its own evaluated clip motion");
        auto older=f;--older.sequence;
        Check(!placement.Draw(i,older,true,false,shown[i],shown[i]),"a reordered packet cannot replace the sampled root");
    }
    const auto previous=localConflict.exchange(f.move.action);
    Lease protectedEnemy{};protectedEnemy.scope=1;protectedEnemy.action=f.move.action;
    const auto oldScope=scopeLive;scopeLive=+[](Id){return true;};
    protectedEnemy.infected=1;
    Check(!EnemyValid(protectedEnemy),"a locally committed grab denies the remote lease before any body access");
    scopeLive=oldScope;localConflict.store(previous);
}

inline void Archived(){
    wchar_t path[MAX_PATH]{};
    if(!GetEnvironmentVariableW(L"NR_CLICKER_GRAB_REPLAY",path,MAX_PATH))return;
    std::ifstream input{std::filesystem::path(path)};
    unsigned index{},count{},beforePass{},afterPass{};
    std::array<unsigned,2> seats{};
    while(input>>index){
        auto f=Standing();
        auto& s=f.move;
        unsigned revision{},host{},role{},age{};
        input>>revision>>host>>role>>s.action>>s.stage>>f.sequence>>s.target.spawner>>s.target.occurrence
             >>s.target.host>>s.target.guest>>s.ticket.allocation>>s.ticket.generation[0]>>s.ticket.generation[1]
             >>s.move>>s.enemyMove>>s.clips[0]>>s.clips[1]>>s.ticket.playerWire>>s.ticket.infectedWire>>age;
        Check(bool(input)&&revision&&index==count+1&&host<2&&role<2&&age<=150&&StandingVictimPair(s),
              "archived signed pair, role, age and move");
        s.reference=r234_tests::ReadPose(input);
        f.grabbedPlayer=r234_tests::ReadPose(input);f.infected=r234_tests::ReadPose(input);
        const auto expected=r234_tests::ReadPose(input),recorded=r234_tests::ReadPose(input);
        const auto received=r232_tests::Exchange(f,host!=0);
        const bool fresh=FreshRunnerSample(received,received.at+age,0,150);
        Roots shown{*f.grabbedPlayer,f.infected};shown[role]=recorded;
        Roots local=shown,target{};
        Check(!GrabEntrance(received.frame,fresh,true,false,shown,local,target),"archived standing entrance admits the signed pair");
        GrabPlacement placement;
        // No matching retail clip-channel sample is retained at these boundaries.
        const auto result=placement.Draw(role,received.frame,fresh,false,{},recorded);
        Check(result&&*result==target[role],"the observer selected the measured role on the authenticated wire");
        const float distance=r207_tests::Distance(*result,expected);
        const float yaw=Degrees(Yaw(*result)-Yaw(expected));
        beforePass+=r207_tests::Distance(recorded,expected)<=.30f&&Degrees(Yaw(recorded)-Yaw(expected))<=15.f;
        afterPass+=distance<=.30f&&yaw<=15.f;
        std::cout<<"standing grab replay "<<index<<" "<<distance<<" "<<yaw<<"\n";
        ++seats[host];++count;
    }
    Check(input.eof()&&count&&seats[0]&&seats[1]&&afterPass>beforePass,"archived grab windows improve with both physical owners");
    std::cout<<"PASS r287 archived clicker grab role placements on both observers "<<beforePass<<"/"<<count
             <<" to "<<afterPass<<"/"<<count<<" within 0.30 m and 15 degrees\n";
}
inline void TakeoverEvidence(){
    using Rows=standalone::tw_player_paired::State;
    const ActorRow enemy{19,20,21,22},player{29,30,31,32};
    grab_selection::Observation rows{};rows.action.live=11;
    const auto membership=[&]{return std::string_view(grab_selection::Membership(rows,enemy,player));};
    Check(membership()=="unreadable","a missing selection read cannot prove local enrollment");
    rows.state=Rows::Ordinary;rows.rows[0].address=1;rows.rows[0].id=20;rows.rows[0].process={21,22,19};
    Check(membership()=="infected alone","only the NPC registered on the selected move");
    rows.state=Rows::Paired;rows.rows[1].address=2;rows.rows[1].id=30;rows.rows[1].process={31,32,29};
    Check(membership()=="physical and infected registered","both exact participants registered on the selected move");
    ++rows.rows[1].process.generation;
    Check(membership()=="other or incomplete registration","a recycled physical handle cannot prove enrollment");
}

inline void ArchivedReleases(){
    wchar_t path[MAX_PATH]{};
    if(!GetEnvironmentVariableW(L"NR_CLICKER_GRAB_RELEASE",path,MAX_PATH))return;
    std::ifstream input{std::filesystem::path(path)};
    unsigned index{},role{},roles{},count{};
    while(input>>index>>role){
        Check(role<2&&index==count+1,"archived release role and index");
        Handback back{};
        back.from=r234_tests::ReadPose(input);
        const auto target=r234_tests::ReadPose(input),ownerNext=r234_tests::ReadPose(input);
        Pose shown=target;back.Draw(target,1000,shown);
        const auto distance=r207_tests::Distance(shown,ownerNext),yaw=Degrees(Yaw(shown)-Yaw(ownerNext));
        Check(distance<=.30f&&yaw<=15.f,"first return command versus the independently measured next owner draw");
        std::cout<<"standing grab handback "<<index<<" "<<distance<<" "<<yaw<<"\n";
        roles|=1u<<role;++count;
    }
    Check(input.eof()&&roles==3,"actual player and infected release records were both exercised");
    std::cout<<"PASS r287 archived clicker handbacks from the two displayed roles\n";
}
inline void StandingStageEdges(bool host){
    auto held=r232_tests::Exchange(Standing(),host).frame;
    held.move.seconds={1.f,1.f};
    held.move.ticket.observedVictimPhase=.4f;
    auto next=held;++next.sequence;++next.move.stage;++next.move.ticket.allocation;
    next.move.ticket.observedVictimPhase=.5f;
    auto end=held;end.released=true;end.sequence=next.sequence+1;
    Check(EarlierStandingRelease(next,end)&&!EarlierStandingRelease(held,end),
          "a previous stage's END leaves the fresh standing pair in control");
    auto other=end;++other.move.target.occurrence;
    Check(!EarlierStandingRelease(next,other),"another occurrence has an independent release");
    Check(GrabPairSample(next)&&ContinuingGrabLayers(held.move,next.move,{.5f,.5f}),
          "the same two running clips survive an owner-confirmed standing stage refresh");
    auto recycled=next;++recycled.move.ticket.generation[1];
    Check(!ContinuingGrabLayers(held.move,recycled.move,{.5f,.5f})&&
          !ContinuingGrabLayers(held.move,next.move,{.5f,-1.f}),"both generations and both phases must agree");
    end=next;end.released=true;++end.sequence;
    Check(StandingReleaseMatches(next.move,end,next.sequence,true)&&!StandingReleaseMatches(held.move,end,held.sequence,true)&&
          !StandingReleaseMatches(next.move,end,next.sequence,false)&&!StandingReleaseMatches(recycled.move,end,next.sequence,true),
          "hand-back requires a fresh release of the exact held stage");
}
inline void Run(){
    Controls(false);Controls(true);TakeoverEvidence();Archived();ArchivedReleases();
    StandingStageEdges(false);StandingStageEdges(true);
    std::puts("PASS r305 standing grab refresh and release verify both ordered roles and the owner stage");
    std::cout<<"PASS r287 standing clicker grab roots, clip-relative travel, physical ownership and stale release guards\n";
}
}
