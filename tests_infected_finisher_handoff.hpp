#pragma once
#include "tests_contextual_dodge_motion.hpp"
#include "tests_finisher_owner_timing.hpp"

namespace infected_finisher_handoff_tests {
using namespace contextual_dodge_motion_tests;
namespace pd=standalone::player_dodge;
namespace vr=standalone::victim_roots;
namespace guard=standalone::r20_off_guard;
static_assert(melee::BackHeadStabFinisher==nr_runner::Sid("switchblade-back-inf-back-head-stab-finisher-sync"));

// Real descriptor decoding, commit observation and signed endpoints. The game
// constructor, local clock and encounter bindings are supplied by the fixture.
inline void Exchange(bool host,bool targetAtOpening,Id finish=pd::NeckSlice,bool peerSupports=true){
    Fixture f;
    NativeLease session(f,!host);
    struct Restore {
        pd::Owner saved=pd::owner;bool observing=pd::observing;
        ~Restore(){pd::owner=saved;pd::observing=observing;}
    } restore;
    pd::ClearOwner();
    auto receiver=session.link,sender=receiver;sender.host=host;
    const Id scope=f.scope,begin=GetTickCount64(),localId=host?34253:77812,peerId=host?77812:34253;
    Id now=begin;
    nr_enemy::View roster{};
    roster.key={sender.run,sender.encounter,1,standalone::runner_swing::Spawner,localId,0};
    roster.peerId=peerId;roster.paired=roster.alive=roster.peerAlive=true;
    const auto player=Address(f.physical.object),mob=Address(f.enemy),instance=Address(f.action);
    Put(player+0xc0,Id{701});Put(mob+0xc0,localId);
    const auto infectedTable=f.image.base+guard::InfectedTable;
    const auto predicate=infectedTable+guard::OffGuardSlot;
    Require(VirtualAlloc(reinterpret_cast<void*>(predicate&~std::uintptr_t{4095}),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,
            "infected class fixture page");
    Put(predicate,f.image.base+guard::OffGuardRva);Put(mob,infectedTable);
    const pd::Pair physical{roster.key,peerId,{f.physical.handle,701},{f.enemyHandle,localId},player,mob};
    melee::Messages tx(melee::Stream::PlayerDodges),rx(melee::Stream::PlayerDodges);
    const auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
    const auto verify=[&](auto bytes,auto tag){const auto expected=sign(bytes);return std::equal(tag.begin(),tag.end(),expected.begin());};
    const auto deliver=[&]()->std::optional<melee::Move>{
        sender.at=receiver.at=now;
        auto forward=[&](auto packet){rx.Receive(packet,receiver,scope,now,verify);return rx.Receive(packet,receiver,scope,now,verify);};
        auto ack=[&](auto packet){return tx.Receive(packet,sender,scope,now,verify);};
        tx.Send(sender,scope,now,sign,forward);rx.Send(receiver,scope,now,sign,ack);
        melee::Move result{},extra{};
        if(!rx.Take(scope,now,result))return {};
        Require(!rx.Take(scope,now,extra),"repeat delivery did not create a second move");
        return result;
    };
    alignas(16) std::array<std::byte,0x440> params{};
    const auto raw=Address(params);
    Put(raw,Address(f.definition));Put(raw+8,f.physical.handle);
    const auto commit=[&](Id name,mem::Handle offered,mem::Handle attached,Lineage selected,Lineage accepted,bool success=true){
        f.definition[0]=name;Put(raw+24,offered);Put(raw+0x3c0,selected);
        const auto d=vr::ReadDescriptor(params.data(),true);
        unsigned calls{};
        const auto result=pd::CommitOwner(params.data(),d,sender,scope,[&]()->std::uintptr_t{
            ++calls;if(!success)return 0;
            f.SetAction(name,accepted);Put(instance+0x1108,f.physical.handle);Put(instance+0x1118,attached);
            return instance;
        },[&]{return now;},[&](Id id){return id==localId?roster:nr_enemy::View{};},
        [&](const pd::Pair& p,Id){return p==physical&&melee::Bound(roster)&&p.attacker.Matches(player)&&p.defender.Matches(mob);},tx);
        Require(calls==1&&result==(success?instance:0),"physical game received its original start exactly once");
    };
    constexpr Id sprint=nr_runner::Sid("switchblade-sprinting-attack-1");
    const Lineage opening{781,0,4},slice{781,1,4};
    const auto offered=targetAtOpening?f.enemyHandle:mem::Handle{};
    commit(sprint,offered,offered,opening,opening);
    auto first=deliver();
    Require(bool(first)==targetAtOpening,"only a swing with a real target owns an enemy episode");
    now+=400; // Illustrative offset within the reference's 1,031 ms root.
    if(finish==melee::BackHeadStabFinisher){
        receiver.at=sender.at=now;
        const auto offer=[&](auto packet){return tx.Receive(packet,sender,scope,now,verify);};
        if(peerSupports)rx.Send<melee::PlayerCatalogue::IncludeBackHeadStab>(receiver,scope,now,sign,offer,true);
        else rx.Send<melee::PlayerCatalogue::IncludeDodgeFrames>(receiver,scope,now,sign,offer,true);
        Require(tx.SupportsBackHeadStab(scope)==peerSupports,"finisher support is negotiated for this run");
    }
    if(!targetAtOpening){
        auto stale=f.enemyHandle;++stale.generation;
        commit(finish,f.enemyHandle,stale,slice,slice);
        commit(finish,f.enemyHandle,f.replica.handle,slice,slice);
        commit(finish,f.enemyHandle,f.enemyHandle,slice,{782,1,4});
        commit(finish,f.enemyHandle,f.enemyHandle,slice,slice,false);
        Put(mob,std::uintptr_t{});commit(finish,f.enemyHandle,f.enemyHandle,slice,slice);Put(mob,infectedTable);
        roster.peerAlive=false;commit(finish,f.enemyHandle,f.enemyHandle,slice,slice);roster.peerAlive=true;
        commit(nr_runner::Sid("switchblade-light-attack-1"),f.enemyHandle,f.enemyHandle,slice,slice);
        Require(!deliver()&&!pd::observing,"unverified targets, unrelated moves and declined starts created no episode");
    }
    commit(finish,f.enemyHandle,f.enemyHandle,slice,slice);
    commit(finish,f.enemyHandle,f.enemyHandle,slice,slice);
    const auto paired=deliver();
    if(!peerSupports){
        Require(!paired,"r157 receives no unknown finisher");
        commit(sprint,f.enemyHandle,f.enemyHandle,opening,opening);
        const auto ordinary=deliver();
        Require(ordinary&&ordinary->name==sprint,"the following ordinary attack reaches an older peer");
        return;
    }
    Require(paired&&paired->witnessedPair&&paired->name==finish&&paired->hostId==34253&&paired->guestId==77812&&
            paired->phase.index==unsigned(targetAtOpening)&&!paired->ended,"exact mapped finisher reached the opposite player");
    Require(first?(paired->episode==first->episode&&paired->phase.previous==sprint):
                  (!paired->phase.root&&!paired->phase.previous&&pd::owner.started==now),"known opening retains its episode; a new pair starts now");
    now=begin+1031;
    Require(pd::EndOwner(sender,now,tx),"owner published its native release");
    const auto end=deliver();
    Require(end&&end->ended&&end->episode==paired->episode&&end->playedMs==(targetAtOpening?1031u:631u),
            "signed end includes only the interval owned by the pair");
    if(finish==melee::BackHeadStabFinisher){
        namespace order=standalone::infected_finisher_order;
        auto local=roster;local.key.id=peerId;local.peerId=localId;
        const standalone::guest_combat::Actor victim{f.enemyHandle,peerId};
        order::Order fence;
        fence.Receive(scope,begin+400,*paired,local,receiver.host,victim);
        auto peerDead=local;peerDead.peerAlive=false;peerDead.peerKilled=true;
        Require(fence.AllowsFinal(scope,begin+416,*paired,peerDead,receiver.host,victim),
                "the original Jackson finisher can start after the owner's death report");
        auto reused=victim;++reused.handle.generation;
        Require(!fence.Holds(scope,begin+416,local.key,local.peerId,reused),"a reused runner cannot hold the death");
        auto localDead=peerDead;localDead.killed=true;localDead.alive=false;
        Require(!fence.AllowsFinal(scope,begin+416,*paired,localDead,receiver.host,victim),"a locally dead body cannot be started");
        fence.Decided(scope,begin+420,*paired,true);
        fence.Receive(scope,now,*end,peerDead,receiver.host,victim);
        Require(!fence.Holds(scope,now,local.key,local.peerId,victim),"the signed release frees the death");
    }
    if(targetAtOpening)return;

    auto remoteRoster=roster;remoteRoster.key.id=peerId;remoteRoster.peerId=localId;Put(mob+0xc0,peerId);
    const pd::Pair remote{remoteRoster.key,localId,f.proof.player,{f.enemyHandle,peerId},f.actor,mob};
    Require(vr::SameEnemy(*paired,remoteRoster,receiver.host),"observer mapped the signed ids to its own runner");
    Put(instance+0x1108,f.replica.handle);
    const auto playing=vr::AcceptedAction(instance,finish);
    Require(pd::AttachedInfectedFinisher(remote,playing),"observer verified the same stock action and its ordered roles");
    for(bool alreadyPlaying:{false,true}){
        pd::Mirror mirror;pd::Action current=alreadyPlaying?playing:pd::Action{};
        unsigned constructed{};
        const auto read=[&]{return std::optional(current);};
        pd::Replay request{receiver,scope,*paired,remote};
        const auto perform=[&]{return mirror.PlayerMelee(scope,now,*paired,remote,read,[]{return pd::Occupancy::Ready;},
            [&](const pd::Action& a){return pd::AttachedInfectedFinisher(remote,a);},[&](pd::Action){
                if(!pd::AdoptPlayingFinisher(request,read,[]{return true;},[&]{return now;})){
                    ++constructed;current=playing;request.result=current;request.acceptedAt=now;
                }
                return vr::Submission{request.result,false};
            },[&]{return request.acceptedAt;});};
        Require(perform()==pd::Result::Started&&perform()==pd::Result::Ignore&&constructed==unsigned(!alreadyPlaying)&&
                request.existingFinisher==alreadyPlaying,"one finisher starts or the matching active finisher is adopted");
        Require(mirror.End(scope,*end,remote),"matching owner end reached this finisher");
        ++current.generation;
        Require(!mirror.OwnsCopy(current)&&mirror.Finish(now+700,read,[](pd::Action){return true;})==pd::Result::Newer&&
                !mirror.OwnsCopy(current)&&!pd::SameContactAction(playing,current,false)&&!pd::SameContactAction(playing,current,true),
                "a delayed end and the contact filter both release a newer use of the same game allocation");
    }
    pd::Replay request{receiver,scope,*paired,remote};
    auto replaced=playing;++replaced.generation;
    unsigned reads{};
    Require(!pd::AdoptPlayingFinisher(request,[&]{return std::optional(++reads==1?playing:replaced);},
                []{return true;},[&]{return now;}),"reused allocation during readback cannot be adopted");
    Put(instance+0x1108,f.physical.handle);
    Require(!pd::AdoptPlayingFinisher(request,[&]{return std::optional(playing);},[]{return true;},[&]{return now;}),
            "the physical player's competing finisher cannot be adopted");
}
inline void Run(){
    for(bool host:{false,true}){
        Exchange(host,false);Exchange(host,true);
        Exchange(host,false,melee::BackHeadStabFinisher);
        Exchange(host,true,melee::BackHeadStabFinisher);
        Exchange(host,false,melee::BackHeadStabFinisher,false);
        finisher_owner_timing_tests::PhysicalFinisher f(host);
        const Id pistol=nr_runner::Sid("meatshield-abby-pistol-whip-finisher");
        f.seen.move.name=f.seen.last.name=f.player.move=f.enemy.move=pistol;
        f.onPlayer=f.onEnemy=f.seen.last;
        Require(!standalone::guest_combat::TerminalMove(pistol)&&f.Observe()==pd::OwnerAttachment::Attached,
                "Jackson pistol-whip keeps the verified physical action after peer death without granting a kill");
        f.player=f.enemy={0,0,0,true};f.onPlayer=f.onEnemy=pd::Action{};
        Require(f.Observe()==pd::OwnerAttachment::Released,"the owner releases the pistol-whip when both stock actors leave");
    }
    vr::History journal(true);
    const standalone::melee_query::Reading observed{melee::BackHeadStabFinisher,701,77812,true};
    journal.Note({},"copy-phase-superseded-unplayed",{},0,"target pair unavailable",pd::NeckSlice,{},{},
                 "infected script reports a different move from the partner",{},observed);
    const auto report=journal.Json(false);
    Require(report.find("\"infectedScriptAtRefusal\":{\"move\":\""+std::to_string(observed.move)+"\",\"attacker\":\"701\",\"defender\":\"77812\"}")!=std::string::npos,
            "a declined knife step retains the infected action and both script participants");
    std::puts("PASS r158 Jackson back-head finisher, paired starts and signed ends, death order and r157 compatibility on both roles");
    std::cout<<"PASS r113 late-bound infected finisher on both roles\n";
}
}
