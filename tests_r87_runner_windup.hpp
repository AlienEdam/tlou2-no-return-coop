#pragma once
#include "tests_r86_runner_swings.hpp"

namespace r87_windup_tests {
namespace vr=standalone::victim_roots;
namespace ml=standalone::r97_melee;

inline void Exercise(r21_enemy_evaluation_fixture::State& bodies){
    const auto runner=standalone::guest_combat::Identify(bodies.npc.address);
    const auto target=standalone::guest_combat::Identify(bodies.partner.address);
    const vr::Pair pair{{5,1,2,standalone::enemy_segments::RunnerSpawner,runner.id,0},73,
                       runner,target,bodies.npc.address,bodies.partner.address};
    for(const auto& family:vr::RunnerSwings)for(const auto name:{family.idle,family.running}){
        using Decision=vr::WindupRead;
        const vr::Action accepted{1000,name,{}},current{2000,name,{17,3,8}},strike{3000,family.strike,{17,4,8}};
        const standalone::melee_query::Reading seen{name,runner.id,target.id,true};
        const auto read=[&](const vr::Action& before,const vr::Action& live,const standalone::melee_query::Reading& query){
            return vr::CompareWindup(before,live,query,runner.id,target.id);
        };
        Check(vr::RunnerWindupToStrike(name,family.strike)&&read(accepted,current,seen)==Decision::Following,
              "observe the same signed target after the engine binds its running action");
        auto moved=current;++moved.instance;
        Check(read(current,moved,seen)==Decision::Following,"a different instance can carry the same windup");
        ++moved.lineage.step;
        Check(read(current,moved,seen)==Decision::Following,"the same sequence can continue under the windup name");
        ++moved.lineage.id;
        Check(read(current,moved,seen)==Decision::OtherSequence,"two known independent sequences stay separate");
        Check(read(current,strike,seen)==Decision::Other,"swing readback cannot invent a strike");
        auto changed=seen;++changed.defender;
        Check(read(accepted,current,changed)==Decision::WrongTarget,"switching from P2 to P1 ends the old attack");
        changed=seen;++changed.attacker;
        Check(read(accepted,current,changed)==Decision::WrongTarget,"the other runner cannot inherit a windup");
        changed=seen;changed.defender=0;
        Check(read(accepted,current,changed)==Decision::Waiting&&read(accepted,current,{})==Decision::Waiting,
              "missing evidence cannot end or sign a same-named attack");
        auto opening=ml::ActionOf(r42_root_tests::View(true),r42_root_tests::Link(true,1000),name,true,false);
        opening.episode=opening.serial=9;opening.spawner=pair.enemy.spawner;opening.ordinal=0;opening.hostId=pair.peer;opening.guestId=runner.id;
        vr::GuestEnemyChain guest;
        guest.Open(6,pair,opening,accepted);
        Check(!guest.scope&&guest.FollowOpening(6,pair,opening,accepted,current),"guest can bind an opening with initially missing lineage");
        auto relocated=current;++relocated.instance;
        Check(guest.FollowOpening(6,pair,opening,current,relocated),"guest observer tracks the same opening as its mirror");
        Check(!guest.FollowOpening(7,pair,opening,relocated,current),"old scopes cannot rebind an opening");
        auto other=opening;++other.episode;
        Check(!guest.FollowOpening(6,pair,other,relocated,current),"a different signed opening cannot claim a live action");
        vr::Move phase{};
        Check(vr::AdvanceOwner(opening,relocated,strike.lineage,strike,phase)&&phase.phase.index==1,
              "the actual successor can now be signed using the observed opening");
        unsigned confirmations{};
        Check(guest.AgreeWithPlayingSwing(6,pair,phase,relocated,strike,[&](const auto&,const auto&){++confirmations;})&&confirmations==1,
              "the already playing strike is confirmed exactly once");
        Check(!guest.FollowOpening(6,pair,opening,relocated,current),"an old opening cannot rewind a confirmed strike");
    }
    std::cout<<"PASS r87 same-target runner windup readback for six idle and six running entries, target changes and native sequence controls\n";
}
inline void Units(){r21_enemy_evaluation_fixture::NativeBoundary(&Exercise);}
}
