#pragma once
#include "tests_infected_finisher_handoff.hpp"

namespace player_free_swing_tests {
using namespace contextual_dodge_motion_tests;
namespace pd=standalone::player_dodge;
namespace vr=standalone::victim_roots;
namespace parts=standalone::player_melee_participants;
namespace guard=standalone::r20_off_guard;
constexpr Id club=nr_runner::Sid("abby-1h-blunt-light-1"),knife=nr_runner::Sid("switchblade-sprinting-attack-1");

// The local constructor return, clock and encounter roster are fixtures. The action
// observer, authenticated channel, participant preparation and receiver use production code.
inline void Exercise(bool hosting,Id name){
    Fixture f;NativeLease session(f,!hosting);
    struct Restore {
        pd::Owner old=pd::owner;bool active=pd::observing;
        ~Restore(){pd::owner=old;pd::observing=active;}
    } restore;
    pd::ClearOwner();
    auto receiver=session.link,sender=receiver;sender.host=hosting;
    Id now=GetTickCount64(),scope=f.scope.load();
    const Id playerId=701,localMob=hosting?34253:77812,peerMob=hosting?77812:34253;
    const auto player=Address(f.physical.object),enemy=Address(f.enemy),ownerAction=Address(f.action);
    Put(player+0xc0,playerId);Put(enemy+0xc0,localMob);
    nr_enemy::View roster{};roster.key={sender.run,sender.encounter,1,standalone::runner_swing::Spawner,localMob,0};
    roster.peerId=peerMob;roster.paired=roster.alive=roster.peerAlive=true;
    const pd::Pair physical{{},0,{f.physical.handle,playerId},{},player,0};
    const pd::Pair displayed{{},0,f.proof.player,{},f.actor,0};
    const pd::Pair boundPair{roster.key,peerMob,physical.attacker,{f.enemyHandle,localMob},player,enemy};
    const auto table=f.image.base+guard::InfectedTable,field=table+guard::OffGuardSlot;
    Require(VirtualAlloc(reinterpret_cast<void*>(field&~std::uintptr_t{4095}),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,"infected class fixture");
    Put(field,f.image.base+guard::OffGuardRva);Put(enemy,table);
    melee::Messages tx{melee::Stream::PlayerDodges},rx{melee::Stream::PlayerDodges};
    const auto sign=[](auto b){return ej::Hmac(r41_wound_tests::PairKey(),b);};
    const auto verify=[&](auto b,auto tag){const auto mac=sign(b);return std::equal(tag.begin(),tag.end(),mac.begin());};
    const auto deliver=[&]()->std::optional<melee::Move>{
        sender.at=receiver.at=now;
        const auto forward=[&](auto bytes){
            std::vector<std::uint8_t> damaged(bytes.begin(),bytes.end());damaged.back()^=1;
            rx.Receive(damaged,receiver,scope,now,verify);auto wrong=receiver;++wrong.run;
            rx.Receive(bytes,wrong,scope,now,verify);
            melee::Move none;Require(!rx.Take(scope,now,none),"bad signature and another encounter declined");
            rx.Receive(bytes,receiver,scope,now,verify);return rx.Receive(bytes,receiver,scope,now,verify);
        };
        const auto ack=[&](auto bytes){return tx.Receive(bytes,sender,scope,now,verify);};
        tx.Send(sender,scope,now,sign,forward);rx.Send(receiver,scope,now,sign,ack);
        melee::Move one,extra;if(!rx.Take(scope,now,one))return {};
        Require(!rx.Take(scope,now,extra),"duplicate packet has no second playback");return one;
    };
    std::vector<std::uint8_t> oldCap,newCap;
    const auto advertise=[&](auto p){(p[6]==2?oldCap:newCap).assign(p.begin(),p.end());return true;};
    rx.Send<melee::PlayerCatalogue::IncludeFreeSwings>(receiver,scope,now,sign,advertise,true);
    Require(oldCap.size()==72&&newCap.size()==72&&newCap[6]==3,"old and new capability receipts");
    tx.Receive(oldCap,sender,scope,now,verify);
    vr::OpeningAction descriptor{};descriptor.definition=Address(f.definition);descriptor.actors[0]=physical.attacker.handle;
    const auto raw=reinterpret_cast<std::uintptr_t>(&descriptor);
    constexpr Lineage opening{103,0,91},selected{103,1,91},observerLine{67,3,48};
    const auto commit=[&](Id move,mem::Handle offered,mem::Handle attached,Lineage step,bool started=true){
        f.definition[0]=move;Put(Address(f.definition)+0x10,nr_runner::Sid("melee-player-swing-free"));
        Put(Address(f.definition)+0x68,Address(f.playerRow));descriptor.actors[1]=offered;Put(raw+0x3c0,step);
        unsigned calls{};
        pd::CommitOwner(&descriptor,vr::ReadDescriptor(&descriptor,true),sender,scope,[&]()->std::uintptr_t{
            ++calls;if(!started)return 0;
            f.SetAction(move,step);Put(ownerAction+0x1108,physical.attacker.handle);Put(ownerAction+0x1118,attached);return ownerAction;
        },[&]{return now;},[&](Id id){return id==localMob?roster:nr_enemy::View{};},
        [&](const pd::Pair& p,Id){return p==physical||p==boundPair;},tx);
        Require(calls==1,"source game received each original constructor once");
    };
    commit(name,{},{},opening);Require(!deliver()&&!pd::observing,"older peer keeps the original stream");
    tx.Receive(newCap,sender,scope,now,verify);
    descriptor.actors[2]={0,9};commit(name,{},{},opening);descriptor.actors[2]={};
    commit(name,{},f.enemyHandle,opening);commit(name,{},{},opening,false);
    Require(!deliver()&&!pd::observing,"stale extra participant, selected target and declined start have no targetless episode");
    commit(name,{},{},opening);commit(name,{},{},opening);
    const auto first=deliver();Require(first&&melee::FreeSwing(*first)&&!first->ended,"accepted opening arrived without an enemy");
    {
        alignas(16) std::array<std::byte,0x628> mob{};
        alignas(16) std::array<std::byte,0x48> hit{};const auto body=Address(mob),event=Address(hit);
        std::array<std::uintptr_t,2> slot{0,body};const mem::Handle target{Address(slot),81};
        Put(body+0x80,target.slot);Put(body+0x94,target.generation);Put(body+0xc0,localMob);
        Put(body+0x610,body+0x180);Put(event+8,displayed.attacker.handle);Put(event+0x18,1u);Put(event+0x40,15.f);
        const auto find=[&](Id id){return id==localMob?roster:nr_enemy::View{};};
        const auto eligible=[&]{return pd::FreeSwingContactTarget(event,body,find);};
        Require(eligible()&&!pd::FreeSwingContactTarget(event,player,find),"only replica melee on the enemy is eligible for suppression");
        Put(event+8,physical.attacker.handle);Require(!eligible(),"physical player's damage is separate");
        Put(event+8,displayed.attacker.handle);Put(event+0x18,0u);Require(!eligible(),"gunshot is separate");
        Put(event+0x18,1u);roster.friendly=true;Require(!eligible(),"friendly actor is separate");roster.friendly=false;
        const auto old=standalone::enemies::applyingHostHealth;standalone::enemies::applyingHostHealth=localMob;
        const bool confirmed=eligible();standalone::enemies::applyingHostHealth=old;
        Require(!confirmed,"confirmed health application passes");
    }
    const auto local=Address(f.childAction);f.childAction=f.action;
    auto localDef=f.definition;Put(local+0xe90,Address(localDef));Put(local+0xd18,observerLine);
    Put(local+0x1108,displayed.attacker.handle);Put(local+0x1118,mem::Handle{});
    const auto localAction=vr::AcceptedAction(local,name);
    Require(pd::AttachedFreeSwing(displayed,localAction)&&!pd::AttachedFreeSwing(physical,localAction),"action verifies only on the displayed partner");
    vr::OpeningAction output{};output.definition=Address(localDef);output.actors[0]=displayed.attacker.handle;
    alignas(16) std::array<std::byte,0x4ac0> search{};
    const auto params=Address(search),row=params+0x40;
    Put(row+0x49c0,1u);Put(row+parts::snapshot::RowBytes,std::uint8_t{1});
    Put(row+parts::snapshot::HandleOffset,displayed.attacker.handle);Put(params+0x4a40,name);
    parts::Copies copies{};
    const auto prepare=[&]{return parts::PreparePair(params,displayed,name,copies,[]{return true;},
        [&](void*,unsigned){Put(row+0x1266,std::uint8_t{1});},parts::PartnerRole::SoleAttacker);};
    Require(prepare()==parts::State::Ready&&!parts::Roles(row).attacker,"only the single-attacker search accepts one row");
    Put(row+0x49c0,2u);Require(prepare()==parts::State::Unavailable,"a foreign second row is preserved");Put(row+0x49c0,1u);
    Put(row+parts::snapshot::RowBytes,std::uint8_t{2});Require(prepare()==parts::State::Unavailable,"a single defender is preserved");
    Put(row+parts::snapshot::RowBytes,std::uint8_t{1});
    pd::Mirror mirror;pd::Action live{};unsigned starts{};
    const auto read=[&]{return std::optional(live);};
    const auto attached=[&](const pd::Action& a){return pd::AttachedFreeSwing(displayed,a);};
    const auto play=[&](pd::Mirror& m,const melee::Move& move){
        pd::Replay request{receiver,scope,move,displayed};request.selectedOpening=&output;
        return m.FreeOpening(scope,now,move,displayed,read,attached,[&]{
            pd::CommitFreeSelection(request,&output,[]{return true;},[&]{++starts;return local;},[&]{return now;});
            live=request.result;return vr::Submission{request.result,!request.decided};
        },[&]{return request.acceptedAt;});
    };
    pd::Replay bad{receiver,scope,*first,displayed};bad.selectedOpening=&output;
    output.actors[1]=f.enemyHandle;
    Require(!pd::CommitFreeSelection(bad,&output,[]{return true;},[&]{++starts;return local;},[&]{return now;}),"unexpected defender blocked");
    output.actors[1]={};bad={receiver,scope,*first,displayed};bad.selectedOpening=&descriptor;
    Require(!pd::CommitFreeSelection(bad,&output,[]{return true;},[&]{++starts;return local;},[&]{return now;}),"unrelated descriptor blocked");
    Require(play(mirror,*first)==pd::Result::Started&&play(mirror,*first)==pd::Result::Ignore&&starts==1,"one local stock opening");
    pd::Mirror adoption;
    Require(play(adoption,*first)==pd::Result::AlreadyPlaying&&starts==1,"adopt exact active opening");
    auto later=*first;++later.episode;
    Require(play(adoption,later)==pd::Result::Wait&&starts==1,"new episode cannot borrow preceding identical swing");
    live.name=pd::NeckSlice;
    Require(play(adoption,later)==pd::Result::Wait&&starts==1,"unrelated partner action preserved");
    live=localAction;const unsigned clubDuration=hosting?735u:766u;
    now+=name==knife?400:clubDuration;
    if(name==knife){
        commit(pd::NeckSlice,f.enemyHandle,f.enemyHandle,selected);
        const auto paired=deliver();
        Require(paired&&paired->name==pd::NeckSlice&&paired->precedingSwing==first->episode&&paired->episode>first->episode&&
                !paired->phase.index&&paired->witnessedPair&&paired->hostId==34253&&paired->guestId==77812,"signed neck slice names the earlier free swing");
        const auto slot=reinterpret_cast<std::uintptr_t>(&output)+0x3c0;Lineage borrowed{};unsigned calls{};
        const auto stock=[&](){++calls;mem::Read(slot,borrowed);return Id{38};};
        Put(slot,Lineage{500,1,4});
        Require(!pd::StartAfterFree(&output,mirror.accepted,read,attached,stock)&&!calls,"an unrelated selected sequence is preserved");
        Put(slot,Lineage{});
        Require(pd::StartAfterFree(&output,mirror.accepted,read,attached,stock)==38&&vr::Follows(borrowed,observerLine),"borrow only the observer's live sequence");
        Lineage after{};Require(mem::Read(slot,after)&&after==Lineage{},"original search restored");
        live={};pd::StartAfterFree(&output,mirror.accepted,read,attached,stock);
        Require(borrowed==Lineage{}&&calls==2,"missed opening retains ordinary targeted playback");
        now+=300;Require(pd::EndOwner(sender,now,tx),"paired owner release");
        const auto end=deliver();Require(end&&end->ended&&end->precedingSwing==first->episode&&end->playedMs==300,"paired clock begins at selection");
    }else{
        Require(pd::EndOwner(sender,now,tx),"club owner release");const auto end=deliver();
        Require(end&&end->playedMs==clubDuration&&mirror.End(scope,*end,displayed),"end carries the measured Jackson club duration");
        auto active=mirror;
        unsigned canceled{};const auto cancel=[&](pd::Action){++canceled;return true;};
        Require(mirror.Finish(now-100,read,cancel)==pd::Result::Held&&!canceled,"copy retains measured duration");
        ++live.generation;
        Require(mirror.Finish(now,read,cancel)==pd::Result::Newer&&!canceled,"late end preserves a reused allocation");
        live=localAction;
        Require(active.Finish(now,read,cancel)==pd::Result::Ended&&canceled==1,"release the accepted club opening at its measured end");
        auto relocated=physical;relocated.attackerBody=f.actor;
        pd::FollowFreeAttacker(relocated,enemy);Require(relocated.attackerBody==f.actor,"another entity cannot replace the attacker");
        pd::FollowFreeAttacker(relocated,player);Require(relocated==physical,"follow the same actor at its verified address");
    }
    Require(!tx.SupportsFreeSwing(scope+1),"a different encounter must negotiate support");
}
inline void Run(){
    for(bool host:{false,true})for(Id name:{club,knife})Exercise(host,name);
    std::cout<<"PASS r114 signed free player swings and infected finisher handoff on both roles\n";
}
}
