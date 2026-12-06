#pragma once
#include "../src/lib/join-run/control.hpp"
#include "../src/partner_flashlight_native.hpp"
#include <stdexcept>
#include <cstdio>

namespace r261_flashlight_tests {
namespace light=standalone::partner_flashlight;
using namespace native_join;
using light::Id;
using light::State;
using light::Handle;
inline void Check(bool v,const char* reason){if(!v)throw std::runtime_error(reason);}
inline Presence BodyFor(Id n,bool encounter=false){
    Presence p;p.look=n;p.rules=81;p.boardKnown=true;p.board[0]=27;p.character=1;
    p.bodyReady=true;p.body.v={0,2,4,1,0,0,0,1};p.scene=encounter?Scene::Encounter:Scene::Hub;
    p.place={20,41,encounter?3u:0u};p.fxIncarnation=n+10;return p;
}
constexpr State Off{true,false,{}},Forward{true,true,{0,0,32767}},Side{true,true,{32767,0,0}};
struct Peer {
    Control control;
    Presence me;
    ControlMessage parsed;
    explicit Peer(bool guest,bool encounter=false):me(BodyFor(guest?11:22,encounter)){
        join_flow::Bytes32 key{};key[0]=64;control.Start(key,guest);
    }
    struct Packet {join_flow::Datagram anchor,page;};
    Packet Make(State state,Id now){
        me.flashlight=state;me.flashlightAt=now;
        return {control.Encode(ControlKind::State,me,now),control.EncodeFlashlight(me,now)};
    }
    void Receive(const Packet& packet,Id now,bool pageFirst=false){
        if(pageFirst)Check(control.ReceiveFlashlight(packet.page,now),"ordered early flashlight page");
        Check(control.Receive(packet.anchor,now,parsed),"signed heartbeat");
        if(!pageFirst&&!packet.page.empty())Check(control.ReceiveFlashlight(packet.page,now),"signed flashlight page");
    }
};
struct Surface {
    Handle viewer{1,1,0},peer{2,1,0},created{},attached{};
    bool viewerLamp{},lit{},pooled=true;
    unsigned spawns{},writes{},points{},removes{};
    light::Aim direction{};
    bool Partner(Handle actor)const{return actor==peer&&actor!=viewer;}
    Handle Spawn(Handle actor){
        Check(Partner(actor),"spawn only on partner");attached=actor;created={99,++spawns,0};lit=false;return created;
    }
    int ReadState(Handle h)const{return pooled&&h==created?static_cast<int>(lit):-1;}
    void Switch(Handle h,bool on){Check(h==created&&h!=viewer,"native light owns switch");lit=on;++writes;}
    void Point(Handle h,light::Aim aim){Check(h==created,"aim applied to owned lamp");direction=aim;++points;}
    void Retire(Handle h){Check(h==created,"only retire owned attachment");created={};lit=false;++removes;}
};
inline void Duplex(bool encounter){
    Peer host(false,encounter),guest(true,encounter);
    Surface atHost,atGuest;
    light::Display<Handle> hostView,guestView;
    const auto tick=[&](Id now){
        const auto apply=[now](Peer& side,auto& display,Surface& adapter){
            const auto& p=side.control.Peer();
            display.Update(adapter,adapter.peer,8,p.fxIncarnation,now<p.flashlightUntil?p.flashlight:State{},now);
        };
        apply(host,hostView,atHost);apply(guest,guestView,atGuest);
    };
    // Already on before the second player joins. The other player's light stays off.
    atHost.viewerLamp=true;
    auto a=host.Make(Forward,1000),b=guest.Make(Off,1000);
    Check(a.anchor.size()==PresenceWireSize&&a.page.size()==56,"old heartbeat shape and small sidecar");
    guest.Receive(a,1010,true);host.Receive(b,1010);tick(1010);
    Check(atGuest.lit&&atGuest.direction==Forward.aim&&!atGuest.viewerLamp&&!atHost.lit&&atHost.viewerLamp,"host to guest, independent of viewer");
    auto stable=host.Make(Forward,1050);
    Check(stable.page.empty(),"steady light does not resend at render rate");
    guest.Receive(stable,1060);tick(1060);Check(atGuest.spawns==1&&atGuest.writes==1,"steady on is idempotent");
    // Simultaneous toggles, drop the first host-off packet. Retry is the absolute state.
    a=host.Make(Off,1100);b=guest.Make(Side,1100);atHost.viewerLamp=false;atGuest.viewerLamp=true;
    Check(!a.page.empty()&&!b.page.empty(),"both toggle independently");
    Check(guest.control.Receive(a.anchor,1110,guest.parsed),"drop host-off companion only");
    host.Receive(b,1110,true);tick(1110);
    Check(atHost.lit&&atHost.direction==Side.aim&&atGuest.lit,"guest to host while off packet is lost");
    guest.Receive(host.Make(Off,1500),1510);tick(1510);
    Check(!atGuest.lit&&atGuest.viewerLamp&&atHost.lit&&!atHost.viewerLamp,"loss recovery affects only partner");
    host.Receive(guest.Make(Forward,1550),1560);tick(1560);
    Check(atHost.direction==Forward.aim&&atHost.writes==1,"aim update does not repeat switch");
    Check(!guest.control.ReceiveFlashlight(a.page,1600),"delayed old on/off cannot rewind");
    // A reused actor slot gets a new generation while the owner keeps their light on.
    ++atHost.peer.generation;tick(1660);
    Check(atHost.spawns==2&&atHost.removes==1&&atHost.lit&&atHost.attached==atHost.peer,"new actor generation reattaches");
    tick(3500);Check(!atHost.lit&&!atGuest.lit&&atHost.removes==2&&atGuest.removes==1,"expired state retires visual");
}
inline void Protocol(){
    Peer host(false),guest(true),sameRole(false);
    const auto a=host.Make(Forward,2000);
    Check(!sameRole.control.ReceiveFlashlight(a.page,2001),"role reflection");
    auto edited=a.page;edited[6]=0;
    Check(!guest.control.ReceiveFlashlight(edited,2001),"unauthenticated state rejected");
    guest.Receive(a,2002);
    auto next=host.Make(Side,2150);
    host.me.fxIncarnation+=1;
    auto newBody=host.Make(Off,2200);
    guest.Receive(newBody,2210);
    Check(!guest.control.ReceiveFlashlight(next.page,2211)&&guest.control.Peer().flashlight==Off,"old life ignored");
    host.me.place.sub+=1;
    const auto otherRoom=host.Make(Forward,2400);
    Check(guest.control.Receive(otherRoom.anchor,2410,guest.parsed)&&!guest.control.Peer().flashlight.known,"room invalidates old state");
    Check(guest.control.ReceiveFlashlight(otherRoom.page,2412)&&guest.control.Peer().flashlight==Forward,"new room bound to fresh anchor");
    host.me.look+=1;
    const auto newLook=host.Make(State{},2450);
    Check(newLook.page.empty()&&guest.control.Receive(newLook.anchor,2460,guest.parsed)&&
          !guest.control.Peer().flashlight.known,"absent capability or unavailable sample stays unknown");
    join_flow::Bytes32 newKey{};newKey[0]=98;guest.control.Start(newKey,true);
    Check(!guest.control.ReceiveFlashlight(otherRoom.page,2470)&&!guest.control.Peer().flashlight.known,"retired session ignored");
    Check(!light::State{true,false,{32767,0,0}}.Sane()&&!light::State{true,true,{2,3,5}}.Sane(),"malformed direction");
    const auto q=light::CameraAim({0,0.70710677f,0,0.70710677f});
    Check(q[0]>=32766&&std::abs(q[1])<=1&&std::abs(q[2])<=1,"owner reticle yaw projects to signed aim");
    Check(light::CameraAim({0,0,0,0})==light::Aim{},"no fabricated aim");
    Surface surface;light::Display<Handle> view;surface.pooled=false;
    view.Update(surface,surface.viewer,9,5,Forward,1000);
    Check(!surface.spawns,"local body cannot become replica target");
    view.Update(surface,surface.peer,9,5,Forward,1500);
    view.Update(surface,surface.peer,9,5,Forward,1800);
    Check(surface.spawns==1&&!surface.writes,"wait for asynchronous pool ownership");
    view.Update(surface,surface.peer,9,5,Forward,3600);
    view.Update(surface,surface.peer,9,5,Forward,3700);
    Check(surface.spawns==1&&surface.removes==1,"unpooled attachment retires with a retry delay");
    surface.pooled=true;view.Update(surface,surface.peer,9,5,Forward,5200);
    Check(surface.spawns==2&&surface.lit,"late native assets recover");
    view.Reset(surface);Check(!surface.lit,"session cleanup");
}
struct ProcessFixture {
    std::array<std::uint8_t,0x1b0> bytes{};
    std::array<std::uintptr_t,2> slot{};
    Handle h{};
    explicit ProcessFixture(std::uint32_t generation){
        slot[1]=reinterpret_cast<std::uintptr_t>(bytes.data());
        h={reinterpret_cast<std::uintptr_t>(slot.data()),generation,0};
        std::memcpy(bytes.data()+0x94,&generation,4);
    }
};
inline void PoolFixture(){
    // Real native adapter against a synthetic pool/seat table with sparse committed
    // pages. No game executable, renderer, or injected process is used by this test.
    struct Mapping {
        std::uintptr_t base{},saved=light::mem::game;
        Mapping(){base=reinterpret_cast<std::uintptr_t>(VirtualAlloc(nullptr,0x4124000,MEM_RESERVE,PAGE_NOACCESS));}
        ~Mapping(){light::mem::game=saved;if(base)VirtualFree(reinterpret_cast<void*>(base),0,MEM_RELEASE);}
        void Commit(std::uintptr_t offset,std::size_t n){
            Check(base&&VirtualAlloc(reinterpret_cast<void*>(base+offset),n,MEM_COMMIT,PAGE_READWRITE),"fixture page");
        }
    } image;
    image.Commit(light::Pool&~std::uintptr_t{0xfff},0x3000);
    image.Commit(light::PlayerLamp&~std::uintptr_t{0xfff},0x1000);
    image.Commit(0x4122000,0x1000);
    light::mem::game=image.base;
    ProcessFixture local(5),partner(7),stock(8),remote(11),stockLight(12),remoteLight(13);
    const auto set=[&](std::uintptr_t at,const auto& value){std::memcpy(reinterpret_cast<void*>(at),&value,sizeof(value));};
    set(image.base+0x41227b0,local.h);set(image.base+0x41227c0,partner.h);set(image.base+light::PlayerLamp,stock.h);
    set(stockLight.slot[1]+0x190,stock.h);set(remoteLight.slot[1]+0x190,remote.h);
    set(image.base+light::Pool,stockLight.h);set(image.base+light::Pool+0x10,std::uint8_t{2});
    set(image.base+light::Pool+0xd0,remoteLight.h);set(image.base+light::Pool+0xe0,std::uint8_t{0});
    light::Native native;
    Check(native.Partner(partner.h)&&!native.Partner(local.h)&&!native.Private(stock.h)&&!native.Private(local.h),"observer's real local actor and singleton are excluded");
    Check(native.Private(remote.h)==remote.slot[1]&&native.ReadState(remote.h)==0,"partner off with unrelated pool light on");
    set(image.base+light::Pool+0xe0,std::uint8_t{2});
    Check(native.ReadState(remote.h)==1&&light::Find(remote.h).light==remoteLight.h,"partner native pool bit readback");
    auto outdated=remote.h;++outdated.generation;
    Check(native.ReadState(outdated)==-1&&light::Find(outdated).on==-1,"compaction handle generation enforced");
    light::Attachment attach(partner.h);Handle attachOwner{};Id socket{},model{};
    std::memcpy(&attachOwner,attach.bytes.data()+0x40,sizeof(attachOwner));std::memcpy(&model,attach.bytes.data()+0x50,8);
    std::memcpy(&socket,attach.bytes.data()+0x70,8);
    Check(attachOwner==partner.h&&socket==light::FlashlightAttach&&model==light::Military,"real spawn settings attach the military lamp to partner's strap");
}
inline void Run(){
    Duplex(false);Duplex(true);Protocol();PoolFixture();
    std::puts("PASS r261 flashlight toggles and aim travel both ways with independent owners, loss recovery, late join and session cleanup");
    std::puts("PASS r261 native flashlight strap settings and pool readback isolate the partner generation from the viewer's lamp");
}
}
