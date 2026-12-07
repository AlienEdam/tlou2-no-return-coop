// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/tw_player_native.hpp"
#include <filesystem>
#include <stdexcept>

namespace partner_collision_solver_tests {
namespace c=standalone::partner_collision;
namespace n=c::native;
namespace tw=standalone::tw_player_native;
namespace wire=standalone::tw_state;
namespace anim=standalone::animation;
namespace rescue=standalone::grapple_rescue;
namespace paired=standalone::tw_player_paired;
namespace mem=native_join::native;
using Ptr=std::uintptr_t;
using Point=n::Point;
using Route=n::Route;
using Why=c::Reason;
inline void Need(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
inline Ptr Addr(auto& item){return reinterpret_cast<Ptr>(std::data(item));}
inline void Put(Ptr where,const auto& value){std::memcpy(reinterpret_cast<void*>(where),&value,sizeof(value));}
inline void ImagePut(Ptr where,const auto& value){
    DWORD old{},unused{};auto* p=reinterpret_cast<void*>(where);
    Need(VirtualProtect(p,sizeof(value),PAGE_EXECUTE_WRITECOPY,&old)!=0,"fixture image page");
    Put(where,value);
    Need(VirtualProtect(p,sizeof(value),old,&unused)!=0,"restore fixture page protection");
}
struct Rig {
    alignas(16) std::array<std::byte,0x5500> actor{};
    alignas(16) std::array<std::byte,0x700> controller{};
    alignas(16) std::array<std::byte,0x20> shape{},slot{};
    alignas(16) std::array<std::byte,0x70> health{};
    mem::Handle handle{};
    c::Id look{};
    explicit Rig(unsigned gen,float width):handle{Addr(slot),gen,0},look(9000+gen){
        const auto a=Addr(actor),ctrl=Addr(controller),base=mem::game;
        Put(handle.slot+8,a);Put(a,base+standalone::tw_player_locator::PlayerVtable);Put(a+0x94,gen);
        Put(a+0xc0,look);Put(a+0x180,look);Put(a+0x50c0,ctrl);Put(a+0x3e70,1.f);
        Put(a+0x610,Addr(health));Put(Addr(health),base+standalone::tw_player_root_owner::HealthTable);
        Put(Addr(health)+0x40,50);Put(Addr(health)+0x4c,100);
        Put(ctrl,base+n::ControllerTable);Put(ctrl+0xb0,handle);Put(ctrl+0x6a0,width);
        Put(ctrl+0x6a8,Addr(shape));Put(Addr(shape),base+n::ShapeTable);Put(Addr(shape)+8,handle);
        Put(ctrl+0x5d0,Point{.18f,.43f,0,0});
    }
    Point Stand(float x,float y=0){
        standalone::tw_player_root_commit::Frame f{};
        f.parent.pose.v={0,0,0,1,0,0,0,1};
        f.local.v={x,y,0,1,0,0,0,1};
        Put(Addr(actor)+0x100,f);
        return {x+.18f,y+.43f,0,1};
    }
};
struct Action {
    alignas(16) std::array<std::byte,0x180> control{};
    alignas(16) std::array<std::byte,0x1120> action{};
    alignas(16) std::array<std::byte,0x200> first{},second{};
    std::array<Ptr,2> slot{};
    Action(Rig& performer,Rig& target){
        const auto a=Addr(performer.actor),instance=Addr(action);
        slot[1]=instance;Put(instance+0x94,84u);
        Put(Addr(control),mem::game+paired::ControllerTable);Put(Addr(control)+0x118,a);
        Put(Addr(control)+0x130,Addr(slot));Put(Addr(control)+0x138,84u);
        Put(a+0x3108,Addr(control));
        Put(Addr(first),mem::game+paired::PlayerRow);Put(Addr(first)+0x10,instance);
        Put(Addr(first)+0x40,performer.look);Put(Addr(first)+0xd0,performer.handle);
        Put(instance+0x10e8,Addr(first));
        Put(Addr(second),mem::game+paired::CharacterRow);Put(Addr(second)+0x10,instance);
        Put(Addr(second)+0x40,target.look);Put(Addr(second)+0x1c0,target.handle);
    }
    void Pair(bool yes){Put(Addr(action)+0x10f0,yes?Addr(second):Ptr{});}
};
struct WorldCall {Ptr controller{};const Point* origin{};Point seen{};bool wall{};unsigned calls{};};
inline WorldCall world;
inline Point* __fastcall Stock(Ptr controller,Point* result,const Point* origin,const Point* delta,
                               const void* filter,bool first,bool second){
    Need(controller==world.controller&&origin==world.origin&&filter==&world&&first&&!second,"world solver ABI");
    world.seen=*delta;*result=*delta;++world.calls;
    if(world.wall)(*result)[2]=std::min((*result)[2],.05f);
    return result;
}
inline void Seat(bool host){
    auto& channel=wire::frames;channel.Disconnect();
    Rig local(37,host?.40f:.28f),peer(79,host?.28f:.40f),infected(93,.45f);
    const auto body=Addr(local.actor),other=Addr(peer.actor),ctrl=Addr(local.controller);
    ImagePut(mem::game+0x41227b0,local.handle);ImagePut(mem::game+0x41227c0,peer.handle);
    const native_join::Place place{91,93,8};constexpr c::Id ticket=11,serial=19;
    anim::Binding binding{};binding.ticket=ticket;binding.place=place;binding.look=peer.look;
    binding.local=local.handle;binding.partner=peer.handle;
    const auto lease=std::make_shared<const anim::Lease>(binding);
    const auto session=std::make_shared<const tw::PublicSession>(tw::PublicSession{3,4,ticket,serial,host});
    anim::publishedBinding=lease;tw::publicSession=session;native_join::shared.actorAllowed=true;
    channel.Bind(ticket,place,peer.look);channel.collisionPeer=true;channel.collisionShapePeer=true;
    const c::Shape peerWidth=n::OwnerWidth(other,peer.handle);
    Need(peerWidth==(host?28:40)&&n::OwnerWidth(body,local.handle)==(host?40:28),"both retail physical radii");
    Put(other+0x50c0,Ptr{}); // A rendered partner with no active collision controller.
    const float sign=host?1.f:-1.f;
    auto origin=local.Stand(-sign*.705f);peer.Stand(0);
    world={ctrl,&origin};n::stockMove=Stock;n::inRoom=tw::CollisionRoom;
    unsigned sequence{};wire::Remote sample{};
    const auto publish=[&](c::Shape shape,c::Id age=0){
        const auto seq=++sequence;const auto now=GetTickCount64();
        wire::Frame frame;frame.ownerAlive=true;frame.lifeStartSeq=1;frame.locator.rotation={0,0,0,1};
        wire::Header h{wire::Kind::State,{place,peer.look,7},seq,2000000ull+seq*16000ull,false,shape};
        join_flow::Bytes32 key{};key[7]=23;const auto packet=wire::Wrap(h,host,key,wire::Encode(frame));
        wire::Span payload;wire::Header verified;
        Need(wire::Open(packet,!host,key,verified,payload)&&channel.Receive(verified,payload,ticket,now-age,double(now-age)),
             "authenticated owner measurement");
        Need(channel.PumpWith(ticket,place,peer.look,[](auto,auto,auto){},[](double t){return t;},&sample),"signed game-frame pump");
        tw::RefreshCollision(session,*lease,&sample,0.,false,false);
    };
    const auto move=[&](Route route,Point delta,Why expected){
        Point output{};const auto before=world.calls;const auto index=static_cast<unsigned>(route);
        const auto& counter=n::decisions[index][static_cast<unsigned>(expected)];const auto count=counter.load();
        Point start=origin;
        if(route==Route::PointToPoint||route==Route::NoGround){start[0]-=.18f;start[1]-=.43f;}
        world.origin=&start;
        Need(n::Moves[index](ctrl,&output,&start,&delta,&world,true,false)==&output&&world.calls==before+1,
             "stock runs once and returns its own result");
        if(counter.load()!=count+1)throw std::runtime_error(std::string(n::RouteNames[index])+" expected "+c::ReasonNames[static_cast<unsigned>(expected)]+" "+n::Status());
        Need(world.seen[1]==delta[1]&&world.seen[3]==delta[3],"vertical motion and SIMD lane survive");
        if(expected!=Why::Block)Need(world.seen==delta,"a skipped step must reach stock unchanged");
        return output;
    };
    publish(peerWidth);
    // Enter at 2.5 cm of clearance. The solver receives the completed motion in
    // metres, including a crouch-scurry or a root delta with no input velocity.
    struct Case{const char* name;Route route;float step;};
    const Case modes[]={{"walk",Route::Ground,.08f},{"sprint",Route::Ground,.32f},{"crouch",Route::Ground,.055f},
        {"prone crawl",Route::Move,.035f},{"solo dodge",Route::MeleeXZ,.75f},{"roll",Route::Slide,1.4f},
        {"animation point-to-point",Route::PointToPoint,2.f},{"animation no-ground",Route::NoGround,2.4f}};
    Action action(local,infected);
    for(const auto& mode:modes){
        const auto out=move(mode.route,{sign*mode.step,.01f,0,0},Why::Block);
        Need(std::abs(out[0]-sign*.025f)<.0002f,mode.name);
    }
    standalone::r97_players::dodgeBody=body;standalone::r97_players::dodgeUntil=GetTickCount64()+1000;
    move(Route::MeleeXZ,{sign,0,0,0},Why::Block);
    standalone::r97_players::dodgeUntil=0;standalone::r97_players::dodgeBody=0;
    origin=local.Stand(-sign*.68f);
    for(unsigned i=0;i<32;++i)
        Need(std::abs(move(Route::Ground,{sign*.1f,0,0,0},Why::Block)[0])<.0002f,"holding contact must not oscillate");
    move(Route::Ground,{-sign*.2f,0,0,0},Why::ClearPath);
    move(Route::Slide,{0,0,.2f,0},Why::ClearPath);
    move(Route::Ground,{0,.03f,0,0},Why::Stationary);
    world.wall=true;const auto slide=move(Route::Slide,{sign*.2f,0,.3f,0},Why::Block);world.wall=false;
    Need(std::abs(slide[0])<.0002f&&world.seen[2]==.3f&&slide[2]==.05f,"stock wall clips the remaining slide");
    origin=local.Stand(-sign*.68f,1.7f);move(Route::Ground,{sign,0,0,0},Why::OtherFloor);
    origin=local.Stand(-sign*.705f);origin[2]+=1.f;
    move(Route::PointToPoint,{sign,0,0,0},Why::Probe);origin[2]-=1.f;

    action.Pair(true);move(Route::MeleeXZ,{sign,0,0,0},Why::PairedAction); // Physical grab/finisher.
    action.Pair(false);Action observed(peer,infected);observed.Pair(true);
    move(Route::Ground,{sign,0,0,0},Why::PairedAction);observed.Pair(false);
    for(bool victim:{false,true}){
        rescue::Cast cast{};cast.actor[victim?1:0].handle=local.handle;cast.actor[victim?0:1].handle=peer.handle;
        auto& active=victim?rescue::nativeSync:rescue::observerSync;
        active=std::make_shared<const rescue::NativeSync>(rescue::NativeSync{standalone::enemies::scopeVersion.load(),GetTickCount64()+500,{},cast});
        move(Route::PointToPoint,{sign,0,0,0},Why::PairedAction);active.store({});
    }
    standalone::revive_tracks::Frame revive{};revive.actor=other;revive.generation=peer.handle.generation;
    revive.attempt=1;revive.stamp=GetTickCount64();revive.expires=revive.stamp+500;
    standalone::revive_tracks::drawing.Set({standalone::revive_tracks::Frame{},revive});
    move(Route::Ground,{sign,0,0,0},Why::Revive);standalone::revive_tracks::drawing.Release(GetTickCount64(),false);
    tw::RefreshCollision(session,*lease,&sample,0.,true,false);
    move(Route::Move,{sign,0,0,0},Why::Revive); // Approach a downed player before either track.
    publish(c::Paired);move(Route::Ground,{sign,0,0,0},Why::PairedAction);
    publish(c::Reviving);move(Route::Ground,{sign,0,0,0},Why::Revive);
    publish(peerWidth);move(Route::Ground,{sign,0,0,0},Why::Block);
    n::Clear(Why::NoSample);publish(peerWidth,600);move(Route::Ground,{sign,0,0,0},Why::Stale);
    publish(c::Legacy);move(Route::Ground,{sign,0,0,0},Why::PeerShape);
    Put(other+0x50c0,Addr(peer.controller));move(Route::Ground,{sign,0,0,0},Why::Block);
    channel.Disconnect();n::Clear(Why::NoSession);anim::publishedBinding.store({});tw::publicSession.store({});
}
inline void Run(const std::filesystem::path& file){
    const auto f=CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    Need(f!=INVALID_HANDLE_VALUE,"open fixture image");
    const auto mapping=CreateFileMappingW(f,nullptr,PAGE_READONLY|SEC_IMAGE,0,0,nullptr);CloseHandle(f);
    Need(mapping!=nullptr,"map fixture image");auto* view=MapViewOfFile(mapping,FILE_MAP_READ,0,0,0);CloseHandle(mapping);
    Need(view!=nullptr,"view fixture image");const auto base=reinterpret_cast<Ptr>(view);
    Need(n::Verify(base),"retail solver callers and controller bindings");
    ImagePut(base+n::ShapeTable+0x40,base+n::ShapeRadius);
    ImagePut(base+standalone::tw_player_locator::PlayerVtable+0xb30,base+0xda7960);
    mem::game=base;Seat(true);Seat(false);mem::game=0;UnmapViewOfFile(view);
    std::puts("PASS r298 physical host and guest block all six world-solver routes across ordinary gaits, solo dodges, rolls and animation motion");
    std::puts("PASS r298 stock wall slide, steady contact, signed owner width without replica physics, stale samples and paired-action exemptions");
}
}
