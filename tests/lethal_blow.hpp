#pragma once
#include "../src/lethal_blow_native.hpp"

namespace lethal_blow_tests {
inline void gc_fixture(const standalone::hits::Blow& hit){
    namespace gc=standalone::guest_combat;namespace lb=standalone::lethal_blow;
    gc::WeaponAttack a{};lb::Frame target{},source{};
    lb::Fill(a,0x10000,{123,5},hit,target,source);
    Check(a.Get<std::uint64_t>(0x20)==hit.weapon&&a.Get<float>(0x40)==lb::Lethal&&a.Get<unsigned>(0x48)==1&&
          a.Get<std::uint64_t>(0x50)==hit.joint&&a.Get<std::array<float,4>>(0x110)==hit.point&&
          a.Get<std::array<float,4>>(0x120)==hit.ray&&a.Get<unsigned>(0x10)==5,"retail field layout");
    auto fallback=hit;fallback.detail=standalone::hits::BlowDetail::MissingPart;fallback.joint=0;fallback.point={};fallback.ray={};
    gc::WeaponAttack b{};lb::Fill(b,0x10000,{123,5},fallback,target,source);
    Check(b.Get<std::uint64_t>(0x20)==hit.weapon&&!b.Get<unsigned>(0x44)&&!b.Get<unsigned>(0x48),"weapon-only fallback has no fabricated hit list");
}
inline void Run(){
    using namespace standalone;
    namespace h=hits;namespace lc=lethal_contacts;
    h::Blow hit{nr_runner::Sid("pistol-beretta"),nr_runner::Sid("head"),{1,2,3,1},{0,1,0,0},h::BlowCause::Headshot,h::BlowDetail::Complete};
    Check(hit.Valid(),"complete stock hit fields");
    const h::Scope scope{11,12,3,4};const h::Target pair{55,2,101,201};
    h::Event e{scope,17,pair,80,h::Cause::MeasuredBullet};e.health={80,0};e.hostContact={hit.weapon,90};
    h::Digest digest{};const auto inner=h::Encode<h::HostWoundDatagram>(digest,h::Kind::Request,e,10);
    auto wire=h::EncodeBlow(digest,inner,hit);h::Kind kind{};h::Event read;unsigned age{};
    Check(h::Decode(digest,wire,kind,read,age)&&read.blow==hit&&read.target==pair&&read.serial==17,"authenticated terminal contact");
    wire[14]^=1;Check(!h::Decode(digest,wire,kind,read,age),"altered joint rejected");
    nr_enemy::View row;row.key={3,4,5,55,101,2};row.slot=47;row.peerId=201;row.paired=true;
    const h::Stamp stamp{5,8,99,77};const lc::Key key{scope,pair,stamp};
    h::Blow selected;
    Check(!lc::Ready(row.slot,key,0,10,selected),"death before wound waits");
    e.blow=hit;lc::Remember(e,stamp,row,false);
    Check(lc::Ready(row.slot,key,0,20,selected)&&selected==hit,"wound after roster matches occurrence");
    gc_fixture(hit);
    Check(lc::Claim(row.slot,key)&&!lc::Claim(row.slot,key),"one stock entry per bound occurrence");
    auto replacement=key;++replacement.victim.generation;
    Check(!lc::Ready(row.slot,replacement,0,900,selected),"replacement generation refused");
    row.slot=48;
    Check(!lc::Ready(row.slot,key,19,100,selected)&&lc::Ready(row.slot,key,19,350,selected),"missing fields wait is bounded");
    std::puts("PASS r316 signed lethal blow carries the killing weapon joint point and ray with one bound stock entry");
}
}
