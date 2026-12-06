// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <winsock2.h>
#include "../src/tw_player_state.hpp"
#include "../src/partner_backpack.hpp"
#include "../src/third_party/twelve_weeks_anim/anim-internal.hpp"
#include "../src/partner_head_native.hpp"
#include "../src/partner_hideout_native.hpp"
#include <cstdio>
#include <stdexcept>

namespace r263_body_bag_tests {
using namespace standalone;
namespace h=partner_hideout;
namespace bag=partner_backpack;
using Ptr=std::uintptr_t;
template<class T> void Put(Ptr at,const T& value){std::memcpy(reinterpret_cast<void*>(at),&value,sizeof(value));}
inline void Check(bool test,const char* description){if(!test)throw std::runtime_error(description);}
struct Rig {
    std::array<std::uint8_t,0x400> actor{},fg{},art{},hier{};
    std::array<std::array<std::uint64_t,2>,48> names{};
    std::array<std::array<float,12>,48> rows{};
    Ptr Actor()const{return reinterpret_cast<Ptr>(actor.data());}
    Rig(unsigned id,unsigned generation,unsigned start,std::uint64_t look){
        const auto a=Actor(),f=reinterpret_cast<Ptr>(fg.data()),r=reinterpret_cast<Ptr>(art.data()),t=reinterpret_cast<Ptr>(hier.data());
        Put(a+0x94,generation);Put(a+0x180,look);Put(a+0x1c0,f);
        Put(f+0x28,r);Put(f+0xe0,reinterpret_cast<Ptr>(rows.data()));Put(f+0xd8,t);
        Put(r+0x34,id);Put(r+0x44,static_cast<unsigned>(names.size()));Put(r+0x50,t);Put(r+0x68,reinterpret_cast<Ptr>(names.data()));
        Put(t+4,id==3262582432u?2618103000u:532837007u);Put(t+0x10,static_cast<std::uint16_t>(names.size()));
        const std::array head{h::Sid("spinea"),h::Sid("spineb"),h::Sid("spinec"),h::Sid("spined"),h::Sid("neck"),h::Sid("heada"),h::Sid("headb")};
        for(unsigned i=0;i<head.size();++i)names[i+1][0]=head[i];
        for(unsigned i=0;i<h::Bones.size();++i)names[start+i][0]=h::Bones[i];
        for(auto& row:rows){row[0]=row[1]=row[2]=row[3]=1;row[7]=1;}
    }
};
inline h::Q Raised(float theta){return {0.f,0.f,std::sin(theta/2.f),std::cos(theta/2.f)};}
inline void Body(unsigned id,unsigned sourceRow,unsigned destRow,std::uint64_t look){
    Rig source(id,55,sourceRow,look),target(id,99,destRow,look);const auto modelOther=target.rows;
    const auto shoulder=Raised(1.53f),elbow=Raised(-1.17f);
    std::copy(shoulder.begin(),shoulder.end(),source.rows[sourceRow+3].begin()+4);
    std::copy(elbow.begin(),elbow.end(),source.rows[sourceRow+5].begin()+4);
    source.rows[sourceRow][9]=.43f;
    const auto pose=h::Capture(source.Actor());Check(h::Valid(pose),"read actual named completed role and pelvis");
    Check(h::Apply(target.Actor(),pose,[]{return true;}),"apply body on the matching target rig");
    Check(target.rows[destRow+3][6]==shoulder[2]&&target.rows[destRow+5][6]==elbow[2]&&target.rows[destRow][9]==.43f,
          "head-scratch elbow and shoulder + pelvis reproduced");
    Check(target.rows[6]==modelOther[6]&&target.rows[42]==modelOther[42],"head, facial and unrelated rows retain their owner");
    auto wrong=pose;++wrong.hierarchy;
    Check(!h::Apply(target.Actor(),wrong,[]{return true;})&&!h::Apply(target.Actor(),pose,[]{return false;}),"other rig or relinquished action cannot write");
}
struct Player {
    std::vector<std::byte> actor=std::vector<std::byte>(0x3200),controller=std::vector<std::byte>(0x240),
                           prop=std::vector<std::byte>(0x650);
    std::array<Ptr,2> actorSlot{},propSlot{};
    bag::Handle owner{},item{};
    Player(Ptr base,unsigned gen,std::uint64_t art){
        const auto a=reinterpret_cast<Ptr>(actor.data()),c=reinterpret_cast<Ptr>(controller.data()),p=reinterpret_cast<Ptr>(prop.data());
        actorSlot[1]=a;propSlot[1]=p;owner={reinterpret_cast<Ptr>(actorSlot.data()),gen};item={reinterpret_cast<Ptr>(propSlot.data()),gen+1};
        Put(a+0x80,owner.slot);Put(a+0x94,gen);Put(a+0x2f58,c);Put(c,base+0x2c99d98);Put(c+0x118,a);Put(c+0x198,item);
        Put(p,base+0x2da2f90);Put(p+0x80,item.slot);Put(p+0x94,item.generation);Put(p+0x600,owner);Put(p+0x180,art);
    }
    bag::Binding Bind(Ptr base)const{
        return bag::Inspect(base,owner,[](Ptr ptr,auto& value){return native_join::native::Read(ptr,value);},
                           [](bag::Handle handle){return native_join::native::Resolve(handle);});
    }
};
inline void Run(){
    constexpr auto joel=h::Sid("joel-local-test-look"),ellie=h::Sid("ellie-local-test-look");
    constexpr auto jbag=h::Sid("joel-local-test-bag"),ebag=h::Sid("ellie-local-test-bag");
    Body(3262582432u,10,19,joel);Body(2583792150u,18,9,ellie);
    h::Still gate;tw_state::Flags flags{};const tw_movement::V3 origin{};
    Check(!gate.Sample(1,1,origin,true,0)&&gate.Sample(1,150,origin,true,0),"stationary owner qualifies");
    Check(!gate.Sample(1,151,{.001f,0,0},true,0),"release on first walking millimetre");
    Check(gate.Sample(1,300,{.001f,0,0},true,0)&&!gate.Sample(1,301,{.001f,0,0},true,3),"a new draw relinquishes the idle");
    for(unsigned action=0;action<10;++action){flags[action]=1;Check(!h::IdleAction(flags),"aim, crouch, prone, combat and inventory relinquish limbs");flags[action]=0;}
    Check(!gate.Sample(1,442,origin,false,3)&&!gate.Sample(2,600,origin,true,3),"exclusive revive/renegotiation relinquishes limbs");
    constexpr Ptr base=0x140000000;Player p1(base,15,jbag),p2(base,230,ebag);
    for(bool reverse:{false,true}){
        Player& watching=reverse?p2:p1;Player& represented=reverse?p1:p2;
        auto a=watching.Bind(base),b=represented.Bind(base);const auto fresh=b;
        Check(bag::Distinct(a,b),"each character uses only their own prop");
        h::Bag open{b.art,true},close{b.art,false};
        Check(bag::Transition(a,b,open)==bag::Change::Open&&bag::Transition(a,b,{a.art,true})==bag::Change::None,"open the partner's private model only");
        Check(!bag::AllowSingleton(true,a.owner,a,b)&&!bag::AllowSingleton(false,b.propHandle,a,b),"both seats exclude the other player's props");
        Check(bag::AllowSingleton(true,b.owner,a,b)&&bag::AllowSingleton(false,a.propHandle,a,b),"own attached items remain available");
        b.active=true;Check(bag::Transition(a,b,open)==bag::Change::ShowProp,"recover missed show without another Enter");
        b.visible=true;Check(bag::Transition(a,b,open)==bag::Change::None&&bag::Transition(a,b,close)==bag::Change::Close,"one swap and return");
        b.active=false;Check(bag::Transition(a,b,close)==bag::Change::HideProp,"recover missed hide without another Leave");
        bag::Attempts attempt;
        Check(attempt.Due(b.owner,b.propHandle,bag::Change::Open,10)&&!attempt.Due(b.owner,b.propHandle,bag::Change::Open,110),"half-transition or failed native receipt has bounded retries");
        Check(!attempt.Due(b.owner,b.propHandle,bag::Change::ShowProp,120)&&attempt.Due(b.owner,b.propHandle,bag::Change::ShowProp,131),"wait for game visibility before recovering a missed handoff");
        const auto propPtr=represented.propSlot[1];represented.propSlot[1]=0;
        Check(!represented.Bind(base).actor,"streamed out bag cannot accept an open");
        represented.propSlot[1]=propPtr;
        Check(bag::Transition(a,represented.Bind(base),open)==bag::Change::Open,"newly available bag converges during the same open");
        Put(propPtr+0x600,watching.owner);Check(!represented.Bind(base).actor,"never adopt an instance parented to the other player");
        Put(propPtr+0x600,represented.owner);
        Check(fresh.actor==represented.Bind(base).actor,"recover only after stock corrects binding");
    }
    native_join::Body body{{2,0,3,1,0,.707106781f,0,.707106781f}},prop{{2.5f,.6f,3.5f,1,0,0,0,1}},moved{{-3,1,8,1,0,0,0,1}},result{};
    h::Bag tracked{jbag,true};Check(bag::Relative(body,prop,tracked)&&bag::Placed(moved,tracked,result),"place prop against translated and rotated partner");
    Check(std::abs(result.v[0]+3.5f)<.001f&&std::abs(result.v[1]-1.6f)<.001f&&std::abs(result.v[2]-8.5f)<.001f,"bag stays in the owner's hand/floor position");
    tw_state::Frame source{};source.ownerAlive=true;source.spineValid=true;source.head={3262582432u,2618103000u};source.locator.rotation[3]=1;
    for(auto& q:source.head.rotation)q={0,0,0,1};for(unsigned i=0;i<5;++i)source.spine[4*i+3]=1;
    source.details.bag=tracked;source.details.pose={source.head.skeleton,source.head.hierarchy};
    for(auto& q:source.details.pose.rotation)q=Raised(.7f);
    tw_state::Frame receiver;auto wire=tw_state::Encode(source,true,true);
    Check(tw_state::Decode(wire,receiver)&&h::Valid(receiver.details.pose)&&h::Track(receiver.details.bag),"body and phase-independent prop travel on signed state");
    static_assert(tw_state::HeaderBytes+tw_state::TagBytes+tw_state::StateBytes+tw_state::HeadBytes+h::BodyBytes+h::BagBytes+h::TrackBytes<=1200);
    source.commands.assign(tw_state::MaxCommands,0x23);native_join::Put(source.commands.data()+9,8*(tw_state::MaxCommands-11),2);
    join_flow::Bytes32 key{};key[0]=23;
    for(bool fromGuest:{false,true}){
        tw_state::Header hdr{tw_state::Kind::State,source.owner,31,789},decoded{};
        const auto detailWire=tw_state::Wrap(hdr,fromGuest,key,wire);
        auto payload=tw_state::Span{};
        Check(detailWire.size()<=1200&&tw_state::Open(detailWire,!fromGuest,key,decoded,payload)&&tw_state::Decode(payload,receiver)&&
              h::Valid(receiver.details.pose)&&h::Track(receiver.details.bag),"full signed movement and prop fit one datagram before maximum-sized animation");
        hdr.kind=tw_state::Kind::Animation;const auto commandWire=tw_state::Wrap(hdr,fromGuest,key,source.commands);
        Check(commandWire.size()==tw_state::MaxDatagram&&tw_state::Open(commandWire,!fromGuest,key,decoded,payload)&&
              std::equal(payload.begin(),payload.end(),source.commands.begin()),"full stock command datagram is independent of extended pose and prop");
    }
    const auto compactError=2.f*std::acos(std::clamp(std::abs(tw_movement::detail::Dot(source.details.pose.rotation[0],receiver.details.pose.rotation[0])),0.f,1.f));
    Check(compactError<.004f,"compressed torso/limb rotation error below a quarter degree");
    ++source.details.pose.hierarchy;
    Check(tw_state::Decode(tw_state::Encode(source,true,true),receiver)&&!h::Valid(receiver.details.pose)&&h::Track(receiver.details.bag),
          "an old body cannot acquire the new head's rig identity; matching bag still travels");
    Check(tw_state::Decode(tw_state::Encode(source,true,false),receiver)&&!receiver.details.bag.art&&!receiver.details.pose.rig,"older peers keep the legacy head format");
    Check(!tw_state::Decode(std::span<const std::uint8_t>(wire).first(wire.size()-1),receiver),"reject truncated bag/body packet");
    std::puts("PASS r263 completed Joel and Ellie idle limbs and owner-specific backpack handoff, prop placement and private singleton filtering in both roles");
}
}
