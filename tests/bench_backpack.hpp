// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "backpack_open.hpp"
#include "../src/bench_backpack.hpp"

namespace bench_backpack_tests {
namespace bench=standalone::bench;
namespace pub=backpack_publication_tests;
using namespace backpack_drawn_tests;
using backpack_drawn_tests::Check;
using Phase=inv::InventoryPhase;

inline void Visit(bool guest,native_join::Place room,unsigned ending){
    ControllerImage image;TestSeats seats(image.base);
    const auto art=guest?inv::Sid("backpack-abby"):inv::Sid("backpack-ellie-16");
    // Each fixture creates new objects in the same stack slots. Give them
    // distinct generations so the stock retry limiter sees separate lives.
    const unsigned life=10*(ending+3*unsigned(guest)+6*unsigned(room.sub==native_join::AquariumTask));
    Player owner(image.base,28300+life,art),viewer(image.base,610+life,inv::Sid("backpack-ellie")),copy(image.base,810+life,art);
    const auto source=owner.Bind(image.base),local=viewer.Bind(image.base),peer=copy.Bind(image.base);
    seats.Set(source.owner,{});image.Bind(peer);
    SkinJob body(source.actor,Worn),prop(source.prop,art),peerBody(peer.actor,Worn),peerProp(peer.prop,art);
    SkinJob localBody(local.actor,Worn),localProp(local.prop,local.art);
    pub::StockSwap stock{source,prop.draw,body.draw},swap{peer,peerProp.draw,peerBody.draw};
    const bench::SceneState hub{native_join::Scene::Hub,room,true,false};
    const auto read=[](bench::Id key,bench::Id& value){
        Check(key==inv::Sid("backpack-swapped?"),"stock flag name");value=1;return true;
    };
    stock.Show(false,0);
    Check(!bench::ObserveBackpack(hub,source.owner,100,read).at,"bench entry alone cannot remove a worn bag");
    stock.Show(true,0);
    for(unsigned flag:{0u,2u,3u})
        Check(!bench::ObserveBackpack(hub,source.owner,100,[&](auto,auto& result){
            result=flag;return flag!=3;
        }).at,"off, invalid and unreadable stock flags cannot open a bag");
    Check(!bench::ObserveBackpack({},source.owner,100,read).at,"loading cannot publish the old room");
    Check(!bench::ObserveBackpack(hub,source.owner,100,[&](auto,auto& result){
        result=1;stock.Show(false,0);return true;
    }).at,"stock reattachment during the script read wins");
    stock.Show(true,0);
    const auto observed=bench::ObserveBackpack(hub,source.owner,100,read);
    Check(observed.at==100,"same live owner and prop after stock flag read");
    bench::backpack.Publish(observed);
    inv::InventoryClock clock;
    inv::Inventory packet{};packet.bag={art,true,false,true,{.22f,1.06f,.52f},{0,0,0,1}};
    // InventoryClock uses host uptime. Start beyond the 2,550 ms return window from zero.
    constexpr bench::Id uptime=264449750;
    const auto ordinary=clock.Sample(14,uptime,true,false,true);
    Check(ordinary==Phase::Returning,"closed inventory reproduced the original misclassification");
    const auto phase=[&](auto place,auto now){return bench::BackpackPhase(ordinary,place,source.owner,packet.bag,now);};
    auto other=room;other.sub=room.sub==native_join::TheaterTask?native_join::AquariumTask:native_join::TheaterTask;
    Check(phase(other,100)==ordinary&&phase(room,99)==ordinary&&phase(room,201)==ordinary,"travel and stale reads");
    auto wrong=observed;++wrong.prop.generation;bench::backpack.Publish(wrong);
    Check(phase(room,100)==ordinary,"prop replacement");
    wrong=observed;++wrong.player.generation;bench::backpack.Publish(wrong);
    Check(phase(room,100)==ordinary,"seat replacement");
    bench::backpack.Publish(observed);
    packet.bag.placed=false;Check(phase(room,100)==ordinary,"missing placement");packet.bag.placed=true;
    Check(bench::BackpackPhase(Phase::Unknown,room,source.owner,packet.bag,100)==Phase::Unknown,"ineligible inventory stays disabled");
    packet.phase=phase(room,101);
    bp::ObserveInventory(source.owner,packet);
    Check(packet.phase==Phase::Holding&&packet.track.loose&&!packet.track.clip&&packet.track.stage==track::Stage::Holding,
          "completed bench swap publishes an owner hold with no invented craft clip");
    Check(!Signed(packet.track,packet.bag,guest,false).enabled,"older peer without drawn tracks");
    seats.Set(local.owner,peer.owner);swap.Show(false,0);
    const auto enter=bp::stockEnter;const auto leave=bp::stockLeave;
    bp::stockEnter=pub::Enter;bp::stockLeave=pub::Leave;pub::stock=&swap;
    const auto display=[&](unsigned us){backpack_open_tests::SignedDisplay(local,peer,14,packet,guest,us);};
    packet.phase=ordinary;packet.track.stage=track::Stage::Returning;
    display(1000000);display(1160000);
    Check(!swap.opens&&pub::Visible(peer.actor),"old returning stream waits for the absent craft proof");
    packet.phase=Phase::Holding;packet.track.stage=track::Stage::Holding;
    display(1200000);display(1200000);display(1359999);
    Check(!swap.opens,"a repeated packet or short hold cannot open the bag");
    display(1360000);display(1380000);
    Check(swap.opens==1&&bp::VisibleOpenSwap(peer,Costume)&&bp::meshToRender.bag.art==art&&
          inv::Track(bp::meshToRender.bag)&&std::abs(bp::meshToRender.bag.point[1]-1.06f)<.002f,
          "one visible private swap and signed owner placement");
    bench::backpack.Publish({});
    if(ending==0){
        packet={};packet.phase=clock.Sample(14,uptime+200,true,false,false);packet.bag={art,false};
        Check(packet.phase==Phase::Worn,"no synthetic inventory return tail");display(1400000);
    }else if(ending==1){packet={};display(1400000);}
    else bp::Restore(local.owner,peer.owner,14,[]{return true;});
    Check(swap.closes==1&&pub::Visible(peer.actor)&&!pub::Visible(peer.prop)&&!bp::wantedProp.load()&&
          !bp::Bound(local.owner).active&&stock.closes==0,"exit, withdrawal or travel releases only the partner copy");
    bp::stockEnter=enter;bp::stockLeave=leave;pub::stock=nullptr;bp::drawing::watched[0]=0;
}
inline void Run(){
    const bool previous=bp::drawTrackPeer.exchange(true);
    for(auto sub:{native_join::TheaterTask,native_join::AquariumTask})
        for(bool guest:{false,true})for(unsigned ending=0;ending<3;++ending)
            Visit(guest,{native_join::HubNode,sub,0},ending);
    bp::drawTrackPeer=previous;
    std::puts("PASS r608 signed workbench backpack follows the stock swap in both rooms and roles, then restores on exit, abort and travel");
}
}
