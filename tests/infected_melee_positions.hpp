#pragma once

namespace infected_melee_position_tests {
namespace pd=standalone::player_dodge;
using pd::Action;
using pd::Id;
using contextual_dodge_motion_tests::Require;

inline void Run(){
    const auto flinch=nr_runner::Sid("infected-hr-head-front-c");
    const auto neckSlice=nr_runner::Sid("switchblade-neck-slice-finisher-sync");
    const auto pistolWhip=nr_runner::Sid("meatshield-abby-pistol-whip-finisher");
    const auto club=nr_runner::Sid("ellie-2h-blunt-left-ko-finisher-1-sync");
    for(const bool host:{false,true})for(unsigned seat=0;seat<2;++seat){
        const nr_enemy::Link link{111,222,6,4,8000,true,host,true};
        pd::Pair pair{};
        pair.enemy={6,4,2,standalone::runner_swing::Spawner,host?31408u:55643u,0};
        pair.peer=host?55643:31408;pair.attacker.id=32;pair.defender.id=pair.enemy.id;
        pair.attackerBody=31;pair.defenderBody=59;
        const std::array<float,3> npc{-65.71f,0.19f,117.07f},player{-65.f,0.19f,118.f};
        Action selected{},playerAction{},infectedAction{};
        unsigned checks{},reads{};
        bool staleAfterRead=false,missingPlayer=false;
        const auto bound=[&]{++checks;return checks==1||!staleAfterRead;};
        const auto current=[&](bool infected){return infected?infectedAction:playerAction;};
        const auto read=[&](std::uintptr_t body,std::array<float,3>& v){
            ++reads;
            if(body==pair.defenderBody){v=npc;return true;}
            if(body!=pair.attackerBody||missingPlayer)return false;
            v=player;return true;
        };
        const auto measure=[&](Id name){
            checks=reads=0;
            return pd::MeasureMeleeBodies(link,pair,seat,name,selected,bound,current,read,[]{return Id{8000};});
        };
        for(Id name:{flinch,neckSlice,pistolWhip,club,nr_runner::Sid("switchblade-inf-head-stab-stun-finisher")}){
            selected={613,name,{300,2,4},17};
            playerAction=name==flinch?Action{}:selected;
            infectedAction=name==flinch?selected:Action{};
            const auto positions=measure(name);
            Require(positions.begin==8000&&positions.end==8000&&positions.seat==seat&&positions.enemy==npc&&
                    positions.player==player&&reads==2&&checks==2,"two live world positions on a same-tick infected stage");
            pd::Move move{};move.episode=33;move.name=name;
            standalone::victim_roots::History history{true};
            history.Note(move,seat?"copy-transitioned":"owner-transitioned",link,0,nullptr,0,positions);
            Require(history.Json().find("\"meleeBodyPositions\":{\"begin\":8000")!=std::string::npos,
                    "paired player melee records its event positions");
            ++infectedAction.generation;++playerAction.generation;
            Require(!measure(name).begin&&!reads,"a reused action allocation supplies no coordinates");
        }
        selected={613,flinch,{300,2,4},17};playerAction=selected;infectedAction={};
        Require(!measure(flinch).begin&&!reads,"defender-only flinch requires the infected's own current action");
        infectedAction=selected;staleAfterRead=true;
        Require(!measure(flinch).begin&&reads==2,"released or relocated binding discarded after reading");
        staleAfterRead=false;missingPlayer=true;
        Require(!measure(flinch).begin,"partial body sample discarded");
        missingPlayer=false;selected.name=nr_runner::Sid("switchblade-light-attack-1");infectedAction=selected;
        Require(!measure(selected.name).begin&&!reads,"ordinary swing does not perform diagnostic position reads");
    }
    std::cout<<"PASS r112 infected melee actor positions on both seats\n";
}
}
