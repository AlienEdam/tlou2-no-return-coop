// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "backpack_drawn.hpp"
#include "backpack_retail_curves.hpp"
#include <thread>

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

// Index 127 is the recorded PC1 NamedIndex result for lid_a on the 182-row Abby rig.
struct JoelRig {
    std::array<std::array<std::uint64_t,2>,182> names{};
    std::array<standalone::player_math::Matrix,182> models{};
    static constexpr unsigned joint=127;
    explicit JoelRig(backpack_drawn_tests::SkinJob& job){
        using namespace backpack_drawn_tests;
        models[joint]=standalone::player_math::IdentityMatrix;
        names[3][0]=inv::Sid("spinec");names[joint][0]=inv::Sid("lid_a");
        Put(Addr(job.asset)+0x34,0x345c7ea2u);Put(Addr(job.hier)+4,0x86c053c3u);
        Put(Addr(job.asset)+0x44,182u);Put(Addr(job.hier)+0x10,std::uint16_t{182});
        Put(Addr(job.asset)+0x68,Addr(names));Put(job.group.Address()+0xf0,Addr(models));
    }
    void Set(const t::Point& p){std::copy(p.begin(),p.end(),models[joint].begin()+12);}
};
inline void __fastcall DuplicateEnter(b::Ptr control,std::uint8_t option,std::uint8_t force){
    pub::Enter(control,option,force);pub::Mask(pub::stock->worn,true);
}
inline void __fastcall PartialLeave(b::Ptr control,std::uint8_t force){
    pub::Leave(control,force);pub::Mask(pub::stock->loose,true);
}
inline void __fastcall HideLoose(b::Ptr prop,int view,bool secondary){
    Check(prop==pub::stock->peer.prop&&view==0&&!secondary,"rollback addresses only the ordinary private loose model");
    pub::Mask(pub::stock->loose,false);
}
// Exercise the authenticated time and inventory together through the ordinary presenter.
template<class Current=bool(*)()>
inline void SignedDisplay(const b::Binding& local,const b::Binding& peer,unsigned binding,
                          const inv::Inventory& inventory,bool guest,std::uint64_t ownerUs,Current current=[]{return true;}){
    namespace state=standalone::tw_state;
    state::Frame f{};f.ownerAlive=true;f.locator.rotation[3]=1;f.details.inventory=inventory;
    auto bytes=state::Encode(f,true,true,true,true,true);
    join_flow::Bytes32 key{};key[3]=83;
    state::Header h{state::Kind::State,f.owner,5,ownerUs},seen{};state::Span payload{};state::Frame decoded{};
    const auto wire=state::Wrap(h,guest,key,bytes);
    Check(state::Open(wire,!guest,key,seen,payload)&&state::Decode(payload,decoded),"owner phase and clock are signed together");
    b::DrawInventory(local.owner,peer.owner,binding,decoded.details.inventory,{},current,
                     backpack_drawn_tests::Costume,seen.sourceUs);
}

