#pragma once
#include "runner_duration.hpp"

namespace stalker_swing_tests {
namespace vr=standalone::victim_roots;
namespace ml=standalone::r97_melee;
namespace ss=standalone::stalker_swings;
using vr::Action;
using vr::Id;
using r88_swing_tests::Endpoint;
using r88_swing_tests::Packet;

inline std::vector<Packet> Announce(Endpoint& host){
    std::vector<Packet> packets;
    auto sign=[](auto input){return encounter_join::Hmac(encounter_join::Digest{},input);};
    auto send=[&](auto bytes){packets.emplace_back(bytes.begin(),bytes.end());return true;};
    host.wire.Send(host.Link(),host.scope,host.now,sign,send,true,false,false,false,false,true);
    return packets;
}

struct Observer {
    Endpoint guest{false,3,19000},host{true,7,74000};
    vr::Pair actors{};
    ml::Move move{};
    vr::HostRoot mirror{};
    Action owner{},local{};
    unsigned starts{};
    Observer(Id hostEnemy,Id guestEnemy,Id root,std::uint16_t occurrence=0){
        for(const auto& packet:Announce(host))guest.Receive(packet);
        Check(guest.wire.HostPlaysStalkerCombos(guest.scope)&&!guest.wire.SupportsLocalRunnerHits(guest.scope),"independent host support");
        actors.enemy={6,4,2,ss::Spawner,hostEnemy,occurrence};actors.peer=guestEnemy;
        actors.attacker.id=hostEnemy;actors.attackerBody=31;actors.defender.id=72;actors.defenderBody=59;
        move.hostId=hostEnemy;move.guestId=guestEnemy;move.spawner=ss::Spawner;move.ordinal=occurrence;move.npcAttacks=true;move.name=root;
        move=r88_swing_tests::Deliver(guest,host,move,false);
        owner={600,root,{11,0,2}};
        Apply(move);
    }
    ml::Move Measure(Id name){
        ++guest.now;++host.now;
        auto next=owner;++next.instance;++next.lineage.step;next.name=name;
        ml::Move measured{};
        Check(vr::AdvanceOwner(move,owner,next.lineage,next,measured),"only the owner's committed next step advances");
        owner=next;move=r88_swing_tests::Deliver(guest,host,measured,false);
        return move;
    }
    bool Apply(const ml::Move& message){
        const auto before=local;
        const auto previousCount=starts;
        auto current=[&]{return std::optional{before};};
        auto start=[&]{
            ++starts;
            local={100+starts,message.name,before.instance?vr::Lineage{before.lineage.id,before.lineage.step+1,5}:vr::Lineage{700+starts,0,5}};
            return vr::Submission{local,false};
        };
        if(!mirror.StartIdleHostPhase(host.scope,message,actors,current(),start))
            mirror.Apply(host.scope,message,actors,start,current,[](Action){return vr::EndResult::Ended;});
        return starts!=previousCount;
    }
    void Phase(Id name,bool idle){
        const auto next=Measure(name);
        if(idle)local={};
        const auto before=starts;
        Check(Apply(next)&&mirror.stage==next.phase.index&&mirror.signedStage==next&&mirror.action==local,"observer accepts the owner's stalker stage");
        Check(!Apply(next)&&starts==before+1,"repeated stage cannot start twice");
    }
};
inline void Run(){
    Observer first{307490,375699,ss::LeftDown[0]},other{307459,375409,ss::RightHorizontal[0]};
    const auto strike=first.Measure(ss::LeftDown[1]);first.local={};
    auto mismatch=strike;
    for(unsigned i=0;i<6;++i){
        mismatch=strike;
        switch(i){
            case 0:++mismatch.guestId;break;
            case 1:++mismatch.ordinal;break;
            case 2:++mismatch.episode;break;
            case 3:mismatch.phase.previous=ss::RightHorizontal[0];break;
            case 4:mismatch.npcAttacks=false;break;
            case 5:mismatch.spawner=standalone::runner_swing::Spawner;break;
        }
        unsigned calls{};
        Check(!first.mirror.StartIdleHostPhase(7,mismatch,first.actors,Action{},[&]{++calls;return vr::Submission{};})&&!calls,
              "a different attacker, pair, episode, stage or role cannot start an idle stalker");
    }
    auto different=first.actors;++different.defender.id;
    Check(!first.mirror.StartIdleHostPhase(7,strike,different,Action{},[]{return vr::Submission{};}),"preserve the recorded defender");
    Check(!other.Apply(strike)&&other.mirror.stage==0,"another stalker cannot receive the first attack");
    Check(first.Apply(strike)&&!first.Apply(strike)&&first.mirror.originalSwingEnded,"idle downward strike starts once");
    auto end=first.move;end.ended=true;end=r88_swing_tests::Deliver(first.guest,first.host,end,false);
    Check(first.mirror.Apply(7,end,first.actors,[]{return vr::Submission{};},[&]{return std::optional{first.local};},
          [](Action){return vr::EndResult::Ended;})==vr::EndResult::NewerKept&&!first.Apply(strike),"ended owner episode cannot cancel or reopen the fresh action");
    other.Phase(ss::RightHorizontal[1],false);
    Observer horizontal{307459,375409,ss::LeftHorizontal[0]};horizontal.Phase(ss::LeftHorizontal[1],false);
    Observer combo{307490,375699,ss::RightUpCombo[0]};
    for(unsigned i=1;i<std::size(ss::RightUpCombo);++i){
        const auto next=ss::RightUpCombo[i];
        if(i==2){
            auto invalid=combo.move;invalid.name=next;invalid.phase={ss::LeftHorizontal[0],combo.move.name,2};
            Check(!ml::ValidVictimPhase(invalid),"another opening cannot borrow a stalker combo");
            invalid.phase={ss::RightUpCombo[0],combo.move.name,2};invalid.spawner=standalone::runner_swing::Spawner;
            Check(!ml::ValidVictimPhase(invalid),"another archetype cannot borrow the stalker tell");
            invalid.spawner=ss::Spawner;invalid.partnerTarget=true;
            Check(!ml::ValidVictimPhase(invalid),"a target offer cannot carry a combo tell");
            invalid.partnerTarget=false;invalid.phase={};
            Check(!ml::ValidVictimPhase(invalid),"a mid-combo tell cannot open a new episode");
        }
        combo.Phase(next,i==3);
    }
    Check(combo.starts==6,"one stock start per phase including both follow-up swings");
    Endpoint oldGuest{false,3,19000},oldHost{true,7,74000};
    auto ordinary=combo.move;ordinary.episode=ordinary.serial=0;ordinary.name=ss::RightUpCombo[0];ordinary.phase={};
    ordinary=r88_swing_tests::Deliver(oldGuest,oldHost,ordinary,false);
    auto initialStrike=ordinary;initialStrike.name=ss::RightUpCombo[1];initialStrike.phase={ordinary.name,ordinary.name,1};
    initialStrike=r88_swing_tests::Deliver(oldGuest,oldHost,initialStrike,false);
    auto tell=initialStrike;tell.name=ss::RightUpCombo[2];tell.phase={ordinary.name,initialStrike.name,2};
    Check(!oldGuest.wire.Publish(3,oldGuest.now,tell),"legacy hosts keep their reliable queue free of new combo tells");
    initialStrike.ended=true;Check(r88_swing_tests::Deliver(oldGuest,oldHost,initialStrike,false).ended,"legacy host can finish the original attack");
    auto ads=Announce(first.host);
    Check(ads.empty(),"capabilities remain rate limited");
    std::cout<<"PASS r108 Overlook stalker swings, active and idle starts, two enemies, signed combo and mixed-version controls\n";
}
}
