// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "backpack_handoff.hpp"
#include <type_traits>

namespace backpack_publication_tests {
namespace bag=standalone::partner_backpack;
namespace inventory=standalone::partner_hideout;
namespace state=standalone::tw_state;
namespace math=standalone::player_math;
using r263_body_bag_tests::Check;
using r263_body_bag_tests::Player;
using r263_body_bag_tests::Put;
using backpack_handoff_tests::CommitFixtureGroup;
using backpack_handoff_tests::DrawFixture;
using backpack_handoff_tests::Group;
using backpack_handoff_tests::Phase;
using backpack_handoff_tests::Ptr;
using backpack_handoff_tests::TestSeats;
using LeaveAt=void(*)(Ptr,std::uint8_t,Ptr);
extern "C" void TestBackpackForcedStow(Ptr control,std::uint64_t previousRdx,Ptr returnAddress,LeaveAt handler);
static_assert(std::is_same_v<decltype(&bag::NativeLeave),void(__fastcall*)(Ptr,std::uint8_t)>);

struct ControllerImage {
    Ptr base=reinterpret_cast<Ptr>(VirtualAlloc(nullptr,0x4124000,MEM_RESERVE,PAGE_NOACCESS));
    Ptr table=base+standalone::tw_player_inputs::detail::ReadOnlyBegin;
    std::array<std::byte,0xb0> model{};
    ControllerImage(){
        Check(base&&VirtualAlloc(reinterpret_cast<void*>(base+0x4122000),0x1000,MEM_COMMIT,PAGE_READWRITE)&&
              VirtualAlloc(reinterpret_cast<void*>(table),0x1000,MEM_COMMIT,PAGE_READWRITE),"private controller and seat table");
        Put(table+0x298,base+standalone::tw_player_inputs::detail::CodeBegin);
    }
    void Bind(const bag::Binding& peer){
        Put(peer.actor+0x2c00,reinterpret_cast<Ptr>(model.data()));Put(peer.actor+0x2fc8,reinterpret_cast<Ptr>(&table));
    }
    ~ControllerImage(){if(base)VirtualFree(reinterpret_cast<void*>(base),0,MEM_RELEASE);}
};

inline math::Matrix World(float x,float y,float z,float yaw){
    return math::MatrixFrom({{x,y,z,1},{0,std::sin(yaw*.5f),0,std::cos(yaw*.5f)}});
}
inline native_join::Body Rendered(Ptr object){
    native_join::Body result{};Check(bag::RenderWorld(object,result),"independent rendered root is readable");return result;
}
inline void Mask(DrawFixture& draw,bool shown){
    Put(draw.At()+0x48,static_cast<std::uint8_t>(shown?3:2));
}
inline bool Visible(Ptr object){
    bag::DrawParts parts{};Check(bag::Parts(object,parts),"stock view masks exist");
    return bag::SubmittedPart(parts)==bag::DrawState::Visible;
}

// Stock enter/leave doubles own the controller and both draw masks. The loose
// prop and the costume attachment have independent world matrices throughout.
struct StockSwap {
    bag::Binding peer;
    DrawFixture& loose;
    DrawFixture& worn;
    unsigned opens{},closes{};
    void Show(bool off,std::uint8_t option){
        Put(peer.control+0x190,static_cast<std::uint8_t>(off));Put(peer.control+0x191,option);
        Put(peer.prop+0x611,static_cast<std::uint8_t>(off));Mask(loose,off);Mask(worn,!off);
    }
};
inline StockSwap* stock{};
inline void __fastcall Enter(Ptr control,std::uint8_t option,std::uint8_t force){
    Check(stock&&control==stock->peer.control&&!force,"open addressed to the private copy");
    ++stock->opens;stock->Show(true,option);
}
inline void __fastcall Leave(Ptr control,std::uint8_t){
    Check(stock&&control==stock->peer.control,"stock leave addressed to the private copy");
    ++stock->closes;stock->Show(false,0);
}
inline inventory::Inventory Packet(Phase phase,const inventory::Bag& sample,bool guest,unsigned seq){
    state::Frame frame{};frame.seq=seq;frame.ownerAlive=true;frame.locator.rotation[3]=1;
    frame.details.inventory.phase=phase;frame.details.inventory.bag=sample;
    const auto data=state::Encode(frame,true,true,true,true);
    join_flow::Bytes32 key{};key[0]=73;
    state::Header header{state::Kind::State,frame.owner,seq,3000},received{};state::Span payload{};state::Frame decoded{};
    const auto wire=state::Wrap(header,guest,key,data);
    Check(state::Open(wire,!guest,key,received,payload)&&state::Decode(payload,decoded)&&decoded.details.inventory.phase==phase,
          "owner inventory phase and rendered root travel through the negotiated signed state");
    return decoded.details.inventory;
}
inline void CheckDistance(const char* seat,const char* phase,const native_join::Body& owner,const native_join::Body& shown){
    const float error=std::sqrt(bag::RootDistanceSquared(shown,owner));
    std::printf("Backpack publication fixture %s %s owner=(%.4f,%.4f,%.4f) observer=(%.4f,%.4f,%.4f) error=%.6f m\n",
        seat,phase,owner.v[0],owner.v[1],owner.v[2],shown.v[0],shown.v[1],shown.v[2],error);
    Check(error<=.05f&&std::abs(standalone::tw_movement::detail::Dot(bag::Rotation(owner),bag::Rotation(shown)))>.99994f,
          "observer's visible published root is within five centimetres of the independent owner render");
}

inline void Replay(bool guest){
    ControllerImage mapping;TestSeats seats(mapping.base);
    constexpr std::uint64_t arts[]{16040498924694527984ULL,17827133528458102741ULL};
    const auto art=arts[guest],otherArt=arts[!guest];
    // Each seat is a separate process in play. Reused fixture storage must
    // carry a new generation before it can represent the other seat.
    const unsigned generation=guest?151u:51u;
    Player source(mapping.base,generation,art),viewer(mapping.base,generation+20,otherArt),copy(mapping.base,generation+40,art);
    const auto owner=source.Bind(mapping.base),local=viewer.Bind(mapping.base),peer=copy.Bind(mapping.base);
    mapping.Bind(peer);
    Group ownerBody(owner.actor),ownerProp(owner.prop),viewerBody(local.actor),viewerBag(local.prop),copyBody(peer.actor),copyProp(peer.prop);
    // The two independently evaluated player draws differ by a few millimetres.
    Put(ownerBody.Address()+0x40,World(7.4f,1.03f,-2.8f,.73f));
    Put(copyBody.Address()+0x40,World(7.402f,1.031f,-2.803f,.73f));
    std::array<std::byte,0x200> ownerAccessory{},copyAccessory{};
    const Ptr ownWorn=reinterpret_cast<Ptr>(ownerAccessory.data()),shownWorn=reinterpret_cast<Ptr>(copyAccessory.data());
    Group originalWorn(ownWorn),visibleWorn(shownWorn);
    Put(originalWorn.Address()+0x40,World(7.27f,1.47f,-3.02f,.73f));
    Put(visibleWorn.Address()+0x40,World(7.272f,1.471f,-3.023f,.73f));
    DrawFixture looseDraw(peer.prop,art),wornDraw(shownWorn,inventory::Sid("costume backpack"));
    StockSwap swap{peer,looseDraw,wornDraw};swap.Show(false,0);
    const auto oldEnter=bag::stockEnter;const auto oldLeave=bag::stockLeave;
    stock=&swap;bag::stockEnter=Enter;bag::stockLeave=Leave;
    const auto viewerBefore=Rendered(local.prop);
    std::array<Ptr,2> job{0,peer.prop};const auto record=reinterpret_cast<Ptr>(job.data());
    const auto seat=guest?"PC1-to-LAN":"LAN-to-PC1";
    const auto shoulder=World(7.27f,1.47f,-3.02f,.73f);
    struct Sample{const char* label;Phase phase;bool off;math::Matrix prop;};
    const Sample samples[]{
        {"opening-worn",Phase::Opening,false,shoulder},
        {"open",Phase::Holding,true,World(7.6813f,.8037f,-2.5104f,-.34f)},
        {"held",Phase::Holding,true,World(7.9042f,.0317f,-2.4138f,-.79f)},
        {"closing",Phase::Returning,true,World(7.6149f,.9261f,-2.5334f,.27f)},
        {"closed-worn",Phase::Worn,false,shoulder}
    };
    const auto current=[]{return true;};
    inventory::Inventory signedHold{};
    unsigned seq=0;
    for(const auto& frame:samples){
        seats.Set(owner.owner,local.owner);
        Put(owner.control+0x190,static_cast<std::uint8_t>(frame.off));Put(owner.prop+0x611,static_cast<std::uint8_t>(frame.off));
        Put(ownerProp.Address()+0x40,frame.prop);
        const auto signedBag=bag::Capture(owner.owner);
        Check(signedBag.art==art&&signedBag.off==frame.off&&inventory::Track(signedBag)==frame.off,"physical-owner capture and actual swap");
        const auto snapshot=Packet(frame.phase,signedBag,guest,++seq);
        if(seq==3)signedHold=snapshot;
        const auto reference=Rendered(frame.off?owner.prop:ownWorn);
        seats.Set(local.owner,peer.owner);
        // Ordinary presentation has a correct early pose. The stock parent
        // overwrites it at the worker boundary, as the retail job can do.
        if(frame.off)Put(copyProp.Address()+0x40,frame.prop);
        bag::DrawInventory(local.owner,peer.owner,17,snapshot,{},current);
        const auto count=bag::publicationRoots.load();
        if(frame.off){
            Check(Visible(peer.prop)&&!Visible(shownWorn)&&swap.opens==1,"first detach and continuous ownership of the private prop");
            const auto held=bag::passiveForcedLeaves.load();
            for(const auto site:{0xafb838u,0xb00b62u})
                TestBackpackForcedStow(peer.control,0x0d9e23f13f218900ULL,mapping.base+site,bag::LeaveFrom);
            Check(bag::passiveForcedLeaves.load()==held+2&&swap.closes==0&&copy.Bind(mapping.base).active&&Visible(peer.prop),
                  "both actual DL writes with live upper RDX keep the negotiated inventory open");
            Put(copyProp.Address()+0x40,shoulder);
            Check(bag::RootDistanceSquared(Rendered(peer.prop),reference)>.05f*.05f,"stock parent displaced the pre-publication root");
            SetLastError(37);
            const auto publish=[&](Ptr original){
                Check(original==record&&GetLastError()==37,"stock receives the job and original LastError");
                CheckDistance(seat,frame.label,reference,Rendered(peer.prop));SetLastError(73);return Ptr{27};
            };
            Check(bag::PublishPropJob(record,CommitFixtureGroup,publish)==27&&GetLastError()==73&&bag::publicationRoots.load()==count+1,
                  "only a matching post-stock readback completes the publication");
            if(seq==3){
                const auto index=static_cast<unsigned>(bag::FloorCheck::PublishedRootChanged);
                const auto prior=bag::publicationChecks[index].load();
                bag::PublishPropJob(record,CommitFixtureGroup,[&](Ptr){Put(copyProp.Address()+0x40,shoulder);return Ptr{0};});
                Check(bag::publicationRoots.load()==count+1&&bag::publicationChecks[index].load()==prior+1,
                      "a stock overwrite inside publication is measured and refused");
            }
        }else{
            unsigned calls{};
            bag::PublishPropJob(record,CommitFixtureGroup,[&](Ptr){++calls;return Ptr{0};});
            Check(calls==1&&!Visible(peer.prop)&&Visible(shownWorn)&&!bag::wantedProp.load()&&bag::publicationRoots.load()==count,
                  "a worn packet releases the private prop and its late job to stock");
            CheckDistance(seat,frame.label,reference,Rendered(shownWorn));
        }
    }
    Check(swap.opens==1&&swap.closes==1&&bag::NearFrame(viewerBefore,Rendered(local.prop)),
          "one detach and one signed close with the local physical bag untouched");
    // A real forced transition at any other site, and either ordinary site after
    // expiry, must still be able to retire the bag.
    Put(copyProp.Address()+0x40,samples[2].prop);
    bag::DrawInventory(local.owner,peer.owner,17,signedHold,{},current);
    Check(swap.opens==2&&bag::wantedProp.load()==peer.prop,"independent signed hold for native refusal controls");
    TestBackpackForcedStow(peer.control,0x0d9e23f13f218900ULL,mapping.base+0xb00b61,bag::LeaveFrom);
    Check(swap.closes==2&&!Visible(peer.prop),"another forced caller keeps stock authority");
    const auto stoppedAt=[&](bag::FloorCheck reason){
        const auto index=static_cast<unsigned>(reason);
        const auto before=bag::publicationChecks[index].load(),matched=bag::publicationRoots.load();
        Put(copyProp.Address()+0x40,shoulder);
        bag::PublishPropJob(record,CommitFixtureGroup,[](Ptr){return Ptr{0};});
        return bag::publicationChecks[index].load()==before+1&&bag::publicationRoots.load()==matched&&
               bag::NearFrame(Rendered(peer.prop),Rendered(shownWorn));
    };
    Check(stoppedAt(bag::FloorCheck::ControllerStowed),"forwarded stock stow stops this prop before final placement");
    swap.Show(true,0);
    Put(peer.prop+0x611,std::uint8_t{0});Mask(looseDraw,false);
    Check(stoppedAt(bag::FloorCheck::PropHidden),"a hidden prop has its own refusal");
    swap.Show(true,0);
    bag::remoteBound.store({peer.owner,peer.propHandle,peer.control,GetTickCount64()});
    Check(stoppedAt(bag::FloorCheck::LeaseEnded),"a stale signed root cannot move the prop");
    TestBackpackForcedStow(peer.control,0x12345600ULL,mapping.base+0xafb838,bag::LeaveFrom);
    Check(swap.closes==3&&!Visible(peer.prop),"expired lease passes ordinary stow to stock");
    stock=nullptr;bag::stockEnter=oldEnter;bag::stockLeave=oldLeave;
}
inline void Run(){
    Replay(false);Replay(true);
    std::puts("PASS r307 partner backpack survives both byte-wide stock stows and publishes the owner root through open, hold and close");
}
}