inline void Open(bool guest,bool patrol=false){
    using namespace backpack_drawn_tests;
    ControllerImage image;TestSeats seats(image.base);
    constexpr auto ellie=inv::Sid("backpack-ellie-16"),joel=inv::Sid("backpack-abby");
    const auto art=patrol?inv::Sid("backpack-ellie"):guest?ellie:joel;
    const auto outfit=patrol?inv::Sid("ellie-patrol"):guest?inv::Sid("ellie-seattle-skin"):inv::Sid("joel-player-t1-hospital");
    Player viewer(image.base,guest?401:501,guest?joel:ellie),actor(image.base,guest?402:502,art);
    const auto local=viewer.Bind(image.base),peer=actor.Bind(image.base);
    Put(peer.actor+0x180,outfit);
    seats.Set(local.owner,peer.owner);image.Bind(peer);
    std::array<std::byte,0xb0> localModels{};
    Put(local.actor+0x2c00,Addr(localModels));
    SkinJob peerBody(peer.actor,Worn),peerProp(peer.prop,art);
    SkinJob localBody(local.actor,Worn),localProp(local.prop,local.art);
    pub::StockSwap swap{peer,peerProp.draw,peerBody.draw};swap.Show(false,0);
    const auto enter=b::stockEnter;const auto leave=b::stockLeave;const auto hide=b::stockModelHide;
    b::stockEnter=pub::Enter;b::stockLeave=pub::Leave;pub::stock=&swap;
    const auto opened=b::opened.load(),starts=b::measure::clipStarts.load();
    b::ReleaseAuthority();b::presented={};
    t::Sample physical{};physical.enabled=true;physical.loose=true;physical.stage=t::Stage::Holding;
    physical.clip=t::ClipId(guest?inv::Sid("crouch-craft-idle"):inv::Sid("abby-crouch-craft-idle"));
    physical.phase=.135f;physical.seconds=7.4f;
    inv::Inventory packet{};packet.phase=inv::InventoryPhase::Holding;packet.bag={art,true};
    packet.track=Signed(physical,packet.bag,guest);
    const auto binding=guest?741u:914u;
    std::uint64_t ownerUs=1000000;
    const auto display=[&]{SignedDisplay(local,peer,binding,packet,guest,ownerUs);};
    display();Check(!swap.opens&&!pub::Visible(peer.prop),"signed request keeps an unproved loose prop hidden");
    const auto r=b::playRequest.load();Check(r.binding==binding&&r.bag.art==art,"signed owner look reaches the VM request");
    std::optional<PanelRig> panel;std::optional<JoelRig> joelRig;
    if(guest)panel.emplace(peerProp);else joelRig.emplace(peerProp);
    const auto& retailKeys=guest?ellieStand:joelStand;
    const auto pose=[&](const t::Point& point){if(panel)panel->Set(point);else joelRig->Set(point);};
    pose(retailKeys[0].point);
    b::PropLayer layer{};std::uint64_t lastClip{};unsigned plays{};
    const auto play=[&](std::uint64_t clip,float,float){lastClip=clip;layer.playing=clip;++plays;return true;};
    float nativePhase=patrol?0.f:.5f;
    const auto read=[&](b::LidSample& sample){
        sample.nativePhase=nativePhase;return b::Lid(r,sample,FixtureModelJoint);
    };
    const auto gate=[](b::evidence::Gate g){return b::evidence::gates[unsigned(g)].count.load();};
    const auto visibleBefore=gate(b::evidence::Gate::SwapVisible);
    const auto panelReads=gate(b::evidence::Gate::PanelRead),panelProofs=gate(b::evidence::Gate::PanelMoved);
    const auto now=GetTickCount64();const auto live=[]{return true;};
    const auto stationary=b::evidence::gates[static_cast<unsigned>(b::evidence::Gate::LidStationary)].count.load();
    ++native_join::shared.frames;b::ConfirmClip(layer,r,now-140,play,read,live);
    const auto delay=gate(b::evidence::Gate::ProbeDelay);
    ++native_join::shared.frames;b::ConfirmClip(layer,r,now-115,play,read,live);
    Check(gate(b::evidence::Gate::ProbeDelay)==delay+1&&plays==1,"a 25 ms wait is accounted without restarting stock");
    if(guest&&!patrol)nativePhase=.55f;
    ++native_join::shared.frames;b::ConfirmClip(layer,r,now-66,play,read,live);
    display();
    Check(!swap.opens&&!pub::Visible(peer.prop)&&plays==2&&b::evidence::gates[
          static_cast<unsigned>(b::evidence::Gate::LidStationary)].count==stationary+1,"stationary stock lid keeps the costume worn");
    Check(!b::VisibleOpenSwap(peer,Costume),"the still-worn stock model prevents a visible-open score");
    std::array<b::Ptr,2> job{0,peer.prop};
    for(unsigned i=1;i<std::size(ellieStand);++i){
        ++native_join::shared.frames;
        b::probe_skin::Published(Addr(job),[&](b::Ptr){pose(retailKeys[i].point);return b::Ptr{7};});
        nativePhase=retailKeys[i].phase;
        b::ConfirmClip(layer,r,now-66+retailKeys[i].ms,play,read,live);
        if(i+1<std::size(ellieStand))Check(!b::Proved(r,now),"the same 66 ms gate governs each retail curve");
    }
    display();display();
    const auto twin=guest?inv::Sid("crouch-craft-idle--backpack"):inv::Sid("abby-crouch-craft-idle--backpack");
    Check(plays==3&&lastClip==twin&&b::opened==opened+1&&b::measure::clipStarts==starts+1&&
          swap.opens==1&&peerProp.draw.control[0x48]==std::byte{3}&&peerBody.draw.control[0x48]==std::byte{2}&&
          pub::Visible(peer.prop)&&!pub::Visible(peer.actor),"one stock open swaps the visible models after measured travel");
    Check(gate(b::evidence::Gate::PanelRead)==panelReads+(guest?8:0)&&
          gate(b::evidence::Gate::PanelMoved)==panelProofs+(guest?1:0),"only the missing-lid Ellie rig used the retail top panel");
    Check(b::VisibleOpenSwap(peer,Costume)&&gate(b::evidence::Gate::SwapVisible)>visibleBefore,
          "the normal presenter credits the observed loose and worn masks to this opening");
    pub::Mask(peerBody.draw,true);
    Check(!b::VisibleOpenSwap(peer,Costume),"a second visible worn bag fails even after a stock clip start");
    pub::Mask(peerBody.draw,false);
    std::printf("Backpack open %s stockOpens=%u visibleLoose=1 bodyWorn=0 clipStarts=1 stationaryOpens=0\n",
        patrol?"Patrol-Ellie-to-Joel":guest?"Ellie-to-Joel":"Joel-to-Ellie",swap.opens);
    const auto proofCount=gate(b::evidence::Gate::RevealProof);
    const auto fallbackCount=gate(b::evidence::Gate::RevealFallback);
    const auto close=[&]{
        auto worn=packet;worn.phase=inv::InventoryPhase::Worn;worn.bag={art,false};worn.track={};
        SignedDisplay(local,peer,binding,worn,guest,ownerUs);
        Check(!pub::Visible(peer.prop)&&pub::Visible(peer.actor),"signed stow restores the worn bag");
    };
    close();ownerUs+=200000;
    const auto firstUs=ownerUs;
    display();display();pose(retailKeys[0].point);nativePhase=0;
    const auto stalledBefore=gate(b::evidence::Gate::LidStationary);
    const auto stall=[&](unsigned ms){
        if(!guest)return; // The reverse control withholds VM service entirely.
        ++native_join::shared.frames;
        const auto req=b::playRequest.load();
        b::ConfirmClip(layer,req,now+10+ms,play,read,live);
        Check(!b::Proved(req,now),"a continuously stationary hidden panel never publishes proof");
    };
    stall(0);ownerUs=firstUs+80000;display();stall(66);
    ownerUs=firstUs+159999;display();stall(132);
    Check(gate(b::evidence::Gate::LidStationary)==stalledBefore+(guest?2:0),"two measured static Ellie windows or zero serviced Joel windows");
    Check(!pub::Visible(peer.prop)&&pub::Visible(peer.actor)&&!b::playRequest.load().revealedWithoutProof,
          "signed Holding below the bound and repeated displays keep the worn bag");
    // Both missing evaluation and repeated static output must yield to the signed hold.
    ownerUs=firstUs+160000;
    if(patrol){
        const auto rolled=gate(b::evidence::Gate::SwapRolledBack);b::stockEnter=DuplicateEnter;
        b::stockLeave=PartialLeave;b::stockModelHide=HideLoose;display();
        Check(!pub::Visible(peer.prop)&&pub::Visible(peer.actor)&&gate(b::evidence::Gate::SwapRolledBack)==rolled+1&&
              gate(b::evidence::Gate::RevealFallback)==fallbackCount,"a double-bag stock result is stowed in the same presentation");
        b::stockEnter=pub::Enter;b::stockLeave=pub::Leave;b::stockModelHide=hide;ownerUs+=10000;display();
        Check(!pub::Visible(peer.prop)&&pub::Visible(peer.actor),"a rejected swap cannot thrash on the next packet");
        ownerUs=firstUs+260000;
    }
    if(!guest){
        // Successive serialized presentation callbacks can use different OS threads.
        std::thread nextPresenter(display);nextPresenter.join();
        Check(pub::Visible(peer.prop)&&!pub::Visible(peer.actor),"a new callback thread inherits the signed hold and swaps once");
    }else display();
    display();
    Check(pub::Visible(peer.prop)&&!pub::Visible(peer.actor)&&gate(b::evidence::Gate::RevealFallback)==fallbackCount+1&&
          gate(b::evidence::Gate::RevealProof)==proofCount,"one observed signed-Holding fallback with a hidden worn bag");
    auto fallback=b::playRequest.load();auto before=plays;
    Check(fallback.revealedWithoutProof,"the VM receives the same confirmed fallback route");
    b::ConfirmClip(layer,fallback,now+170,play,read,live);
    Check(plays==before||lastClip==twin,"visible fallback never restarts the diagnostic intro");
    Check(!b::Proved(fallback,now),"a fallback cannot manufacture a motion proof");
    close();
    std::printf("Backpack signed fallback %s fallbackReveals=1 duplicateVisible=0 deadlineUs=160000\n",
        patrol?"Patrol-Ellie-to-Joel":guest?"Ellie-to-Joel":"Joel-to-Ellie");
    b::ReleaseAuthority();b::presented={};b::stockEnter=enter;b::stockLeave=leave;b::stockModelHide=hide;pub::stock=nullptr;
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

inline void FlatIntro(){
    using namespace backpack_drawn_tests;
    ControllerImage image;Player actor(image.base,711,inv::Sid("backpack-abby"));
    const auto bag=actor.Bind(image.base);SkinJob prop(bag.prop,bag.art);JoelRig rig(prop);
    b::PlayRequest r{};r.bag=bag;r.binding=812;r.sample.clip=t::ClipId(inv::Sid("abby-crouch-craft-intro"));
    r.sample.seconds=47.f/30;r.sample.phase=.25f;r.sample.stage=t::Stage::Opening;
    b::PropLayer layer{};std::vector<float> anchors;
    const auto play=[&](auto id,float phase,float){layer.playing=id;anchors.push_back(phase);
        rig.Set(phase==.5f?joelCrouchHalf[0].point:joelCrouchQuarter[0].point);return true;};
    const auto read=[&](b::LidSample& s){return b::Lid(r,s,FixtureModelJoint);};
    ++native_join::shared.frames;Check(!b::DriveClip(layer,r,1000,play,read),"take the retail crouch baseline");
    rig.Set(joelCrouchHalf[4].point);++native_join::shared.frames;
    Check(!b::DriveClip(layer,r,1066,play,read)&&anchors==std::vector<float>{.5f,.25f},"flat half-phase retries at the signed opening phase");
    rig.Set(joelCrouchQuarter[4].point);++native_join::shared.frames;
    Check(b::DriveClip(layer,r,1132,play,read)&&layer.ready,"the independent quarter-phase curve supplies lid proof");
}
inline void SignedTiming(){
    b::Opening opening{};b::Binding bag{};bag.owner={1,41};bag.propHandle={2,43};bag.art=117;
    auto observe=[&](std::uint64_t t,bool holding=true){return opening.Observe(bag,17,89,holding,t);};
    Check(!observe(1000000)&&!observe(1159999)&&!observe(1159999)&&observe(1160000),"deadline uses advancing signed time only");
    Check(!observe(1170000,false)&&!observe(1180000)&&!observe(1500000),"a close or a source gap restarts the hold");
    Check(!observe(1490000)&&!observe(1649999),"a backward owner clock starts a fresh hold");
    ++bag.propHandle.generation;
    Check(!observe(1650000)&&!observe(1700000)&&!observe(0),"a rebound prop and a missing source cannot inherit a hold");
    Check(!opening.Observe(bag,17,89,true,2000000,71)&&!opening.Observe(bag,17,89,true,2160000,72),
          "a different source life starts a fresh hold");
}
inline void HiddenSkin(){
    using namespace backpack_drawn_tests;
    ControllerImage image;TestSeats seats(image.base);
    const auto art=inv::Sid("backpack-ellie");
    Player viewer(image.base,951,inv::Sid("backpack-abby")),actor(image.base,972,art);
    const auto local=viewer.Bind(image.base),peer=actor.Bind(image.base);
    seats.Set(local.owner,peer.owner);SkinJob skin(peer.prop,art),other(local.prop,local.art);
    const auto stock=b::stockSkinCopy;b::stockSkinCopy=SkinJob::Stock;
    b::drawing::watched[0]=0;b::drawing::watched[1]=0;
    const auto frame=++native_join::shared.frames;
    auto event=b::BagEvent(peer,77,1);event.outfit=inv::Sid("hidden-skin-control");
    const auto token=b::probe_skin::Begin(peer,b::MeshOf(peer),1,event);
    b::probe_skin::Sample(token,frame,.5f,0,nullptr);
    std::array<Ptr,2> job{0,peer.prop},foreign{0,local.prop};
    const auto publish=[](Ptr){SetLastError(59);return Ptr{31};};
    Check(b::probe_skin::Published(Addr(foreign),publish)==31&&b::probe_skin::Published(Addr(job),publish)==31&&
          b::probe_skin::Published(Addr(job),publish)==31&&GetLastError()==59,"duplicate and foreign pose jobs forward normally");
    const auto visible=b::measure::paletteReads[1].load();
    auto copy=[&](SkinJob& job,Point position){
        job.model=position;Put(Addr(job.ctx)+0xc8,0u);SkinJob::running=&job;
        const auto old=job.calls;
        Check(b::CopyDrawnSegment(job.ctx.data(),nullptr,job.src.data(),0,8)==73&&GetLastError()==423&&job.calls==old+1,
              "the observed hidden skin call forwards once with its stock return and last error");
    };
    copy(other,{4,2,1});copy(skin,{.4f,.3f,.2f});
    ++native_join::shared.frames;b::probe_skin::Sample(token,frame+1,.54f,.004f,nullptr);copy(skin,{.4f,.32f,.2f});
    const auto reads=b::probe_skin::End(token);
    Check(reads.firstFrame==frame&&reads.lastFrame==frame+1&&(reads.frames[0].flags&7)==7&&(reads.frames[1].flags&7)==5&&
          reads.matched==2&&reads.planned==2&&reads.completed==2&&
          std::abs(reads.first[1]-.3f)<.00001f&&std::abs(reads.last[1]-.32f)<.00001f&&
          b::measure::paletteReads[1]==visible,"completed hidden skin follows stock while visible draw counts stay zero");
    const auto old=b::probe_skin::Begin(peer,b::MeshOf(peer),1);
    Put(Addr(skin.ctx)+0xc8,0u);
    const auto plan=b::probe_skin::Before(Addr(skin.ctx),Addr(skin.src),0,8);
    const auto next=b::probe_skin::Begin(peer,b::MeshOf(peer),1);
    Put(Addr(skin.ctx)+0xc8,1u);b::probe_skin::After(plan,Addr(skin.ctx));
    Check(b::probe_skin::End(old).completed==0&&b::probe_skin::End(next).completed==0,
          "a previous probe completion cannot be credited to a later window");
    b::stockSkinCopy=stock;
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
    const auto priorFrame=native_join::shared.frames.load();
    Resources();Open(true);Open(true,true);Open(false);PanelControls();FlatIntro();SignedTiming();HiddenSkin();
    std::ostringstream outcomes;b::evidence::outfits.Write(outcomes);
    std::printf("Backpack outfit fixture %s\n",outcomes.str().c_str());
    std::puts("PASS r329 per-outfit backpack probes distinguish native phase, completed hidden skin and the visible stock swap");
    native_join::shared.frames=priorFrame;
    b::ready=ready;b::inventoryPeer=peer;b::negotiated=base;b::drawTrackPeer=track;
    std::puts("PASS r329 bounded signed Holding reveals both Ellie outfits and Joel with retail curves and per-frame probe evidence");
    std::puts("PASS r326 retail Ellie top-panel motion admits the private bag in all four stances and preserves Joel's lid proof");
    std::puts("PASS r319 both signed backpack directions swap visible stock models and retain named pending evidence");
}
}
