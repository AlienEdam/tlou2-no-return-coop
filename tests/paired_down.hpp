// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/paired_down.hpp"
#include "bystander.hpp"
#include "revive_transport.hpp"
#include "../src/coop_revive_damage.hpp"
#include "../src/infected_archetype.hpp"
#include <thread>

namespace paired_down_tests {
namespace pd=standalone::paired_down;
namespace by=standalone::bystander;
namespace moves=standalone::r97_melee;
namespace rescue=r249_revive_transport_tests;
using rescue::Check;
using pd::State;
using pd::Result;
using pd::U;

template<class Sign> void Order(bool host,const Sign& sign,bool escape=false,U recipe=123,U move=31){
    rescue::Pair<Sign> p(sign);p.Ready();
    auto& patient=host?p.host:p.guest;
    auto& other=host?p.guest:p.host;
    const auto token=patient.See(p.at).binding;
    nr_enemy::Link sender{91,182,7,3,100,true,host,true},observer=sender;
    observer.host=!host;
    const U scope=51;
    auto verify=[&](auto data,auto tag){
        const auto mac=sign(data);return std::equal(mac.begin(),mac.end(),tag.begin());
    };
    moves::Messages owner(moves::Stream::PlayerDodges),peer(moves::Stream::PlayerDodges);
    std::vector<std::uint8_t> offer;
    auto send=[&](auto bytes){
        if(bytes[6]==pd::Capability)offer.assign(bytes.begin(),bytes.end());
        return true;
    };
    pd::peerScope=0;pd::enabled=false;
    owner.Send<moves::PlayerCatalogue::IncludeEscapeRoots>(sender,scope,100,sign,send,true);
    Check(offer.empty(),"off advertised paired rescue");
    pd::enabled=true;sender.at=observer.at=2200;
    owner.Send<moves::PlayerCatalogue::IncludeEscapeRoots>(sender,scope,2200,sign,send,true);
    Check(!offer.empty(),"missing paired rescue offer");
    offer.back()^=1;peer.Receive(offer,observer,scope,2200,verify);
    Check(!pd::Shared(scope),"forged offer");offer.back()^=1;
    peer.Receive(offer,observer,scope,2200,verify);
    Check(pd::Shared(scope)&&!pd::Shared(scope+1),"room negotiation");
    auto f=r207_tests::Example();
    f.move.target.spawner=recipe;f.move.move=f.move.enemyMove=move;
    f.move.ticket.allocation=5;f.move.ticket.generation={11,12};
    f.grabbedPlayer=f.move.reference;
    // Separate sender and receiver channels. Switch the process-local
    // capability at the PC boundary, including a lost owner offer.
    const auto delivery=[&](bool reverse,bool peerOff,bool play){
        by::Channel a(host),b(host);
        std::vector<std::vector<std::uint8_t>> packets;
        auto end=f;end.released=true;++end.sequence;end.grabbedPlayer.reset();
        auto save=[&](auto bytes){packets.emplace_back(bytes.begin(),bytes.end());};
        pd::peerScope=scope;
        a.Publish(scope,2200,f,true);a.SendFrames(sender,scope,2201,sign,save,true,true);
        a.Publish(scope,2202,end,true);a.SendFrames(sender,scope,2203,sign,save,true,true);
        Check(packets.size()==2,"start/end packet count");
        pd::peerScope=peerOff?0:scope;
        auto receive=[&](unsigned i){Check(b.Receive(packets[i],observer,scope,2204+i,verify,true,true),"frame rejected");};
        if(reverse){
            receive(1);Check(!b.Pop(scope),"END before START was consumed");
            b.SendFrames(observer,scope,2205,sign,[&](auto){Check(false,"orphan END echo");},true,true);
        }
        receive(0);const auto start=b.Pop(scope);
        Check(start&&!start->frame.released,"delayed START lost");
        if(play)b.Started(scope,start->frame);
        receive(1);const auto stop=b.Pop(scope);
        Check(stop&&stop->frame.released,"repeated END lost");
        b.Processed(scope,stop->frame);
        b.SendFrames(observer,scope,2207,sign,save,true,true);
        Check(packets.size()==3,"missing receipt");
        pd::peerScope=scope;
        Check(a.Receive(packets.back(),sender,scope,2208,verify,true,true),"receipt rejected");
        Check(a.HandedBack(scope,end.sequence)==(!peerOff&&play),"false handback");
    };
    delivery(true,false,true);delivery(false,true,true);delivery(false,false,false);
    by::Channel tx(host),rx(host);
    auto transfer=[&](U now){
        tx.SendFrames(sender,scope,now,sign,[&](auto bytes){
            Check(rx.Receive(bytes,observer,scope,now,verify,true,true),"signed grab rejected");
        },true,true);
    };
    unsigned receipts{};
    auto echo=[&](U now){
        rx.SendFrames(observer,scope,now,sign,[&](auto bytes){
            ++receipts;Check(tx.Receive(bytes,sender,scope,now,verify,true,true),"signed echo rejected");
        },true,true);
    };
    tx.Publish(scope,2200,f,true);transfer(2201);
    const auto first=rx.Pop(scope);
    Check(first&&by::GrabPairSample(first->frame)&&first->frame.move.clips==f.move.clips&&
        first->frame.move.seconds==f.move.seconds&&first->frame.move.reference==f.move.reference,
        "lost signed paired roles or reference");
    rx.Started(scope,first->frame);
    echo(2202);Check(receipts==1,"start echo");
    unsigned writes{};
    const auto floor=[&]{++writes;return true;};
    if(escape){
        ++f.sequence;f.released=true;f.grabbedPlayer.reset();
        tx.Publish(scope,2300,f,true);transfer(2301);
        const auto end=rx.Pop(scope);
        Check(end&&end->frame.released,"escape lacked signed end");
        rx.Processed(scope,end->frame);echo(2302);p.Run(1100);
        for(const auto& state:{patient.See(p.at),other.See(p.at)})
            Check(!state.localEpisode&&!state.remoteEpisode&&!state.localDown&&!state.remoteDown,"escape opened rescue");
        Check(!writes&&tx.HandedBack(scope,f.sequence),"escape floor write or missing release");return;
    }
    pd::Wait kill{2203};
    Check(kill.Step(2240,State::Ended,State::Playing,false)==Result::Wait,"shorter role released both");
    p.Run(500);
    Check(!patient.See(p.at).localDown&&!other.See(p.at).remoteDown,"rescue spent during playback");
    Check(kill.Step(2300,State::Ended,State::Ended,false)==Result::Release,"missing release");
    ++f.sequence;f.released=true;f.grabbedPlayer.reset();
    tx.Publish(scope,2300,f,true);transfer(2301);echo(2302);transfer(2340);echo(2341);
    Check(receipts==1&&!tx.HandedBack(scope,f.sequence),"network acknowledged an unprocessed release");
    auto end=rx.Pop(scope);
    Check(end&&end->frame.released&&by::SameTerminal(first->frame.move,end->frame.move),"release key");
    rx.Processed(scope,end->frame);echo(2342);
    Check(receipts==2&&tx.HandedBack(scope,f.sequence)&&!tx.HandedBack(scope,f.sequence-1)&&
        kill.Step(2343,State::Ended,State::Ended,true)==Result::Finish,"wrong release receipt");
    Check(!pd::Down(patient.channel,patient.Time(p.at),token+1,floor)&&!writes,"foreign patient");
    Check(pd::Down(patient.channel,patient.Time(p.at),token,floor)&&writes==1,"ordinary down refused");
    Check(!pd::Down(patient.channel,patient.Time(p.at),token,floor)&&writes==1,"duplicate restarted rescue");
    const auto seen=patient.See(p.at);
    Check(seen.localDown&&seen.bleedRemainingMs==rescue::rv::InitialBleedMs,"early timer");
    p.Run(350);
    Check(other.See(p.at).remoteDown&&!other.See(p.at).localDown&&
          other.See(p.at).remoteEpisode==seen.localEpisode,"signed down episode missing");
    other.held=true;other.metres=patient.metres=.6f;p.Run(6500);
    Check(patient.See(p.at).restorePending&&patient.channel.ConfirmRestore(patient.Time(p.at),
        seen.localEpisode,token),"ordinary restore refused");p.Run(350);
    Check(!patient.See(p.at).localDown&&!patient.See(p.at).terminal&&!other.See(p.at).remoteDown,"ordinary rescue failed");
}
inline void Run(){
    const auto save=pd::enabled;const auto peer=pd::peerScope.load();const auto handler=pd::intercept;
    pd::enabled=false;
    pd::intercept=[](pd::Death,U,U)->bool{throw std::runtime_error("disabled callback");};
    for(auto s:{pd::Signal::Die,pd::Signal::Quiet,pd::Signal::Set,pd::Signal::Debit})
        Check(!pd::Request({s},1,5),"off intercepted a request");
    pd::intercept=nullptr;
    const auto sign=[](auto bytes){
        std::array<std::uint8_t,32> mac{};
        for(std::size_t i=0;i<bytes.size();++i)mac[i%32]=std::uint8_t(mac[i%32]*17+bytes[i]);
        return mac;
    };
    const auto wire=[&](bool viaGate){
        rescue::Pair<decltype(sign)> p(sign);p.Ready();
        if(!viaGate||!pd::Request({pd::Signal::Die},1,100))p.Knock(p.guest);
        p.Run(300);return std::pair{p.host.last,p.guest.last};
    };
    Check(wire(true)==wire(false),"off packet bytes changed");
    std::cout<<"PASS r534 disabled callback bypass, no capability and byte-identical signed rescue packets\n";
    pd::Action a{1,2,{3,4,5},6},v=a;
    Check(pd::Linked(v,a),"shared pair");++a.generation;
    Check(!pd::Linked(v,a),"allocation reuse");++a.instance;
    Check(pd::Linked(v,a),"linked pair");++a.lineage.step;
    Check(!pd::Linked(v,a),"wrong step");
    Check(!pd::Related(pd::Signal::Die,true,true,true)&&!pd::Related(pd::Signal::Quiet,true,true,true)&&
          !pd::Related(pd::Signal::Set,true,false,true)&&pd::Related(pd::Signal::Set,true,true,false)&&
          !pd::Related(pd::Signal::Debit,false,true,true)&&!pd::Related(pd::Signal::Debit,true,false,true)&&
          pd::Related(pd::Signal::Debit,true,true,true)&&
          !pd::Related(pd::Signal::Debit,true,true,false),"foreign lethal attribution");
    for(bool host:{false,true})Order(host,sign,true);
    std::cout<<"PASS r534 reversed END, delayed START, skipped playback and one-way capability on both seats\n";
    std::cout<<"PASS r534 escape without a kill, unrelated damage, shared allocation and linked step controls\n";
    pd::Track shortRole,longRole;
    pd::Wait early{100},late{900},abort{100},stalled{100};
    Check(early.Step(300,shortRole.Read(1,2,1),longRole.Read(3,4,.25f),false)==Result::Wait&&
          early.Step(600,shortRole.Read(0,0,-1),longRole.Read(3,4,.9f),false)==Result::Wait&&
          early.Step(900,State::Ended,longRole.Read(3,4,1),false)==Result::Release,"early kill");
    Check(late.Step(900,State::Ended,State::Ended,false)==Result::Release&&
          late.Step(901,State::Ended,State::Ended,true)==Result::Finish,"late kill");
    Check(abort.Step(110,State::Playing,longRole.Read(3,5,.1f),false)==Result::Interrupted,"abort");
    Check(stalled.Step(100+pd::Wait::Limit,State::Missing,State::Playing,false)==Result::Expired&&
          early.Step(900+pd::Wait::ReceiptLimit,State::Ended,State::Ended,false)==Result::LostReceipt,"bounded wait");
    std::cout<<"PASS r534 kill before and after both ends, abort, stalled sampler and lost release timeout\n";
    using encounter_start::Sid;
    for(bool host:{false,true}){
        rescue::Pair<decltype(sign)> p(sign);p.Ready();
        auto& seat=host?p.host:p.guest;
        const auto at=seat.Time(p.at),binding=seat.See(p.at).binding;
        unsigned callbacks{};
        Check(seat.channel.ReplayStanding(at,[&]{
            ++callbacks;
            std::thread worker([&]{
                Check(!seat.channel.Down(at,binding)&&!seat.channel.CoverNativeDeath(at,binding,[]{return true;}),
                      "competing injury won during replay");
            });
            worker.join();
            Check(!seat.channel.Inspect(at).localDown,"reentrant inspection blocked or down");
        })&&callbacks==1,"replay reservation");
        Check(seat.channel.Down(at,binding)&&!seat.channel.ReplayStanding(at,[&]{++callbacks;})&&callbacks==1,
              "existing patient replayed");
        for(auto recipe:{Sid("infected-clicker"),Sid("infected-bloater"),Sid("infected-runner"),Sid("infected-stalker")}){
            const auto kind=standalone::infected_archetype::FromActor(recipe);
            using K=standalone::infected_archetype::Kind;
            Check(kind!=K::Unknown,"unknown test cast");
            const auto move=kind==K::Clicker?Sid("rogue-infected-shared-left-neck-bite-finisher"):
                kind==K::Bloater?Sid("rogue-infected-bloater-kill-gorilla-pound"):Sid("rogue-npc-infected-standing-struggle-finisher");
            Order(host,sign,false,recipe,move);
        }
    }
    // Recorded host hit. The trace has no registered bite on either machine.
    namespace health=standalone::coop_revive_health;
    rescue::Pair<decltype(sign)> recorded(sign);recorded.Ready();
    const auto hit=recorded.host.Time(recorded.at);
    Check(health::HealthLoss({100,100,0,0,1,1},2000).candidate&&
          health::ClaimDown(recorded.host.channel,hit,recorded.host.See(recorded.at).binding,true),
          "unpaired lethal clicker hit missed ordinary rescue");
    recorded.Step(16);Check(recorded.host.See(recorded.at).localDown,"patient missing at +16 ms");
    recorded.Run(6937-16);recorded.guest.held=true;recorded.guest.metres=recorded.host.metres=.6f;
    recorded.Run(5500);
    const auto patient=recorded.host.See(recorded.at);
    Check(patient.restorePending&&recorded.host.channel.ConfirmRestore(recorded.host.Time(recorded.at),
        patient.localEpisode,patient.binding),"recorded patient did not revive");
    pd::Wait delayed{2000};
    Check(delayed.Step(32500,State::Ended,State::Playing,false)==Result::Wait&&
          pd::FollowOwner(true,32500,32495,10)&&!pd::FollowOwner(true,32500,31900,0)&&
          delayed.Step(34000,State::Ended,State::Playing,false)==Result::Expired,"observer used its own start");
    std::cout<<"PASS r534b both seats reserve replay, follow late acceptance and revive after four infected grab types\n";
    pd::intercept=handler;pd::enabled=save;pd::peerScope=peer;
    std::cout<<"PASS r534 both owner seats sign paired roles, process release, then start one full rescue and revive\n";
}
}
