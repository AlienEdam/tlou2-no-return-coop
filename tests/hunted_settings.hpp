#pragma once
#include "encounter_scaling.hpp"

namespace hunted_settings_tests {
namespace es=standalone::encounter_scaling;
namespace ej=encounter_join;
using Id=es::Id;
struct Seat {
    ej::Session session;
    es::Channel channel;
    es::EncounterHistory history;
    es::Settings configured;
    bool capable{true};
    Seat(bool host,Id boot,es::Settings local):session(host?ej::Role::Host:ej::Role::Join,boot),configured(local){}
    void Hello(Seat& other,ej::Signer& signer,Id now){
        session.AdvertiseEncounterScaling(capable);
        session.Tick(now,true,{},nullptr,[&](const ej::Message& m){
            const auto wire=signer.Sign(m);ej::Message received{};
            Check(signer.Authentic(wire)&&ej::Decode(std::span(wire).first(ej::PayloadBytes),received),"production signed Hello");
            other.session.Receive(received,now,nullptr,[]{return ej::BoardState{};},[](auto){});
        });
    }
    void Update(Id now,bool present=true){channel.Update(session,present,false,capable,configured,now);}
};
inline void Run(){
    es::activeRuleScope=7;es::blockedManagers=1u<<8;es::ObserveMode(7,1);
    Check(es::CanApplyRules(),"an unrelated boss script cannot withdraw verified Hunted rules");
    es::blockedManagers|=es::HuntedRule;Check(!es::CanApplyRules(),"the consuming Hunted manager failed");
    es::activeRuleScope=8;Check(!es::CanApplyRules(),"a new room cannot inherit old mode evidence");
    es::blockedManagers=0;es::activeRuleScope=0;
    ej::Digest secret{};secret[0]=27;ej::Signer signer(secret);
    for(bool swap:{false,true}){
        const es::Settings pcA=encounter_scaling_tests::Parse("[Encounters]\nHoldoutEnemiesPerWave=1\nHuntedSpawnRate=1\nHuntedActiveEnemyCap=1\nBossHealth=3");
        const es::Settings pcB=encounter_scaling_tests::Parse("[Encounters]\nHoldoutEnemiesPerWave=1\nHuntedSpawnRate=2\nHuntedActiveEnemyCap=2\nCaptureEnemies=5");
        Seat host(true,swap?702:701,swap?pcB:pcA),guest(false,swap?701:702,swap?pcA:pcB);
        const auto chosen=host.configured;
        std::vector<std::uint8_t> wire,oldConfirm;
        auto capture=[&](auto bytes){wire.assign(bytes.begin(),bytes.end());};
        auto send=[&](Seat& from,Seat& to,Id tick,bool drop=false){
            wire.clear();from.channel.SendDue(signer,tick,capture);Check(!wire.empty(),"expected settings datagram");
            if(!drop)Check(to.channel.Receive(signer,wire,tick),"parsed settings datagram");
        };
        auto update=[&](Id tick){host.Update(tick);guest.Update(tick);};
        auto hello=[&](Id tick){host.Hello(guest,signer,tick);guest.Hello(host,signer,tick);update(tick);};
        const es::EncounterKey room{host.session.Boot(),guest.session.Boot(),1};
        auto record=[&](Id tick,unsigned seq){
            auto key=room;key.seq=seq;
            host.channel.Record(host.history,key,true,tick);guest.channel.Record(guest.history,key,false,tick);
        };
        auto stock=[&](Id tick){return !host.channel.Expiry(tick)&&!guest.channel.Expiry(tick);};
        host.session.OfferRules(81);hello(1000);
        Check(stock(1000),"unmatched ordinary rules select stock");
        wire.clear();host.channel.SendDue(signer,1001,capture);Check(wire.empty(),"no offer before accepted rules");
        Check(guest.session.AcceptRules(room.host,room.guest,81),"guest accepts host rules");
        hello(1200);record(1200,1);
        send(host,guest,1210);send(guest,host,1220,true);Check(stock(1220),"lost echo leaves both seats stock");
        send(host,guest,1420);send(guest,host,1430);send(host,guest,1630,true);oldConfirm=wire;
        Check(!guest.channel.Expiry(1630),"lost first confirmation cannot scale guest");
        send(host,guest,2050);send(guest,host,2060);send(host,guest,2260);
        Check(host.channel.Current(2260)==chosen&&guest.channel.Current(2260)==chosen,"both use this host's complete tuple");
        record(2260,1);
        for(auto* seat:{&host,&guest})seat->history.Consume(es::Consumer::Cap,chosen.cap,4,4*chosen.cap,2261);
        send(host,guest,2750);
        Check(guest.channel.Current(2750)==chosen&&guest.channel.Expiry(2750)==4060,
            "an identical retry preserves the confirmed tuple without extending its lease");
        guest.channel.Receive(signer,oldConfirm,3900);
        Check(stock(4060),"duplicate packets and a silent link cannot renew either lease");
        record(4060,1);record(4061,0);
        guest.capable=false;hello(4300);record(4300,2);
        Check(host.session.SupportsExtendedWaveClaims(),"a temporary rule refusal preserves the peer's extended claim range");
        wire.clear();host.channel.SendDue(signer,4310,capture);Check(wire.empty()&&stock(4310),"missing capability inhibits scaling");
        guest.capable=true;hello(5500);send(host,guest,5510);send(guest,host,5520);send(host,guest,5720);
        Check(guest.channel.Current(5720)==chosen,"compatible profile recovers on the next Hello");
        host.session.OfferRules(82);hello(6000);
        guest.channel.Receive(signer,oldConfirm,6001);Check(stock(6001),"changed rules reject the older confirmation");
        Check(guest.session.AcceptRules(room.host,room.guest,82),"new host rules");hello(6200);
        host.Update(6220,false);guest.Update(6220,false);update(6250);
        guest.channel.Receive(signer,oldConfirm,6251);Check(stock(6251),"reconnect requires a fresh offer and echo");
        send(host,guest,6260);send(guest,host,6270);send(host,guest,6470);
        record(6470,2);
        host.capable=false;hello(6500);Check(stock(6500),"host rule loss withdraws capability in its signed Hello");
        record(6500,0);record(6510,0);
        std::ostringstream out;guest.history.Json(out);const auto log=out.str();
        Check(log.find("\"encounterSeq\":1")!=log.npos&&log.find("\"encounterSeq\":2")!=log.npos&&
            log.find("\"lastTick\":2260")!=log.npos&&log.find("\"leaseLoss\":4060")!=log.npos&&
            log.find("\"leaseLoss\":6500,\"leaseUntil\":0")!=log.npos&&
            log.find("\"huntedActiveCap\":{\"reads\":1")!=log.npos,"two encounters retain phases, consumption and expiry");
        for(auto* seat:{&host,&guest}){
            std::ostringstream snapshot;seat->history.Json(snapshot);
            std::cout<<"Offline Hunted settings {\"swapped\":"<<swap<<",\"localHost\":"<<(seat==&host)<<snapshot.str()<<"}\n";
        }
    }
    Seat host(true,901,es::Defaults),guest(false,902,es::Settings{});
    ej::Digest key{};ej::Signer mac(key);
    host.session.OfferRules(31);
    host.Hello(guest,mac,10);guest.Hello(host,mac,10);
    Check(guest.session.AcceptRules(901,902,31),"Holdout run rules");
    guest.Hello(host,mac,1100);host.Hello(guest,mac,1100);
    auto deliver=[&](Seat& from,Seat& to,Id now){
        from.Update(now);to.Update(now);
        bool sent=false;from.channel.SendDue(mac,now,[&](auto wire){
            sent=to.channel.Receive(mac,wire,now);
        });Check(sent,"Holdout signed exchange");
    };
    deliver(host,guest,1110);
    auto legacyHost=host.channel;
    auto echoSender=guest.channel;
    echoSender.SendDue(mac,1120,[&](auto bytes){
        // r377 uses the same signed payload with an ordinary, unflagged sequence.
        bytes[39]&=0x7f;
        auto tag=mac.ExtensionMac(std::span(bytes).first(es::Channel::Bytes));
        std::copy(tag.begin(),tag.end(),bytes.begin()+es::Channel::Bytes);
        legacyHost.Receive(mac,bytes,1120);
        bytes[39]|=0x80;
        legacyHost.Receive(mac,bytes,1121); // Unauthenticated capability change.
    });
    legacyHost.Update(host.session,true,false,true,host.configured,1122);
    auto legacyExpected=es::Defaults;legacyExpected.holdout=1;
    Check(legacyHost.Current(1122)==legacyExpected,"legacy guest keeps the first five factors and stock Holdout");
    deliver(guest,host,1120);
    Check(host.channel.Current(1120).holdout==1&&host.channel.Current(1120).capture==2,
          "first offer preserves the legacy tuple");
    deliver(host,guest,1330);deliver(guest,host,1340);deliver(host,guest,1540);
    Check(guest.channel.Current(1540)==es::Defaults&&host.channel.Current(1540)==es::Defaults,
          "capable guest agrees to host Holdout factor despite different local settings");
    Check(guest.channel.Current(3340)==es::Settings{},"expired Holdout lease restores stock");
    std::puts("PASS r381 signed Holdout capability, legacy offer, agreement and expiry");
    // Keep both channels (including sent_, seen_ and capability state) across the role change.
    auto& nextHost=guest;
    auto& nextGuest=host;
    nextHost.session=ej::Session(ej::Role::Host,902);
    nextGuest.session=ej::Session(ej::Role::Join,901);
    nextHost.configured=es::Defaults;
    nextHost.configured.capture=6;
    nextHost.configured.holdout=7;
    nextHost.session.OfferRules(32);
    nextHost.Hello(nextGuest,mac,4000);nextGuest.Hello(nextHost,mac,4000);
    Check(nextGuest.session.AcceptRules(902,901,32),"swapped guest accepts the new host's rules");
    nextGuest.Hello(nextHost,mac,5100);nextHost.Hello(nextGuest,mac,5100);
    deliver(nextHost,nextGuest,5110);deliver(nextGuest,nextHost,5120);
    auto firstOffer=nextHost.configured;firstOffer.holdout=1;
    Check(nextHost.channel.Current(5120)==firstOffer,"only the guest echo establishes Holdout capability");
    deliver(nextHost,nextGuest,5330);deliver(nextGuest,nextHost,5340);deliver(nextHost,nextGuest,5540);
    Check(nextHost.channel.Current(5540)==nextHost.configured&&nextGuest.channel.Current(5540)==nextHost.configured,
          "same-boot role swap confirms the new host's settings on both seats");
    std::puts("PASS r381 same-boot role swap preserves the signed settings watermark and confirms the new host");
    // A legacy guest restarts while the host and rules stay the same.
    es::Pair replacement{902,903,32,true};
    es::Channel olderGuest;
    auto guestPair=replacement;guestPair.localHost=false;
    olderGuest.Link(guestPair,{});
    auto expected=nextHost.configured;expected.holdout=1;
    auto offerToOlder=[&](Id now){
        nextHost.channel.Link(replacement,nextHost.configured);
        bool accepted=false;
        nextHost.channel.SendDue(mac,now,[&](auto wire){
            Id packed{};std::memcpy(&packed,wire.data()+40,sizeof(packed));
            Check((packed>>48)==0&&packed==es::Pack(expected),"r377 can round-trip the host offer");
            accepted=olderGuest.Receive(mac,wire,now);
        });
        Check(accepted,"legacy peer receives the signed host packet");
    };
    offerToOlder(6100);
    bool echoed=false;
    olderGuest.SendDue(mac,6110,[&](auto wire){
        wire[39]&=0x7f; // r377 starts at sequence one without the capability bit.
        const auto tag=mac.ExtensionMac(std::span(wire).first(es::Channel::Bytes));
        std::copy(tag.begin(),tag.end(),wire.begin()+es::Channel::Bytes);
        echoed=nextHost.channel.Receive(mac,wire,6110);
    });
    offerToOlder(6320);
    Check(echoed&&nextHost.channel.Expiry(6320)&&olderGuest.Expiry(6320)&&
          nextHost.channel.Current(6320)==expected&&olderGuest.Current(6320)==expected,
          "replacement legacy guest and continuing host agree on all six settings");
    std::puts("PASS r385 restarted r377 peer confirms the five host factors and stock Holdout after an extended peer");
    std::puts("PASS r279 production signed Hello and settings exchange, lease loss, replay, reconnect and encounter evidence");
}
}
