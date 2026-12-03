#pragma once
#include "tests_r89_idle_runner.hpp"
#include "tests_r90_host_runner.hpp"

namespace r95_runner_strikes {
namespace vr=standalone::victim_roots;
using vr::Action;
using vr::Id;
using vr::Move;

inline void CheckReplacement(const Move& strike,Id attacker,Id victim){
    using Result=vr::StrikeReplacement;
    const Action before{91,strike.name,{17,3,4}},replacement{92,strike.name,before.lineage};
    const standalone::melee_query::Reading reading{strike.name,attacker,victim,true};
    auto compare=[&](const Action& current,const standalone::melee_query::Reading& actors){
        return vr::CompareStrikeReplacement(strike,before,current,actors,attacker,victim);
    };
    Check(compare(replacement,reading)==Result::Confirmed,"same strike step and bodies survive an allocation change");
    auto other=replacement;++other.lineage.step;
    Check(compare(other,reading)==Result::SequenceChanged,"later step cannot prolong the previous swing");
    other=replacement;++other.lineage.context;
    Check(compare(other,reading)==Result::SequenceChanged,"same name in a different action context");
    other=replacement;other.lineage={};
    Check(compare(other,reading)==Result::Unverified,"unreadable action sequence");
    auto actors=reading;++actors.defender;
    Check(compare(replacement,actors)==Result::TargetChanged,"wrong victim cannot prolong the strike");
    actors=reading;actors.attacker=0;
    Check(compare(replacement,actors)==Result::SameSequence,"the identical native step is visible while one participant is unreadable");
    auto end=strike;end.ended=true;
    Check(!vr::FirstRunnerStrike(end),"an end cannot supply a signed strike");
}

inline void HostObserver(Id p1Enemy,Id p2Enemy,Id root,Id name,unsigned untilEnd){
    r90_host_runner::Encounter fight{p1Enemy,p2Enemy,root};
    const Move strike=fight.Next(name,100);
    auto& mirror=fight.mirror;
    const auto scope=fight.host.scope,seen=fight.host.now;
    CheckReplacement(strike,fight.pair.attacker.id,fight.pair.defender.id);
    vr::PendingHostStrike pending{};
    Move end=strike;end.ended=true;
    end=r88_swing_tests::Deliver(fight.guest,fight.host,end,false);
    Check(!pending.Pending(mirror,scope,fight.pair,seen,&end),"an end alone supplies no prior strike");
    Check(pending.Observe(mirror,scope,fight.pair,strike,seen)&&
          !pending.Observe(mirror,scope,fight.pair,strike,seen),"first receipt recorded once");
    auto wrong=end;++wrong.guestId;
    Check(!pending.Pending(mirror,scope,fight.pair,seen,&wrong),"a different runner cannot trigger final readback");
    wrong=end;++wrong.episode;
    Check(!pending.Pending(mirror,scope,fight.pair,seen,&wrong),"a different episode cannot trigger final readback");
    auto other=fight.pair;++other.defenderBody;
    auto rebound=pending,stale=pending,priorScope=pending;
    Check(!rebound.Pending(mirror,scope,other,seen)&&!stale.Pending(mirror,scope,fight.pair,seen+501)&&
          !priorScope.Pending(mirror,scope+1,fight.pair,seen),"a remap, expiry or encounter change discards the pending strike");
    Check(pending.Pending(mirror,scope,fight.pair,seen)==strike&&!pending.Pending(mirror,scope,fight.pair,seen),
          "one readback per local tick");
    const auto due=pending.Pending(mirror,scope,fight.pair,seen+untilEnd,&end);
    Check(due==strike,"last readback uses the original nonterminal phase and serial");
    const auto prior=fight.local;
    const Action live{prior.instance+1,name,{prior.lineage.id,prior.lineage.step+1,prior.lineage.context}};
    auto natural=mirror;
    // An earlier stock attempt used this serial. Readback may still confirm the natural successor.
    natural.attemptStage=1;natural.attemptSerial=strike.serial;
    Check(natural.AgreeWithPlayingSwing(scope,*due,fight.pair,[&](const Action&){return std::optional{live};})&&
          natural.action==live,"recognize a strike that is already playing without restarting it");
    Check(!natural.AgreeWithPlayingSwing(scope,*due,fight.pair,[&](const Action&){return std::optional{live};}),
          "no duplicate acknowledgement");
    fight.StartIdle(*due);
    Check(!pending.Pending(mirror,scope,fight.pair,seen+untilEnd+1),"completed host phase cannot replay again");
}

inline void GuestObserver(Id p1Enemy,Id p2Enemy,Id root,Id name,unsigned windupMs){
    r89_idle_runner::Fight fight{p1Enemy,p2Enemy,root};
    const auto opening=fight.sent;
    const auto scope=fight.guest.scope;
    fight.host.now+=windupMs;fight.guest.now+=windupMs;
    Move strike=opening;strike.phase={root,root,1};strike.name=name;
    strike=r88_swing_tests::Deliver(fight.host,fight.guest,strike,false);
    const auto seen=fight.guest.now;
    auto& chain=fight.chain;
    auto& mirror=fight.mirror;
    Check(!chain.PendingFirstStrike(scope,mirror,seen),"opening alone cannot start a strike");
    Check(chain.TrackHostPhase(scope,fight.pair,strike,mirror,seen),"guest retained the host's signed first strike");
    const auto prior=fight.live;
    const Action current{prior.instance+1,name,{prior.lineage.id,prior.lineage.step+1,prior.lineage.context}};
    // On these modeled frames the original action has changed and the stock callback has not run.
    Check(chain.Receive(scope,fight.pair,strike,current)==vr::PhaseArrival::Outside&&chain.remote.size()==1,
          "exercise the gap where the old per-frame guest check lost the signed strike");
    auto end=strike;end.ended=true;
    end=r88_swing_tests::Deliver(fight.host,fight.guest,end,false);
    auto wrong=end;++wrong.hostId;
    Check(!chain.PendingFirstStrike(scope,mirror,seen,&wrong)&&!chain.PendingFirstStrike(scope+1,mirror,seen)&&
          !chain.PendingFirstStrike(scope,mirror,seen+501),"runner, scope and receipt age must match");
    const auto* saved=chain.PendingFirstStrike(scope,mirror,seen+1,&end);
    Check(saved&&*saved==strike,"even at end, recover only the exact signed first strike");
    auto unrelated=current;++unrelated.lineage.id;
    unsigned matched{};
    auto acknowledge=[&](const Move& notice,const Action& action){
        Check(notice==strike&&action==current,"confirm the original notice and local action");++matched;
    };
    Check(!chain.AgreeWithPlayingSwing(scope,fight.pair,*saved,prior,unrelated,acknowledge),"a different action with this name stays untouched");
    Check(chain.AgreeWithPlayingSwing(scope,fight.pair,*saved,prior,current,acknowledge)&&matched==1,
          "guest confirms the naturally playing strike after its first read missed");
    chain.UpdateMirror(scope,mirror);
    Check(mirror.stage==1&&mirror.action==current&&!chain.PendingFirstStrike(scope,mirror,seen+2)&&!fight.cancellations,
          "confirmed local animation is retained once");
}

inline void StrikeLifetime(bool host){
    using R=vr::StrikeReplacement;
    constexpr Id openingName=0x0ccc8fdff17e9f1fULL,strikeName=0x48726a7cd24c41cbULL;
    constexpr Id hostRunner=45984,guestRunner=26037,player=71;
    const Id runner=host?hostRunner:guestRunner;
    r88_swing_tests::Endpoint peer{!host,41,40000};
    const Id scope=host?5002:5001,start=8000;
    nr_enemy::Link link{111,222,6,4,start,true,host,true};
    auto& wire=standalone::r97_melee::victimRoots;
    const auto sign=[](auto data){return encounter_join::Hmac(encounter_join::Digest{},data);};
    const auto receive=[&](const auto& packet,Id now){
        const auto verify=[&](auto bytes,auto mac){const auto digest=sign(bytes);return std::equal(mac.begin(),mac.end(),digest.begin());};
        link.at=now;
        Check(wire.Receive(packet,link,scope,now,verify),"authenticated swing timing capability and ACK");
    };
    for(const auto& advert:peer.Send())receive(advert,start);
    const auto deliver=[&](Id now){
        link.at=now;peer.now=40000+now-start;
        auto sendCopies=[&](auto bytes){
            r88_swing_tests::Packet packet(bytes.begin(),bytes.end());
            peer.Receive(packet);peer.Receive(packet);return true;
        };
        wire.Send(link,scope,now,sign,sendCopies,false);
        auto got=peer.TakeOne();
        for(const auto& ack:peer.Send(false))receive(ack,now);
        return got;
    };
    auto opening=r88_swing_tests::OpeningMove();opening.name=openingName;opening.hostId=hostRunner;opening.guestId=guestRunner;
    Check(wire.Publish(scope,start,opening)!=0,"original physical windup");
    auto first=deliver(start);first.phase={openingName,openingName,1};first.name=strikeName;
    Check(wire.Publish(scope,start+766,first)!=0,"first physical strike after the Brewery windup");
    first=deliver(start+766);
    const Action prior{33,strikeName,{82,1,5},17};
    const standalone::melee_query::Reading pair{strikeName,runner,player,true},missing{};
    vr::Owner owner{};owner.scope=scope;owner.move=first;owner.action=prior;owner.link=link;owner.started=start;
    auto running=prior;++running.instance;++running.generation;
    const auto classify=[&](const Action& live,const standalone::melee_query::Reading& actors){
        return vr::CompareStrikeReplacement(first,prior,live,actors,runner,player);
    };
    auto noSequence=running;noSequence.lineage={};
    Check(classify(noSequence,pair)==R::SamePair&&classify(running,missing)==R::SameSequence,"independent target and native sequence observations");
    for(const auto elapsed:{62u,78u,94u,297u,547u}){
        const auto state=elapsed<=94?classify(noSequence,pair):classify(running,missing);
        Check(owner.strikeWatch.Hold(state,start+766+elapsed)&&owner.action==prior&&!owner.move.ended,
              "a witnessed native strike can continue after the original allocation changes");
    }
    unsigned sent{};link.at=start+766+547;
    auto countPackets=[&](auto){++sent;return true;};
    wire.Send(link,scope,start+766+547,sign,countPackets,false);
    Check(!sent,"watching sent no extra strike, contact or end");
    Check(!owner.strikeWatch.Hold(classify({},missing),start+1438)&&vr::EndOwner(owner,start+1438,"runner advanced to a different action"),
          "an observed idle ends the native strike");
    const auto end=deliver(start+1438);
    Check(end.ended&&end.playedMs==1438&&end.name==strikeName&&end.episode==first.episode&&!owner.move.episode,
          "the peer receives one END with the duration of the recorded Brewery root");
    auto replaced=running;++replaced.lineage.id;
    auto wrong=pair;++wrong.defender;
    auto other=pair;++other.move;
    vr::StrikeWatch watch;
    for(auto state:{classify(replaced,pair),classify(noSequence,wrong),classify(running,other),R::BindingLost})
        Check(!watch.Hold(state,1000),"positive sequence, target, move and encounter changes end immediately");
    Check(classify(noSequence,missing)==R::Unverified&&watch.Hold(R::Unverified,2000)&&watch.Hold(R::Unverified,2099)&&
          !watch.Hold(R::Unverified,2100),"ambiguous samples expire after one existing refresh interval");
    Check(watch.Hold(R::SamePair,2110)&&watch.Hold(R::Unverified,2400)&&!watch.Hold(R::Unverified,2300),
          "positive evidence resets the uncertain interval and backwards time cannot extend it");
    Check(classify(running,pair)==R::Confirmed&&!watch.Hold(R::Confirmed,2450)&&watch.uncertainSince==0,
          "a complete read resumes the original confirmed-action path");
    vr::Pair actors{};actors.enemy={6,4,2,first.spawner,runner,first.ordinal};actors.peer=host?guestRunner:hostRunner;
    vr::RunnerContact contact{};contact.scope=scope;contact.pair=actors;contact.parent=running;
    contact.follow={51,0xab0dbe977b723c5cULL,{82,2,5}};
    contact.reaction={52,0xa419336ce991c1caULL,{82,2,5}};
    vr::Move next{};
    Check(contact.Advance(scope,actors,first,prior,next)&&next.runnerReaction==contact.reaction.name,
          "the actual two sibling starts identify the physical contact across a relocated strike");
    contact.parent=noSequence;
    Check(!contact.Advance(scope,actors,first,prior,next),"a name and target alone cannot authorize a contact");
    contact.parent=replaced;
    Check(!contact.Advance(scope,actors,first,prior,next),"another sequence never supplies contact to this strike");
    contact.parent=running;auto unrelated=actors;++unrelated.peer;
    Check(!contact.Advance(scope,unrelated,first,prior,next)&&!contact.Advance(scope+1,actors,first,prior,next),
          "contacts retain their exact pair and scope");
}
inline void CheckSwingPositions(bool host){
    constexpr Id hostRunner=45984,guestRunner=26037;
    const nr_enemy::Link link{111,222,6,4,8000,true,host,true};
    vr::Pair pair{};
    pair.enemy={6,4,2,standalone::runner_swing::Spawner,host?hostRunner:guestRunner,0};
    pair.peer=host?guestRunner:hostRunner;pair.attacker.id=pair.enemy.id;pair.defender.id=71;
    pair.attackerBody=31;pair.defenderBody=59;
    const auto& swing=standalone::runner_swing::RunnerSwings.front();
    Move opening{};opening.episode=10;opening.hostId=hostRunner;opening.guestId=guestRunner;
    opening.spawner=pair.enemy.spawner;opening.npcAttacks=true;opening.name=swing.running;
    auto strike=opening;strike.name=swing.strike;strike.phase={opening.name,opening.name,1};
    for(unsigned seat=0;seat<2;++seat){
        Id tick=8000;unsigned checks{},reads{};bool unreadable{},relocated{},invalid{};
        const auto bound=[&]{++checks;return !relocated || checks==1;};
        const auto read=[&](std::uintptr_t body,std::array<float,3>& xyz){
            ++reads;
            if(body==pair.attackerBody){xyz={-167.23f,17.75f,-464.98f};return true;}
            if(body!=pair.defenderBody || unreadable)return false;
            xyz={-166.f,17.75f,-464.f};
            if(invalid)xyz[1]=std::numeric_limits<float>::quiet_NaN();
            return true;
        };
        const auto measure=[&](const Move& move,Action action){
            checks=reads=0;
            return vr::MeasureSwing(move,pair,link,seat,action,bound,read,[&]{return tick++;});
        };
        for(const Move& m:{opening,strike}){
            const auto p=measure(m,{9,m.name});
            Check(p.begin&&p.end==p.begin+1&&p.seat==seat&&p.enemy[0]==-167.23f&&p.player[2]==-464.f&&checks==2&&reads==2,
                  "same runner and victim data at each local stage");
            vr::History history;
            history.Note(m,"stage",link,0,nullptr,0,p);
            const auto json=history.Json(vr::HistoryKind::Ordinary);
            Check(json.find("\"swingBodyPositions\"")!=std::string::npos&&json.find("\"seat\":"+std::to_string(seat))!=std::string::npos,
                  "positions stay with their ordinary history event");
        }
        const Action action{9,opening.name};
        auto wrong=opening;++wrong.hostId;Check(!measure(wrong,action).begin&&!reads,"other host enemy");
        wrong=opening;++wrong.guestId;Check(!measure(wrong,action).begin&&!reads,"other guest enemy");
        wrong=opening;++wrong.ordinal;Check(!measure(wrong,action).begin&&!reads,"other occurrence");
        wrong=opening;wrong.ended=true;Check(!measure(wrong,action).begin&&!reads,"late end");
        wrong=opening;wrong.name=vr::IdleTell;Check(!measure(wrong,{9,wrong.name}).begin&&!reads,"unrelated move");
        Check(!measure(opening,{9,strike.name}).begin&&!reads,"different accepted move");
        relocated=true;Check(!measure(opening,action).begin&&checks==2,"body changed during read");relocated=false;
        unreadable=true;Check(!measure(opening,action).begin,"one body unavailable");unreadable=false;
        invalid=true;Check(!measure(opening,action).begin,"non-finite root");invalid=false;
        tick=12000;Check(!measure(opening,action).begin&&!reads,"stale session");
    }
}
inline void Units(){
    const auto& swing=standalone::runner_swing::RunnerSwings.front();
    HostObserver(61,72,swing.running,swing.strike,47);
    GuestObserver(61,72,swing.idle,swing.strike,797);
    StrikeLifetime(false);StrikeLifetime(true);
    CheckSwingPositions(false);CheckSwingPositions(true);
    std::cout<<"PASS r104 paired positions for the same runner and victim on both roles\n";
    std::cout<<"PASS r103 physical runner strike lifetime and peer endings on both roles\n";
    std::cout<<"PASS r95 signed ordinary runner strikes across local action changes on both observers\n";
}
}
