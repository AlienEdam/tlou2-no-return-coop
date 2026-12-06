#pragma once
#include "revive_transport.hpp"
#include "../src/coop_revive_damage.hpp"
#include "../src/coop_revive_pose.hpp"
#include "../src/coop_revive_outcome.hpp"

namespace revive_pair_tests {
namespace net=encounter_join;
namespace rules=standalone::coop_revive;
namespace health=standalone::coop_revive_health;
namespace outcome=standalone::coop_revive_outcome;
namespace play=standalone::coop_revive_play;
struct Player:r249_revive_transport_tests::Seat {
    net::Udp socket;
    net::Address address;
    play::Sequence animation;
    bool helped{},wasPatient{},sawPatient{};
    Player(bool host,net::Address bind):Seat(host),socket(bind),address(net::MakeAddress(L"127.0.0.1",socket.Port())){}
};
inline void Run(){
    WSADATA ws{};Check(!WSAStartup(MAKEWORD(2,2),&ws),"start UDP for both rescue owners");
    struct Winsock {~Winsock(){WSACleanup();}} winsock;
    net::Address loop{};loop.value.sin_family=AF_INET;loop.value.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    net::Digest key{};key[5]=47;nr_enemy::Signer signer(key);
    for(bool hostVictim:{false,true}){
        Player host(true,loop),guest(false,loop);
        auto& patient=hostVictim?host:guest;auto& helper=hostVictim?guest:host;
        rules::Id tick=0;unsigned wires=0;
        auto frame=[&](Player& here,Player& peer){
            here.Frame(tick);const auto now=here.Time(tick);
            here.channel.Send(now,[&](auto bytes){return signer.Mac(bytes);},[&](auto bytes){
                Check(here.socket.Send(peer.address,bytes),"deliver signed rescue over paired socket");++wires;
            });
            std::array<std::uint8_t,256> buffer{};sockaddr_in source{};
            for(int size;(size=here.socket.Receive(source,buffer))>=0;){
                const rules::Bytes bytes(buffer.data(),static_cast<size_t>(size));
                Check(peer.address.Same(source)&&here.channel.Receive(bytes,now,[&](auto data,auto tag){
                    const auto mac=signer.Mac(data);return std::equal(mac.begin(),mac.end(),tag.begin());
                }),"paired socket and authenticated rescue payload");
            }
            const auto v=here.See(tick);const auto m=here.animation.Select(v,now,{});
            here.helped|=play::Giving(m);here.wasPatient|=play::Receiving(m);here.sawPatient|=v.remoteDown;
        };
        auto step=[&](unsigned ms){for(unsigned t=0;t<ms;t+=25){tick+=25;frame(host,guest);frame(guest,host);}};
        step(750);auto state=patient.See(tick);Check(state.armed&&helper.See(tick).armed,"both r249 peers ready");
        // The archived owner lost its entire 100 HP in a single engine update.
        health::Health hp{100,100,0,0.f,1.f,1.f};
        Check(health::HealthLoss(hp,100.f).candidate&&health::ClaimDown(patient.channel,patient.Time(tick),state.binding,true),
              "single fatal write becomes one owned down");
        hp.current=1;step(450);
        const outcome::Seat ownerSeat{100,10,1,4,0,1}, copySeat{200,20,2,3,0,100};
        state=patient.See(tick);const auto observer=helper.See(tick);
        Check(outcome::Decide({outcome::PlayerDied,ownerSeat.handle,ownerSeat.generation},ownerSeat,copySeat,
             state.negotiated,state.localDown,state.remoteDown)==outcome::Suppress::Patient,"owner death blocked before both stock handlers");
        Check(outcome::Decide({outcome::NpcDied,0,0,ownerSeat.id},copySeat,ownerSeat,
             observer.negotiated,observer.localDown,observer.remoteDown)==outcome::Suppress::Partner,"observer buddy death blocked");
        helper.held=true;step(5500);state=patient.See(tick);
        Check(state.restorePending&&helper.helped&&patient.wasPatient&&helper.sawPatient,"both animation roles and accepted five-second hold");
        hp.current=health::RestoredHealth(hp.maximum);
        Check(hp.current==40&&patient.channel.ConfirmRestore(patient.Time(tick),state.localEpisode,state.binding),"only owner acknowledges restored HP");
        helper.held=false;step(550);Check(!patient.See(tick).localDown&&!helper.See(tick).remoteDown&&
            !patient.See(tick).terminal&&!helper.See(tick).terminal&&wires>30,"both continue the original encounter after rescue");
        state=patient.See(tick);
        Check(state.armed&&health::HealthLoss(hp,static_cast<float>(hp.current)).candidate&&
              health::ClaimDown(patient.channel,patient.Time(tick),state.binding,true),"second recoverable lethal hit after the help-up");
        const unsigned secondWindow=rules::BleedWindow(1);
        step(secondWindow-25);
        const auto last=patient.See(tick),standing=helper.See(tick);
        Check(last.localDown&&last.bleedRemainingMs==25&&!last.terminal&&standing.remoteDown&&
              !standing.localDown&&!standing.terminal,"with 25 ms left both games stay live and the helper is standing");
        step(1200);
        const auto expired=patient.See(tick),survivor=helper.See(tick);
        Check(expired.terminal&&survivor.terminal&&!expired.negotiated&&!survivor.negotiated,
              "one natural bleed-out returns both connected seats to the stock failure path");
        Check(outcome::Decide({outcome::PlayerDied,ownerSeat.handle,ownerSeat.generation},ownerSeat,copySeat,
              expired.negotiated,expired.localDown,expired.remoteDown)==outcome::Suppress::None&&
              outcome::Decide({outcome::PlayerDied,copySeat.handle,copySeat.generation},copySeat,ownerSeat,
              survivor.negotiated,survivor.localDown,survivor.remoteDown)==outcome::Suppress::None,
              "the native player death reaches the retail scripts on the patient and the previously standing helper");
    }
    std::puts("PASS r249 lethal hit to two-way UDP revive, both animation roles, stock outcome and owner HP handback");
    std::puts("PASS r249 a lone patient bleeding out ends both runs with the partner still standing over signed UDP");
}
}
