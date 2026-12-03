#pragma once
#include "tests_r88_runner_duration.hpp"

namespace r90_host_runner {
namespace vr=standalone::victim_roots;
namespace ml=standalone::r97_melee;
using vr::Action;
using vr::Id;
using r88_swing_tests::Deliver;
using r88_swing_tests::Endpoint;

struct Encounter {
    Endpoint guest{false,3,19000},host{true,7,74000};
    vr::HostRoot mirror{};
    vr::Pair pair{};
    ml::Move source{};
    Action local{};
    unsigned freshCalls{},cancels{};
    Encounter(Id p1Enemy,Id p2Enemy,Id name,std::uint16_t occurrence=0){
        pair.enemy={6,4,2,standalone::runner_swing::Spawner,p1Enemy,occurrence};pair.peer=p2Enemy;
        pair.attacker.id=p1Enemy;pair.defender.id=72;pair.attackerBody=31;pair.defenderBody=59;
        source.name=name;source.npcAttacks=true;source.spawner=pair.enemy.spawner;source.hostId=p1Enemy;source.guestId=p2Enemy;source.ordinal=occurrence;
        source=Deliver(guest,host,source,false);
        Stock(source);
    }
    ml::Move Next(Id name,unsigned elapsed){
        guest.now+=elapsed;host.now+=elapsed;
        auto next=source;next.phase={ml::RootName(source),source.name,source.phase.index+1};next.name=name;
        source=Deliver(guest,host,next,false);return source;
    }
    void Stock(const ml::Move& move){
        const auto before=local;
        mirror.Apply(host.scope,move,pair,[&]{
            local=before.instance?Action{before.instance+1,move.name,{before.lineage.id,before.lineage.step+1,5}}:
                                  Action{100,move.name,{11,0,5}};
            return vr::Submission{local,false,host.now};
        },[&]{return std::optional{before};},[&](Action){++cancels;return vr::EndResult::Ended;},{},host.now);
        Check(mirror.action==local&&mirror.stage==move.phase.index&&mirror.signedStage==move,"stock continuation keeps its signed predecessor");
    }
    bool Fresh(const ml::Move& move){
        return mirror.StartIdleHostPhase(host.scope,move,pair,local,[&]{
            ++freshCalls;local={300+freshCalls,move.name,{24+freshCalls,0,5}};
            return vr::Submission{local,false};
        });
    }
    void StartIdle(const ml::Move& move){
        const auto before=freshCalls;
        Check(!Fresh(move),"a host runner that is still in its move stays on its normal path");
        local={};
        Check(Fresh(move)&&mirror.stage==move.phase.index&&mirror.action==local&&mirror.originalSwingEnded,
              "host starts the signed guest phase on the idle runner");
        Check(!Fresh(move)&&freshCalls==before+1,"retry does not create a second local action");
    }
    void End(bool actionStillRunning){
        auto end=source;end.ended=true;
        end=Deliver(guest,host,end,false);
        if(!actionStillRunning)local={};
        const auto result=mirror.Apply(host.scope,end,pair,[]{return vr::Submission{};},[&]{return std::optional{local};},
            [&](Action){++cancels;return vr::EndResult::Ended;},{},host.now);
        Check(result==(actionStillRunning?vr::EndResult::NewerKept:vr::EndResult::AlreadyEnded)&&!cancels,
              "ending a completed windup preserves a later host action");
        local={};
        Check(!Fresh(source),"a terminal or re-delivered phase cannot reopen its episode");
    }
};

inline void Units(){
    constexpr Id horizontal=0x5ddbc369556b8ed2ULL,hit=0xdfa2ba6576015fd1ULL;
    Encounter school{111926,135476,horizontal};
    const auto first=school.Next(hit,468);
    school.local={};
    unsigned unexpectedCalls{};
    const auto unexpected=[&]{++unexpectedCalls;return vr::Submission{};};
    auto wrong=first;++wrong.guestId;
    Check(!school.mirror.StartIdleHostPhase(school.host.scope,wrong,school.pair,Action{},unexpected),"other guest runner rejected");
    wrong=first;++wrong.hostId;
    Check(!school.mirror.StartIdleHostPhase(school.host.scope,wrong,school.pair,Action{},unexpected),"other host runner rejected");
    wrong=first;++wrong.phase.index;
    Check(!school.mirror.StartIdleHostPhase(school.host.scope,wrong,school.pair,Action{},unexpected),"missing signed predecessor rejected");
    wrong=first;wrong.ended=true;
    Check(!school.mirror.StartIdleHostPhase(school.host.scope,wrong,school.pair,Action{},unexpected),"end cannot start a phase");
    auto other=school.pair;++other.defenderBody;
    Check(!school.mirror.StartIdleHostPhase(school.host.scope,first,other,Action{},unexpected)&&
          !school.mirror.StartIdleHostPhase(school.host.scope+1,first,school.pair,Action{},unexpected)&&
          !school.mirror.StartIdleHostPhase(school.host.scope,first,school.pair,std::nullopt,unexpected),"players, encounter and readable runner required");
    using R=standalone::melee_query::Reading;
    const R idle{0,0,0,true},p1Knife{17,33,111926,true};
    Check(!vr::CanResumeAgainstPartner(idle,p1Knife,idle,111926,33,72)&&vr::CanResumeAgainstPartner(idle,idle,idle,111926,33,72),
          "P1's own melee takes priority over partner playback");
    Check(school.mirror.StartIdleHostPhase(school.host.scope,first,school.pair,Action{},[]{return vr::Submission{{},true};})&&
          !school.mirror.StartIdleHostPhase(school.host.scope,first,school.pair,Action{},unexpected),
          "unavailable actors require a new signed refresh");
    Check(!unexpectedCalls,"none of the rejected requests entered stock");
    auto refresh=Deliver(school.guest,school.host,first,false);
    Check(refresh.serial>first.serial&&school.Fresh(refresh)&&school.mirror.action==school.local&&school.freshCalls==1,"later refresh starts the still valid strike once");
    school.End(true);

    Encounter subway{403934,495221,0xbcb3723ffe2af5a5ULL};
    subway.Stock(subway.Next(0x5771dde51b8a3c62ULL,469));
    subway.Stock(subway.Next(0x11b010e901cb958bULL,531));
    subway.StartIdle(subway.Next(0x865c895c41dc6dd7ULL,719));
    subway.Stock(subway.Next(0xfdeb2005dd285053ULL,437));
    subway.StartIdle(subway.Next(0x7cd5306369fc0f4fULL,735));
    subway.End(false);

    Encounter brewery{48474,28791,0x09fb8fc5557ba51bULL};
    brewery.StartIdle(brewery.Next(0xb95b3c9ad7f94698ULL,469));
    brewery.Stock(brewery.Next(0x0c02fe819695ce5cULL,547));
    brewery.StartIdle(brewery.Next(0x8bb7f6044577ad54ULL,781));
    brewery.End(true);

    Encounter changed{111926,135476,horizontal};
    auto late=changed.Next(hit,468);
    Check(changed.mirror.StartIdleHostPhase(changed.host.scope,late,changed.pair,Action{},[&]{
        changed.mirror.closed=true;return vr::Submission{Action{90,late.name,{29,0,5}},false};
    })&&changed.mirror.stage==0&&changed.mirror.closed,"a terminal that arrives during stock selection wins");
    std::cout<<"PASS r90 host resumes the guest runner strikes in School, Subway and Brewery and preserves P1's fight\n";
}
}
