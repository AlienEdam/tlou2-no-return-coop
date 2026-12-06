#pragma once
#include "../src/enemy_weapons.hpp"

namespace r67_weapons {
namespace eq=standalone::enemy_weapons;
using Pair=r15_awareness_fixture::EngagementPair;
using Id=eq::Id;
constexpr Id Pipe=0x8d6843d0484b5aa2ULL,Revolver=0x5970d8cb67aebceeULL,Bat=0x12058893db29e333ULL;
inline void Units(){
    eq::Draw draw;unsigned asks{},matches{};std::vector<Id> intervals;
    auto tick=[&](Id origin,Id expected,std::optional<Id> hands,Id now,std::optional<bool> result){
        eq::FollowHands(draw,origin,expected,hands,now,[&]{++asks;return result;},[&](std::string_view event,Id wait){
            if(event=="guest-hands-matched"){++matches;intervals.push_back(wait);}
        });
    };
    tick(1,Pipe,Revolver,2000,true);tick(1,Pipe,Revolver,2300,true);
    Check(asks==1&&!matches,"accepted native request still needs independent hands readback");
    tick(1,Pipe,Revolver,2301,false);tick(1,Pipe,Pipe,2312,{});
    tick(1,Pipe,Pipe,2313,{});Check(asks==2&&matches==1&&intervals.back()==312,"strict 300 ms retry and independent confirmation");
    tick(1,Revolver,{},2314,true);Check(asks==2,"unreadable hands cannot trigger a request");
    tick(1,Revolver,Pipe,2315,{});Check(asks==2,"P1 changing weapons during an existing draw keeps the actor's stock retry interval");
    tick(1,Revolver,Pipe,2602,{});tick(2,Revolver,Revolver,2603,{});
    Check(asks==3&&matches==2&&!intervals.back(),"a recycled binding cannot inherit the old mismatch interval");
    tick(2,0,0,2700,{});Check(!draw.wanted&&!eq::Competes(0,Pipe)&&eq::Competes(Revolver,Pipe)&&!eq::Competes(Pipe,Pipe),
        "an empty owner hand releases stock AI; matching requests stay native");
    auto hands=[](std::uintptr_t one,std::uintptr_t two,Id id){
        unsigned reads{};
        return eq::StableHands([&](std::uintptr_t& out){out=reads++?two:one;return true;},
            [&](std::uintptr_t,Id& out){out=id;return id!=0;},[]{return true;});
    };
    Check(hands(10,10,Pipe)==Pipe&&hands(7,7,Revolver)==Revolver&&hands(0,0,0)==0&&
          !hands(10,12,Pipe)&&!hands(10,10,0),"stable stock weapon object, empty hands, and inventory changing during readback");
    auto f=std::make_unique<Pair>();f->Read(Pair::G);
    auto publish=[&](Id id,Id now){f->p1.authority.ObserveHost(Pair::Link(true,now),Pair::HostScope,Pair::HostSlot,f->host,now,true,{},id);};
    publish(Pipe,Pair::H);f->Round(Pair::H,Pair::G);Check(!f->Read(Pair::G),"initial binding cannot give equipment authority");
    auto prior=f->Round(Pair::H+190,Pair::G+190);
    const auto link=Pair::Link(false,Pair::G+190);
    auto wanted=[&](const standalone::r20_awareness::Binding& b,Id now){return f->p2.authority.GuestWeapon(Pair::Link(false,now),Pair::GuestScope,b,now);};
    Check(wanted(f->guest,Pair::G+191)==Pipe,"fresh signed owner observation");
    auto foreign=f->guest;++foreign.npc.generation;Check(!wanted(foreign,Pair::G+192),"refuse recycled body");
    foreign=f->guest;++foreign.seat0.generation;Check(!wanted(foreign,Pair::G+192),"physical guest seat must still match");
    publish(Revolver,Pair::H+380);f->Round(Pair::H+380,Pair::G+380);f->Deliver(prior,false,Pair::G+381);
    Check(wanted(f->guest,Pair::G+382)==Revolver&&!wanted(f->guest,Pair::G+1200),"stale and reordered owner weapon gives way");
    f->p2.authority.Forget(link,Pair::GuestScope,Pair::GuestSlot,Pair::G+191);
    Check(!wanted(f->guest,Pair::G+382),"retired enemy restores its stock choice");
    std::cout<<"PASS r67 enemy weapon authority, observed hands, retired bindings and delayed requests\n";
}
inline void Endpoint(bool guest,unsigned port,std::string_view mode){
    const bool station=mode=="tv-station";Check(station||mode=="police-basement","known armed-enemy reference");
    WSADATA ws{};Check(!WSAStartup(MAKEWORD(2,2),&ws),"open paired weapon test");
    namespace net=encounter_join;
    net::Udp udp(net::MakeAddress(L"127.0.0.1",port+(guest?2:1)));
    const auto peer=net::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    auto f=std::make_unique<Pair>();auto& binding=guest?f->guest:f->host;
    const Id enemy=station?205978:66119;
    binding.target.hostId=enemy;binding.target.guestId=enemy+1000000;binding.npc.id=guest?binding.target.guestId:enemy;
    const auto base=guest?Pair::G:Pair::H;Id clock=base;
    eq::Journal journal;eq::Draw draw;Id held=station?Revolver:0;
    unsigned attempted{},matched{},refused{},conflicts{},rounds{};std::vector<std::uint8_t> prior;
    const auto round=[&](Id weapon){
        const auto now=clock;clock+=190;++rounds;
        const auto link=Pair::Link(!guest,now);
        if(!guest){
            f->p1.authority.ObserveHost(link,Pair::HostScope,Pair::HostSlot,binding,now,true,{},weapon);
            f->Deliver(r50_awareness_tests::Receive(udp,peer),true,now);
            const auto bytes=f->Send(true,now);Check(bytes.size()==136&&udp.Send(peer,bytes),"P1 publishes the held weapon with its observed actor");
        }else{
            f->Read(now);const auto bytes=f->Send(false,now);Check(bytes.size()==106&&udp.Send(peer,bytes),"P2 challenges its own actor binding");
            auto answer=r50_awareness_tests::Receive(udp,peer);f->Deliver(answer,false,now);
            if(!prior.empty())f->Deliver(prior,false,now);
            prior=std::move(answer);
        }
        return now;
    };
    auto check=[&](Id now,Id sid){
        auto state=f->Read(now);Check(state&&state->weapon==sid&&
            f->p2.authority.GuestWeapon(Pair::Link(false,now),Pair::GuestScope,binding,now)==sid,"only current same-enemy observation can direct P2");
        return *state;
    };
    auto sample=[&](Id now,Id sid,bool accepts){
        auto state=check(now,sid);
        eq::FollowHands(draw,state.origin,sid,held,now,[&]()->std::optional<bool>{++attempted;return accepts;},[&](std::string_view k,Id wait){
            if(k=="guest-hands-matched")++matched;
            if(k=="guest-draw-refused")++refused;
            journal.Put(Pair::Link(false,now),binding.target,sid,held,now,wait,k.data());
        });
    };
    const auto first=round(station?Revolver:Bat);if(guest)Check(!f->Read(first),"first host answer only proves the binding");
    if(station){
        const auto now=round(Revolver);
        if(guest)sample(now,Revolver,true);else journal.Put(Pair::Link(true,now),binding.target,Revolver,Revolver,now,0,"host-hands");
        const std::array<Id,4> waits={312,1578,954,1922};
        for(unsigned i=0;i<waits.size();++i){
            const auto want=i%2?Revolver:Pipe,other=i%2?Pipe:Revolver;
            const auto began=clock;
            if(!guest)journal.Put(Pair::Link(true,began),binding.target,want,want,began,0,"host-hands");
            for(Id offset=0;offset<=waits[i];offset+=190){
                const auto at=round(want);
                if(guest){
                    sample(at,want,true);
                    if(!offset&&eq::Competes(check(at,want).weapon,other)){
                        ++conflicts;journal.Put(Pair::Link(false,at),binding.target,want,other,at,0,"guest-choice-refused");
                    }
                    if(offset+190>waits[i]){held=want;sample(began+waits[i],want,true);}
                }
            }
        }
        const auto at=round(0);if(guest){auto state=check(at,0);Check(!eq::Competes(state.weapon,Bat),"empty hands release guest choice");}
        else journal.Put(Pair::Link(true,at),binding.target,0,0,at,0,"host-hands");
    }else{
        const auto at=round(Bat);
        if(guest){sample(at,Bat,false);sample(at+300,Bat,false);sample(at+313,Bat,false);}
        else journal.Put(Pair::Link(true,at),binding.target,Bat,Bat,at,0,"host-hands");
    }
    std::cout<<"{\"requests\":"<<attempted<<",\"matches\":"<<matched<<",\"refusals\":"<<refused<<",\"conflicts\":"<<conflicts
             <<",\"rounds\":"<<rounds<<",\"history\":"<<journal.Json()<<"}\n";WSACleanup();
}
}
