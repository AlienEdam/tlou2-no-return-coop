#pragma once
#include "tests_r122_infected_start_frame.hpp"

namespace knife_windup_tests {
using namespace infected_start_frame_tests;
namespace dodge=standalone::player_dodge;
namespace roots=standalone::victim_roots;
inline void Exchange(bool ownerHost,bool modern,unsigned swing){
    using Frames=frame::WindupFrames;
    const auto& positions=measured[swing==2?3:4];
    ActorBuffer owner,enemy,displayed,observedEnemy,physical;
    const auto a=Address(owner.data),b=Address(enemy.data),p=Address(displayed.data),q=Address(observedEnemy.data);
    const float right=1.5f,left=-1.4f;
    Locator(a+0x100,positions.ownerPlayer,right);Locator(b+0x100,positions.ownerEnemy,left);
    Locator(p+0x100,positions.observerPlayer,left);Locator(q+0x100,positions.observerEnemy,right);
    roots::OpeningAction original{},local{},copied{};
    const auto sourceDescriptor=reinterpret_cast<std::uintptr_t>(&original);
    const auto localDescriptor=reinterpret_cast<std::uintptr_t>(&local);
    Locator(sourceDescriptor+0x50,positions.ownerPlayer,right);
    Locator(sourceDescriptor+0xa0,positions.ownerEnemy,-.75f);
    Locator(localDescriptor+0x50,positions.observerPlayer,left);
    Locator(localDescriptor+0xa0,positions.observerPlayer,left);
    const auto source=frame::ReadWindup(sourceDescriptor,a,b);
    Require(source&&source->first.position==positions.ownerPlayer&&source->second.position==positions.ownerEnemy&&
            std::abs(source->first.yaw-right)<1e-5f&&std::abs(source->second.yaw+.75f)<1e-5f,"two independent source locators");
    const auto archiveLocal=local;
    auto move=Opening(1);move.witnessedPair=true;
    move.name=swing==2?nr_runner::Sid("switchblade-light-attack-2"):nr_runner::Sid("switchblade-light-attack-3");
    move.phase={nr_runner::Sid("switchblade-dodge-back-attack-1-hit-inf"),
                nr_runner::Sid("switchblade-light-attack-2-hit-inf"),swing==2?3u:6u};
    move.windupFrames=source;
    nr_enemy::Link link{};link.host=ownerHost;link.enabled=link.connected=true;link.hostBoot=219;link.joinBoot=221;
    link.run=1;link.encounter=1;link.at=4000;auto peer=link;peer.host=!link.host;
    constexpr unsigned scope=19;
    melee::Messages sender(melee::Stream::PlayerDodges),receiver(melee::Stream::PlayerDodges);
    const join_flow::Bytes32 key{125,73};
    const auto sign=[&](join_flow::Span bytes){return join_flow::Sha(key,{bytes});};
    const auto verify=[&](join_flow::Span bytes,join_flow::Span tag){
        const auto expected=sign(bytes);return tag.size()==expected.size()&&std::equal(tag.begin(),tag.end(),expected.begin());};
    const auto ack=[&](auto bytes){return sender.Receive(bytes,link,scope,link.at,verify);};
    if(modern)receiver.Send<melee::PlayerCatalogue::IncludeWindupFrames>(peer,scope,link.at,sign,ack,true);
    else receiver.Send<melee::PlayerCatalogue::IncludeInfectedFrames>(peer,scope,link.at,sign,ack,true);
    Require(sender.SupportsWindupFrames(scope)==modern&&sender.SupportsInfectedFrames(scope),"windup negotiation keeps older contact frames");
    Require(sender.Publish(scope,link.at,move)!=0,"signed windup queued");
    std::vector<std::uint8_t> wire;
    const auto keep=[&](auto bytes){wire.assign(bytes.begin(),bytes.end());return true;};
    sender.Send(link,scope,link.at,sign,keep);
    Require(wire.size()==(modern?176u:144u),"negotiated windup payload length");
    auto damaged=wire;damaged.back()^=1;
    auto wrong=peer;++wrong.encounter;
    melee::Move got{};
    receiver.Receive(damaged,peer,scope,link.at,verify);receiver.Receive(wire,wrong,scope,link.at,verify);
    Require(!receiver.Take(scope,link.at,got),"other encounter or bad signature cannot change a windup");
    receiver.Receive(wire,peer,scope,link.at,verify);receiver.Receive(wire,peer,scope,link.at,verify);
    Require(receiver.Take(scope,link.at,got)&&got.name==move.name&&got.windupFrames==(modern?source:std::nullopt),"exact windup delivered");
    roots::Pair pair{};pair.attackerBody=p;pair.defenderBody=q;
    const auto self=Address(physical.data);
    Require(!dodge::CopyWindupDescriptor(&local,&original,got,pair,self,copied)&&
            !dodge::CopyWindupDescriptor(&local,&local,got,pair,p,copied),"unselected descriptor and local player are protected");
    const auto accepted=dodge::CopyWindupDescriptor(&local,&local,got,pair,self,copied);
    Require(accepted==modern,"only the negotiated stage uses owner locators");
    const auto selected=frame::ReadWindup(accepted?reinterpret_cast<std::uintptr_t>(&copied):localDescriptor,
                                         accepted?a:p,accepted?b:q);
    const auto equivalent=[](const frame::Frame& x,const frame::Frame& y){
        return x.position==y.position&&std::abs(x.yaw-y.yaw)<1e-5f;};
    Require(selected&&(modern?equivalent(selected->first,source->first)&&equivalent(selected->second,source->second):
            selected->first.position==positions.observerPlayer&&selected->second==selected->first),
            "stock receives each source frame or both legacy partner frames");
    Require(!receiver.Take(scope,link.at,got)&&std::memcmp(&local,&archiveLocal,sizeof(local))==0,
            "a repeated delivery cannot place twice and original game selection is unchanged");
    move.windupFrames->second.position[0]+=90.f;
    Require(!dodge::CopyWindupDescriptor(&local,&local,move,pair,self,copied),"out-of-range second frame discards the whole copy");
    move.name=nr_runner::Sid("switchblade-chest-finisher-sync");
    Require(!melee::ValidWindup(move),"an unrelated melee stage cannot carry windup locators");
    Put(sourceDescriptor+0xa0+0x10,std::numeric_limits<float>::quiet_NaN());
    Require(!frame::ReadWindup(sourceDescriptor,a,b),"an unreadable world frame cannot supply a heading");
}
inline void Run(){
    for(bool host:{false,true})for(bool modern:{false,true})for(unsigned swing:{2u,3u})Exchange(host,modern,swing);
    std::puts("PASS r125 knife windup locators in both directions, two switchblade stages and legacy control");
}
}
