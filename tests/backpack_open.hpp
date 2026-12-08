// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "backpack_drawn.hpp"

namespace backpack_open_tests {
namespace b=standalone::partner_backpack;
namespace t=standalone::backpack_track;
namespace inv=standalone::partner_hideout;
namespace pub=backpack_publication_tests;
using pub::Check;

// Captured retail skeleton metadata and local translations from the matching
// --backpack intro programs at half phase and two 30 Hz frames later.
struct PanelTrack {const char* intro;t::Point half,later;};
inline constexpr PanelTrack panelTracks[]{
    {"stand^craft-intro", {-.150542468f,.138452768f,-.172376633f},{-.149081931f,.139556408f,-.176957130f}},
    {"crouch-craft-intro",{-.150481880f,.138477564f,-.171131015f},{-.149337173f,.139411569f,-.175795436f}},
    {"prone-craft-intro", {-.159419626f,.125408173f,-.192480087f},{-.142070115f,.121484518f,-.227043390f}},
    {"supine-craft-intro",{-.168284416f,.136236846f,-.192682475f},{-.165573597f,.135695219f,-.182982653f}}
};
struct PanelRig {
    std::array<std::array<std::uint64_t,2>,238> names{};
    std::array<std::array<float,12>,238> locals{};
    static constexpr unsigned joint=40;
    explicit PanelRig(backpack_drawn_tests::SkinJob& job){
        using namespace backpack_drawn_tests;
        names[0][0]=inv::Sid("root");names[joint][0]=inv::Sid("pack_top_bm");
        Put(Addr(job.asset)+0x34,0x1a01b39eu);Put(Addr(job.hier)+4,0xfc9a47cau);
        Put(Addr(job.asset)+0x44,238u);Put(Addr(job.hier)+0x10,std::uint16_t{238});
        Put(Addr(job.asset)+0x68,Addr(names));Put(job.group.Address()+0xe0,Addr(locals));
    }
    void Set(const t::Point& point){std::copy(point.begin(),point.end(),locals[joint].begin()+8);}
};
inline const standalone::player_math::Matrix* __fastcall FixtureModelJoint(b::Ptr root,unsigned index){
    b::Ptr models{};
    if(!b::mem::Read(root-0x40+0xf0,models))return nullptr;
    return reinterpret_cast<const standalone::player_math::Matrix*>(models)+index;
}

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
    std::optional<PanelRig> panel;
    if(guest){panel.emplace(peerProp);panel->Set(panelTracks[0].half);}
    b::PropLayer layer{};std::uint64_t lastClip{};unsigned plays{};
    const auto play=[&](std::uint64_t clip,float,float){lastClip=clip;layer.playing=clip;++plays;return true;};
    const auto read=[&](b::LidSample& sample){return b::Lid(r,sample,FixtureModelJoint);};
    const auto gate=[](b::evidence::Gate g){return b::evidence::gates[unsigned(g)].count.load();};
    const auto panelReads=gate(b::evidence::Gate::PanelRead),panelProofs=gate(b::evidence::Gate::PanelMoved);
    const auto now=GetTickCount64();const auto live=[]{return true;};
    const auto stationary=b::evidence::gates[static_cast<unsigned>(b::evidence::Gate::LidStationary)].count.load();
    b::ConfirmClip(layer,r,now-145,play,read,live);
    b::ConfirmClip(layer,r,now-75,play,read,live);
    display();
    Check(!swap.opens&&!pub::Visible(peer.prop)&&plays==2&&b::evidence::gates[
          static_cast<unsigned>(b::evidence::Gate::LidStationary)].count==stationary+1,"stationary stock lid keeps the costume worn");
    if(guest)panel->Set(panelTracks[0].later);
    else peerProp.models[2*16+12]=.012f;
    b::ConfirmClip(layer,r,now,play,read,live);display();display();
    const auto twin=guest?inv::Sid("crouch-craft-idle--backpack"):inv::Sid("abby-crouch-craft-idle--backpack");
    Check(plays==3&&lastClip==twin&&b::opened==opened+1&&b::measure::clipStarts==starts+1&&
          swap.opens==1&&peerProp.draw.control[0x48]==std::byte{3}&&peerBody.draw.control[0x48]==std::byte{2}&&
          pub::Visible(peer.prop)&&!pub::Visible(peer.actor),"one stock open swaps the visible models after measured travel");
    Check(gate(b::evidence::Gate::PanelRead)==panelReads+(guest?4:0)&&
          gate(b::evidence::Gate::PanelMoved)==panelProofs+(guest?1:0),"only the missing-lid Ellie rig used the retail top panel");
    std::printf("Backpack open %s stockOpens=%u visibleLoose=1 bodyWorn=0 clipStarts=1 stationaryOpens=0\n",
        guest?"Ellie-to-Joel":"Joel-to-Ellie",swap.opens);
    b::ReleaseAuthority();b::presented={};b::stockEnter=enter;pub::stock=nullptr;
}

inline void PanelControls(){
    using namespace backpack_drawn_tests;
    ControllerImage image;
    Player actor(image.base,614,inv::Sid("backpack-ellie-16"));const auto bag=actor.Bind(image.base);
    SkinJob prop(bag.prop,bag.art);PanelRig panel(prop);
    b::PlayRequest r{};r.bag=bag;r.binding=146;
    const auto read=[&](b::LidSample& sample){return b::Lid(r,sample,FixtureModelJoint);};
    for(const auto& track:panelTracks){
        b::PropLayer layer{};r.sample.clip=t::ClipId(inv::Sid(track.intro));r.sample.seconds=2.f;
        r.sample.phase=.5f;r.sample.stage=t::Stage::Opening;
        unsigned plays{};
        const auto play=[&](auto sid,float phase,float){++plays;layer.playing=sid;return phase==.5f;};
        panel.Set(track.half);
        Check(!b::DriveClip(layer,r,1000,play,read)&&layer.probe==1000,"stock hidden probe took its named baseline");
        Put(prop.group.Address()+0x40,World(7.f,1.f,-4.f,1.2f));
        Check(!b::DriveClip(layer,r,1066,play,read)&&!layer.ready,"moving only the entire prop keeps the worn bag visible");
        panel.Set(track.later);
        Check(b::DriveClip(layer,r,1132,play,read)&&layer.ready&&plays==3,"retail top-panel displacement proves each stance");
    }
    Put(Addr(prop.hier)+4,0xfc9a47cbu);
    b::LidSample unfitted{};
    Check(!read(unfitted),"an unverified hierarchy with the same named top joint stays closed");
    Put(Addr(prop.hier)+4,0xfc9a47cau);
    b::PropLayer layer{};auto play=[](auto,float,float){return true;};
    panel.Set(panelTracks[0].half);
    Check(!b::DriveClip(layer,r,2000,play,read),"take the first joint baseline");
    auto replacement=panel.names;Put(Addr(prop.asset)+0x68,Addr(replacement));
    panel.Set(panelTracks[0].later);
    Check(!b::DriveClip(layer,r,2066,play,read)&&!layer.ready,"a replaced rig table cannot manufacture motion");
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
    Resources();Open(true);Open(false);PanelControls();
    b::ready=ready;b::inventoryPeer=peer;b::negotiated=base;b::drawTrackPeer=track;
    std::puts("PASS r326 retail Ellie top-panel motion admits the private bag in all four stances and preserves Joel's lid proof");
    std::puts("PASS r319 both signed backpack directions swap visible stock models and retain named pending evidence");
}
}
