// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "src/tw_player_root_owner.hpp"
#include "src/tw_player_state.hpp"
#include "tests_tw_root_commit.hpp"
#include "tests_tw_player_paired.hpp"

namespace tw_root_owner_tests {
namespace owner=standalone::tw_player_root_owner;
namespace commit=standalone::tw_player_root_commit;
namespace state=standalone::tw_state;
namespace mem=native_join::native;
using tw_root_commit_tests::Address;
using tw_root_commit_tests::Put;
using tw_root_commit_tests::Require;

struct Player {
    alignas(16) std::array<std::byte,0x5540> object{};
    alignas(16) std::array<std::uintptr_t,2> slot{};
    alignas(16) std::array<std::byte,0x80> health{};
    mem::Handle handle{};
    void Bind(unsigned seat,std::uint32_t generation,std::uint64_t look){
        slot[1]=Address(object);
        handle={Address(slot),generation,0};
        Put(Address(object),mem::game+standalone::tw_player_locator::PlayerVtable);
        Put(Address(object)+0x94,generation);
        Put(Address(object)+0x5528,seat);
        Put(Address(object)+0x180,look);
        Put(Address(object)+0x610,Address(health));
        Put(Address(health),mem::game+owner::HealthTable);
        Put(Address(health)+0x40,std::int32_t{10});
        Put(Address(health)+0x4c,std::int32_t{100});
        Put(mem::game+0x41227b0+seat*sizeof(mem::Handle),handle);
    }
};
inline void SignedLife(){
    const join_flow::Bytes32 key{28};
    for(bool guest:{false,true}){
        state::Frame frame{};
        frame.owner={native_join::Place{19,23,2},41,8};
        frame.seq=27;frame.spineValid=true;
        for(bool alive:{false,true}){
            frame.ownerAlive=alive;
            const auto payload=state::Encode(frame);
            auto wire=state::Wrap({state::Kind::State,frame.owner,frame.seq,19},guest,key,payload);
            state::Header message{};join_flow::Span content{};
            state::Frame decoded{};
            Require(state::Open(wire,!guest,key,message,content)&&state::Decode(content,decoded)&&
                    decoded.ownerAlive==alive&&decoded.spineValid,"both roles read independent authenticated life and spine flags");
            wire[state::HeaderBytes+payload.size()-1]^=1;
            Require(!state::Open(wire,!guest,key,message,content),"edited owner life cannot enter a paired receiver");
            auto malformed=payload;malformed.back()=2;
            Require(!state::Decode(malformed,decoded),"nonboolean life is rejected");
        }
    }
}
inline void Units(){
    SignedLife();
    tw_player_paired_tests::Units();
    constexpr auto span=native_join::ReplicaReportMs;
    Require(!owner::Fresh(100,0)&&!owner::Fresh(99,100)&&owner::Fresh(100+span,100)&&
            !owner::Fresh(101+span,100),"authenticated movement freshness boundary");
    const auto oldGame=mem::game;
    const bool allowed=native_join::shared.actorAllowed.exchange(true);
    alignas(16) std::array<std::byte,0x400> block{};
    mem::game=Address(block)-commit::Cache;
    Player local,partner;
    constexpr std::uint64_t look=11,ticket=133;
    local.Bind(0,9,7);partner.Bind(1,14,look);
    const auto actor=Address(partner.object);
    auto session=owner::Session(ticket);
    const native_join::Body want{{.25f,14.f,53.f,1.f,0,0,0,1.f}};
    commit::Frame frame{};frame.parent.pose.v[7]=1.f;frame.local=want;
    Put(actor+0x100,frame);
    owner::Health life{};
    Require(owner::HasLife(actor,life),"known, living physical playable");
    const auto now=GetTickCount64();
    auto publish=[&]{owner::Publish(ticket,session,23,now,now,look,actor,local.handle,partner.handle,life,want);};
    auto selects=[&](std::uintptr_t at,std::uint32_t gen){
        commit::Selection selection{};
        bool ok{};
        commit::Change([&]{ok=owner::Select(at,gen,selection);});
        return ok&&selection.serial==23&&selection.frame.local.v==want.v;
    };
    auto active=[&]{return selects(actor,partner.handle.generation);};
    publish();
    Require(active()&&!selects(Address(local.object),local.handle.generation)&&!selects(actor,15),
            "only the current remote physical seat and generation qualify");
    {
        owner::PreviousPlacement prior;
        Require(active(),"previous placement survives the next observer and receive pump");
        prior.Retire();Require(!active(),"previous placement retired before applying a new SET");
        publish();
    }
    Require(active(),"finishing the frame preserves the replacement target");
    {owner::PreviousPlacement ineligible;}
    Require(!active(),"an ineligible frame releases its prior target");
    publish();
    Put(actor+0x5239,std::uint8_t{1});
    Require(!active(),"outfit transition releases a previously accepted target");
    Put(actor+0x5239,std::uint8_t{0});Put(actor+0x180,look+1);
    Require(!active(),"stale outfit cannot correct an actor");
    Put(actor+0x180,look);Put(Address(partner.health)+0x40,std::int32_t{0});
    Require(!active(),"physical death passes through the native cache");
    Put(Address(partner.health)+0x40,std::int32_t{10});
    Put(Address(partner.health)+0x4c,std::int32_t{0});
    Require(!active(),"stock maximum clamps a retired health component to zero");
    Put(Address(partner.health)+0x4c,std::int32_t{100});
    native_join::shared.actorAllowed=false;
    Require(!active(),"actor removal releases the target immediately");
    native_join::shared.actorAllowed=true;
    owner::Session(0);publish();Require(!active(),"late publish cannot resurrect disconnected attempt");
    const auto newSession=owner::Session(ticket);
    publish();Require(!active(),"same local ticket on a new session cannot admit an old frame");
    session=newSession;publish();Require(active(),"fresh session can hand ownership back");
    Put(actor+0x94,partner.handle.generation+1);
    Require(!active(),"physical handle reuse cannot accept a previous life");
    owner::Release();owner::Session(0);native_join::shared.actorAllowed=allowed;mem::game=oldGame;
}
}
