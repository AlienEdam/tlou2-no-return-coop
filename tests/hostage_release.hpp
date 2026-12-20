#pragma once
#include "../src/hostage_release_native.hpp"
namespace hostage_release_tests {
namespace hr=standalone::hostage_release;
namespace lc=standalone::lethal_contacts;
namespace tf=standalone::terminal_finisher;
namespace h=standalone::hits;
using hr::U;
inline void Check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
inline h::Event Bullet(bool holderHost){
    auto e=paired_lethal_shot_tests::Shot();
    const auto gun=nr_runner::Sid("pistol-beretta");
    if(holderHost)e.bullet.weapon=gun;
    else{
        e.cause=h::Cause::MeasuredBullet;e.amount=e.health.before;e.bullet={};
        e.hostContact={gun,1020.f};
    }
    Check(h::Valid(e)&&hr::Gun(e),"valid lethal firearm input");
    const auto roundTrip=[&](auto packet){
        const auto secret=r41_wound_tests::PairKey();
        h::Kind k{};h::Event copy{};unsigned age{};
        Check(h::Decode(secret,packet,k,copy,age)&&k==h::Kind::Request&&copy==e,"signed shot");
        packet.back()^=1;
        h::Event bad{};
        Check(!h::Decode(secret,packet,k,bad,age),"changed signature");
        return copy;
    };
    const auto secret=r41_wound_tests::PairKey();
    return holderHost?roundTrip(h::Encode<h::MeasuredImpactDatagram>(secret,h::Kind::Request,e,0)):
        roundTrip(h::Encode<h::HostWoundDatagram>(secret,h::Kind::Request,e,0));
}
inline hr::Grip Held(bool host,unsigned family,const h::Event& e){
    return {{e.scope,e.target,{5,7,8,9}},1,2,3,4,5,6,7,8,9,family,host};
}
inline void Timeline(bool host,unsigned family){
    const auto e=Bullet(host);
    const auto g=Held(host,family,e);
    nr_enemy::View row{};
    row.key={e.scope.run,e.scope.encounter,g.key.victim.book,e.target.spawner,
        host?e.target.hostId:e.target.guestId,e.target.occurrence};
    row.peerId=host?e.target.guestId:e.target.hostId;row.paired=true;row.slot=3;
    lc::slots[row.slot]={};
    lc::Remember(e,g.key.victim,row,host);
    const auto slot=lc::slots[row.slot];
    Check(!hr::Contact(slot,g.key,row,host),"wound alone");
    row.guestDeathReported=host;row.reportedShot=host?e.serial:0;row.peerKilled=!host;
    Check(hr::Contact(slot,g.key,row,host)==e.serial,"same shot and death");
    auto changed=slot;changed.ambiguous=true;
    Check(!hr::Contact(changed,g.key,row,host),"conflicting contact");
    changed=slot;changed.issued=true;
    Check(!hr::Contact(changed,g.key,row,host),"already claimed");
    changed=slot;changed.hit.cause=h::BlowCause::Melee;
    Check(!hr::Contact(changed,g.key,row,host),"no melee bypass");
    changed=slot;++changed.key.victim.generation;
    Check(!hr::Contact(changed,g.key,row,host),"recycled contact");
    if(host){++row.reportedShot;Check(!hr::Contact(slot,g.key,row,host),"wrong death serial");--row.reportedShot;}
    unsigned runs{},latest{};
    for(unsigned delay=16;delay<=150;++delay)for(unsigned offset=0;offset<16;++offset)
    for(unsigned order=0;order<3;++order)for(unsigned lag:{0u,32u}){
        const unsigned wound=delay+(order==1?16:0),death=delay+(order==2?16:0);
        const unsigned ready=(std::max)(wound,death);
        const unsigned stock=ready+lag;
        hr::Watch w{};
        unsigned calls{},released{};
        for(unsigned tick=offset;tick<=stock+64;tick+=16){
            auto notice=row;
            if(tick<death){notice.peerKilled=notice.guestDeathReported=false;notice.reportedShot=0;}
            const auto proof=tick<wound?0:hr::Contact(slot,g.key,notice,host);
            const bool zero=proof!=0;
            Check(zero==(tick>=ready),"neither message is sufficient alone");
            const auto read=[&]{return hr::Sample{g,zero};};
            if(!w.live)w.Begin({g,false});
            w.Begin(read());
            if(zero)w.Applied(e,g.key.victim,host);
            const auto killed=[&](const auto&){return tick>=stock;};
            const auto end=[&](const hr::Grip& actual){
                Check(actual==g&&zero&&tick>=stock&&w.spent,"only the same dead captive");
                ++calls;released=tick;
            };
            w.Finish(read,killed,end);
            if(zero)w.Applied(e,g.key.victim,host);
            Check(!w.Finish(read,killed,end),"duplicate release");
        }
        Check(calls==1&&released>=stock&&released-stock<16,"first eligible service frame");
        latest=(std::max)(latest,released-stock);++runs;
    }
    Check(runs==12960&&latest==15,"all frame phases");
    std::printf("PASS r695 %s %s %u signed shot schedules 16-150 ms, one end at first eligible frame, 0-%u ms sampling delay\n",
        host?"host":"guest",family==1?"infected":"human",runs,latest);
}
inline void Controls(){
    const auto e=Bullet(false);const auto g=Held(false,2,e);
    const auto killed=[](const auto&){return true;};
    unsigned unwanted{};
    const auto fail=[&](const auto&){++unwanted;};
    for(unsigned i=0;i<17;++i){
        auto other=g;
        switch(i){
        case 0:++other.version;break;case 1:++other.key.scope.run;break;case 2:++other.key.target.hostId;break;
        case 3:++other.key.target.occurrence;break;case 4:++other.key.victim.book;break;
        case 5:++other.key.victim.generation;break;case 6:++other.key.victim.component;break;
        case 7:++other.player;break;case 8:++other.playerGeneration;break;case 9:++other.controller;break;
        case 10:++other.linkGeneration;break;case 11:other.host=true;break;case 12:other={};break;
        case 13:++other.body;break;case 14:++other.linkSlot;break;case 15:++other.key.scope.guestBoot;break;
        case 16:++other.key.victim.entry;break;
        }
        hr::Watch w{};w.Begin({g,false});w.Applied(e,g.key.victim,false);
        unsigned reads{};
        Check(!w.Finish([&]{return hr::Sample{++reads==1?g:other,true};},killed,fail)&&reads==2,"final reenquiry");
        w.Begin({other,true});Check(!w.live,"a corpse cannot start a hold");
    }
    const auto dead=[&]{return hr::Sample{g,true};};
    hr::Watch w{};
    w.Applied(e,g.key.victim,false);Check(!w.Finish(dead,killed,fail),"unheld");
    w.Begin({g,false});
    for(auto cause:{h::Cause::MeasuredMelee,h::Cause::MeasuredExplosive,h::Cause::Finisher}){
        auto invalid=e;invalid.cause=cause;w.Applied(invalid,g.key.victim,false);
    }
    w.Applied(e,g.key.victim,true);Check(!w.shot,"seat and cause");
    w.Applied(e,g.key.victim,false);
    Check(!w.Finish([&]{return hr::Sample{g,false};},killed,fail),"positive HP");
    Check(!w.Finish(dead,[](const auto&){return false;},fail),"zero without local death");
    w.Applied(g.key,false,e.serial+1);Check(!w.Finish(dead,killed,fail),"ambiguous result");
    w={};w.Begin({g,false});w.Applied(e,g.key.victim,false);
    unsigned calls{};
    Check(w.Finish(dead,killed,[&](const auto&){++calls;Check(!w.Finish(dead,killed,fail),"nested call");})&&calls==1,"spent before entry");
    Check(!unwanted,"unwanted release");
    std::puts("PASS r695 living, missing, reverse, reused, old room, competing, repeated and nested release checks");
}
inline void Native(bool host,unsigned family,U pool){
    using namespace paired_melee_hit_tests;
    hr::supported=true;
    hr::Begin(true);
    const auto g=hr::watch.live;
    Check(g&&g.host==host&&g.family==family&&g.key.victim.component==pool,
          family==1?"linked living infected body":"linked living human body");
    auto e=Bullet(host);e.target=g.key.target;e.scope=g.key.scope;
    hr::watch.Applied(e,g.key.victim,host);
    unsigned calls{};
    const auto end=[&](const auto& grip){Check(grip==g,"exact native grip");++calls;};
    const auto killed=[](const auto&){return true;};
    Check(!hr::watch.Finish(hr::Read,killed,end),"native living");
    StartHealth(pool,0);
    Check(hr::watch.Finish(hr::Read,killed,end)&&!hr::watch.Finish(hr::Read,killed,end)&&calls==1,"native zero and repeated service");
    StartHealth(pool,73);hr::watch={};hr::supported=false;
}
inline void Terminal(){
    const auto e=Bullet(true);
    const auto g=Held(true,2,e);
    const tf::Binding binding{g.key.victim,g.body};
    const tf::Claim claim{{e.scope,e.target,g.key.victim.book,g.key.victim.generation},e,binding,binding};
    for(unsigned mode=0;mode<3;++mode){
        lc::slots[5]={};
        unsigned reads{},issued{};
        const auto roles=[&]{
            ++reads;
            return mode==0||(mode==1&&reads>1)?tf::Physical::Role:tf::Physical::Captive;
        };
        const bool ok=tf::Service(5,claim,binding,73.f,[](auto){return true;},roles,
            [&](const auto& key,auto safe,auto&,bool& zero){
                if(!safe()||key!=g.key||!lc::Claim(5,key))return false;
                ++issued;zero=true;return true;
            },1000);
        Check(ok==(mode==2)&&issued==unsigned(ok),"paired shot needs a stable captive");
    }
    lc::slots[5]={};
    std::puts("PASS r695 host terminal shot waits on an ordinary or changed pair, stable shield admitted once");
}

inline void Run(){
    Controls();Terminal();
    for(bool host:{true,false}){
        for(unsigned family:{1u,2u})Timeline(host,family);
        hostage_tests::Physical(host,Native);
    }
    std::puts("PASS r695 both physical seats and families through the stock shield reader, recorder off");
}
}
