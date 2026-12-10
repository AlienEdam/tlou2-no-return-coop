#pragma once
#include "../src/enemy_shot_params.hpp"
namespace human_handoff_tests {
namespace es=standalone::enemy_shots;
using Pair=r15_awareness_fixture::EngagementPair;
using es::Id;
struct Mapping {Id scope{},id{},peerId{},spawner{};unsigned occurrence{},generation{};};
constexpr Id Shooter=6128709987718544557ULL,Spawner=11288121080509118904ULL;
constexpr Id InHand=18116839947850705236ULL,GuestDeath=630391015;
constexpr std::array<Id,9> firstService{630337781,630339640,630342812,630378765,630385500,630386968,630388187,630389937,630391031};
inline void Queue(bool queued){
    auto pair=std::make_unique<Pair>();
    pair->host.target=pair->guest.target={Spawner,Shooter,Shooter,0};pair->host.npc.id=pair->guest.npc.id=Shooter;pair->Prime();
    auto journal=std::make_unique<es::Journal>();es::Channel tx,rx(*journal);
    const auto host=Pair::Link(true,Pair::H+2),guest=Pair::Link(false,Pair::G+2);
    const auto signedTicket=pair->p1.authority.HostShot(host,Pair::HostScope,pair->host,Pair::H+2);
    const auto sign=[&](auto bytes){return pair->signer.Mac(bytes);};
    const auto verify=[&](auto bytes,auto mac){const auto expected=sign(bytes);return std::equal(expected.begin(),expected.end(),mac.begin(),mac.end());};
    const auto lookup=[&](const auto& t,auto p){return pair->p2.authority.GuestShot(guest,Pair::GuestScope,t,p,Pair::G+2);};
    const auto ticket=[&](const auto&){return signedTicket;};
    std::array<unsigned,15> emissions{},hpDebits{};
    const auto service=[&](unsigned serial,Id tick){
        const auto e=rx.Front(guest,Pair::GuestScope,Pair::G+2);Check(e&&e->serial==serial,"expected FIFO serial");
        const bool handoff=serial>=10;
        nr_enemy::View v{};v.key={guest.run,guest.encounter,pair->guest.book,Spawner,Shooter,0};
        v.peerId=Shooter;v.paired=v.peerAlive=true;v.alive=tick<GuestDeath;
        Mapping m{Pair::GuestScope,Shooter,Shooter,Spawner,0,pair->guest.npc.generation};
        const auto ready=[&](Id held,const es::Binding& actual){
            return es::RosterGate(v,guest)==es::Gate::None&&
                es::MapGate(handoff?nullptr:&m,v,Pair::GuestScope,pair->guest.npc.generation,handoff)==es::Gate::None&&
                es::ReplayBinding(actual,Pair::GuestScope,held,*e,Pair::GuestScope)==es::Gate::None&&
                pair->p2.authority.GuestShotOwner(guest,Pair::GuestScope,actual,e->proof.origin,Pair::G+2);
        };
        auto replacement=pair->guest;++replacement.npc.generation;
        Check(!ready(InHand+1,pair->guest)&&!ready(InHand,replacement),"live weapon mismatch and recycled life refuse independently");
        Check(rx.Consume(guest,Pair::GuestScope,serial,Pair::G+2,nullptr),"consume once before dispatch");
        es::Parameters prepared{};
        const auto fire=[&]{++emissions[serial];if(e->shot.player==es::Player::Guest)++hpDebits[serial];};
        bool changed=false;
        Check(!es::Issue(prepared,[&]{return ready(changed?InHand+1:InHand,pair->guest);},[&](const auto&){changed=true;return true;},fire),"in-hand change between copy and commit");
        const bool fired=es::Issue(prepared,[&]{return ready(InHand,pair->guest);},[](const auto&){return true;},fire);
        Check(fired==(tick<GuestDeath)&&!rx.Consume(guest,Pair::GuestScope,serial,Pair::G+2),"life fence and repeat receipt");
    };
    for(unsigned serial=1;serial<=14;++serial){
        auto shot=r68_shots::Observed(serial>=9,serial);shot.weapon=InHand;
        Check(tx.Publish(host,Pair::HostScope,Pair::H+2,pair->host,shot,signedTicket)==serial,"monotonic authenticated shot");
        tx.Send(host,Pair::HostScope,Pair::H+2,sign,[&](auto bytes){
            rx.Receive(bytes,guest,Pair::GuestScope,Pair::G+2,verify,lookup);
            rx.Receive(bytes,guest,Pair::GuestScope,Pair::G+2,verify,lookup);
        },ticket);
        rx.Send(guest,Pair::GuestScope,Pair::G+2,sign,[&](auto bytes){tx.Receive(bytes,host,Pair::HostScope,Pair::H+2,verify,lookup);},ticket);
        if(serial<6){Check(rx.Consume(guest,Pair::GuestScope,serial,Pair::G+2),"drain other shooter's preceding releases");continue;}
        if(queued&&serial==13)continue;
        if(queued&&serial==14)service(13,630390859);
        service(serial,firstService[serial-6]);
    }
    for(unsigned n=6;n<=14;++n)Check(emissions[n]==unsigned(n<14)&&hpDebits[n]==unsigned(n>=9&&n<14),
        "each eligible presentation and modeled physical debit is single");
}
inline void Run(){
    Queue(false);Queue(true);
    std::cout<<"PASS r359 human shots 9 through 14 in both queue orders, signed live gun, target, retirement and duplicate controls\n";
}
}
