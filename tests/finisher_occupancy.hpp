#pragma once
#include "../src/player_dodge.hpp"

namespace finisher_occupancy_tests {
namespace pd=standalone::player_dodge;
namespace mq=standalone::melee_query;

inline void Run(){
    for(const bool host:{false,true}){
        const std::uint64_t physical=host?51:71,partner=host?71:51,infected=83,other=97;
        const mq::Reading idle{0,0,0,true},foreign{100,other,infected,true};
        mq::FightReadings reads{physical,partner,infected,idle,foreign,idle};
        bool retried=false;
        Check(pd::WitnessedFight(reads,false,retried)==pd::Occupancy::OtherFight&&!retried,
              "a stage outside the signed infected scope keeps the original refusal");
        Check(pd::WitnessedFight(reads,true,retried)==pd::Occupancy::AwaitRelease&&retried,
              "one observation is deferred while the physical player is positively idle");
        Check(pd::WitnessedFight(reads,true,retried)==pd::Occupancy::AwaitRelease,
              "a persistent foreign fight is preserved on the next frame");
        reads.enemy=idle;
        Check(pd::WitnessedFight(reads,true,retried)==pd::Occupancy::Ready,
              "the original participant predicate admits a positively clear pair");
        reads.enemy={100,physical,infected,true};retried=false;
        Check(pd::WitnessedFight(reads,true,retried)==pd::Occupancy::OtherFight&&!retried,
              "the infected naming the physical player is an immediate refusal");
        reads.enemy=idle;reads.copy={100,partner,physical,true};
        Check(pd::WitnessedFight(reads,true,retried)==pd::Occupancy::OtherFight&&!retried,
              "the partner naming the physical player is an immediate refusal");
        reads.copy=idle;reads.local={100,infected,physical,true};
        Check(pd::WitnessedFight(reads,true,retried)==pd::Occupancy::OtherFight&&!retried,
              "the physical player's own pair is preserved");
        reads.local={};reads.enemy=foreign;
        Check(pd::WitnessedFight(reads,true,retried)==pd::Occupancy::OtherFight&&!retried,
              "an unreadable physical action cannot allow a recheck");
        reads.local=idle;reads.enemy={100,partner,infected,true};
        Check(pd::WitnessedFight(reads,true,retried)==pd::Occupancy::Ready,
              "the two signed actors may already be paired");
        pd::Move intro{};intro.episode=14;intro.serial=18;intro.witnessedPair=true;
        intro.spawner=8646814886783720135ULL;intro.hostId=intro.guestId=17821508523882670250ULL;
        const auto opening=nr_runner::Sid("switchblade-light-attack-1");
        intro.name=nr_runner::Sid("switchblade-inf-head-stab-stun-finisher");intro.phase={opening,opening,1};
        auto finish=intro;finish.serial=19;finish.name=nr_runner::Sid("switchblade-inf-head-stab-stun-finisher-sync");
        finish.phase={opening,intro.name,2};
        pd::Pair pair{};pair.attackerBody=partner;pair.defenderBody=infected;
        pd::Mirror mirror{1,14};mirror.last=intro;mirror.pair=pair;
        unsigned starts=0;reads.enemy=foreign;retried=false;
        const auto advance=[&]{
            return mirror.PlayerMelee(1,100,finish,pair,[]{return std::optional<pd::Action>{pd::Action{}};},
                [&]{return pd::WitnessedFight(reads,true,retried);},[](const pd::Action&){return false;},
                [&](const pd::Action&){++starts;return standalone::victim_roots::Submission{{123,finish.name,{},4}};},
                []{return std::uint64_t{100};});
        };
        Check(advance()==pd::Result::Wait&&!starts&&mirror.last.serial==18,"the first conflict leaves the signed finisher pending");
        reads.enemy=idle;
        Check(advance()==pd::Result::FreshPhase&&starts==1&&mirror.last.serial==19,"the cleared pair plays the signed finisher once");
        Check(advance()==pd::Result::Ignore&&starts==1,"duplicate signed finisher cannot start again");
        standalone::victim_roots::History journal{true};
        standalone::r97_melee::Move move{};move.episode=14;move.serial=19;move.witnessedPair=true;
        standalone::victim_roots::SwingPositions evidence{};reads.enemy=foreign;evidence.occupancy=reads;
        const nr_enemy::Link link{41,82,2,1,1000,host,true,true};
        journal.Note(move,"other-fight-preserved",link,0,nullptr,0,evidence);
        const auto json=journal.Json();
        Check(json.find("\"fightOccupancy\"")!=std::string::npos&&
              json.find("\"attacker\":\"97\"")!=std::string::npos&&json.find("\"physicalId\":\""+std::to_string(physical)+"\"")!=std::string::npos,
              "the refusal preserves the physical identity and competing native reading");
    }
    std::puts("PASS r165 signed infected finisher occupancy recheck and physical fight preservation on both observers");
}
}
