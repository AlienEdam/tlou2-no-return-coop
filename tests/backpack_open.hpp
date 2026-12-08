// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "backpack_drawn.hpp"

namespace backpack_open_tests {
namespace b=standalone::partner_backpack;
namespace t=standalone::backpack_track;
namespace inv=standalone::partner_hideout;
namespace pub=backpack_publication_tests;
using pub::Check;

inline void Open(bool guest){
    using namespace backpack_drawn_tests;
    ControllerImage image;TestSeats seats(image.base);
    constexpr auto ellie=inv::Sid("backpack-ellie-16"),joel=inv::Sid("backpack-abby");
    const auto art=guest?ellie:joel;
    Player viewer(image.base,guest?401:501,guest?joel:ellie),actor(image.base,guest?402:502,art);
    const auto local=viewer.Bind(image.base),peer=actor.Bind(image.base);
    seats.Set(local.owner,peer.owner);image.Bind(peer);
    SkinJob peerBody(peer.actor,Worn),peerProp(peer.prop,art);
    SkinJob localBody(local.actor,Worn),localProp(local.prop,local.art);
    pub::StockSwap swap{peer,peerProp.draw,peerBody.draw};swap.Show(false,0);
    const auto enter=b::stockEnter;b::stockEnter=pub::Enter;pub::stock=&swap;
    const auto opened=b::opened.load(),starts=b::measure::clipStarts.load();
    b::ReleaseAuthority();b::presented={};
    t::Sample physical{};physical.enabled=true;physical.loose=true;physical.stage=t::Stage::Holding;
    physical.clip=t::ClipId(guest?inv::Sid("crouch-craft-idle"):inv::Sid("abby-crouch-craft-idle"));
    physical.phase=.135f;physical.seconds=7.4f;
    inv::Inventory packet{};packet.phase=inv::InventoryPhase::Holding;packet.bag={art,true};
    packet.track=Signed(physical,packet.bag,guest);
    const auto binding=guest?741u:914u;
    const auto display=[&]{b::DrawInventory(local.owner,peer.owner,binding,packet,{},[]{return true;});};
    display();Check(!swap.opens&&!pub::Visible(peer.prop),"signed request keeps an unproved loose prop hidden");
    const auto r=b::playRequest.load();Check(r.binding==binding&&r.bag.art==art,"signed owner look reaches the VM request");
    b::PropLayer layer{};t::Point lid{};std::uint64_t lastClip{};unsigned plays{};
    const auto play=[&](std::uint64_t clip,float,float){lastClip=clip;++plays;return true;};
    const auto read=[&](auto& value){value=lid;return true;};
    const auto now=GetTickCount64();const auto live=[]{return true;};
    const auto stationary=b::evidence::gates[static_cast<unsigned>(b::evidence::Gate::LidStationary)].count.load();
    b::ConfirmClip(layer,r,now-145,play,read,live);
    b::ConfirmClip(layer,r,now-75,play,read,live);
    display();
    Check(!swap.opens&&!pub::Visible(peer.prop)&&plays==2&&b::evidence::gates[
          static_cast<unsigned>(b::evidence::Gate::LidStationary)].count==stationary+1,"stationary stock lid keeps the costume worn");
    lid[0]=.012f;
    b::ConfirmClip(layer,r,now,play,read,live);display();display();
    const auto twin=guest?inv::Sid("crouch-craft-idle--backpack"):inv::Sid("abby-crouch-craft-idle--backpack");
    Check(plays==3&&lastClip==twin&&b::opened==opened+1&&b::measure::clipStarts==starts+1&&
          swap.opens==1&&peerProp.draw.control[0x48]==std::byte{3}&&peerBody.draw.control[0x48]==std::byte{2}&&
          pub::Visible(peer.prop)&&!pub::Visible(peer.actor),"one stock open swaps the visible models after measured travel");
    std::printf("Backpack open %s stockOpens=%u visibleLoose=1 bodyWorn=0 clipStarts=1 stationaryOpens=0\n",
        guest?"Ellie-to-Joel":"Joel-to-Ellie",swap.opens);
    b::ReleaseAuthority();b::presented={};b::stockEnter=enter;pub::stock=nullptr;
}

inline void Resources(){
    namespace a=native_join::appearance;
    // The test registry supplies the answers independently of the asset poll.
    struct Registry {
        int state=1,wants=0;
        int State(const char* name)const{return std::string_view(name)=="backpack-ellie-16"?state:2;}
        int WantName(const char*){++wants;return 1;}
    } native;
    a::Supplemental<Registry> collector(native);a::Dependencies deps;
    for(const char* name:{"backpack-ellie-16","anim-ellie-player-backpack"}){
        auto* at=deps.bytes.data()+deps.list.used;
        const auto length=std::strlen(name)+1;
        std::memcpy(at,name,length);deps.names[deps.list.count++]=at;deps.list.used+=static_cast<int>(length);
    }
    native_join::AssetDetail detail;nr::AppearanceAssetPlan plan{};
    const auto art=inv::Sid("backpack-ellie-16");
    Check(collector.Poll(deps,plan,detail,art)==0,"registry reports one pending look dependency");
    native.state=2;
    Check(collector.Poll(deps,plan,detail,art)==1&&native.wants==2,"loaded registry reuses each retained want");
    std::ostringstream record;b::evidence::resources.Write(record);
    Check(record.str().find("\"package\":\"backpack-ellie-16\",\"n\":2,\"pending\":1,\"firstPendingState\":1")!=std::string::npos&&
          record.str().find("\"package\":\"anim-ellie-player-backpack\",\"n\":2,\"pending\":0")!=std::string::npos,
          "each native dependency has its own history through readiness");
}
inline void Run(){
    const bool ready=b::ready.exchange(true),peer=b::inventoryPeer.exchange(true),base=b::negotiated.exchange(true),
        track=b::drawTrackPeer.exchange(true);
    Resources();Open(true);Open(false);
    b::ready=ready;b::inventoryPeer=peer;b::negotiated=base;b::drawTrackPeer=track;
    std::puts("PASS r319 both signed backpack directions swap visible stock models and retain named pending evidence");
}
}
