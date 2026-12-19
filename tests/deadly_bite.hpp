// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "grab_replay_checks.hpp"
#include "../src/deadly_bite_hooks.hpp"

namespace bite_tests {
namespace b=standalone::deadly_bite;
namespace pins=standalone::retail::bite;
namespace inj=standalone::injuries;
namespace mem=native_join::native;
namespace gr=standalone::grab_replay;
namespace rv=standalone::coop_revive;
namespace sim=grab_replay_checks;
using sim::Check;
using b::Id;
inline const char* denial{};
inline unsigned calls{},reads{};inline bool throwing{},empty{};
inline const char* Current(const b::Key&,Id){++reads;return denial;}
inline Id __fastcall Constructor(void*){++calls;if(throwing)throw 17;return empty?0:999;}
inline const char* failedRead{};
inline bool Capture(Id,bool,Id slot,Id,unsigned generation,gr::Cast& c){
    if(failedRead)return inj::Check(false,failedRead);
    if(!sim::sample.move.action)return inj::Check(false,"missing controller");
    return sim::Sample(0,false,slot,0,generation,c);
}
inline bool Binding(Id,Id,const rv::LocalBody&,Id){
    return inj::Check(sim::verified,"health pair changed");
}
inline void Delayed(bool host,gr::Cast c,Id address,Id row,std::array<Id,125> args){
    const auto sign=[](rv::Bytes){return std::array<std::uint8_t,32>{1};};
    for(unsigned stop=0;stop!=7;++stop){
        sim::rescue::Pair<decltype(sign)> p(sign);
        auto& seat=host?p.host:p.guest;auto& other=host?p.guest:p.host;
        seat.offset=GetTickCount64()-500;p.Ready();gr::peerScope=seat.room.generation;
        b::local=&seat.channel.Bite();sim::sample=c;sim::verified=true;
        args[3]=seat.physical.entry;args[4]=seat.physical.generation;
        inj::Damage hit({"physical hit",host?362u:1150u,host?41u:42u,host?42u:41u,33,1,0,2.5f});
        p.Knock(seat);calls=0;
        b::Dispatch(address,row,[&]{
            Check(b::Eligible(address,row,mem::game+pins::EligibilityReturn,[&]{
                if(!b::Answer(c.patientBody,mem::game+pins::DeathReturn))return false;
                const auto* visit=b::visits.Current();visit->script=true;
                Id frame[]{43,visit->program},out=1;
                const auto* query=b::HealthCall(&seat.physical.id,[](unsigned){return true;},
                    [&](unsigned,Id* ptr){*ptr=reinterpret_cast<Id>(frame);});
                Check(query==visit,"health call missed");b::HealthResult(*query,&out);visit->script=false;
                return !out;
            }),"missing script answer");
            const Id request=b::visits.Current()->ticket.request;
            if(stop==0)p.Run(475);
            if(stop==1||stop==4){
                other.held=true;p.Run(250);Check(seat.See(p.at).beingHelped,"help not accepted");
                p.Run(stop==1?250:5250);
                if(stop==4){
                    const auto down=seat.See(p.at);
                    Check(seat.channel.ConfirmRestore(seat.Time(p.at),down.localEpisode,down.binding),"revive failed");
                    other.held=false;p.Run(250);p.Knock(seat);Check(b::local->Active(),"new grab missing");
                }
            }
            if(stop==2){p.Knock(other);p.Run(200);}
            if(stop==3)seat.channel.Disconnect(seat.Time(p.at));
            if(stop==5){seat.matched=false;p.Run(100);}
            Check(b::visits.Current()->ticket.request==request,"lost delayed request number");
            const auto action=b::Construct(args.data(),&Constructor);
            Check(calls==unsigned(stop==6)&&action==(stop==6?999u:0u),"delayed constructor count");
        });
    }
}
inline void Native(){
    b::Gate gate;
    b::local=&gate;b::current=&Current;
    Check(b::visits.Prepare(),"fiber scope");
    for(const auto h:b::holds)for(bool host:{false,true})for(bool endFirst:{false,true}){
        std::array<Id,512> action{};std::array<Id,25> def{};std::array<Id,2> list{};
        std::array<Id,85*7> rows{};std::array<Id,125> args{};
        std::array<Id,24> enemy{},player{};std::array<Id,2> a{},v{};
        const Id address=reinterpret_cast<Id>(action.data()),base=reinterpret_cast<Id>(rows.data());
        a[1]=reinterpret_cast<Id>(enemy.data());v[1]=reinterpret_cast<Id>(player.data());
        enemy[18]=Id{7}<<32;player[18]=Id{8}<<32;
        const mem::Handle first{reinterpret_cast<Id>(a.data()),7},second{reinterpret_cast<Id>(v.data()),8};
        action[18]=Id{9}<<32;action[0xe90/8]=reinterpret_cast<Id>(def.data());
        def[0]=h.name;def[0xb0/8]=reinterpret_cast<Id>(list.data());list={h.count,base};
        for(auto i:{h.row,h.row+4}){rows[i*7]=67;rows[i*7+2]=109;}
        Id move=h.move;
        args[0]=reinterpret_cast<Id>(&move);std::memcpy(args.data()+1,&first,16);std::memcpy(args.data()+3,&second,16);
        const standalone::victim_roots::Lineage next{123,5,2};std::memcpy(args.data()+120,&next,16);
        gr::Cast c{{h.name,33,41,42,{},1},second.slot,first.slot,8,7,{123,4,2},true};
        c.patientAction=c.holderAction=address;c.patientGeneration=c.holderGeneration=9;
        c.patientBody=v[1];c.holderBody=a[1];
        inj::Row r{};r.at=GetTickCount64();r.damage={"physical hit",362,host?41u:42u,host?42u:41u,33,1,0,2.5f};
        r.player=50;
        const auto open=[&]{calls=0;r.at=GetTickCount64();Check(gate.Begin(c,r,host),"no permit");};
        const auto failure=base+56*h.row,end=failure+224,live=mem::game+pins::EligibilityReturn;
        const auto ask=[&]{
            return b::Eligible(address,failure,live,[&]{
                Check(!b::Answer(a[1],mem::game+pins::DeathReturn),"attacker answered dead");
                Check(!b::Answer(v[1],mem::game+pins::DeathReturn+1),"unrelated question");
                b::Eligible(address,failure,live+1,[&]{
                    Check(!b::Answer(v[1],mem::game+pins::DeathReturn),"nested question");return false;
                });
                return b::Answer(v[1],mem::game+pins::DeathReturn);
            });
        };
        const auto commit=[&]{return b::Construct(args.data(),&Constructor);};
        const auto ordinary=[&]{b::Dispatch(address,end,[&]{
            b::Eligible(address,end,live,[]{return true;});commit();
        });};
        const auto attempt=[&]{b::Dispatch(address,failure,[&]{if(ask())commit();});};
        if(h.name==b::holds[0].name&&!endFirst){Delayed(host,c,address,failure,args);b::local=&gate;}
        open();
        if(endFirst){ordinary();attempt();}else{attempt();ordinary();}
        Check(calls==1,"two rows did not construct exactly once");
        open();b::Dispatch(address,failure,[&]{
            Check(ask(),"live failure unanswered");
            b::Dispatch(address,failure,[&]{Check(!ask(),"recursive full dispatch used two answers");});
            Check(commit()==999,"nested visit lost outer request");
        });
        Check(calls==1,"recursive allocation");
        open();b::Dispatch(address,failure,[&]{
            Check(ask(),"used visit");++args[1];Check(commit()==999,"foreign roles lost stock");--args[1];
            move=777;Check(!commit(),"wrong move");move=h.move;++args[120];Check(!commit(),"wrong lineage");--args[120];
            Check(commit()==999&&calls==2,"foreign request spent bite");});
        open();attempt();
        ++args[120];ordinary();--args[120];move=777;ordinary();move=h.move;
        Check(calls==3,"foreign continuation blocked");
        for(const auto* busy:{"publication busy","first roster busy","second roster busy"}){
            open();denial=busy;reads=0;ordinary();Check(calls==1&&!reads,"stock depended on publication");denial=nullptr;
            attempt();Check(calls==1,"stock first allowed a duplicate");
        }
        open();empty=true;attempt();empty=false;attempt();ordinary();
        Check(calls==2&&gate.Read().State()==b::Stock,"null result, second answer or stock veto");
        open();throwing=true;
        try{attempt();Check(false,"exception swallowed");}catch(int n){Check(n==17,"exception changed");}
        throwing=false;Check(calls==1&&gate.Read().State()==b::Answered,"exception stranded reservation");
        ordinary();Check(calls==2,"exception blocked stock");
        open();denial="fresh stun";attempt();denial=nullptr;Check(!calls,"stun answered");
        open();action[18]=Id{10}<<32;attempt();action[18]=Id{9}<<32;Check(!calls,"reused hold");
        open();b::Dispatch(address,failure,[&]{
            Check(ask(),"failure before suspension");gate.Close(r.at,"lost hold");
            Check(!commit()&&!calls,"empty gate accepted delayed override");
        });
        ordinary();Check(calls==1,"stock lost without a gate");
        r.at=GetTickCount64()-gr::AcquireMs;Check(gate.Begin(c,r,host),"expired fixture");
        attempt();ordinary();Check(calls==2,"deadline affected stock");
        gate.Close(r.at,"end");b::enabled=false;
        Check(!gate.Begin(c,r,host)&&commit()==999&&calls==3,"off changed stock");b::enabled=true;
    }
    b::visits.Close();b::local=nullptr;b::current=nullptr;
    Check(!b::Definition(7351526084272508116ULL),"direct clicker changed");
    std::puts("PASS r634 delayed script results on host and joined guest, timeout, help then timeout, partner down, disconnect, regrab, rebind, live control");
    std::puts("PASS r634 six holds both seats both row orders, recursive dispatch, busy stock, null action, exception propagation and off");
}
inline void Run(){
    const bool prior=b::enabled,was=gr::enabled;
    const auto scope=gr::peerScope.load();const auto old=gr::capture;const auto bound=rv::canPresent;
    b::enabled=true;
    gr::enabled=true;gr::capture=&Capture;rv::canPresent=&Binding;Native();
    const auto sign=[](rv::Bytes){return std::array<std::uint8_t,32>{1};};
    for(bool host:{false,true})for(unsigned scenario=0;scenario<19;++scenario){
        sim::rescue::Pair<decltype(sign)> p(sign);p.Ready();
        auto& seat=host?p.host:p.guest;auto& other=host?p.guest:p.host;
        auto& gate=seat.channel.Bite();
        b::enabled=scenario!=12;gr::peerScope=scenario==13?0:seat.room.generation;
        auto& c=sim::sample;
        c={{b::holds[0].name,33,41,42,{},1},0,83,0,7,{123,4,2},true};
        c.patientAction=99;c.holderAction=100;c.patientGeneration=9;c.holderGeneration=10;
        c.patientBody=71;c.holderBody=72;
        const auto saved=c;
        sim::verified=scenario!=0&&scenario!=12;
        constexpr Id hits[]{362,1150,605,1031,441,1069};
        const auto hit=hits[scenario%6];
        {inj::Damage src({"physical hit",hit,host?41u:42u,host?42u:41u,33,1,0,
            hit==441?1000.f:hit==1069?2000.f:hit==1031?3.5f:2.5f});p.Knock(seat);}
        sim::verified=true;
        if(scenario==0||scenario==12)
            Check(std::string_view(inj::journal.rows[(inj::journal.count-1)%32].gate)=="health pair changed","first refusal overwritten");
        if(scenario==12||scenario==13){Check(!gate.Active()&&!seat.See(p.at).checkFall,"off or legacy delay");continue;}
        auto now=[&]{return seat.Time(p.at);};
        Check(gate.Active(),"protected hit lost");
        const auto episode=seat.See(p.at).localEpisode;
        gr::Driver driver{};sim::Api api{};
        auto tick=[&](gr::End e=gr::End::None){return driver.Tick(api,seat.channel,now(),0,e);};
        if(scenario==1){
            for(unsigned age:{15u,16u,0u,15u}){
                p.at+=age;if(now()-gate.Read().key.at==46)c={};
                Check(!tick(),"gap played");auto view=seat.See(p.at);seat.channel.PatientFall(view,now(),seat.physical);
                Check(view.deferFall,"gap forced prone");
            }
            c=saved;
        }
        if(scenario==2||scenario==3){
            if(scenario==2)p.at+=15;
            Check(!tick(),"recorded struggle started a move");
            p.at=gate.Read().key.at-seat.offset+gr::AcquireMs;Check(!tick()&&!gate.Active()&&
            seat.See(p.at).bleedRemainingMs==rv::InitialBleedMs-gr::AcquireMs,"fallback deadline");continue;}
        if(scenario==6){
            other.held=true;p.Run(250);
            Check(seat.See(p.at).beingHelped&&!gate.Active(),"help lost");
            p.Run(5250);const auto down=seat.See(p.at);
            Check(down.restorePending&&seat.channel.ConfirmRestore(now(),episode,down.binding),"first revive");
            other.held=false;p.Run(250);++c.patientGeneration;++c.holderGeneration;
            inj::Damage nextHit({"physical hit",777,host?41u:42u,host?42u:41u,33,1,0,2.5f});
            p.Knock(seat);
            Check(gate.Active()&&gate.Read().key.hit==777&&seat.See(p.at).localEpisode!=episode,"new grab after revive");
            continue;
        }
        if(scenario>=16){
            failedRead=scenario==16?"holder or body changed":scenario==17?"victim action changed during read":"attacker action changed during read";
            p.at+=15;tick();failedRead=nullptr;
            auto view=seat.See(p.at);seat.channel.PatientFall(view,now(),seat.physical);
            Check(view.localDown&&!view.deferFall&&!gate.Active(),"contradiction delayed prone");continue;
        }
        if(scenario==7){++c.holderGeneration;tick();}
        if(scenario==8){seat.channel.Disconnect(now());}
        if(scenario==9){++c.patientBody;tick();}
        if(scenario==10){p.Knock(other);p.Run(200);}
        if(scenario==11){tick(gr::End::Kill);}
        if(scenario==14){c.struggle=false;tick();}
        if(scenario>=7&&scenario<15){Check(!gate.Active(),"exit leaked permit");continue;}
        p.at+=15;
        c.struggle=false;++c.lineage.step;c.move.action=b::standing;c.move.clips={13,14};
        if(scenario==15){
            struct Retry:sim::Api {bool Prepare(const gr::Request&,std::array<float,2>&,Id){return false;}} retry;
            Check(!driver.Tick(retry,seat.channel,now(),0)&&!gate.Active(),"failed prepare retained reservation");
            other.held=true;p.Run(250);Check(seat.See(p.at).beingHelped,"prepare blocked help");continue;
        }
        Check(tick()&&api.plays==3&&seat.See(p.at).localEpisode==episode,"same down playback");
        seat.channel.Send(now(),sign,[&](rv::Bytes bytes){return p.Read(other,bytes);});
        gr::Driver observer{};sim::Api remote{};
        Check(observer.Tick(remote,other.channel,other.Time(p.at),0)&&remote.shown==api.shown,"peer playback");
        Check(!tick(scenario==5?gr::End::Kill:gr::End::Complete)&&!gate.Active()&&
            seat.See(p.at).localEpisode==episode&&!seat.See(p.at).terminal,"return to down");
    }
    b::enabled=prior;gr::enabled=was;gr::peerScope=scope;gr::capture=old;rv::canPresent=bound;
    std::puts("PASS r634 protected injury and first refusal, six hit inputs, 46 ms gap, both seats, exits, paired playback and deadline");
}
}
