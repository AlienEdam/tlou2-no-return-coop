#pragma once
#include "tests_r154_impact_end.hpp"

namespace signed_knife_chain_tests {
namespace pd=standalone::player_dodge;
namespace melee=standalone::r97_melee;
using impact_release_tests::Contact;
inline void Run(){
    for(bool host:{false,true}){
        Contact c(host,0);
        const auto link=c.s.session.link;
        auto other=link;other.host=!host;
        const auto now=c.s.now;
        pd::Move opening=melee::ActionOf(c.row,link,impact_release_tests::root,false,false);
        opening.serial=opening.episode=69;opening.witnessedPair=true;
        auto phase=opening;phase.serial=70;phase.name=impact_release_tests::flinch;
        phase.phase={opening.name,opening.name,1};
        pd::Mirror closed{c.scope,69};
        closed.last=opening;closed.pair=c.pair;closed.closed=closed.bindingInterrupted=true;
        auto stale=c.pair;++stale.defender.handle.generation;
        auto gap=phase;++gap.phase.index;
        Check(!closed.Reopen(c.scope,phase,stale,true,pd::Occupancy::Ready)&&
              !closed.Reopen(c.scope,phase,c.pair,false,pd::Occupancy::Ready)&&
              !closed.Reopen(c.scope,phase,c.pair,true,pd::Occupancy::OtherFight)&&
              !closed.Reopen(c.scope,gap,c.pair,true,pd::Occupancy::Ready),"recovery requires exact target, order, reach and a free pair");
        auto ended=closed;ended.terminal.ended=true;
        Check(!ended.Reopen(c.scope,phase,c.pair,true,pd::Occupancy::Ready),"a signed end is final");
        Check(closed.Reopen(c.scope,phase,c.pair,true,pd::Occupancy::Ready),"the bound signed successor recovers");
        unsigned calls{};
        const auto play=[&]{return closed.PlayerMelee(c.scope,now,phase,c.pair,
            []{return std::optional{pd::Action{}};},[]{return pd::Occupancy::Ready;},[](auto){return false;},
            [&](auto){++calls;return pd::vr::Submission{{11,phase.name,{},3}};},[&]{return now;});};
        Check(play()==pd::Result::FreshPhase&&play()==pd::Result::Ignore&&calls==1,"one fresh start follows a local closure");

        const auto chain=[&](pd::Id episode,std::span<const pd::Id> moves){
            auto signedMove=opening;signedMove.episode=signedMove.serial=episode;signedMove.name=moves.front();
            pd::Mirror playback{c.scope,episode};playback.pair=c.pair;playback.last=signedMove;
            playback.closed=playback.bindingInterrupted=true;
            unsigned starts{};
            for(unsigned i=1;i<moves.size();++i){
                signedMove.phase={moves.front(),signedMove.name,i};signedMove.name=moves[i];++signedMove.serial;
                if(i==1)Check(playback.Reopen(c.scope,signedMove,c.pair,true,pd::Occupancy::Ready),"archived successor re-admitted");
                const auto result=playback.PlayerMelee(c.scope,now+i,signedMove,c.pair,
                    []{return std::optional{pd::Action{}};},[]{return pd::Occupancy::Ready;},[](auto){return false;},
                    [&](auto){++starts;return pd::vr::Submission{{100+i,signedMove.name,{},i}};},[&]{return now+i;});
                Check(result==pd::Result::FreshPhase&&playback.last.phase.index==i,"every observed legal phase progresses once");
            }
            Check(starts+1==moves.size(),"all archived phases accounted for");
        };
        constexpr std::array<pd::Id,3> pickup{13050708741081517165ULL,2947169761259739895ULL,7376963928221484420ULL};
        constexpr std::array<pd::Id,12> wall{5450999780754023009ULL,15041604139033387766ULL,6718723743053772015ULL,
            5450996482219138376ULL,8874782765660899274ULL,9637267175827472014ULL,5450997581730766587ULL,
            2947169761259739895ULL,5992351310535227737ULL,5451003079288907642ULL,16920153092652136834ULL,1204429551625777144ULL};
        chain(41,pickup);chain(69,wall);

        const auto originalOwner=pd::owner;const bool originalObserving=pd::observing;
        pd::ClearOwner();
        melee::Messages tx(melee::Stream::PlayerDodges),rx(melee::Stream::PlayerDodges);
        const auto native=c.Play(2,0);
        const auto definition=standalone::tw_player_dodge_root::CurrentDefinition(native);
        Check(pd::PhysicalDebitAction(c.pair)==native&&pd::CommittedContact(c.pair,native,definition),
              "the debit samples the resident physical action and the two native participant handles");
        auto wrong=c.pair;++wrong.defender.handle.generation;
        Check(!pd::CommittedContact(wrong,native,definition),"a recycled victim cannot sign a lethal move");
        wrong=c.pair;wrong.attackerBody=pd::mem::Player(1);
        Check(!pd::PhysicalDebitAction(wrong),"the partner replica cannot supply the physical debit action");
        pd::Move debit{};
        pd::ObserveCommittedOwner(link,c.scope,now,c.pair,c.row,native,native.lineage,tx);
        Check(!pd::owner.move.episode,"a lone continuation has no normal opening");
        pd::ObserveCommittedOwner(link,c.scope,now,c.pair,c.row,native,native.lineage,tx,{},&debit);
        Check(debit.episode&&debit.name==native.name,"the verified physical hit signs the actual move");
        const auto first=debit.episode;
        pd::ObserveCommittedOwner(link,c.scope,now,c.pair,c.row,native,native.lineage,tx,{},&debit);
        Check(first==debit.episode,"a nested debit cannot create a second action");
        const auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
        const auto verify=[&](auto bytes,auto tag){const auto h=sign(bytes);return std::equal(tag.begin(),tag.end(),h.begin());};
        auto deliver=[&](auto bytes){
            rx.Receive(bytes,other,c.scope,now,verify);
            return rx.Receive(bytes,other,c.scope,now,verify);
        };
        tx.Send(link,c.scope,now,sign,deliver);
        pd::Move received{};
        Check(rx.Take(c.scope,now,received)&&received.name==native.name&&received.episode==first&&
            !rx.Take(c.scope,now,received),"the observer accepts the physical stage exactly once");
        auto ack=[&](auto bytes){return tx.Receive(bytes,link,c.scope,now,verify);};
        rx.Send(other,c.scope,now,sign,ack);
        auto next=opening;next.serial=next.episode=0;
        Check(tx.Publish(c.scope,now,next)!=0,"a second signed stage queues");
        tx.Send(link,c.scope,now,sign,deliver);
        Check(!rx.Take(c.scope,now+501,received),"the incoming queue keeps its original deadline");
        const auto trail=rx.StageReceiptsJson();
        Check(trail.find("ignored-duplicate")!=std::string::npos&&trail.find("expired-before-script")!=std::string::npos&&
              tx.StageReceiptsJson().find("acknowledged")!=std::string::npos,"both peers expose the authenticated stage fate");
        auto extra=opening;extra.episode=extra.serial=0;
        extra.name=nr_runner::Sid("switchblade-stab-chest-stun-finisher-sync");
        Check(melee::DebitFinisher(extra)&&!tx.Publish(c.scope,now,extra),"a legacy peer receives only its original catalogue");
        // Both endpoints advertise the expanded, registered finishing catalogue on the player channel.
        rx.Send<melee::PlayerCatalogue::IncludeDebitFinishers>(other,c.scope,now,sign,ack,true);
        tx.Send<melee::PlayerCatalogue::IncludeDebitFinishers>(link,c.scope,now,sign,deliver,true);
        Check(tx.SupportsDebitFinishers(c.scope)&&rx.SupportsDebitFinishers(c.scope),"the current peers negotiated debit finishers");
        Check(tx.Publish(c.scope,now,extra)!=0,"the actual registered terminal action can open at the debit");
        rx.Send(other,c.scope,now,sign,ack);
        tx.Send(link,c.scope,now,sign,deliver);
        Check(rx.Take(c.scope,now,received)&&received.name==extra.name&&
            standalone::infected_finisher_order::ExpectedFinal(received)==extra.name,"the new signed terminal starts a death reservation");
        standalone::infected_finisher_order::Order order;
        standalone::hits::Event hit{};
        hit.serial=26;hit.scope={link.hostBoot,link.joinBoot,c.row.key.run,c.row.key.encounter};
        hit.target={c.row.key.spawner,c.row.key.occurrence,c.row.peerId,c.row.key.id};
        hit.cause=standalone::hits::Cause::SwitchbladeFinishHealth;hit.amount=15000.f;hit.health={10.f,0.f};
        order.ReserveDebit(c.scope,now,c.row,c.pair.defender,hit,10.f);
        Check(order.Holds(c.scope,now+499,c.row.key,c.row.peerId,c.pair.defender),"hit-first preserves the exact living target for the signed phase");
        Check(!order.Holds(c.scope,now+499,c.row.key,c.row.peerId+1,c.pair.defender),"the hold cannot follow a different binding");
        order.ReserveDebit(c.scope,now+499,c.row,c.pair.defender,hit,10.f);
        Check(!order.Holds(c.scope,now+501,c.row.key,c.row.peerId,c.pair.defender),"retry cannot extend the stage deadline");
        standalone::infected_finisher_order::Order arriving;
        arriving.ReserveDebit(c.scope,now,c.row,c.pair.defender,hit,10.f);
        arriving.Receive(c.scope,now+40,received,c.row,host,c.pair.defender);
        arriving.Decided(c.scope,now+43,received,false);
        Check(!arriving.Holds(c.scope,now+44,c.row.key,c.row.peerId,c.pair.defender),"a refused signed finisher releases the damage");
        pd::owner=originalOwner;pd::observing=originalObserving;
    }
    std::puts("PASS r168 signed knife chain recovery, phase receipts and physical lethal melee stage");
}
}
