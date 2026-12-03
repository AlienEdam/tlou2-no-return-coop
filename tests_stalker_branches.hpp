#pragma once
#include "tests_stalker_swings.hpp"
#include "src/guest_enemy_chain.hpp"

namespace stalker_branch_tests {
namespace vr=standalone::victim_roots;
namespace ml=standalone::r97_melee;
namespace ss=standalone::stalker_swings;
using vr::Action;
using vr::Id;
using r88_swing_tests::Endpoint;
using r88_swing_tests::Packet;

inline void Advertise(Endpoint& sender,Endpoint& receiver,bool branches){
    auto sign=[](auto payload){return encounter_join::Hmac(encounter_join::Digest{},payload);};
    auto deliver=[&](auto bytes){receiver.Receive(Packet(bytes.begin(),bytes.end()));return true;};
    sender.wire.Send(sender.Link(),sender.scope,sender.now,sign,deliver,true,false,false,false,false,true,branches);
}

struct Brewery {
    Endpoint host{true,7,74000},guest{false,3,19000};
    vr::GuestEnemyChain observer{};
    vr::Pair actors{};
    ml::Move move{};
    Action owner{},local{};
    explicit Brewery(Id root){
        Advertise(host,guest,true);Advertise(guest,host,true);
        Check(host.wire.TracksStalkerBranches(host.scope)&&guest.wire.TracksStalkerBranches(guest.scope),"both peers advertised native stalker branches");
        Check(!guest.wire.SupportsLocalRunnerHits(guest.scope)&&!host.wire.SupportsLocalRunnerHits(host.scope),"the new receipt is independent of player damage");
        move.spawner=ss::Spawner;move.npcAttacks=true;move.hostId=57664;move.guestId=36746;move.name=root;
        move=r88_swing_tests::Deliver(host,guest,move,false);
        actors.enemy={6,4,2,ss::Spawner,move.guestId,0};actors.peer=move.hostId;
        actors.attacker.id=move.guestId;actors.defender.id=442;actors.attackerBody=31;actors.defenderBody=59;
        owner={500,root,{11,0,2},9};local={800,root,{23,0,4},14};
        observer.Open(guest.scope,actors,move,local);
        Check(observer.TracksStalker(guest.scope,actors),"signed host opening binds to the guest's stalker and partner");
    }
    ml::Move HostPhase(Id name){
        ++guest.now;++host.now;
        auto next=owner;++next.instance;++next.lineage.step;next.name=name;
        ml::Move measured{};
        Check(vr::AdvanceOwner(move,owner,next.lineage,next,measured),"physical host selected a real successor");
        owner=next;move=r88_swing_tests::Deliver(host,guest,measured,false);
        return move;
    }
    void LocalPhase(Id name){
        auto next=local;++next.instance;++next.lineage.step;next.name=name;
        ml::Move measured{};
        Check(observer.Observe(guest.scope,move.episode,actors,local,next.lineage,next,nullptr,&measured),"guest follows its own native action");
        Check(measured.episode==move.episode&&measured.phase.previous==local.name&&measured.name==name&&
              measured.hostId==57664&&measured.guestId==36746,"log the actual local choice under the physical host episode");
        local=next;
    }
    void Stage(Id physical,Id copy,bool arriveFirst){
        const auto message=HostPhase(physical);
        if(!arriveFirst)LocalPhase(copy);
        const auto result=observer.Receive(guest.scope,actors,message,local);
        const auto expected=arriveFirst?vr::PhaseArrival::LetChain:
                            physical==copy?vr::PhaseArrival::AlreadyPlaying:vr::PhaseArrival::Different;
        Check(result==expected,"a live guest chain can play ahead, agree or select a different swing");
        if(arriveFirst)LocalPhase(copy);
        observer.Confirm([](const ml::Move& m,const Action& a){Check(m.name==a.name,"only identical stages can be confirmed");});
        Check(observer.Receive(guest.scope,actors,message,local)==vr::PhaseArrival::Repeated,"duplicate receipt cannot start or publish another attack");
        Check(guest.wire.wireSent==0,"the observing PC never originates a victim attack here");
    }
};

inline void Run(){
    for(bool first:{false,true}){
        Brewery fight(ss::RightAcross.idle);
        fight.Stage(ss::RightAcross.strike,ss::RightAcross.strike,first);
        fight.Stage(ss::RightUp.tell,ss::RightDown.tell,first);
        auto choice=fight.local.lineage;++choice.step;
        Check(!fight.observer.Permits(fight.guest.scope,fight.actors,ss::RightUp.combo,fight.local,choice),
              "the copy's downward tell cannot select the host's upward stroke");
        auto stranger=fight.actors;++stranger.defender.id;
        Check(!fight.observer.Permits(fight.guest.scope,stranger,ss::RightDown.combo,fight.local,choice),"another target cannot inherit this attack");
        auto unrelated=fight.local;unrelated.lineage.id+=1;
        auto wrong=unrelated.lineage;++wrong.step;
        Check(!fight.observer.Permits(fight.guest.scope,fight.actors,ss::RightDown.combo,unrelated,wrong),"a new action sequence cannot advance the old tell");
        fight.Stage(ss::RightUp.combo,ss::RightDown.combo,first);
        Check(fight.observer.agreed==1&&fight.observer.local.back().name==ss::RightDown.combo&&
              fight.observer.remote.back().name==ss::RightUp.combo,"both actual branches retained under one opening");
    }
    Brewery matched(ss::LeftUp.idle);
    matched.Stage(ss::LeftUp.strike,ss::LeftUp.strike,true);
    matched.Stage(ss::LeftDownward.tell,ss::LeftDownward.tell,false);
    Check(matched.observer.agreed==2,"second Brewery stalker continued the same combo tell on both PCs");
    Endpoint host{true,7,74000},guest{false,3,19000};
    Advertise(host,guest,false);Advertise(guest,host,false);
    Check(!host.wire.TracksStalkerBranches(7)&&!guest.wire.TracksStalkerBranches(3)&&guest.wire.HostPlaysStalkerCombos(3),"preserve r108 support in its original direction");
    ml::Move unsupported=matched.move;
    Check(!host.wire.CanPublishStalkerStage(7,unsupported)&&!host.wire.Publish(7,host.now,unsupported),"r108 guest never receives a new host combo");
    Check(!guest.wire.CanPublishStalkerStage(3,unsupported)&&!guest.wire.Publish(3,guest.now,unsupported),"r108 host never receives an unfamiliar guest combo");
    std::cout<<"PASS r109 Brewery stalkers, matching and different local combo choices, signed progression and legacy peers\n";
}
}
