#pragma once
#include "tests_r84_standing_grab.hpp"

namespace r85_hold_tests {
namespace vr=standalone::victim_roots;
namespace ml=standalone::r97_melee;
using vr::Id;

inline void Exercise(r21_enemy_evaluation_fixture::State& bodies){
    const auto runner=standalone::guest_combat::Identify(bodies.npc.address);
    const auto partner=standalone::guest_combat::Identify(bodies.partner.address);
    const vr::Pair actors{{5,1,2,standalone::enemy_segments::RunnerSpawner,runner.id,0},73,
                          runner,partner,bodies.npc.address,bodies.partner.address};
    for(bool host:{false,true}){
        auto link=r42_root_tests::Link(host,1000);
        auto hold=ml::ActionOf(r42_root_tests::View(host),link,ml::StandingStruggle,true,false);
        hold.episode=hold.serial=17;hold.hostId=host?actors.attacker.id:actors.peer;
        hold.guestId=host?actors.peer:actors.attacker.id;hold.spawner=actors.enemy.spawner;
        const vr::Action first{1024,ml::StandingStruggle};
        vr::Owner owner{6,1000,hold,actors,first,link,1000};
        Check(vr::FollowOwnerStage(owner,actors,first),"source positively identifies the initial shared hold");
        for(std::uintptr_t body:{2048u,3072u,4096u})
            Check(vr::FollowOwnerStage(owner,actors,{body,ml::StandingStruggle})&&owner.move.episode==17&&owner.action.instance==body,
                  "four distinct shared native actions keep the same reported hold");
        Check(owner.standingStage.replaced&&!vr::FollowOwnerStage(owner,actors,{5120,0x77d513f986eac2b4ULL}),
              "an actual escape never continues the old hold");
        auto different=actors;++different.defender.handle.generation;
        Check(!vr::FollowOwnerStage(owner,different,{6144,ml::StandingStruggle}),"a new generation cannot inherit the hold");
        Check(!vr::FollowOwnerStage(owner,actors,{6144,ml::StandingStruggle}),"a lost observation requires exact shared attachment again");
        for(bool gap:{false,true}){
            vr::HostRoot mirror{};
            unsigned starts{},ends{};vr::Action live=first;
            auto deliver=[&](const vr::Move& move){
                return mirror.Apply(6,move,actors,[&]{++starts;return vr::Submission{first,false};},
                    [&]{return std::optional<vr::Action>{live};},[&](const vr::Action& a){
                        Check(a==live&&a.instance==7168,"a signed end reaches the current shared action");
                        ++ends;return vr::EndResult::Ended;
                    },{},1000);
            };
            deliver(hold);
            Check(mirror.signedStage.episode==hold.episode&&mirror.standingStage.Observe(actors,actors,mirror.action,live),
                  "the observer tracks only the initial confirmed signed hold");
            for(auto allocation:{1024u,1024u,2048u,3072u,4096u,5120u,6144u,6144u,6144u,6144u,7168u}){
                live={allocation,ml::StandingStruggle};
                if(gap&&allocation==2048u)mirror.standingStage.witnessed=false;
                const bool followed=mirror.standingStage.Observe(actors,actors,mirror.action,live);
                Check(followed==(!gap||allocation==1024u),"a continuous hold follows native replacements until the pair disappears");
                auto repeated=hold;++repeated.serial;deliver(repeated);
            }
            auto end=hold;end.ended=true;end.serial+=2;
            Check(deliver(end)==(gap?vr::EndResult::NewerKept:vr::EndResult::Ended),"a signed end cannot cancel a new pair after a gap");
            deliver(end);
            Check(starts==1&&ends==unsigned(!gap),"repeated receipts start and release the continuing hold once");
        }
        vr::StandingStageContinuity unseen{};
        auto tracked=first;
        Check(!unseen.Observe(actors,actors,tracked,{2048,ml::StandingStruggle}),"an engine start alone does not authorize a later allocation");
        Check(unseen.Observe(actors,actors,tracked,first),"the exact initially authorized action can still be witnessed");
        const vr::Action escape{7168,0x77d513f986eac2b4ULL};
        Check(!unseen.Observe(actors,actors,tracked,escape)&&tracked==first,"an escape is never overwritten by hold tracking");
        for(const auto name:{ml::EllieStandingEscape,ml::AbbyStandingEscape}){
            auto escaping=hold;escaping.name=name;
            vr::HostRoot observer{};unsigned starts{},ends{};
            vr::Action current{8192,name};
            const auto deliver=[&](const vr::Move& m){
                return observer.Apply(6,m,actors,[&]{++starts;return vr::Submission{current,false};},
                    [&]{return std::optional<vr::Action>{current};},[&](const vr::Action& a){
                        Check(a.Matches(current),"the escape end reaches the currently attached pair");
                        ++ends;return vr::EndResult::Ended;
                    });
            };
            deliver(escaping);
            for(unsigned i=0;i<22;++i){
                current.instance=8192+i*64;
                Check(observer.standingStage.Observe(actors,actors,observer.action,current),"the same shared escape continues across native replacements");
                deliver(escaping);
            }
            auto ended=escaping;ended.ended=true;++ended.serial;deliver(ended);deliver(ended);
            Check(starts==1&&ends==1&&observer.signedStage.name==name,"both characters can complete one continuous escape on either observer");
        }
    }
    std::cout<<"PASS r85 four owner and seven observer standing-hold actions, gap controls and exact native release\n";
    std::cout<<"PASS r85 Ellie and Abby continuous escape on either observer\n";
}
inline void Units(){r21_enemy_evaluation_fixture::NativeBoundary(&Exercise);}
}
