// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "backpack_drawn.hpp"

namespace backpack_placement_tests {
namespace drawn=backpack_drawn_tests;
namespace pub=backpack_publication_tests;
namespace bp=standalone::partner_backpack;
namespace inv=standalone::partner_hideout;
namespace track=standalone::backpack_track;
using r263_body_bag_tests::Check;
using r263_body_bag_tests::Player;
using r263_body_bag_tests::Put;
using backpack_handoff_tests::Group;
using backpack_handoff_tests::TestSeats;
using pub::ControllerImage;
using pub::World;
using r267_backpack_tests::DrawFixture;
using track::Point;
using track::Stage;
using Ptr=bp::Ptr;
using drawn::Costume;
using drawn::Signed;
using drawn::Worn;
struct Recording {
    std::uint64_t art;
    Point owner,floating,earlierObserver;
};
// Worst paired Holding landmarks from the two-holdout run and from the
// earlier two-seat hideout with the same bag looks and running prop layers.
constexpr Recording joel{16040498924694527984ULL,
    {-.0164388f,.220747f,.293840f},{-.0239685f,1.216290f,.313785f},{-.0158891f,.220842f,.293382f}};
constexpr Recording ellie{17827133528458102741ULL,
    {.0424873f,.175616f,.296351f},{.213012f,1.142440f,.322810f},{.0411218f,.175481f,.297898f}};

inline void Replay(bool guest){
    const auto& row=guest?ellie:joel;
    const float floated=bp::measure::Distance(row.owner,row.floating);
    const float earlier=bp::measure::Distance(row.owner,row.earlierObserver);
    Check(floated>.98f&&floated<1.f&&earlier<.003f,"archived signed and drawn landmarks distinguish the two sessions");
    ControllerImage image;TestSeats seats(image.base);
    Player viewer(image.base,guest?401:404,guest?joel.art:ellie.art),partner(image.base,guest?407:410,row.art);
    const auto local=viewer.Bind(image.base),peer=partner.Bind(image.base);
    seats.Set(local.owner,peer.owner);image.Bind(peer);
    Group localGroup(local.actor),localBag(local.prop),body(peer.actor),loose(peer.prop);
    DrawFixture looseDraw(peer.prop,row.art),wornDraw(peer.actor,Worn);
    pub::StockSwap swap{peer,looseDraw,wornDraw};
    const auto oldEnter=bp::stockEnter;const auto oldLeave=bp::stockLeave;
    pub::stock=&swap;bp::stockEnter=pub::Enter;bp::stockLeave=pub::Leave;
    const bool oldTrack=bp::drawTrackPeer.exchange(true);
    swap.Show(false,0);
    const auto signedBag=pub::Packet(inv::InventoryPhase::Holding,{row.art,true,false,true,{.1f,0,.3f},{0,0,0,1}},guest,48).bag;
    track::Sample sample{};sample.enabled=sample.drawn=sample.loose=true;sample.stage=Stage::Holding;
    sample.relative=row.owner;sample.clip=static_cast<std::uint8_t>(guest?2:2+track::BankSize);sample.phase=.5f;sample.seconds=2;
    inv::Inventory hold{};hold.phase=inv::InventoryPhase::Holding;hold.bag=signedBag;hold.track=Signed(sample,signedBag,guest);
    const auto now=GetTickCount64();constexpr std::uint64_t binding=433;
    bp::clipProof.store({peer.owner,peer.propHandle,binding,now+180,hold.track.clip,bp::openingEpoch.load()});
    bp::DrawInventory(local.owner,peer.owner,binding,hold,{},[]{return true;},Costume);
    Check(swap.opens==1&&bp::wantedProp.load()==peer.prop,"signed open binds the observer's private prop");
    native_join::Body actor=drawn::Body({7,3,-2}),prop=drawn::Body({7,5,-2});
    unsigned sets{},stocks{};
    const auto read=[&](Ptr object,native_join::Body& value){
        if(object!=peer.actor&&object!=peer.prop)return false;
        value=object==peer.actor?actor:prop;return true;
    };
    const auto place=[&](const bp::Binding& target,const inv::Bag& bag,const auto& current,bp::TrackedRoot* receipt){
        Check(target.prop==peer.prop&&target.art==row.art,"tracked placement stays on the matching private bag");
        const auto set=[&](const auto& to){if(!current())return false;prop=to;++sets;return true;};
        const auto stage=[&](const auto& to,bp::TrackedRoot& out){
            if(!current())return false;
            auto drawn=to;drawn.v[1]+=.125f; // The instance has an authored offset from the bound origin.
            const auto mat=standalone::player_math::MatrixFrom({{drawn.v[0],drawn.v[1],drawn.v[2],1},bp::Rotation(drawn)});
            out.group=out.asset=loose.Address();
            auto before=pub::Rendered(peer.prop);Put(loose.Address()+0x40,mat);
            out.rendered=pub::Rendered(peer.prop);out.corrected=!bp::NearFrame(before,out.rendered);return true;
        };
        return bp::PlaceLocator(target.actor,target.prop,bag,read,set,stage,*receipt,current);
    };
    const auto publish=[&](const auto& during){
        return bp::PublishTracked(427,peer.prop,31,[&](Ptr job){
            Check(job==427&&GetLastError()==31,"stock receives its original job and last error");
            ++stocks;during();SetLastError(49);return Ptr{813};
        },place,read)==813&&GetLastError()==49;
    };
    const auto completed=bp::finalRoots.load(),corrections=bp::placed.load(),matched=bp::publicationRoots.load();
    Check(publish([]{})&&sets==1&&bp::placed==corrections+1&&bp::finalRoots==completed+1,"first publication verifies one actual placement");
    Check(publish([]{})&&sets==1&&bp::placed==corrections+1&&bp::finalRoots==completed+2,"unchanged placement is verified without a correction");
    Check(publish([&]{actor=drawn::Body({13,1,6});actor.v[5]=1;actor.v[7]=0;prop=drawn::Body({7,5,-2});
                       Put(loose.Address()+0x40,World(7,5,-2,0));})&&sets==2&&bp::finalRoots==completed+3,
          "post-stock repair follows a translated and turned partner");
    Check(std::abs(prop.v[0]-12.9f)<.001f&&std::abs(prop.v[1]-1)<.001f&&std::abs(prop.v[2]-5.7f)<.001f&&
          std::abs(pub::Rendered(peer.prop).v[1]-1.125f)<.001f&&bp::publicationRoots==matched+3,
          "independent coordinates preserve the authored offset");
    const auto refused=bp::publicationChecks[static_cast<unsigned>(bp::FloorCheck::RootUnavailable)].load();
    unsigned tries{};
    const auto failedRepair=[&](const bp::Binding& b,const inv::Bag& track,const auto& current,bp::TrackedRoot* out){
        return ++tries==1&&place(b,track,current,out);
    };
    bp::PublishTracked(427,peer.prop,31,[&](Ptr){prop.v[1]+=1;return Ptr{0};},failedRepair,read);
    Check(tries==2&&bp::publicationRoots==matched+3&&bp::maximumPlacementErrorMm>=1000&&
          bp::publicationChecks[static_cast<unsigned>(bp::FloorCheck::RootUnavailable)]==refused+1,
          "a failed repair keeps the measured metre error and earns no completed placement");
    prop.v[1]-=1;
    inv::Inventory worn{};worn.phase=inv::InventoryPhase::Worn;worn.bag={row.art,false};
    const auto beforeClose=sets;
    Check(publish([&]{bp::DrawInventory(local.owner,peer.owner,binding,worn,{},[]{return true;},Costume);})&&
          swap.closes==1&&!bp::wantedProp.load()&&sets==beforeClose&&bp::finalRoots==completed+3&&
          !pub::Visible(peer.prop)&&pub::Visible(peer.actor),"signed close inside publication restores the worn socket and retires late work");
    Check(stocks==4&&bp::NearFrame(pub::Rendered(local.prop),drawn::Body({})),"both seats retain the physical bag");
    std::printf("Backpack placement replay %s archivedFloatMm=%.3f earlierClipDrawMm=%.3f publications=3 setters=%u closed=1\n",
                guest?"guest-owner":"host-owner",floated*1000,earlier*1000,sets);
    bp::drawTrackPeer=oldTrack;bp::stockEnter=oldEnter;bp::stockLeave=oldLeave;pub::stock=nullptr;
}
inline void Run(){
    Replay(false);Replay(true);
    std::puts("PASS r383 signed backpack placement follows the displayed partner through stock publication and releases on close");
}
}
