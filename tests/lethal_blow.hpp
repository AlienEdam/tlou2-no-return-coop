#pragma once
#include "../src/lethal_blow_native.hpp"

namespace lethal_blow_tests {
inline void* expectedVictim{};
inline void* expectedEvent{};
inline unsigned dispatched{};
inline std::uint8_t __fastcall Stock(void* event,void* victim){
    Check(event==expectedEvent&&victim==expectedVictim,"stock receives the attack and exact victim in retail order");
    ++dispatched;return 7;
}
inline void gc_fixture(const standalone::hits::Blow& hit){
    namespace gc=standalone::guest_combat;namespace lb=standalone::lethal_blow;
    gc::WeaponAttack a{};lb::Frame target{},source{};
    lb::Fill(a,0x10000,{123,5},hit,target,source);
    Check(a.Get<std::uint64_t>(0x20)==hit.weapon&&a.Get<float>(0x40)==lb::Lethal&&a.Get<unsigned>(0x48)==1&&
          a.Get<std::uint64_t>(0x50)==hit.joint&&a.Get<std::array<float,4>>(0x110)==hit.point&&
          a.Get<std::array<float,4>>(0x120)==hit.ray&&a.Get<unsigned>(0x10)==5,"retail field layout");
    namespace h=standalone::hits;
    h::Blow header;header.weapon=hit.weapon;header.cause=h::BlowCause::Gun;header.detail=h::BlowDetail::MissingPart;
    const auto address=reinterpret_cast<std::uintptr_t>(a.data.data());
    Check(gc::ReadImpactFields(address,0,header,true)==hit,"stock wound joint and contact survive owner capture");
    a.Put(0x50,nr_runner::Sid("face"));
    Check(gc::ReadImpactFields(address,0,header,true).cause==h::BlowCause::Headshot,"stock projectile headshot bit survives a different joint name");
    a.Put(0x48,2u);
    Check(gc::ReadImpactFields(address,0,header,true).detail==h::BlowDetail::AmbiguousPart,"multiple parts use weapon only");
    a.Put(0x48,1u);a.Put(0x44,0u);
    Check(gc::ReadImpactFields(address,0,header,true).detail==h::BlowDetail::MissingPoint,"empty hit list uses weapon only");
    const auto selected=gc::ReadImpactFields(address,0,header,true,hit.joint);
    Check(selected==hit,"verified physical wound provides its selected joint when the incoming list is empty");
    a.Put(0x44,1u);a.Put(0x120,std::array<float,4>{});
    Check(gc::ReadImpactFields(address,0,header,true).detail==h::BlowDetail::MissingDirection,"zero ray uses weapon only");
    int victim{};
    expectedVictim=&victim;expectedEvent=a.data.data();dispatched=0;
    std::uint8_t result{};
    Check(lb::Fire(Stock,a,reinterpret_cast<std::uintptr_t>(&victim),result)&&result==7&&dispatched==1,
          "the guarded dispatcher preserves the retail byte result");
    auto fallback=hit;fallback.detail=standalone::hits::BlowDetail::MissingPart;fallback.joint=0;fallback.point={};fallback.ray={};
    gc::WeaponAttack b{};lb::Fill(b,0x10000,{123,5},fallback,target,source);
    Check(b.Get<std::uint8_t>(0x9b4)==1,"retail headshot flag survives a signed killing hit with no unique body part");
    auto gun=fallback;gun.cause=h::BlowCause::Gun;gc::WeaponAttack plain{};lb::Fill(plain,0x10000,{123,5},gun,target,source);
    Check(!plain.Get<std::uint8_t>(0x9b4),"an ordinary firearm fallback has no headshot flag");
    Check(b.Get<std::uint64_t>(0x20)==hit.weapon&&!b.Get<unsigned>(0x44)&&!b.Get<unsigned>(0x48),"weapon-only fallback has no fabricated hit list");
}
inline standalone::hits::Blow captured{};
inline void Transport(const standalone::hits::Event& event,const standalone::hits::Blow& hit,bool host,bool capable){
    namespace h=standalone::hits;
    h::Channel tx(host?h::Origin::Host:h::Origin::Guest),rx(host?h::Origin::Host:h::Origin::Guest);
    h::Digest secret{};tx.Pair(secret);rx.Pair(secret);
    tx.Link(event.scope,host,100,true,false,capable);rx.Link(event.scope,!host,100,true,false,capable);
    auto previous=h::Channel::captureBlow;
    captured=hit;h::Channel::captureBlow=[](std::uint64_t){return captured;};
    const auto serial=host?tx.QueueHostWound(event.scope,event.target,event.cause,event.health,event.hostContact,100):
        tx.QueueMeasured(event.scope,event.target,event.cause,event.health,100);
    h::Channel::captureBlow=previous;
    Check(serial!=0,"measured terminal producer queued");
    tx.Flush(101,[&](h::Bytes w){
        Check(h::IsBlow(w)==capable&&rx.Receive(w,101),"negotiated or legacy terminal packet admitted");
        rx.Receive(w,101);
    });
    unsigned applied{};
    rx.Drain(102,[&](const h::Event& e,h::Progress&){
        Check(e.serial==serial&&e.blow==(capable?hit:h::Blow{}),"terminal receiver gets exactly negotiated fields");
        ++applied;return h::Result::Applied;
    });
    rx.Flush(103,[&](h::Bytes w){tx.Receive(w,103);});
    Check(applied==1&&tx.acknowledged==1,"duplicate terminal datagram gets one settlement and one acknowledgment");
}
inline void Run(){
    using namespace standalone;
    namespace h=hits;namespace lc=lethal_contacts;
    h::Blow hit{nr_runner::Sid("pistol-beretta"),nr_runner::Sid("head"),{1,2,3,1},{0,1,0,0},h::BlowCause::Headshot,h::BlowDetail::Complete};
    Check(hit.Valid(),"complete stock hit fields");
    const h::Scope scope{11,12,3,4};const h::Target pair{55,2,101,201};
    h::Event e{scope,17,pair,80,h::Cause::MeasuredBullet};e.health={80,0};e.hostContact={hit.weapon,90};
    for(bool host:{false,true})for(bool capable:{false,true})Transport(e,hit,host,capable);
    h::Digest digest{};const auto inner=h::Encode<h::HostWoundDatagram>(digest,h::Kind::Request,e,10);
    auto wire=h::EncodeBlow(digest,inner,hit);h::Kind kind{};h::Event read;unsigned age{};
    Check(h::Decode(digest,wire,kind,read,age)&&read.blow==hit&&read.target==pair&&read.serial==17,"authenticated terminal contact");
    h::Event explosion=e;explosion.cause=h::Cause::MeasuredExplosive;explosion.hostContact.raw=0;
    h::Blow explosive=hit;explosive.cause=h::BlowCause::Explosive;
    const auto basePacket=h::Encode<h::HostWoundDatagram>(digest,h::Kind::Request,explosion,10);
    Check(!h::Decode(digest,basePacket,kind,read,age)&&
          h::Decode(digest,h::EncodeBlow(digest,basePacket,explosive),kind,read,age)&&read.blow==explosive&&
          read.cause==h::Cause::MeasuredExplosive&&!read.hostContact.raw,"signed throw retains its item without inventing nominal damage");
    wire[14]^=1;Check(!h::Decode(digest,wire,kind,read,age),"altered joint rejected");
    nr_enemy::View row;row.key={3,4,5,55,101,2};row.slot=47;row.peerId=201;row.paired=true;
    const h::Stamp stamp{5,8,99,77};const lc::Key key{scope,pair,stamp};
    h::Blow selected;
    Check(!lc::Ready(row.slot,key,0,10,selected),"death before wound waits");
    e.blow=hit;lc::Remember(e,stamp,row,false);
    Check(lc::Ready(row.slot,key,0,20,selected)&&selected==hit,"wound after roster matches occurrence");
    gc_fixture(hit);
    std::puts("PASS r320 retail headshot bit survives a missing joint without inventing impact geometry");
    Check(lc::Claim(row.slot,key)&&!lc::Claim(row.slot,key),"one stock entry per bound occurrence");
    auto replacement=key;++replacement.victim.generation;
    Check(!lc::Ready(row.slot,replacement,0,900,selected),"replacement generation refused");
    row.slot=48;
    Check(!lc::Ready(row.slot,key,19,100,selected)&&lc::Ready(row.slot,key,19,350,selected),"missing fields wait is bounded");
    std::puts("PASS r316 signed lethal blow carries the killing weapon joint point and ray with one bound stock entry");
}
}
