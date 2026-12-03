#pragma once
#include "src/player_dodge_native.hpp"
#include "tests_r25_defender_snapshot.hpp"
#include "tests_r81_infected_defender.hpp"
#include "tests_r82_infected_opening.hpp"
#include "tests_finisher_continuation.hpp"

namespace r71_player_participants {
namespace parts=standalone::player_melee_participants;
namespace pd=standalone::player_dodge;
namespace fix=standalone::r25_defender_snapshot;
namespace old=r21_enemy_evaluation_fixture;
namespace f25=r25_defender_snapshot_fixture;
using old::Store;
struct CopyTest {std::array<std::byte,8> input{},output{},unrelated{};pd::Replay request{};};
inline void* __fastcall StubCopy(void* to,const void*){SetLastError(187);return to;}
inline void __fastcall ObserveCopy(void* raw){
    auto& test=*static_cast<CopyTest*>(raw);
    fix::Copy(test.unrelated.data(),test.input.data());
    Check(!test.request.copied.source,"nested copies of other rows cannot claim this play");
    fix::Copy(test.output.data(),test.input.data());
    Check(test.request.copied.source==reinterpret_cast<std::uintptr_t>(test.input.data())&&GetLastError()==187,
        "native copier records its returned destination and precise source on the submitting fiber");
}
inline void Exercise(old::State& actors){
    auto store=std::make_unique<f25::Case>();auto& f=*store;f.actors=&actors;
    auto previous=f25::active;f25::active=&f;
    const auto initialPose=fix::worldPose;const auto initialGame=fix::game;fix::game=native_join::native::game;fix::worldPose=&f25::Pose;
    Store(actors.partner.address+0x3108,f.Ptr(f.controller.data()));Store(actors.host.address+0x3108,f.Ptr(f.hostController.data()));
    Store(f.Ptr(f.controller.data()),f.Ptr(f.componentTable.data()));Store(f.Ptr(f.controller.data())+0x118,actors.partner.address);
    Store(f.Ptr(f.controller.data())+0x150,f.Ptr(f.manager.data()));Store(f.Ptr(f.hostController.data())+0x150,f.Ptr(f.params.data()));
    Store(f.Ptr(f.manager.data()),f.Ptr(f.managerTable.data()));
    f.componentTable[0x1d0/8]=fix::game+fix::Pins[5].rva;f.managerTable[0x68/8]=fix::game+fix::Pins[6].rva;
    native_join::Body pose{{1.25f,0,0,1,0,0.70710678f,0,0.70710678f}};
    std::memcpy(f.partnerLocator.data()+0x30,&pose,sizeof(pose));
    const auto partner=standalone::guest_combat::Identify(actors.partner.address),enemy=standalone::guest_combat::Identify(actors.npc.address);
    const auto other=standalone::guest_combat::Identify(actors.host.address);
    const parts::Pair pair{{},73,partner,enemy,actors.partner.address,actors.npc.address};
    constexpr std::uint64_t move=0x81a34d755887b6a1ULL;
    enum class Case {Valid,Empty,WrongSource,Foreign,LostEnemy,Recycled,DuplicateRole,WrongMove,Withdrawn,BadPose,SwappedRows};
    for(const auto kind:{Case::Valid,Case::Empty,Case::WrongSource,Case::Foreign,Case::LostEnemy,Case::Recycled,Case::DuplicateRole,
                         Case::WrongMove,Case::Withdrawn,Case::BadPose,Case::SwappedRows}){
        f.params.fill(std::byte{});f.manager.fill(std::byte{});Store(f.Ptr(f.manager.data()),f.Ptr(f.managerTable.data()));
        Store(actors.partner.address+0x94,actors.partner.gen);Store(actors.partner.address+0x100,f.partnerLocator);f.poseError=kind==Case::BadPose;
        const auto params=f.Ptr(f.params.data()),list=params+0x40;
        const auto a=list+(kind==Case::SwappedRows?fix::RowStride:0),b=list+(kind==Case::SwappedRows?0:fix::RowStride);
        Store(list+0x49c0,2u);Store(a+fix::RowBytes,std::uint8_t{1});Store(b+fix::RowBytes,static_cast<std::uint8_t>(kind==Case::DuplicateRole?1:2));
        Store(a+fix::HandleOffset,partner.handle);Store(b+fix::HandleOffset,enemy.handle);
        Store(params+0x4a40,move);Store(params+0x4a58,std::uint32_t{7});
        constexpr std::uint32_t padding=0x92aff113;Store(a+0x14c,padding);
        const auto source=f.Src();bool live=true;unsigned prepares=0;
        parts::Copies copied{};
        const auto state=parts::PreparePair(params,pair,kind==Case::WrongMove?move+1:move,copied,[&]{return live;},
            [&](void* nativeList,std::uint32_t mode){
                ++prepares;Check(f.Ptr(nativeList)==list&&mode==7&&copied.row==a,"stock preparation owns the exact local argument list");
                if(kind!=Case::Valid){
                    const auto sourceOwner=kind==Case::Foreign?other.handle:native_join::native::Handle{};
                    Store(a+fix::HandleOffset,sourceOwner);Store(a+0x14c,padding);Store(source+fix::HandleOffset,sourceOwner);
                    copied.source=kind==Case::WrongSource?b:source;
                }
                if(kind==Case::Valid)Store(b+fix::HandleOffset,actors.npc.Target());
                if(kind==Case::LostEnemy)Store(b+fix::HandleOffset,native_join::native::Handle{});
                if(kind==Case::Recycled)Store(actors.partner.address+0x94,actors.partner.gen+1);
                if(kind==Case::Withdrawn)live=false;
                Store(a+0x1266,std::uint8_t{1});Store(b+0x1266,std::uint8_t{1});
            });
        const bool repaired=kind==Case::Empty||kind==Case::SwappedRows;
        Check(state==(kind==Case::Valid?parts::State::Ready:repaired?parts::State::Repaired:parts::State::Unavailable),"the captured empty attacker and identity controls reach the correct search decision");
        Check(prepares==static_cast<unsigned>(kind!=Case::WrongMove&&kind!=Case::DuplicateRole),"unrelated move or malformed roles cannot enter native preparation");
        std::uint32_t kept{};native_join::native::Read(a+0x14c,kept);Check(kept==padding,"only locator and 12-byte owner can change");
        if(repaired){
            fix::Locator observed{};Check(parts::Owned(a,partner,actors.partner.address)&&parts::Owned(b,enemy,actors.npc.address)&&parts::Empty(source)&&
                native_join::native::Read(a+fix::LocatorOffset,observed)&&observed==f.partnerLocator,"remote source cache stays empty and only the private attacker row gets the partner transform and identity");
        }
        Store(actors.partner.address+0x94,actors.partner.gen);
    }
    // Repeat the observed nested selection on the same private row and native copy observer.
    f.params.fill(std::byte{});f.manager.fill(std::byte{});Store(f.Ptr(f.manager.data()),f.Ptr(f.managerTable.data()));
    f.poseError=false;
    const auto params=f.Ptr(f.params.data()),list=params+0x40,a=list,b=list+fix::RowStride;
    const auto source=f.Ptr(f.manager.data())+0x8960;
    const auto action=f.Ptr(f.controller.data());
    Store(params,action);Store(list+0x49c0,2u);Store(a+fix::RowBytes,std::uint8_t{1});Store(b+fix::RowBytes,std::uint8_t{2});
    Store(a+fix::HandleOffset,partner.handle);Store(b+fix::HandleOffset,enemy.handle);
    Store(actors.partner.address+0x100,f.partnerLocator);Store(params+0x4a58,UINT32_MAX);
    Check(parts::OwnContinuation(params,action)&&!parts::OwnContinuation(params,action+16)&&
          !parts::OwnContinuation(params,0),"only the search owned by the ticking action qualifies");
    Store(params+0x4a40,move);Check(!parts::OwnContinuation(params,action),"an explicit script search stays separate");Store(params+0x4a40,std::uint64_t{});
    pd::Continuation query{};query.copied.row=a;Check(pd::continuations.Prepare(),"continuation observer is ready");
    auto prepare=[&](void*,std::uint32_t mode){
        Check(mode==UINT32_MAX,"the engine chooses the continuation group");
        Store(a+fix::HandleOffset,native_join::native::Handle{});Store(a+0x1266,std::uint8_t{1});Store(b+0x1266,std::uint8_t{1});
        struct Locations {std::uintptr_t a,s;};Locations loc{a,source};
        pd::continuations.Within(&query,[](void* p){auto& x=*static_cast<Locations*>(p);pd::Copied(x.a,x.s);},&loc);
    };
    const auto state=parts::PreparePair(params,pair,0,query.copied,[]{return true;},prepare);
    Check(state==parts::State::Repaired&&parts::Owned(a,partner,actors.partner.address)&&parts::Owned(b,enemy,actors.npc.address)&&parts::Empty(source),
          "Shipyard follow-up repairs only the private attacker row before the second native selection");
    std::cout<<"PASS r72 Shipyard nested melee search and action ownership controls\n";
    alignas(16) std::array<std::byte,0x100> frame{};const auto at=f.Ptr(frame.data())+0x40;std::array<std::uint64_t,8> args{},nested{};
    standalone::melee_arguments::Cursor cursor{args.data(),8,8};Store(at-0x38,cursor);
    Check(parts::OwnScriptArgs(at,args.data())&&!parts::OwnScriptArgs(at,nested.data())&&!parts::OwnScriptArgs(at,nullptr),"search belongs to the exact script invocation");
    cursor.position=7;Store(at-0x38,cursor);Check(!parts::OwnScriptArgs(at,args.data()),"incomplete script cursor cannot claim an unrelated search");
    CopyTest capture{};capture.request.copied.row=f.Ptr(capture.output.data());
    const auto originalCopy=fix::originalCopy;const auto observer=fix::observeCopy;
    Check(pd::replay.Prepare(),"partner replay scope is available");
    fix::originalCopy=&StubCopy;fix::observeCopy=&pd::Copied;
    pd::replay.Within(&capture.request,&ObserveCopy,&capture);
    Check(!pd::replay.Any(),"the observed source stays within the submitted attack");
    fix::originalCopy=originalCopy;fix::observeCopy=observer;
    r81_infected_defender::Exercise(actors,f);
    r82_infected_opening::Exercise(actors);
    finisher_continuation_fixture::Exercise(actors,f);
    fix::worldPose=initialPose;fix::game=initialGame;f25::active=previous;
    Store(actors.partner.address+0x3108,std::uintptr_t{});Store(actors.host.address+0x3108,std::uintptr_t{});
}
inline void Units(){old::NativeBoundary(&Exercise);std::cout<<"PASS r71 Capitol Hill melee attacker and 10 participant controls\n";}
}
