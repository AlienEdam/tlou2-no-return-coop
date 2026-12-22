// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/grapple_rescue_native.hpp"
#include <stdexcept>

namespace rescue_grant_tests {
namespace g=standalone::grapple_rescue;
using g::Id;
inline void Require(bool ok,const char* what){if(!ok)throw std::runtime_error(what);}
inline g::Live Scene(bool hostVictim,g::Variant variant){
    g::Live l{};
    l.grab={{8410816843716098218ull,8419388689906294947ull,8419388689906294947ull,4},0,variant,hostVictim};
    l.cast.actor={{{{100,255695},10},{{200,250443},20},{{300,306133},l.grab.target.host}}};
    l.action={400,5996787383996192422ull,{},325756};
    l.localVictim=hostVictim;
    return l;
}
inline void Play(){
    g::HoldLifetime span{};
    auto l=Scene(true,g::Variant::Open);
    l.BindObserved(span,true,false);
    nr_enemy::Link host{41,82,3,1,166760453,true,true,true},guest=host;guest.host=false;
    g::Message offer{};offer.id.grab=l.grab;offer.sequence=20;offer.step=g::Step::Offer;
    offer.hostDecision=true;offer.hostHold=l.Offer(span,true);offer.decision=g::ClipDecision{g::AllFamilies};
    g::Message seen{};
    Require(g::Decode(g::Encode(host,offer,0),guest,seen)&&seen.hostHold->hold==g::HostHold{1,306133},"first offer");
    auto edge=*seen.hostHold;edge.tick=523992734;edge.helper.position={-415.864f,19.7053f,-170.234f,1};
    g::Message press=seen;press.step=g::Step::Request;press.id.press=1;press.sequence=22;press.hostHold=edge;
    g::Message received{};
    Require(g::Decode(g::Encode(guest,press,0),host,received),"press decode");
    received.received=166760484;
    l.episode=152;l.BindObserved(span,true,true);
    Require(received.id.grab==l.grab&&l.Identity(g::Assist::Off)!=edge.hold&&l.episode==152&&span.episode==152,
            "unchanged grab with a newly identified owner");
    Require(l.Identity(g::Assist::Admitted)==edge.hold&&l.Offer(span,true).hold==edge.hold&&
            g::ApproachAdmission({},received,166760484,true,false)==g::Admission::Issue,"first press can approach");
    const g::ApproachGrant grant{received.id,edge.hold,166761984,166761884};
    auto placed=received;placed.hostHold->assist=g::Assist::Placed;++placed.sequence;
    Require(grant.PlacedCurrent(placed,166761884)&&l.Identity(g::Assist::Placed)==edge.hold&&
            !grant.PlacedCurrent(placed,166761885),"placement and original admission deadline");
    l.episode=0;l.BindObserved(span,true,true);
    Require(!l.grab,"a missing owner cannot authorize contact");
    l.grab=Scene(true,g::Variant::Open).grab;
    l.episode=152;l.BindObserved(span,true,true);
    Require(l.grab==received.id.grab&&l.Identity(g::Assist::Placed)==edge.hold,"owner returned");
    l.episode=153;l.BindObserved(span,true,true);
    Require(l.grab!=received.id.grab&&l.Offer(span,true).hold.episode==153,"changed signed episode");
    span.End();l.BindObserved(span,true,false);
    Require(l.grab.token==3,"regrab after end");
    g::OwnerChoice owner{};g::HelperChoice helper{};unsigned starts{};
    auto id=received.id;id.press=2;
    Require(helper.Reserve(id.grab,id.press,166760671,true),"second press");
    const g::ApproachGrant second{id,{152,306133},166762203,166762071};
    Require(166761906<second.through&&166761906<second.admittedThrough&&
            owner.Decide(id,{},true,false,[&]{++starts;return true;})==g::Step::Ordinary&&
            helper.Reply(id,owner.result)&&!helper.TakeOrdinary()&&!starts,"end beats an unexpired grant");
    std::puts("PASS r758 play2 press 1 keeps offer 20 through episode publication, end beats press 2 without an attack");
}

// Independent state machine. The model numbers lifetimes by physical changes
// and stores the first advertised label. It has no production messages or binds.
// Enumerate all six-event histories including offers before and after a source,
// missing observations, same-life reallocation, real replacement and release.
inline void Schedules(){
    constexpr unsigned base=9,count=base*base*base*base*base*base;
    Id compared{},retained{},oldRefusals{};
    for(bool host:{false,true})for(auto variant:{g::Variant::Open,g::Variant::Wall})
    for(unsigned code=0;code<count;++code){
        auto l=Scene(host,variant);
        const auto observation=l.grab;
        g::HoldLifetime span{};
        Id serial{},owner{},label{},offerSerial{},offerKey{};
        unsigned offerGen{},digits=code;
        bool open=false;
        g::Grab sent{};g::HostHold stamp{};
        for(unsigned step=0;step<6;++step,digits/=base){
            const auto event=digits%base;
            if(event==8){open=false;span.End();continue;}
            if(event==7)continue; // No observation and no permission this frame.
            const Id source=event==0||event==3?0:event==2?153:152;
            const bool recast=event==4||event==5;
            if(recast)++l.cast.actor[event==4?0:2].handle.generation;
            if(event==6){++l.action.instance;++l.action.generation;}
            const bool unknown=open&&!recast&&owner&&!source;
            if(!unknown){
                if(!open||recast||(owner&&source!=owner)||(event==6&&!owner)){
                    ++serial;label=0;
                }
                open=true;owner=source;
            }
            // ObserveGrab rereads the target even after a rejected bind.
            l.grab=observation;l.episode=source;
            l.BindObserved(span,false,false);
            if(unknown){Require(!l.grab,"owner proof missing");continue;}
            Require(l.grab.token==serial&&l.episode==source,"lifetime mismatch");
            const Id raw=owner?owner:serial;
            if(event<=2){
                if(!label)label=raw;
                offerKey=host?label:raw;offerSerial=serial;offerGen=l.cast.actor[2].handle.generation;
                sent=l.grab;stamp=l.Offer(span,true).hold;
                Require(stamp==g::HostHold{offerKey,offerGen},"published identity mismatch");
            }
            Require(l.Identity(g::Assist::Off).episode==raw,"unassisted route changed");
            if(!offerSerial)continue;
            const bool expected=offerSerial==serial&&offerGen==l.cast.actor[2].handle.generation&&
                                (host||offerKey==raw);
            const bool admitted=l.grab==sent&&l.Identity(g::Assist::Admitted)==stamp;
            const bool placed=l.grab==sent&&l.Identity(g::Assist::Placed)==stamp;
            Require(expected==admitted&&expected==placed,"request/placement disagrees with model");
            ++compared;
            if(expected){
                ++retained;
                if(stamp.episode!=raw){Require(host&&owner,"only host promotion changes the echo");++oldRefusals;}
            }
        }
    }
    Require(oldRefusals&&retained<compared,"negative and promotion controls ran");
    std::cout<<"PASS r758 "<<4u*count<<" six-event schedules, "<<compared<<" offer comparisons, "
             <<retained<<" eligible, "<<oldRefusals<<" promoted echoes recovered\n";
}

inline void Deadlines(){
    g::Message m{};m.id={Scene(true,g::Variant::Open).grab,7};m.id.grab.token=1;
    m.received=5000;m.sequence=23;m.hostDecision=true;m.step=g::Step::Request;
    m.hostHold=g::RescuePress{{1,306133},4500,{},g::Assist::Admitted};
    unsigned n{};
    for(unsigned age:{0u,1u,175u,349u,350u,351u,1400u,1501u})
    for(int elapsed=-1;elapsed<=1502;++elapsed)
    for(unsigned prior=0;prior<5;++prior)for(bool fresh:{false,true})for(bool busy:{false,true}){
        m.age=age;
        const Id now=static_cast<Id>(5000+elapsed);
        g::ApproachGrant active{m.id,m.hostHold->hold,6500,6400};
        if(!prior)active={};
        if(prior==2)--active.id.press;
        if(prior==3){--active.id.press;++active.id.grab.token;}
        if(prior==4)++active.hold.generation;
        const bool blocked=busy||!fresh||(prior==2&&elapsed<=1500);
        const bool existing=prior==1||prior==4;
        const bool within=elapsed>=0&&age+unsigned(elapsed)<=350;
        auto expected=g::Admission::Expired;
        if(blocked)expected=g::Admission::Reserved;
        else if(existing){if(prior==1&&elapsed<=1500)expected=g::Admission::Pending;}
        else if(within)expected=g::Admission::Issue;
        Require(g::ApproachAdmission(active,m,now,fresh,busy)==expected,"admission clock or reservation");
        Require(m.Fresh(now,1400)==(elapsed>=0&&age+unsigned(elapsed)<=1400),"helper deadline");
        ++n;
    }
    std::cout<<"PASS r758 "<<n<<" admission, duplicate, busy, replacement and timeout schedules\n";
}
inline void Recorder(){
    namespace h=standalone::history_log;
    const bool enabled=h::enabled,archive=h::archive,history=standalone::interaction_history::enabled;
    standalone::interaction_history::enabled=true;
    g::Message m{};m.id={Scene(true,g::Variant::Wall).grab,17};m.id.grab.token=2;
    m.hostHold=g::RescuePress{{2,306133},2000,{},g::Assist::Admitted};
    m.sequence=23;m.received=1000;
    for(unsigned i=0;i<4;++i){
        h::enabled=!(i&1);h::archive=!(i&2);
        const auto before=h::sequence.load();
        g::GrantRecord r(13,m);r.currentToken=2;r.current=2;r.observed=152;r.grantThrough=2500;r.admittedThrough=2400;
        r.Save(1000,"issued");
        g::GrantRecord a(13,m,true);a.permissionSequence=31;a.offerSequence=30;
        a.Save(1047,"projected floor outside contact tolerance");
        Require(h::sequence.load()==before+(i?0u:2u),"disabled history recorded a decision");
    }
    h::enabled=enabled;h::archive=archive;standalone::interaction_history::enabled=history;
    std::ostringstream text;g::WriteGrants(text);
    Require(text.str().find("\"ownerEpisode\":152,\"current\":2")!=std::string::npos&&
            text.str().find("\"permissionSequence\":31,\"gate\":\"projected floor outside contact tolerance\"")!=std::string::npos,
            "status lost helper or host grant");
    std::puts("PASS r758 grant history preserves clocks, owner promotion and floor wait under both trace switches");
}
inline void Run(){Play();Schedules();Deadlines();Recorder();}
} // namespace rescue_grant_tests