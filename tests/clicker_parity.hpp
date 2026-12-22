#pragma once
#include "../src/clicker_reaction_wire.hpp"
#include "../src/clicker_outcome.hpp"
namespace r229_tests {
inline void Run(){
    using namespace standalone;
    Check(!victim_roots::ClickerSelection(false,true,false,false)&&victim_roots::ClickerSelection(true,true,false,false)&&
          !victim_roots::ClickerSelection(true,false,false,false)&&victim_roots::ClickerSelection(false,false,false,true),
          "clicker offers are scoped to reach while a committed performer keeps its action");
    const paired_body::Pose enemy{{101,32,-45,1},{0,0,0,1}};
    auto expected=enemy;expected.position[0]+=.10f;auto wrong=enemy;wrong.position[0]-=.10f;
    Check(paired_body::ContactMatches(expected,enemy,expected)&&!paired_body::ContactMatches(wrong,enemy,expected),
          "opposite contact sides within the distance tolerance cannot pass");
    wrong=expected;wrong.rotation={0,.656f,0,.755f};
    Check(!paired_body::ContactMatches(wrong,enemy,expected),"a close but reversed contextual placement cannot pass");
    r97_melee::Move stage{};stage.serial=9;stage.spawner=71;stage.hostId=31;stage.guestId=41;
    stage.name=21;stage.episode=13;stage.witnessedPair=true;stage.phase={20,21,2};
    stage.performers=r97_melee::NativePair{{21,51,2,0},{22,52,4,1}};
    infected_archetype::registry.Begin(229);infected_archetype::registry.Observe(229,71,encounter_start::Sid("infected-clicker"));
    auto next=stage;++next.serial;Check(r97_melee::RedundantSample(stage,next),"a duplicate clicker allocation and phase can fold");
    ++next.phase.index;Check(r97_melee::RedundantSample(stage,next),"an unchanged unanchored self-edge keeps its original wait deadline");
    stage.partnerRelative=paired_body::Anchor{{},1,8,9};next.partnerRelative=stage.partnerRelative;
    Check(!r97_melee::RedundantSample(stage,next),"a signed placement successor survives a repeated clip");
    ArchivedArchetypes(); // Restore the shared fixture room for subsequent revision suites.
    using namespace clicker_reaction;
    const Key key{{11,22,1,4},{63,2,44,55},8};encounter_join::Digest secret{};
    Witness w{77,100,125,8,190,17,2,4,3,.25f};w.copyNumber=1;
    auto bytes=Encode(secret,key,w);Key got{};Witness sample{};
    Check(Decode(secret,bytes,got,sample)&&got==key&&sample.symbol==77&&sample.firstFrame==8&&sample.endTick==190,
          "signed reaction evidence preserves the exact wound and its own evaluated exit");
    bytes[66]^=1;Check(!Decode(secret,bytes,got,sample),"a modified victim witness is refused");
    Ledger reserve;clicker_reaction::Sample observed{99,12,44,77,100,4,2,true};
    reserve.Wound(key,false,87,17,99,observed,3,103);
    unsigned sends{};reserve.Pending(key.scope,104,[&](const auto& k,const auto& row){++sends;return k==key&&row.Stage()==1;});
    reserve.Evaluate(key.scope,125,8,[](const Row&,bool&){return std::optional<float>{.25f};});
    reserve.Evaluate(key.scope,190,10,[](const Row&,bool& end){end=true;return std::optional<float>{};});
    reserve.Pending(key.scope,191,[&](const auto& k,const auto& row){++sends;Check(k==key&&row.endTick==190&&row.firstFrame==8,"only an evaluated victim exits");return true;});
    Check(sends==2,"the reaction ledger reserves capacity independently of the verbose trace");
    Ledger observer;unsigned updates{};
    observer.Peer(key,w,145);observer.Wound(key,true,91,24,105,{},3,150);
    auto update=[&](const Row& row){++updates;auto play=row.playback;play.state=Presentation::Ended;return play;};
    observer.Present(key.scope,151,update);Check(!updates,"a peer clip cannot play without host wound settlement");
    observer.Settled(key);observer.Present(key.scope,154,update);observer.Present(key.scope,155,update);
    Check(updates==1,"the observer sees the exact signed outcome once after the matching wound settles");
    bystander::MoveReference ref{};victim_roots::Action one{},two{};one.instance=2;one.generation=1;
    two.instance=4;two.generation=7;ref.Select(one,two);ref.world=enemy;
    ++two.generation;ref.Select(one,two,true);Check(ref.world==enemy,"same ordered grab retains its solved reference across allocations");
    ++two.generation;ref.Select(one,two);Check(!ref.world,"another action requires a new reference");
    bystander::PerformerControls roles{};std::array<bystander::BodyFlags,2> flags{};unsigned released{};
    auto set=[&](unsigned i,bystander::BodyFlags,bool restore){if(restore)released|=1u<<i;return true;};
    Check(roles.Take(0,flags,set),"both grab roles acquired");
    roles.ReleaseRole(0,set);Check(released==1&&roles.owned&&roles.mask==2,"the escaped player returns while the infected remains authored");
    roles.Release(set);Check(released==3&&!roles.owned,"the second role restores independently");
    std::cout<<"PASS r229 clicker selection, scoped wound witnesses, signed contact and grab hand-back\n";
}
}
