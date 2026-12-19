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
inline bool alive{};
inline bool Current(const b::Key&,Id){return alive;}
inline bool Capture(Id,bool,Id slot,Id,unsigned generation,gr::Cast& c){
    if(!sim::sample.move.action)return inj::Check(false,"victim action unreadable");
    return sim::Sample(0,false,slot,0,generation,c);
}
inline bool Binding(Id,Id,const rv::LocalBody&,Id){
    return inj::Check(sim::verified,"health pair changed");
}
inline void Native(){
    b::Gate gate;
    b::local=&gate;b::current=&Current;alive=true;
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
        Check(gate.Begin(c,r,host),"no permit");
        const auto ask=[&](unsigned i,Id caller){
            const auto row=base+i*56;
            bool answer{};
            b::Dispatch(address,row,[&]{
                b::Eligible(address,row,caller,[&]{
                    Check(!b::Answer(a[1],mem::game+pins::DeathReturn),"attacker answered dead");
                    Check(!b::Answer(v[1],mem::game+pins::DeathReturn+1),"unrelated death question");
                    b::Eligible(address,row,mem::game+0xedc56e,[&]{
                        Check(!b::Answer(v[1],mem::game+pins::DeathReturn),"inner query inherited answer");
                        return false;
                    });
                    answer=b::Answer(v[1],mem::game+pins::DeathReturn);return answer;
                });
            });
            return answer;
        };
        const auto live=mem::game+pins::EligibilityReturn;
        Check(!ask(h.row,live+1)&&!ask(h.row+4,live)&&!ask(h.row-1,live),"wrong dispatch");
        action[18]=Id{10}<<32;Check(!ask(h.row,live),"reused hold");action[18]=Id{9}<<32;
        Check(ask(h.row,live),"live failure unanswered");
        const auto nullStart=b::Before(args.data());
        Check(nullStart.choice==b::Choice::Reserve&&!ask(h.row,live),"reservation");
        b::After(nullStart,0);
        Check(ask(h.row,live),"null constructor consumed permit");
        unsigned starts{};
        for(bool end:{endFirst,!endFirst}){
            const auto row=base+56*(h.row+(end?4:0));
            b::Dispatch(address,row,[&]{
                const auto s=b::Before(args.data());
                if(s.choice==b::Choice::Reserve){
                    Check(!gate.Rescue(r.at)&&b::Before(args.data()).choice==b::Choice::Refuse,"nested selection");
                    ++starts;b::After(s,999);
                }else Check(s.choice==b::Choice::Refuse,"second selection passed");
            });
        }
        Check(starts==1&&!ask(h.row,live),"duplicate move");
        move=777;Check(b::Before(args.data()).choice==b::Choice::Refuse,"paired duplicate");
        ++args[120];Check(b::Before(args.data()).choice==b::Choice::Pass,"different lineage");--args[120];
        gate.Close(r.at,"end");move=h.move;
        Check(gate.Begin(c,r,host)&&gate.Rescue(r.at)&&!ask(h.row,live)&&
            b::Before(args.data()).choice==b::Choice::Refuse,"rescue lost");
        gate.Close(r.at,"revived");Check(gate.Begin(c,r,host),"new life");
        b::After(nullStart,999);Check(ask(h.row,live),"stale completion");
        alive=false;Check(!ask(h.row,live)&&b::Before(args.data()).choice==b::Choice::Refuse,"dead holder");
        alive=true;gate.Close(r.at,"attacker killed");
        b::enabled=false;Check(!gate.Begin(c,r,host)&&!ask(h.row,live)&&
            b::Before(args.data()).choice==b::Choice::Pass,"off changed selector");b::enabled=true;
    }
    b::visits.Close();b::local=nullptr;b::current=nullptr;
    Check(!b::Definition(7351526084272508116ULL),"direct clicker changed");
    std::puts("PASS r634 six holds both seats both row orders, masked queries, null action, nested and late commits, rescue, death and off");
}
inline void Run(){
    const bool prior=b::enabled,was=gr::enabled;
    const auto scope=gr::peerScope.load();const auto old=gr::capture;const auto bound=rv::canPresent;
    b::enabled=true;Native();
    gr::enabled=true;gr::capture=&Capture;rv::canPresent=&Binding;
    const auto sign=[](rv::Bytes){return std::array<std::uint8_t,32>{1};};
    for(bool host:{false,true})for(unsigned scenario=0;scenario<15;++scenario){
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
            Check(seat.See(p.at).beingHelped&&gate.Read().State()==b::Cancelled,"help lost");
            p.Run(5250);const auto down=seat.See(p.at);
            Check(down.restorePending&&seat.channel.ConfirmRestore(now(),episode,down.binding),"first revive");
            other.held=false;p.Run(250);++c.patientGeneration;++c.holderGeneration;
            inj::Damage nextHit({"physical hit",777,host?41u:42u,host?42u:41u,33,1,0,2.5f});
            p.Knock(seat);
            Check(gate.Active()&&gate.Read().key.hit==777&&seat.See(p.at).localEpisode!=episode,"new grab after revive");
            continue;
        }
        if(scenario==7){++c.holderGeneration;tick();}
        if(scenario==8){seat.channel.Disconnect(now());}
        if(scenario==9){++c.patientBody;tick();}
        if(scenario==10){p.Knock(other);p.Run(200);}
        if(scenario==11){tick(gr::End::Kill);}
        if(scenario==14){c.struggle=false;tick();}
        if(scenario>=7){Check(!gate.Active(),"exit leaked permit");continue;}
        p.at+=15;
        auto ticket=gate.Read();
        Check(gate.Select(ticket,now(),b::standing,true,true)==b::Choice::Reserve,"commit");
        gate.Finish(ticket,now(),b::standing,true);
        c.struggle=false;++c.lineage.step;c.move.action=b::standing;c.move.clips={13,14};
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
