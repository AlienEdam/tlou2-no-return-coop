#pragma once
#include "tests_r98_dodge_targets.hpp"

namespace r108_dodge_targets {
using namespace contextual_dodge_motion_tests;
namespace vr=standalone::victim_roots;
inline constexpr Id rightHorizontal=0x3f44c9be93967931ULL;
inline void OneRole(bool guest){
    Fixture f;NativeLease native(f,guest);
    r98_dodge_targets::StockAction stock{f,rightHorizontal};stock.Select();
    const replay::Pair peer{{native.link.run,native.link.encounter,1,8410816843716098218ULL,enemyId,0},
                            enemyId,f.proof.player,f.proof.enemy,f.actor,Address(f.enemy)};
    const auto now=GetTickCount64();
    melee::Move move{};move.serial=move.episode=23;move.spawner=peer.enemy.spawner;
    move.hostId=move.guestId=enemyId;move.name=rightHorizontal;move.witnessedPair=true;
    replay::Replay request{native.link,f.scope,move,peer};
    vr::OpeningAction args{},local{};
    args.definition=Address(f.definition);args.actors[0]=f.replica.handle;request.selectedOpening=&args;
    Put(Address(args)+0x3c0,Lineage{});
    const auto complete=[&]{return replay::CompleteDodgeTarget(request,&args,vr::ReadDescriptor(&args,true),local);};
    Require(complete()&&vr::ReadDescriptor(&local,true).b==Address(f.enemy)&&vr::NoActor(args.actors[1]),
            "the exact single-player stock search may omit the target; only its local copy receives the signed enemy");
    auto expected=args;expected.actors[1].slot=f.enemyHandle.slot;expected.actors[1].generation=f.enemyHandle.generation;
    Require(std::memcmp(&expected,&local,sizeof(expected))==0,"move, facing, properties and all other constructor bytes pass through");
    request.selectedOpening=&local;Require(!complete(),"another search output cannot borrow these roles");request.selectedOpening=&args;
    args.actors[1]=f.physical.handle;Require(!complete(),"a foreign chosen defender cannot be redirected");args.actors[1]={};
    args.actors[1].generation=enemyGeneration;Require(!complete(),"partially cleared target cannot be used");args.actors[1]={};
    args.actors[2]=f.physical.handle;Require(!complete(),"a third actor retains stock control");args.actors[2]={};
    Put(Address(args)+0x108,f.physical.handle);Require(!complete(),"an additional target cannot be smuggled through the retained descriptor");Put(Address(args)+0x108,mem::Handle{});
    Put(Address(args)+0x3c0,rootLineage);Require(!complete(),"a native follow-up cannot be treated as an opening");Put(Address(args)+0x3c0,Lineage{});
    Put(Address(f.definition)+0x70,Address(f.enemyRow));Require(!complete(),"an authored second performer excludes the optional-target repair");
    Put(Address(f.definition)+0x70,std::uintptr_t{});
    Require(replay::SoleSelectedEvasion(peer,f.proof.action),"exact existing native evasion has one performer and the requested current target");
    auto other=peer;other.defenderBody=Address(f.physical.object);Require(!replay::SoleSelectedEvasion(other,f.proof.action),"existing evasion cannot stand in for a different target");
    f.Rows(true,true);Require(!replay::SoleSelectedEvasion(peer,f.proof.action),"existing two-person action cannot be adopted as the solo opening");f.Rows(true,false);
    const auto ready=[](const replay::Pair&){return replay::Occupancy::Ready;};
    const auto read=[&](const replay::Pair& p){return stock.Read(p);};
    const auto same=[&](const replay::Pair& p){return p==peer;};
    const auto tick=[&]{replay::MaintainObserver(native.link,now,same,read,ready,[](const auto&,const auto&){return false;},[](const auto&,const auto&){return false;});};
    replay::mirror={};
    const auto open=[&]{return replay::mirror.PlayerMelee(f.scope,now,move,peer,[&]{return read(peer);},[&]{return ready(peer);},
        [](const auto&){return false;},[&](const auto&){return vr::Submission{f.proof.action,false};},[&]{return now;});};
    Require(open()==replay::Result::Started,"the exact evasion is accepted once");tick();
    Require(owner::Access(f.actor,now).dodge.participants==dodge::Participants::ActionHandles,"successful initial action-handle match");
    Put(Address(f.action)+0x1128,f.enemyHandle);Put(Address(f.action)+0x1118,mem::Handle{});
    Require(owner::Mode(f.actor,now)==owner::RootMode::Blocked,"a target disappearing mid-frame invalidates the old admission");
    tick();const auto resumed=owner::Access(f.actor,now);
    Require(resumed.mode==owner::RootMode::ContextualDodge&&resumed.dodge.participants==dodge::Participants::IndependentSolo,
            "freshly checked same signed solo action can carry the owner after retail clears its target");
    const auto desired=f.Place({{6.f,1.f,2.f},{0,0,0,1}},resumed,now);
    Require(f.Read(f.actor+0x100).v==desired.v&&f.Selected(),"placement reaches the actual partner frame and native cache");
    Put(Address(f.action)+0x1128,f.physical.handle);Require(!f.Selected(),"a different former target cannot authorize a detached dodge");
    Put(Address(f.action)+0x1128,f.enemyHandle);
    Require(open()==replay::Result::Ignore&&f.Selected(),"duplicate signed opening cannot assign a second native action");
    Put(Address(f.action)+0x1118,f.physical.handle);Require(!f.Selected(),"new target revokes the committed hold before another tick");tick();
    Require(owner::Mode(f.actor,now)==owner::RootMode::Blocked,"a foreign actual target remains ineligible");
    Put(Address(f.action)+0x1118,mem::Handle{});tick();Require(owner::Mode(f.actor,now)==owner::RootMode::Blocked,"a cleared target cannot reacquire a discarded proof");
    stock.Select();tick();
    auto counter=move;counter.name=0x4ba5d76b82936261ULL;counter.phase={move.name,move.name,1};
    const auto wait=replay::mirror.PlayerMelee(f.scope,now,counter,peer,[&]{return read(peer);},
        []{return replay::Occupancy::Unknown;},[](const auto&){return false;},[](auto){return vr::Submission{};},[&]{return now;},&dodge::Clear);
    Require(wait==replay::Result::Wait&&!f.Selected(),"a signed attack takes ownership even while its native contact is pending");
    tick();Require(owner::Mode(f.actor,now)==owner::RootMode::Blocked,"no evasion placement across the successor");
    f.End();native.End();Require(owner::Mode(f.actor,now)==owner::RootMode::Ordinary,"normal source playback returns after the action");
}
inline void ShipyardDodgeSelection(bool guest){
    Fixture f;
    NativeLease native(f,guest);
    r98_dodge_targets::StockAction stock{f,0xafc9f555a52da7daULL};
    stock.Select();
    const auto inspect=[&]{return replay::InspectDodgeTarget(f.proof.action,f.proof.player,f.actor,&f.proof.enemy);};
    const auto refused=[&](std::string_view reason){
        const auto result=inspect();
        Require(!result.enemy.id&&result.refusal&&reason==result.refusal,reason.data());
    };
    Require(inspect().enemy==f.proof.enemy&&!inspect().refusal,"recorded right-back dodge accepts its verified target");
    const auto action=Address(f.action);
    Put(action+0x1118,mem::Handle{});Put(action+0x1128,mem::Handle{});
    refused("dodge has no current target");
    Put(action+0x1128,f.enemyHandle);
    refused("dodge released the expected target");
    Put(action+0x1128,f.physical.handle);
    refused("dodge has no current target");
    Put(action+0x1118,f.physical.handle);
    refused("dodge target identity unconfirmed");
    Put(Address(f.physical.object)+0xc0,Id{701});
    refused("dodge selected a different live target");
    auto stale=f.enemyHandle;++stale.generation;
    Put(action+0x1118,stale);
    refused("dodge target handle unavailable");
    stock.Select();Put(action+0x1108,f.physical.handle);
    refused("dodge selected another attacker");
    stock.Select();Put(Address(f.definition)+0x70,Address(f.enemyRow));
    refused("dodge single-performer definition unconfirmed");
    Put(Address(f.definition)+0x70,std::uintptr_t{});Put(action+0xe90,std::uintptr_t{});
    refused("dodge definition unavailable");
    Put(action+0xe90,Address(f.definition));
    stock.Select();
    Require(inspect().enemy==f.proof.enemy,"reading a refusal preserves the next valid selection");
    f.End();native.End();
}
inline void Run(){
    OneRole(false);OneRole(true);
    ShipyardDodgeSelection(false);ShipyardDodgeSelection(true);
    std::puts("PASS r142 Shipyard contextual dodge target refusal reasons on both observers");
    std::puts("PASS r108 exact selected dodge target, single-performer handback and competing ownership");
}
}
