#pragma once
#include "tests_r118_dodge_world.hpp"

namespace r120_dodge_authority {
using namespace contextual_dodge_motion_tests;
namespace vr=standalone::victim_roots;
template<class A,class T> inline auto BeginFrame(A actor,T now){
    if constexpr(requires{owner::Access(actor,now,true);})return owner::Access(actor,now,true);
    else return owner::Access(actor,now);
}

inline void One(bool guest){
    Fixture f;NativeLease native(f,guest);
    constexpr Id opening=4558990543162865969ULL,localEvasion=795150193339377358ULL;
    r98_dodge_targets::StockAction stock{f,opening};stock.Select();
    alignas(16) std::array<std::byte,0x70> pause{};
    constexpr std::uintptr_t slot=0x360e568;
    Require(VirtualAlloc(reinterpret_cast<void*>(f.image.base+(slot&~std::uintptr_t{4095})),4096,
                         MEM_COMMIT,PAGE_READWRITE)!=nullptr,"fixture native pause singleton");
    Put(f.image.base+slot,Address(pause));
    const replay::Pair pair{{native.link.run,native.link.encounter,1,5454861603677196160ULL,enemyId,0},
                            enemyId,f.proof.player,f.proof.enemy,f.actor,Address(f.enemy)};
    auto& mirror=replay::mirror;mirror={};
    const auto read=[&](const auto& p){return stock.Read(p);};
    const auto ready=[](const auto&){return replay::Occupancy::Ready;};
    const auto tick=[&]{replay::MaintainObserver(native.link,GetTickCount64(),[&](const auto& p){return p==pair;},read,ready,
        [](const auto&,const auto&){return false;},[](const auto&,const auto&){return false;});};
    SignedMoves(native.link,f.scope,!guest,[&](const auto& exchange,const auto&){
        auto sent=Opening(0);sent.witnessedPair=true;sent.name=opening;sent.hostId=sent.guestId=enemyId;
        sent.spawner=pair.enemy.spawner;sent.ordinal=0;sent=exchange(sent);
        const auto now=GetTickCount64();
        Require(mirror.PlayerMelee(f.scope,now,sent,pair,[&]{return read(pair);},[&]{return ready(pair);},
                [](const auto&){return false;},[&](const auto&){return vr::Submission{*read(pair),false};},[&]{return now;},
                &dodge::Clear)==replay::Result::Started,"signed opening reached native presentation");
        tick();Require(owner::Access(f.actor,now).dodge.participants==dodge::Participants::ActionHandles,
                       "actual r120 opening case has one animated player and two selected action handles");
        f.Place({{-405.372070f,14.701972f,-167.568817f},{0,0,0,1}},owner::Access(f.actor,now),now);
        // The local game can choose its own single-performer evasion. Its clip
        // and sequence do not identify the other computer's world-space pose.
        f.definition[0]=localEvasion;
        Require(!f.Selected(),"a previous SET cannot cross the private branch change");
        Require(BeginFrame(f.actor,GetTickCount64()).mode==owner::RootMode::ContextualDodge,
                "r120 dispatcher failed to place independent single actor");
        tick();
        auto mode=[&]{return owner::Access(f.actor,GetTickCount64());};
        bool moved=false;Body last{};
        // Measured endpoints from episode 39. Intermediate coordinates are a
        // controlled moving trajectory, not surviving owner poses from that window.
        for(unsigned i=1;i<=22;++i){
            const float t=static_cast<float>(i-1)/21.f;
            const Body source{{-405.372070f-2.690399f*t,14.701972f,-167.568817f-1.584046f*t,1,0,0,0,1}};
            const auto at=GetTickCount64();const auto draw=f.DrawSigned(guest,i,source,at);if(!draw.locatorValid)continue;
            if(i==7){
                auto old=f.physical.handle;++old.generation;
                Put(Address(f.action)+0x10f0,Address(f.enemyRow));Put(Address(f.enemyRow)+0x1c0,old);
                Put(Address(f.action)+0x1118,old);tick();
            }
            if(i==12){
                Put(Address(f.action)+0x10f0,std::uintptr_t{});Put(Address(f.action)+0x1118,f.enemyHandle);tick();
            }
            const auto accepted=mode();Require(accepted.mode==owner::RootMode::ContextualDodge,"positive sole performer must continue receiving world placement");
            const auto actual=f.Place(draw.locator,accepted,at);f.DrawGraph(true);
            if(i>4)moved|=std::abs(actual.v[0]-last.v[0])>.01f;
            last=actual;
        }
        Require(moved&&last.v[0]<-407.8f,"travel occurs throughout the active signed evasion before handback");
        Put(Address(f.action)+0x10f0,Address(f.enemyRow));Put(Address(f.enemyRow)+0x1c0,f.enemyHandle);
        Require(!f.Selected()&&mode().mode==owner::RootMode::Blocked,"genuinely enrolled second actor revokes the previous placement immediately");
        Put(Address(f.action)+0x10f0,std::uintptr_t{});
        Require(BeginFrame(f.actor,GetTickCount64()).mode==owner::RootMode::Blocked,"a new render cannot resurrect an observed real pair");
        tick();
        Require(mode().mode==owner::RootMode::ContextualDodge,"fresh single-player evaluation resumes movement");
        alignas(16) std::array<std::byte,0xb0> other{};
        std::array<std::uintptr_t,2> otherSlot{{0,Address(other)}};
        const mem::Handle redirect{Address(otherSlot),87};Put(Address(other)+0x94,87u);
        Put(Address(f.action)+0x1118,redirect);tick();
        Require(mode().mode==owner::RootMode::Blocked,"a live redirected target owns the actor");
        Put(Address(f.action)+0x1118,mem::Handle{});tick();
        Require(BeginFrame(f.actor,GetTickCount64()).mode==owner::RootMode::Blocked,"a merely cleared redirect proves no release");
        Put(Address(f.action)+0x1118,redirect);Put(Address(other)+0x94,88u);
        Require(mode().mode==owner::RootMode::Blocked,"a retired redirect cannot revive the old placement");
        tick();Require(mode().mode==owner::RootMode::ContextualDodge,"fresh stock solo read proves the same redirected handle retired");
        Put(Address(f.action)+0x1118,f.enemyHandle);tick();
        f.definition[0]=melee::DodgeBackCounter;tick();
        Require(mode().mode==owner::RootMode::Blocked,"local counter does not inherit the signed evasion");
        f.definition[0]=localEvasion;tick();
        auto next=sent;next.name=334919401158758918ULL;next.phase={opening,opening,1};next=exchange(next);
        Require(mirror.PlayerMelee(f.scope,now,next,pair,[&]{return read(pair);},[]{return replay::Occupancy::Unknown;},
                [](const auto&){return false;},[](const auto&){return vr::Submission{};},[&]{return now;},&dodge::Clear)==replay::Result::Wait,
                "ordered signed flinch changes world ownership before waiting for its native presentation");
        Require(mode().mode==owner::RootMode::Blocked,"the old evasion cannot place the receiver during its successor");
    });
}
inline void Run(){One(false);One(true);std::puts("PASS r120 signed owner evasion translates the independent observer body through local playback changes on both roles");}
}
