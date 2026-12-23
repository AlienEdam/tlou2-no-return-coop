// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/hit_wire.hpp"
#include "../src/host_hits.hpp"
#include <iostream>
#include <stdexcept>

namespace hit_receipt_tests {
namespace h=standalone::hits;
inline void Require(bool test,const char* message){if(!test)throw std::runtime_error(message);}
inline constexpr h::Target target{921,3,110,111};
inline h::BulletImpact Shot(){
    h::BulletImpact b{99,{}, {1,0,0},h::BulletWorld{{2,3,4,1},0,1,0}};
    b.contact={99,47,b.world->point,b.WorldRay(),1,1,0,30};
    return b;
}
inline void Connect(h::Channel& channel,h::Scope room,bool host,h::Time now,bool ready=true,bool support=true){
    channel.Link(room,host,now,ready,false,false,false,false,false,support);
}
enum Route {Fail,Lost,Closed,Double,Defer};
enum Mode {Success,Reject,WaitOnce,WaitTwice,ReadLater,NoBody,NoReadback,Kill,Count};
struct Totals {
    unsigned requests{},replies{},checks{},writes{},credits{},ack{},refusals{},expired{},hostExpired{};
    bool operator==(const Totals&)const=default;
};
// Each digit describes one link at one transmission opportunity. Delivery of
// a deferred packet follows the newer packet. The last tick only drains work.
inline unsigned RouteAt(unsigned plan,unsigned t){
    return t==3?unsigned(Double):(plan/(t==0?1:t==1?5:25))%5;
}
// Independent time-line oracle. A successful delivery makes a hit eligible
// from its first arrival. Completion is determined by the environment, not
// by the implementation's pending slots, cache or retry state.
inline Totals Expected(unsigned forward,unsigned reverse,Mode mode){
    Totals x{};
    unsigned first=4;
    const unsigned issue=mode==NoBody?4:mode==WaitOnce?1:mode==WaitTwice?2:0;
    const unsigned finish=mode==NoReadback?4:mode==ReadLater?2:issue;
    bool incoming[4]{},ackDue[4]{};
    for(unsigned t=0;t<4;++t){
        if(!x.ack&&t<3){
            ++x.requests;
            const auto way=RouteAt(forward,t);
            if(way==Double||way==Defer)incoming[t+(way==Defer)]=true;
        }
        if(incoming[t]&&first==4)first=t;
        if(t>=first){
            const unsigned settled=(std::max)(first,finish);
            if(t<=settled)++x.checks;
            if(t==(std::max)(first,issue)&&mode!=Reject){
                ++x.writes;if(mode==Kill)++x.credits;
            }
            if(t==settled||(t>settled&&incoming[t])){
                ++x.replies;
                const auto way=RouteAt(reverse,t);
                if(way==Double||way==Defer)ackDue[t+(way==Defer)]=true;
            }
        }
        if(ackDue[t]){x.ack=1;x.refusals=mode==Reject;}
    }
    x.expired=!x.ack;x.hostExpired=first<4&&finish==4;
    return x;
}
struct World {
    Mode mode{};
    unsigned tick{},writes{},credits{},checks{};
    h::BulletApplication bulletApplication{};
    h::Observation Inspect(const h::Event&,const h::Progress&){
        if(mode==NoBody||(mode==WaitOnce&&!tick)||(mode==WaitTwice&&tick<2))return {};
        if(mode==Reject)return {h::Health::Refused,{},0,0,0,0,{},"target replaced"};
        if(writes&&(mode==NoReadback||(mode==ReadLater&&tick<2)))return {};
        const float hp=(mode==Kill?30.f:90.f)-30.f*writes;
        return {hp==0?h::Health::Killed:h::Health::Alive,{17,42,201,301},0,hp,0,writes};
    }
    bool Issue(const h::Event& e,const h::Observation&,unsigned amount){
        Require(!writes++&&amount==30,"repeated or incorrect debit");
        auto& b=bulletApplication;
        b.entered=b.stockEvent=b.guestSource=b.nativeAttack.debitEntered=b.nativeAttack.debitReturned=true;
        b.nativeAttack.responseEntered=b.nativeAttack.responseReturned=true;
        b.stockWeapon=e.bullet.weapon;b.stockAmount=e.amount;
        b.responsePoint=e.bullet.world->point;b.responseRay=e.bullet.WorldRay();b.responseKind=1;
        return true;
    }
    bool Confirm(const h::Event&,const h::Observation&){
        Require(mode==Kill&&!credits++,"repeated or unearned credit");return true;
    }
};
using Packet=std::vector<std::uint8_t>;
inline Totals Play(h::Channel& guest,h::Channel& host,h::Scope room,unsigned forward,unsigned reverse,Mode mode){
    const auto count=[](auto& v){return static_cast<unsigned>(v.load());};
    const auto ack=count(guest.acknowledged),refused=count(guest.refused),expired=count(guest.expired),stale=count(host.expired);
    World game{mode};h::HostResolver resolver;
    Packet later,back;
    Totals x{};
    for(unsigned t=0;t<4;++t){
        const auto g=1000+85*t,s=7000+85*t;
        Connect(guest,room,false,g);Connect(host,room,true,s);
        if(!t)Require(guest.QueueMeasuredImpact(room,target,30,Shot(),{90,60},g)==1,"numbered projectile");
        const auto deliver=[&](h::Channel& peer,bool isHost,unsigned plan,Packet& pending,h::Bytes packet){
            const auto now=isHost?s:g;
            switch(RouteAt(plan,t)){
            case Fail:return false;
            case Lost:break;
            case Closed:
                Connect(peer,room,isHost,now,false);peer.Receive(packet,now);Connect(peer,room,isHost,now);break;
            case Double:peer.Receive(packet,now);peer.Receive(packet,now);break;
            case Defer:pending.assign(packet.begin(),packet.end());break;
            }
            return true;
        };
        Packet request,reply;
        if(t<3)guest.Flush(g,[&](h::Bytes packet){
            ++x.requests;return deliver(host,true,forward,request,packet);
        });
        if(!later.empty())host.Receive(later,s);
        later=std::move(request);game.tick=t;
        host.Drain(s,[&](const h::Event& hit,h::Progress& p){
            Require(hit.scope==room&&hit.serial==1&&hit.target==target&&hit.bullet==Shot(),"wrong hit identity");
            ++game.checks;return resolver.Step(hit,p,game);
        });
        host.Flush(s,[&](h::Bytes packet){
            ++x.replies;return deliver(guest,false,reverse,reply,packet);
        });
        if(!back.empty())guest.Receive(back,g);
        back=std::move(reply);
    }
    Connect(guest,room,false,4000);Connect(host,room,true,10085);
    const auto noSend=[](h::Bytes){throw std::runtime_error("send past expiry");};
    guest.Flush(4000,noSend);host.Flush(10085,noSend);
    x.ack=count(guest.acknowledged)-ack;x.refusals=count(guest.refused)-refused;
    x.expired=count(guest.expired)-expired;x.hostExpired=count(host.expired)-stale;
    x.writes=game.writes;x.credits=game.credits;x.checks=game.checks;
    return x;
}
template<class Factory> void Sweep(Factory make){
    unsigned cases{},ack{},debits{},credits{},checks{},lostAfterWrite{};
    for(unsigned m=0;m<Count;++m)for(unsigned block=0;block<125;block+=25){
        auto pair=make();
        auto& guest=pair->guest;auto& host=pair->host;
        guest.Pair({});host.Pair({});
        for(unsigned q=block;q<block+25;++q)for(unsigned a=0;a<125;++a){
            ++cases;
            const auto mode=static_cast<Mode>(m);
            const auto want=Expected(q,a,mode),got=Play(guest,host,{311,312,cases,1},q,a,mode);
            if(want!=got)throw std::runtime_error("receipt schedule mismatch at "+std::to_string(cases));
            ack+=got.ack;debits+=got.writes;credits+=got.credits;checks+=got.checks;
            lostAfterWrite+=got.expired&&got.writes;
        }
    }
    std::cout<<"PASS hit receipt model cases="<<cases<<" acknowledged="<<ack<<" checks="<<checks
             <<" debits="<<debits<<" credits="<<credits<<" expiredAfterDebit="<<lostAfterWrite<<'\n';
}
}
