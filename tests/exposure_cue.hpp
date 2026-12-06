#pragma once
#include "../src/exposure_cue.hpp"
#include "../src/awareness_state.hpp"
#include "../src/lib/enemy/wire.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace r265_exposure_tests {
namespace cue=standalone::exposure_cue;
namespace sight=standalone::enemy_awareness;
namespace state=standalone::r20_awareness;
using Id=std::uint64_t;
inline void Expect(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
inline cue::Room Room(bool host){return {41,52,6,9,host,{12,312,8},{18,326,13}};}
struct Game {
    cue::Tracker& t;cue::Room room;Id now{};
    unsigned calls{},heard{};bool enable{true},asset{true};
    void Call(const cue::Pin& p,Id n,const Id* args){
        Expect(p.rva==cue::Play.rva&&!n&&!args,"exact zero-argument stock stinger");
        ++calls;if(!enable)return;
        const auto reserve=t.Before(room,now,cue::Invoking());
        if(reserve.pass){heard+=asset;t.After(reserve,now,asset);}
    }
};
inline void Seat(bool host){
    auto room=Room(host);cue::Tracker t;Game game{t,room};
    sight::Sight data{{0,0},static_cast<std::uint8_t>(host?0:1)};
    const unsigned local=host?0:1,peer=1-local;
    auto update=[&](Id now,unsigned slot,bool engaged=true,Id revision=1){
        game.now=now;
        const auto ticket=t.Observe(room,slot,now,now+750,cue::LocalSight(host,revision,engaged,data));
        cue::Dispatch(t,ticket,game,[]{return true;});
    };
    for(const auto level:std::array<std::uint8_t,4>{0,1,3,4}){
        data.player[local]=level;data.player[peer]=2;
        update(1100+level,0);update(1300+level,0);
    }
    data.player[local]=2;data.target=sight::Unknown;update(1550,0);update(1700,0);
    data.target=static_cast<std::uint8_t>(local);
    update(1800,0,false);update(1940,0,false);update(1990,0,true,0);
    Expect(!game.calls,"firing, suspicion, partial detection, partner-only and unconfirmed data stay quiet");
    update(2000,0);update(2070,1);update(2121,0);update(2140,1);update(2300,0);
    Expect(game.calls==1&&game.heard==1,"multiple genuine NPCs and repeated snapshot produce one local cue");
    update(3500,1);
    Expect(!t.Before(room,3505,{}).pass,"a late stock duplicate during fresh ongoing exposure is covered");
    auto stale=t.Before(room,4400,{});Expect(stale.pass,"loss of evidence cannot mask stock forever");t.After(stale,4400,false);
    data.player[local]=0;update(5000,0);update(5030,1);update(7150,1);
    data.player[local]=2;update(7300,0);
    auto stock=t.Before(room,7370,{});Expect(stock.pass,"new stealth cycle admits normal stock");
    t.After(stock,7370,true);update(7450,0);Expect(game.heard==1,"native stock covers second period of exposure");
    data.player[local]=0;update(7900,0);update(10100,0);data.player[local]=2;update(10200,0);
    game.enable=false;update(10350,0);update(10490,0);
    Expect(game.calls==2&&game.heard==1&&t.Snapshot().silent==1,"stock muted option consumes once without invented audio");
}
inline void Timing(){
    const auto room=Room(false);
    cue::Tracker t;Game game{t,room};
    auto positive=[&](Id now){game.now=now;return t.Observe(room,0,now,now+750,cue::Sight::Exposed);};
    positive(1000);
    auto reserved=positive(1130);Expect(t.Issue(reserved),"pending ticket issued");
    t.Forget(0,1131);
    Expect(!t.Before(room,1132,reserved).pass,"last visible hostile retires inside native command");
    t.Finish(reserved,true);
    t.Reset();positive(2000);reserved=positive(2130);
    cue::Dispatch(t,reserved,game,[]{return false;});
    Expect(!game.calls,"retired, downed or stale current binding cannot issue native sound");
    t.Suspend();Expect(!positive(2230),"pausing or going down cancels the outstanding episode");
    t.Reset();positive(3000);const auto old=t.Before(room,3010,{});
    auto newer=room;++newer.local.generation;
    t.Observe(newer,4,3030,3700,cue::Sight::Exposed);
    auto fresh=t.Before(newer,3040,{});t.After(fresh,3040,true);
    t.After(old,3060,true);
    Expect(!t.Observe(newer,4,3170,3900,cue::Sight::Exposed),"old body completion cannot overwrite current genuine coverage");
    t.Reset();positive(4000);Expect(!t.Observe(room,0,4150,4150,cue::Sight::Exposed),"expired proof is ineligible at its deadline");
    game.asset=false;cue::Dispatch(t,positive(4200),game,[]{return true;});
    game.asset=true;cue::Dispatch(t,positive(4350),game,[]{return true;});
    Expect(game.calls==2&&game.heard==1,"failed original spawn may retry without duplicating presentation");
}
inline void Fibers(){
    const auto converted=!IsThreadAFiber();
    void* primary=converted?ConvertThreadToFiber(nullptr):GetCurrentFiber();
    Expect(primary!=nullptr,"main test fiber");
    struct Switch{void* primary{};bool clean{};} sw{primary};
    auto child=CreateFiber(0,[](void* raw){
        auto& f=*static_cast<Switch*>(raw);f.clean=!cue::Invoking();
        SwitchToFiber(f.primary);
    },&sw);
    Expect(child!=nullptr,"independent work fiber");
    struct Swap{void* child;bool seen{};} run{child};
    const cue::Ticket outer{Room(false),7};
    cue::submitting.Within(&outer,[](void* raw){
        auto& w=*static_cast<Swap*>(raw);w.seen=cue::Invoking().serial==7;
        SwitchToFiber(w.child);w.seen&=cue::Invoking().serial==7;
    },&run);
    DeleteFiber(child);
    Expect(run.seen&&sw.clean&&!cue::Invoking(),"same worker thread cannot lend a supplemental request to another fiber");
    if(converted)Expect(ConvertFiberToThread()!=0,"restore thread after fiber test");
}
inline void SignedSight(){
    state::Authority h,g;
    const auto host=[](Id n){return nr_enemy::Link{41,52,6,9,n,true,true,true};};
    const auto guest=[](Id n){return nr_enemy::Link{41,52,6,9,n,true,false,true};};
    constexpr Id H=51000,G=2100;h.Begin(host(H),7,H,true);g.Begin(guest(G),13,G,true);
    state::Binding hb{{301,110,220,0},13,{110,810,4},{34,820,7},{48,830,8}};
    state::Binding gb{{301,110,220,0},25,{220,910,2},{67,920,14},{90,930,19}};
    nr_enemy::Signer signer{encounter_join::Digest{}};
    auto sign=[&](auto data){return signer.Mac(data);};
    auto verify=[&](auto data,auto mac){const auto expected=signer.Mac(data);return std::equal(expected.begin(),expected.end(),mac.begin(),mac.end());};
    auto send=[&](state::Authority& a,const nr_enemy::Link& link,Id version,Id now){
        std::vector<std::uint8_t> bytes;auto store=[&](auto data){bytes.assign(data.begin(),data.end());};a.Send(link,version,now,sign,store);return bytes;
    };
    sight::Sight physical{{0,2},1};
    h.ObserveHost(host(H),7,2,hb,H,true,physical);g.Guest(guest(G),13,5,gb,G);
    for(int i=0;i<2;++i){
        auto ask=send(g,guest(G),13,G);h.Receive(ask,host(H),7,H,verify);
        auto answer=send(h,host(H),7,H);Expect(answer.size()==136,"real NA2H signed response");
        if(i) {
            auto corrupt=answer;corrupt.back()^=1;g.Receive(corrupt,guest(G),13,G,verify);
            Expect(!g.Guest(guest(G),13,5,gb,G),"changed MAC cannot originate an exposed sound");
        }
        g.Receive(answer,guest(G),13,G,verify);g.Receive(answer,guest(G),13,G,verify);
    }
    auto s=g.Guest(guest(G+1),13,5,gb,G+1);
    Expect(s&&cue::LocalSight(false,s->sightRevision,s->engaged,s->sight)==cue::Sight::Exposed&&
        cue::LocalSight(true,s->sightRevision,s->engaged,s->sight)==cue::Sight::Clear,
        "authentic guest full sight enables P2 only");
    ++gb.seat0.generation;Expect(!g.Guest(guest(G+3),13,5,gb,G+3),"old physical incarnation cannot play a cue");
}
inline void Run(){
    Expect(cue::submitting.Prepare(),"retail fiber context allocated for fixture");
    Seat(true);Seat(false);Timing();SignedSight();Fibers();
    std::cout<<"PASS r265 physical player exposure cue for both seats, native one-shot deduplication and signed per-player sight\n";
}
}

