#pragma once
#include "flashlight.hpp"
#include "flashlight_projection.hpp"

namespace r264_flashlight_tests {
namespace light=standalone::partner_flashlight;
using namespace r263_flashlight_tests;
using r261_flashlight_tests::Peer;
using P3=std::array<float,3>;
struct Snapshot {
    std::array<std::uint8_t,light::ProjectorCount*light::ProjectorStride> bytes{};
    Ptr At(unsigned i)const{return reinterpret_cast<Ptr>(bytes.data())+i*light::ProjectorStride;}
    explicit Snapshot(Ptr bank){std::memcpy(bytes.data(),reinterpret_cast<void*>(bank),bytes.size());}
};
inline native_join::Body Pose(P3 point,light::Axis q={0,0,0,1}){
    return {{point[0],point[1],point[2],1,q[0],q[1],q[2],q[3]}};
}
inline bool Close(P3 a,P3 b,float threshold=.002f){for(unsigned i=0;i<3;++i)if(std::abs(a[i]-b[i])>threshold)return false;return true;}
inline P3 XYZ(const native_join::Body& b){return {b.v[0],b.v[1],b.v[2]};}
inline void Row(Ptr address,Process& job,Process& container,unsigned index,bool on,P3 point,P3 direction){
    Set(address+0x50,job.handle);Set(address+0x60,static_cast<std::uint8_t>(on?3:1));
    Set(address,Axis{point[0],point[1],point[2],1});Set(address+0x10,Axis{direction[0],direction[1],direction[2],0});
    Set(job.p+0x190,container.handle);Set(job.p+0x1a0,index);
}
inline unsigned FirstHit(P3 origin,P3 dir){
    // Ray from the translated fixture room with ceiling y=4, floor y=0, east wall x=+3.
    float t=1e6f;unsigned hit{};
    const auto test=[&](unsigned face,float value){if(value>=0.f&&value<t){t=value;hit=face;}};
    if(dir[1]>.001f)test(1,(4.f-origin[1])/dir[1]);
    if(dir[1]<-.001f)test(2,(0.f-origin[1])/dir[1]);
    if(dir[0]>.001f)test(3,(3.f-origin[0])/dir[0]);
    return hit;
}
inline void Duplex(bool guest,bool localOn,bool ceiling){
    constexpr P3 east{1,0,0},north{0,0,1};
    const float yaw=guest?-1.03f:.72f;
    const P3 beam{.34202015f*std::sin(yaw),ceiling?.93969262f:-.93969262f,.34202015f*std::cos(yaw)};
    const auto beforeReady=light::projectionReady.load();light::projectionReady=true;
    Image image;Process physical(1),partner(2),stock(3),owned(4),stockJob(5),job(6),npc(7),npcJob(8);
    const auto bank=image.base+light::Pool-0x50,row=bank+light::ProjectorStride;
    Set(image.base+0x41227b0,physical.handle);Set(image.base+0x41227c0,partner.handle);Set(image.base+light::PlayerLamp,stock.handle);
    light::ScopeProjection(physical.handle,{11,12,0});
    const auto senderRoot=Pose({150.f,10.f,-25.f});
    const auto physicalSource=light::PlacedOrigin(senderRoot,{true,{.2f,1.65f,.32f}});
    Row(bank,stockJob,stock,0,true,physicalSource.world,beam);
    Set(bank+0xb0,Axis{1,0,0,0});Set(bank+0x60,std::uint8_t{0x23});
    Require(light::DrawnOwnerAim(physical.handle)==light::Aim{32767,0,0},"r263 could publish a pending direction before this scene renders");
    Snapshot submission(bank);light::RenderSnapshot(submission.bytes.data(),reinterpret_cast<void*>(bank),submission.bytes.size(),1000);
    auto source=light::SubmittedOwnerLight(physical.handle,1002);
    Require(source.source==physicalSource&&source.aim!=light::Aim{}&&light::SubmittedOwnerLight(partner.handle,1002)==light::State{},"only the physical owner's submitted ray can be signed");
    Require(!light::SubmittedOwnerLight(physical.handle,1200).known,"old render snapshot expires");
    light::ScopeProjection(physical.handle,{11,13,0});Require(!light::SubmittedOwnerLight(physical.handle,1003).known,"same physical actor entering a new room cannot reuse the prior camera sample");
    Peer sender(guest),receiver(!guest),legacy(!guest),early(!guest),badRole(guest);
    sender.me.body=senderRoot;
    const auto exchange=sender.Make(source,1020);
    const auto rich=sender.control.EncodeFlashlightOrigin(sender.me,1020);
    Require(exchange.page.size()==56&&rich.size()==62,"old sender packet is bit-compatible and the new relative-origin page is optional");
    Require(!badRole.control.ReceiveFlashlight(rich,1021),"opposite physical seat only");
    auto edited=rich;edited[24]^=1;Require(!receiver.control.ReceiveFlashlight(edited,1021),"reject altered source");
    receiver.Receive(exchange,1021);Require(receiver.control.ReceiveFlashlight(rich,1022),"origin can refine a committed matching direction");
    Require(!receiver.control.ReceiveFlashlight(exchange.page,1023)&&!receiver.control.ReceiveFlashlight(rich,1023),"duplicate pages cannot replace or extend the ray");
    Require(early.control.ReceiveFlashlight(rich,1021)&&!early.control.ReceiveFlashlight(exchange.page,1022)&&
            early.control.Receive(exchange.anchor,1023,early.parsed)&&early.control.Peer().flashlight.source.known,"rich data can arrive before both anchor and legacy page");
    legacy.Receive(exchange,1021);Require(!legacy.control.Peer().flashlight.source.known&&legacy.control.Peer().flashlight.aim==source.aim,"older recipient still receives the same full direction");
    auto wrong=sender.me;wrong.flashlight.source.world[1]+=100.f;Require(sender.control.EncodeFlashlightOrigin(wrong,1020).empty(),"remote coordinates cannot be substituted into an existing signed sample");
    auto& control=receiver.control;const auto& p=control.Peer();
    Require(p.flashlight.source.known&&Close(p.flashlight.source.world,physicalSource.world),"owner world ray reconstructed from signed actor-local millimetres");
    // The observer's scene is translated. The displayed owner is rotated 90 degrees in its own rotated parent.
    // The viewer looks north; its aim is never an input to the peer cone.
    Set(partner.p+0x110,Pose({.5f,0,-.5f},{0,.70710678f,0,.70710678f}));
    Set(partner.p+0x130,Pose({-.5f,0,-.5f}));native_join::Body displayRoot{};
    Require(light::DisplayedRoot(partner.handle,displayRoot)&&Close(XYZ(displayRoot),{0,0,0}),"actual cached parent composes the displayed world root");
    Row(bank,stockJob,stock,0,localOn,{-1,1.8f,.5f},north);
    Row(row,job,owned,1,true,{0.f,1.4f,0.f},east);Row(row+light::ProjectorStride,npcJob,npc,2,true,{-2,1,1},north);
    const auto localOffset=light::RelativeOrigin(p.body,p.flashlight.source);
    light::frameRequest.Update(partner.handle,8,p.fxIncarnation,p.flashlight,p.flashlightUntil,localOffset);
    light::frameRequest.Bound(partner.handle,owned.handle);
    auto af=light::ForFrame(job.p,1025,[](Handle){});Require(static_cast<bool>(af),"native private row recognized before projector copy");
    Snapshot copy(bank);const auto original=copy.bytes;
    Require(FirstHit({0,1.4f,0},east)==3,"stock strap fallback puts the spot on the wall");
    light::RenderSnapshot(copy.bytes.data(),reinterpret_cast<void*>(bank),copy.bytes.size(),1026);
    P3 actual{},axis{};light::mem::Read(copy.At(1),actual);light::mem::Read(copy.At(1)+0x10,axis);
    const auto expected=light::PlacedOrigin(displayRoot,{true,{.2f,1.65f,.32f}});
    Require(Close(actual,expected.world)&&Close(axis,beam)&&FirstHit(actual,axis)==(ceiling?1u:2u),"observer draws the physical owner's ceiling or floor ray from the displayed body");
    for(std::size_t i=0;i<original.size();++i){const auto rel=i-light::ProjectorStride;const bool spatial=(rel<12)||(rel>=0x10&&rel<0x1c);
        Require(spatial||original[i]==copy.bytes[i],"the physical view, NPCs, unused rows, W lanes and cone settings are byte-identical");}
    Require(std::memcmp(original.data(),reinterpret_cast<void*>(bank),original.size())==0,"renderer-side correction cannot change the gameplay lighting pool");
    const auto untouched=[&](Id now){Snapshot checked(bank);const auto old=checked.bytes;light::RenderSnapshot(checked.bytes.data(),reinterpret_cast<void*>(bank),checked.bytes.size(),now);return checked.bytes==old;};
    Require(untouched(p.flashlightUntil),"expired network state cannot write a later view");
    Set(row+0x60,std::uint8_t{2});Require(untouched(1028),"on but unregistered is not a projected row");
    Set(row+0x60,std::uint8_t{11});Require(untouched(1029),"alternate particle mode stays stock");Set(row+0x60,std::uint8_t{3});
    Set(image.base+0x41227c0,physical.handle);Require(untouched(1030),"changing the observer's partner seat invalidates the old row");Set(image.base+0x41227c0,partner.handle);
    Set(row+0x50,stockJob.handle);Require(untouched(1031),"copied row with a different current process is never changed");Set(row+0x50,job.handle);
    // A legacy sender's direction can still drive a modern observer without manufacturing an origin for it.
    light::frameRequest.Update(partner.handle,8,p.fxIncarnation,legacy.control.Peer().flashlight,p.flashlightUntil);
    Snapshot oldPeer(bank);light::RenderSnapshot(oldPeer.bytes.data(),reinterpret_cast<void*>(bank),oldPeer.bytes.size(),1040);
    light::mem::Read(oldPeer.At(1),actual);light::mem::Read(oldPeer.At(1)+0x10,axis);
    Require(Close(actual,{0,1.4f,0})&&Close(axis,beam),"old sender keeps its actual observer-mounted origin and signed world direction");
    light::frameRequest.Clear();light::projectionReady=beforeReady;
}
inline void ComposedPosition(){
    Image image;Process viewer(1),partner(2),own(3),owned(4),job(5);
    const auto bank=image.base+light::Pool-0x50,row=bank+light::ProjectorStride;
    Set(image.base+0x41227b0,viewer.handle);Set(image.base+0x41227c0,partner.handle);Set(image.base+light::PlayerLamp,own.handle);
    Row(row,job,owned,1,true,{0,1,0},{1,0,0});
    light::frameRequest.Update(partner.handle,8,33,{true,true,{0,32767,0}},6000);light::frameRequest.Bound(partner.handle,owned.handle);
    unsigned oldWrites{},newWrites{};
    // These two complete raw locators were saved by the retail root reader on PC1 and PC2 in the failed r263 run.
    const native_join::Body cases[]{ {{-396.192566f,14.701969f,-171.348999f,810.265991f,0,.195007f,0,-.980802f}},
        {{-393.698669f,14.702706f,-168.310287f,97.680969f,0,-.96654f,0,.256517f}}, {{0,1,0,2,0,0,0,1}} };
    for(const auto& pose:cases){
        if(native_join::ValidBody(pose))++oldWrites;
        light::ProcessFrame(job.p,2000,[&](const light::FrameInput& f){++newWrites;Require(Close({f.source[0],f.source[1],f.source[2]}, {pose.v[0],pose.v[1]+.15f,pose.v[2]}),"normalize only W, preserve authored XYZ");return true;},
            [&](Ptr,auto& resolved){resolved(owned.p+0x100,pose);},[](Handle){});
    }
    Require(!oldWrites&&newWrites==3,"all observed parented XYZ poses survive the homogeneous translation lane");
    native_join::Body broken=cases[0];broken.v[0]=std::numeric_limits<float>::quiet_NaN();
    light::ProcessFrame(job.p,2010,[&](const auto&){++newWrites;return true;},[&](Ptr,auto& resolved){resolved(owned.p+0x100,broken);},[](Handle){});
    Require(newWrites==3,"invalid spatial component still rejected");
}
inline void Run(){
    ComposedPosition();
    for(bool guest:{false,true})for(bool localOn:{false,true})for(bool ceiling:{false,true})Duplex(guest,localOn,ceiling);
    std::puts("PASS r264 parented flashlights submit the authenticated owner ceiling and floor rays in both roles with independent viewer lights");
}
}
