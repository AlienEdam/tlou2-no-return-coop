#pragma once
#include "../src/enemy_shot_params.hpp"
#include "../src/commands.hpp"
namespace human_handoff_tests {
namespace es=standalone::enemy_shots;
using Pair=r15_awareness_fixture::EngagementPair;
using es::Id;
struct Mapping {Id scope{},id{},peerId{},spawner{};unsigned occurrence{},generation{};};
constexpr Id Shooter=6128709987718544557ULL,Spawner=11288121080509118904ULL;
constexpr Id InHand=18116839947850705236ULL,GuestDeath=630391015;
constexpr std::array<Id,14> accepted{630265593,630267234,630268843,630270421,630271125,630337781,630339640,630342812,630378750,630385484,630386421,630388187,630389937,630390859};
constexpr std::array<Id,14> firstService{630265609,630267234,630268843,630270421,630271125,630337781,630339640,630342812,630378765,630385500,630386968,630388187,630389937,630391031};
inline void Queue(bool queued){
    auto pair=std::make_unique<Pair>();
    pair->host.target=pair->guest.target={Spawner,Shooter,Shooter,0};pair->host.npc.id=pair->guest.npc.id=Shooter;pair->Prime();
    auto opening=std::make_unique<Pair>();
    constexpr Id openingShooter=16559740607205570922ULL,openingSpawner=3644443577285513992ULL,openingWeapon=6557636444410872296ULL;
    opening->host.target=opening->guest.target={openingSpawner,openingShooter,openingShooter,1};
    opening->host.npc.id=opening->guest.npc.id=openingShooter;
    ++opening->guest.npc.generation;++opening->host.npc.generation;opening->Prime();
    auto journal=std::make_unique<es::Journal>();es::Channel tx,rx(*journal);

    const auto sign=[&](auto bytes){return pair->signer.Mac(bytes);};
    const auto verify=[&](auto bytes,auto mac){const auto expected=sign(bytes);return std::equal(expected.begin(),expected.end(),mac.begin(),mac.end());};

    std::array<unsigned,15> emissions{},hpDebits{};
    const auto service=[&](unsigned serial,Id tick){
        auto& source=serial<=5?*opening:*pair;const auto guest=Pair::Link(false,tick);
        const auto heldItem=serial<=5?openingWeapon:InHand;
        const auto e=rx.Front(guest,Pair::GuestScope,tick);Check(e&&e->serial==serial&&e->at==accepted[serial-1],"expected FIFO serial and arrival time");
        const bool handoff=serial>=10;
        const auto& b=source.guest;const bool nativeAlive=tick<GuestDeath;
        nr_enemy::View v{};v.key={guest.run,guest.encounter,b.book,b.target.spawner,b.npc.id,b.target.ordinal};
        v.peerId=b.target.hostId;v.paired=v.peerAlive=true;
        // The roster can publish the death on either side of this service. The physical read is independent.
        v.alive=queued||nativeAlive;
        const auto life=es::ShooterLife(v,guest,true,[&]{return nativeAlive;});
        if(serial==14)Check(life==(queued?es::Gate::NativeLife:es::Gate::LocalDead),"post-death service in both death/shot queue orders");
        Mapping m{Pair::GuestScope,b.npc.id,v.peerId,b.target.spawner,b.target.ordinal,b.npc.generation};
        const auto ready=[&](Id held,const es::Binding& actual){
            return life==es::Gate::None&&
                es::MapGate(handoff?nullptr:&m,v,Pair::GuestScope,b.npc.generation,handoff)==es::Gate::None&&
                es::ReplayBinding(actual,Pair::GuestScope,held,*e,Pair::GuestScope)==es::Gate::None&&
                source.p2.authority.GuestShotOwner(guest,Pair::GuestScope,actual,e->proof.origin,tick);
        };
        auto replacement=b;++replacement.npc.generation;auto victim=b;++victim.seat0.generation;
        Check(!ready(heldItem+1,b)&&!ready(heldItem,replacement)&&!ready(heldItem,victim),"live weapon, shooter and target generations checked independently");
        es::Parameters prepared{};
        const auto fire=[&]{
            Check(rx.Consume(guest,Pair::GuestScope,serial,tick,nullptr),"one claim immediately before stock can act");
            ++emissions[serial];if(e->shot.player==es::Player::Guest)++hpDebits[serial];
        };
        bool changed=false;
        Check(!es::Issue(prepared,[&]{return ready(changed?heldItem+1:heldItem,b);},[&](const auto&){changed=true;return true;},fire),"in-hand change between copy and commit");
        const auto retry=rx.Front(guest,Pair::GuestScope,tick);
        Check(retry&&retry->serial==serial&&!emissions[serial],"transient pre-entry refusal leaves the signed event available");
        const bool fired=es::Issue(prepared,[&]{return ready(heldItem,b);},[](const auto&){return true;},fire);
        if(!nativeAlive)Check(rx.Consume(guest,Pair::GuestScope,serial,tick,"binding-retired"),"retire without native entry");
        Check(fired==nativeAlive&&!rx.Consume(guest,Pair::GuestScope,serial,tick),"life fence and repeat receipt");
    };
    for(unsigned serial=1;serial<=14;++serial){
        auto& source=serial<=5?*opening:*pair;
        const auto g=accepted[serial-1],h=g+200000;
        const auto host=Pair::Link(true,h),guest=Pair::Link(false,g);
        source.Observe(h,true);source.Read(g);source.Round(h,g);
        const auto signedTicket=source.p1.authority.HostShot(host,Pair::HostScope,source.host,h);
        const auto ticket=[&](const auto&){return signedTicket;};
        const auto lookup=[&](const auto& target,auto proof){return source.p2.authority.GuestShot(guest,Pair::GuestScope,target,proof,g);};
        auto shot=r68_shots::Observed(serial<=5||serial>=9,serial);shot.weapon=serial<=5?openingWeapon:InHand;
        Check(tx.Publish(host,Pair::HostScope,h,source.host,shot,signedTicket)==serial,"monotonic authenticated shot");
        tx.Send(host,Pair::HostScope,h,sign,[&](auto bytes){
            rx.Receive(bytes,guest,Pair::GuestScope,g,verify,lookup);
            rx.Receive(bytes,guest,Pair::GuestScope,g,verify,lookup);
        },ticket);
        rx.Send(guest,Pair::GuestScope,g,sign,[&](auto bytes){tx.Receive(bytes,host,Pair::HostScope,h,verify,lookup);},ticket);
        if(queued&&serial==13)continue;
        if(queued&&serial==14)service(13,630390859);
        service(serial,firstService[serial-1]);
    }
    for(unsigned n=1;n<=14;++n)Check(emissions[n]==unsigned(n<14)&&hpDebits[n]==unsigned(n<=5||(n>=9&&n<14)),
        "each eligible presentation and modeled physical debit is single");
}
// r815 play 1, guest shot 10. The host fired at 403737109 and this PC accepted it
// at 403737140, but the enemy had no playback slot until 403738187.
inline void Handoff(){
    namespace oa=standalone::ordinary_animation;using standalone::r97_commands::Actor;using standalone::r97_commands::HumanWithoutSlot;
    constexpr Id scope=16,spawner=4690767843380649781ULL;constexpr std::uint16_t ordinal=1;
    std::array<oa::Slot,2> roster{};roster[0]={spawner,0,{oa::Life::Local,"other life"}};
    roster[1]={spawner,ordinal,{oa::Life::Bound,"host human pose during guest AI handoff"}};
    Actor a{};a.key.scope=scope;a.key.spawner=spawner;a.key.occurrence=ordinal;a.human=a.humanAiHandoff=true;
    bool handoff{};
    const auto ready=[&]{return HumanWithoutSlot(roster,std::span(&a,1),scope,spawner,ordinal,&handoff);};
    Check(ready()&&handoff,"host pose during the AI handoff fires at once, subject to a live fight check");
    a.humanAiHandoff=false;Check(!ready(),"an ordinary slot keeps its own check");
    a.humanAiHandoff=true;a.human=false;Check(!ready(),"infected unchanged");a.human=true;
    a.key.scope=15;Check(!ready(),"earlier encounter");a.key.scope=scope;
    a.key.occurrence=0;Check(!ready(),"another life of the spawner");a.key.occurrence=ordinal;
    roster[1].state.life=oa::Life::Removed;a.humanAiHandoff=false;Check(!ready(),"removed body");
    roster[1].state.life=oa::Life::Local;Check(ready()&&!handoff,"local playback unchanged");
    a.humanAiHandoff=true;Check(ready()&&!handoff,"explicit local playback wins");
    nr_enemy::View v{};v.key={2,1,2,spawner,9509633373190018587ULL,ordinal};v.peerId=v.key.id;
    Check(es::MapGate<Mapping>(nullptr,v,scope,236739,false)==es::Gate::Slot&&
          es::MapGate<Mapping>(nullptr,v,scope,236739,true)==es::Gate::None,"the missing slot was the only refusal");
    std::cout<<"PASS r816 signed human shot during an AI handoff, with life, scope and infected controls\n";
}
inline void Run(){
    Handoff();
    Queue(false);Queue(true);
    std::cout<<"PASS r359 human shots 9 through 14 in both queue orders, signed live gun, target, retirement and duplicate controls\n";
}
}
