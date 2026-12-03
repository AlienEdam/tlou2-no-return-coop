#pragma once
#include "tests_contextual_dodge_motion.hpp"
#include "tests_tw_root_hardware.hpp"
#include <cstdio>

namespace r98_dodge_targets {
using namespace contextual_dodge_motion_tests;
namespace vr=standalone::victim_roots;

// Consecutive published owner locator samples in r98's episode 11, translated
// to a local origin. Relative distances and Y-axis body rotations are preserved.
struct Step {float x,y,z,qy,qw;};
inline constexpr Step jackson[]{
    {0.f,0.f,0.f,-.727099121f,.686532557f},{-.00293f,.00544548f,.035766f,-.742778718f,.669537067f},
    {-.00659f,.00985527f,.077270f,-.756058455f,.654504061f},{-.01013f,.01174545f,.115982f,-.769976914f,.638071597f},
    {-.01440f,.01358605f,.150299f,-.782552481f,.622584581f},{-.01916f,.01560784f,.187546f,-.793179512f,.608987749f},
    {-.02404f,.01768303f,.225799f,-.802454710f,.596712828f},{-.02807f,.01941876f,.258133f,-.815426171f,.578861177f},
    {-.03222f,.02120590f,.291458f,-.823268950f,.567651451f},{-.03649f,.02303982f,.325531f,-.833726048f,.552178025f},
    {-.04101f,.02497200f,.361359f,-.841692746f,.539956689f},{-.04467f,.02653694f,.390350f,-.851986766f,.523563266f},
    {-.04858f,.02822113f,.421738f,-.859255552f,.511546433f},{-.05224f,.02979183f,.450912f,-.866955042f,.498386204f}
};

struct StockAction {
    Fixture& f;
    Id name{};
    void Select(){
        f.SetAction(name,rootLineage);
        f.Rows(true,false);
        Put(Address(f.definition)+0x68,Address(f.playerRow));
        auto attacker=f.replica.handle,defender=f.enemyHandle;
        // The constructor initializes a pointer and 32-bit generation in each
        // 16-byte slot. The final four bytes are not part of retail identity.
        attacker.reserved=0xf123ab98;defender.reserved=0x769afde4;
        Put(Address(f.action)+0x1108,attacker);Put(Address(f.action)+0x1118,defender);
    }
    std::optional<replay::Action> Read(const replay::Pair& p)const{
        const auto seen=paired::detail::Observe(f.image.base,p.attackerBody);
        if(seen.state==paired::State::Unverified)return std::nullopt;
        if(!seen.action.live)return replay::Action{};
        std::uintptr_t def{};Id selected{};
        if(!mem::Read(seen.action.live+0xe90,def)||!def||!mem::Read(def,selected))return std::nullopt;
        return vr::AcceptedAction(seen.action.live,selected);
    }
};

// Only the retail constructor and occupancy queries are supplied by the
// fixture. The signed publisher, accept/renew lifecycle, movement receiver,
// native setter/competing cache writer and pose dispatcher are production.
inline constexpr Id recorded=0xec497df42bf502cbULL,newStanding=0x95e3966fb982bc62ULL,
                    newTwoHand=0x08867d31789fde23ULL,exhausted=0x13ddb1e30858f5fcULL;
inline void OneRole(bool sourceGuest,Id moveName){
    Fixture f;NativeLease native(f,sourceGuest);StockAction stock{f,moveName};
    const auto originalOwner=replay::owner;const bool originalObserving=replay::observing.load();
    struct Restore {replay::Owner o;bool seen;~Restore(){replay::owner=o;replay::observing=seen;}} restored{originalOwner,originalObserving};
    replay::ClearOwner();replay::mirror={};
    nr_enemy::View mapped{};mapped.key={native.link.run,native.link.encounter,1,8410816843716098218ULL,enemyId,0};mapped.peerId=enemyId;
    mapped.paired=mapped.alive=mapped.peerAlive=true;
    const replay::Pair local{mapped.key,enemyId,{f.physical.handle,701},f.proof.enemy,Address(f.physical.object),Address(f.enemy)};
    const replay::Pair remote{mapped.key,enemyId,f.proof.player,f.proof.enemy,f.actor,Address(f.enemy)};
    const auto now=GetTickCount64();auto sender=native.link;sender.host=!native.link.host;
    melee::Messages outgoing(melee::Stream::PlayerDodges),incoming(melee::Stream::PlayerDodges);
    const join_flow::Bytes32 key{29,98};
    const auto sign=[&](join_flow::Span data){return join_flow::Sha(key,{data});};
    const auto verify=[&](join_flow::Span data,join_flow::Span tag){
        const auto expected=sign(data);return tag.size()==expected.size()&&std::equal(tag.begin(),tag.end(),expected.begin());};
    const auto deliver=[&](auto packet){return incoming.Receive(packet,native.link,f.scope,now,verify);};
    if(melee::AdditionalContextualDodge(moveName)){
        const auto offer=[&](auto packet){return outgoing.Receive(packet,sender,f.scope,now,verify);};
        incoming.Send(native.link,f.scope,now,sign,offer,true);
    }
    // Feed the same constructor descriptor the owner hook decodes after stock succeeds.
    Put(Address(f.physical.object)+0xc0,Id{701});
    alignas(16) std::array<std::byte,0x410> params{};
    const auto at=Address(params);f.definition[0]=stock.name;
    const auto offered=moveName==newStanding?mem::Handle{}:moveName==exhausted?f.replica.handle:f.enemyHandle;
    Put(at,Address(f.definition));Put(at+8,f.physical.handle);Put(at+24,offered);Put(at+0x3c0,rootLineage);
    const auto selected=vr::ReadDescriptor(params.data(),true);
    Require(selected.a==local.attackerBody&&selected.b==mem::Resolve(offered)&&selected.name==stock.name,"retail owner descriptor preserves a supplied, omitted or redirected target");
    const auto lookup=[&](Id id){return id==enemyId?mapped:nr_enemy::View{};};
    const auto validate=[&](const replay::Pair& p,Id){return p==local&&melee::Bound(mapped)&&p.attacker.Matches(p.attackerBody)&&p.defender.Matches(p.defenderBody);};
    unsigned stockCalls{};
    const auto nativeStart=[&](mem::Handle attacker,mem::Handle target){
        ++stockCalls;f.SetAction(stock.name,rootLineage);Put(Address(f.definition)+0x68,Address(f.playerRow));
        attacker.reserved=0x7d;target.reserved=0x8b;
        Put(Address(f.action)+0x1108,attacker);Put(Address(f.action)+0x1118,target);return Address(f.action);
    };
    const auto choose=[&](mem::Handle actor,mem::Handle target){
        return replay::CommitOwner(params.data(),selected,sender,f.scope,[&]{return nativeStart(actor,target);},[&]{return now;},lookup,validate,outgoing);
    };
    auto stale=f.enemyHandle;++stale.generation;
    const auto refused=[&](mem::Handle actor,mem::Handle target){
        const auto calls=stockCalls;Require(choose(actor,target)==Address(f.action)&&stockCalls==calls+1&&!replay::observing,"stock starts once and an unverified selected pair stays unpublished");
    };
    refused(f.physical.handle,{});refused(f.physical.handle,stale);refused(f.physical.handle,f.replica.handle);
    refused(f.replica.handle,f.enemyHandle);mapped.alive=false;refused(f.physical.handle,f.enemyHandle);mapped.alive=true;
    const auto before=stockCalls;
    Require(choose(f.physical.handle,f.enemyHandle)==Address(f.action)&&stockCalls==before+1&&replay::observing,"real completed selection publishes the mapped, current target");
    outgoing.Send(sender,f.scope,now,sign,deliver);
    melee::Move request{};Require(incoming.Take(f.scope,now,request)&&request.witnessedPair&&request.name==stock.name,"owner selection must reach the peer on the signed witnessed path");
    const auto read=[&](const replay::Pair& p){return stock.Read(p);};
    const auto fight=[](const replay::Pair&){return replay::Occupancy::Ready;};
    const auto noTwoTracks=[](const replay::Pair&,const replay::Action&){return false;};
    const auto bound=[&](const replay::Pair& p){return p==remote&&p.attacker.Matches(p.attackerBody)&&p.defender.Matches(p.defenderBody);};
    const auto tick=[&]{replay::MaintainObserver(native.link,GetTickCount64(),bound,read,fight,noTwoTracks,[](const auto&,const auto&){return false;});};
    f.Rows(false);
    const auto result=replay::mirror.PlayerMelee(f.scope,now,request,remote,[&]{return read(remote);},[&]{return fight(remote);},
        [&](const auto& a){return noTwoTracks(remote,a);},[&](const replay::Action&){
            stock.Select();return vr::Submission{vr::AcceptedAction(Address(f.action),stock.name),false};},[&]{return now;});
    Require(result==replay::Result::Started,"the observer's native constructor accepted the signed evasion");
    tick();
    const auto mode=[&]{return owner::Mode(f.actor,GetTickCount64());};
    Require(mode()==owner::RootMode::ContextualDodge,"actual one-track dodge against a separately bound runner must place the owner locator");
    move::peer.Configure({});move::peer.Reset();
    namespace hardware=tw_root_hardware_tests;
    const std::array<float,6> unit{1,1,1,0,0,0};
    const auto restRig=hardware::math::MatrixFromAffine({hardware::ToPose(Fixture::still),unit});
    hardware::RigConsumer rig(Fixture::still,restRig);
    unsigned seq=0,interior{},poses{};Body first{},last{};
    for(unsigned i=0;i<8+std::size(jackson);++i){
        tick();
        const auto& s=jackson[i<8?0:i-8];const Body sent{{3.f+s.x,s.y,2.f+s.z,1,0,s.qy,0,s.qw}};
        const auto drawn=f.DrawSigned(sourceGuest,++seq,sent,GetTickCount64());
        if(!drawn.locatorValid)continue;
        const auto access=owner::Access(f.actor,GetTickCount64());
        Require(access.mode==owner::RootMode::ContextualDodge,"signed locator ownership survives successive native script ticks");
        ++poses;last=f.Place(drawn.locator,access,GetTickCount64());f.DrawGraph(true);
        rig(f.actor,reinterpret_cast<const void*>(f.image.base+commit::Cache+sizeof(commit::Frame)));
        Put(Address(f.graph.fg)+0x40,rig.presented);
        move::Locator sampled{};
        Require(standalone::animation::TraceSkeleton(f.actor,sampled)&&
                std::abs(sampled.position[0]-last.v[0])<.001f&&std::abs(sampled.position[2]-last.v[2])<.001f,
                "the stock-cache consumer and the production skeleton sampler see the placed partner during the dodge");
        if(i==8)first=last;
        if(i>9&&last.v[2]>first.v[2]+.01f)++interior;
    }
    Require(interior>=6&&poses>=14&&last.v[2]>first.v[2]+.20f,"an authentic moving owner segment translates on the observer before handback");
    const auto requireBlocked=[&]{Require(!f.Selected()&&mode()==owner::RootMode::Blocked,"a replaced action, role or competing participant must revoke the committed root");};
    const auto restore=[&]{stock.Select();tick();Require(mode()==owner::RootMode::ContextualDodge,"a fully verified action remains eligible on both roles");};
    auto wrong=f.enemyHandle;++wrong.generation;Put(Address(f.action)+0x1118,wrong);requireBlocked();restore();
    Put(Address(f.action)+0x1118,f.physical.handle);requireBlocked();restore();
    Put(Address(f.action)+0x1108,f.enemyHandle);requireBlocked();restore();
    Put(Address(f.action)+0x1118,mem::Handle{});requireBlocked();restore();
    Put(Address(f.action)+0x10f0,Address(f.enemyRow));Put(Address(f.enemyRow)+0x1c0,mem::Handle{});requireBlocked();
    Put(Address(f.enemyRow)+0x1c0,f.enemyHandle);restore();
    Put(Address(f.action)+0x10e8,std::uintptr_t{});Put(Address(f.action)+0x10f0,Address(f.playerRow));requireBlocked();restore();
    Put(Address(f.definition)+0x70,Address(f.enemyRow));requireBlocked();Put(Address(f.definition)+0x70,std::uintptr_t{});restore();
    Put(Address(f.definition)+0x120,Address(f.enemyRow));requireBlocked();Put(Address(f.definition)+0x120,std::uintptr_t{});restore();
    f.definition[0]=melee::DodgeBackCounter;requireBlocked();tick();
    Require(mode()!=owner::RootMode::ContextualDodge,"the real renewal path releases a superseding counter");
    restore();++f.actionSlot[1];requireBlocked();--f.actionSlot[1];restore();
    const auto newName=Id{0x4ba5d76b82936261ULL};f.SetAction(newName,{35,0,92});requireBlocked();tick();
    Require(mode()!=owner::RootMode::ContextualDodge,"the native player strike retains gameplay control");
    restore();Put(Address(f.controller)+0x130,std::uintptr_t{});requireBlocked();tick();
    Require(mode()==owner::RootMode::Ordinary,"ordinary placement resumes after the native dodge exits");
    const auto row=standalone::player_dodge_placements::history;
    const auto& reported=row.rows[(row.next+row.rows.size()-1)%row.rows.size()];
    Require(reported.episode==request.episode&&reported.actionHandleFrames>=14&&!reported.animatedPairFrames,
            "successful measured placements identify the exact single-animated-player action path");
}
inline void Capability(bool sourceHost){
    const auto now=GetTickCount64();const Id scope=27;
    nr_enemy::Link sender{71,73,3,1,now,true,sourceHost,true},receiver=sender;receiver.host=!sourceHost;
    melee::Messages out(melee::Stream::PlayerDodges),in(melee::Stream::PlayerDodges);
    const join_flow::Bytes32 key{29,98};const auto sign=[&](join_flow::Span data){return join_flow::Sha(key,{data});};
    const auto verify=[&](join_flow::Span data,join_flow::Span tag){const auto expected=sign(data);
        return tag.size()==expected.size()&&std::equal(tag.begin(),tag.end(),expected.begin());};
    auto legacy=Opening(0);legacy.witnessedPair=true;legacy.name=recorded;
    auto extra=legacy;extra.name=newStanding;
    Require(!out.Publish(scope,now,extra)&&!in.Publish(scope,now,extra),"upgraded peers wait for verified capability in both roles");
    Require(out.Publish(scope,now,legacy)!=0,"the original signed evasion never waits for the new catalogue");
    std::vector<std::uint8_t> cap;
    const auto save=[&](auto p){cap.assign(p.begin(),p.end());return true;};
    in.Send(receiver,scope,now,sign,save,true);
    Require(cap.size()==72&&cap[6]==2,"NRD1 catalogue advert is an empty signed receipt");
    auto corrupt=cap;corrupt.back()^=1;
    Require(out.Receive(corrupt,sender,scope,now,verify)&&!out.Publish(scope,now,extra),"corrupted catalogue advertisement is inert");
    auto wrong=sender;++wrong.run;
    Require(out.Receive(cap,wrong,scope,now,verify)&&!out.Publish(scope,now,extra),"another signed run cannot advertise for the current dodge stream");
    Require(out.Receive(cap,sender,scope,now,verify)&&!out.wireAcknowledged&&out.Publish(scope,now,extra),"an advert opens only new publication without acknowledging older moves");
    const auto forward=[&](auto p){return in.Receive(p,receiver,scope,now,verify);};
    std::vector<std::uint8_t> firstAck,secondAck;
    const auto back=[&](auto p){firstAck.assign(p.begin(),p.end());return out.Receive(p,sender,scope,now,verify);};
    melee::Move delivered{};
    out.Send(sender,scope,now,sign,forward);
    Require(in.Take(scope,now,delivered)&&delivered.name==recorded,"ordinary signed move remains at the front of the reliable queue");
    in.Send(receiver,scope,now,sign,back);
    out.Send(sender,scope,now,sign,forward);
    Require(in.Take(scope,now,delivered)&&delivered.name==newStanding,"catalogued evasion follows the older ACK");
    const auto drop=[&](auto p){secondAck.assign(p.begin(),p.end());return true;};
    in.Send(receiver,scope,now,sign,drop);
    Require(secondAck.size()==72&&out.wireAcknowledged==1,"new-only action remains pending when its first ACK is dropped");
    auto future=secondAck;std::fill(future.begin()+32,future.begin()+40,std::uint8_t{0xff});
    const auto tag=sign(join_flow::Span(future).first(40));std::copy(tag.begin(),tag.end(),future.begin()+40);
    Require(out.Receive(firstAck,sender,scope,now,verify)&&out.Receive(future,sender,scope,now,verify)&&out.wireAcknowledged==1,"duplicate and future signed ACKs cannot pop the active serial");
    out.Send(sender,scope,now+36,sign,forward);
    Require(!in.Take(scope,now+36,delivered),"retried valid datagram does not replay the same dodge");
    in.Send(receiver,scope,now+36,sign,back);
    Require(out.wireAcknowledged==2,"both actual movement receipts were acknowledged once after loss");
    Require(!out.Publish(scope+1,now,extra)&&out.Publish(scope+1,now,legacy),"a scope change forgets capability and immediately accepts established actions");
    Require(out.Receive(cap,wrong,scope+1,now,verify)&&!out.Publish(scope+1,now,extra),"old-run advertisement cannot qualify a new encounter");
    auto sameTupleNewRole=sender;sameTupleNewRole.host=!sameTupleNewRole.host;
    Require(standalone::enemies::ScopeChanged(sender,sameTupleNewRole)&&!standalone::enemies::ScopeChanged(sender,sender),"changing only role rolls the publication scope");
    Require(out.Receive(cap,sameTupleNewRole,scope+2,now,verify)&&!out.Publish(scope+2,now,extra)&&out.Publish(scope+2,now,legacy),"an advertisement from the old role cannot reenable new-only moves after a same-tuple role swap");
}
inline void FirstAdvertisementLost(){
    Id at=9000;const Id scope=44;
    nr_enemy::Link host{81,82,13,6,at,true,true,true},guest=host;guest.host=false;
    melee::Messages a(melee::Stream::PlayerDodges),b(melee::Stream::PlayerDodges);
    const join_flow::Bytes32 key{30,98};const auto sign=[&](join_flow::Span data){return join_flow::Sha(key,{data});};
    const auto verify=[&](join_flow::Span data,join_flow::Span tag){const auto expected=sign(data);return tag.size()==expected.size()&&std::equal(tag.begin(),tag.end(),expected.begin());};
    unsigned lost{};const auto drop=[&](auto p){Require(p[6]==2,"only idle catalogue announcements should be emitted");++lost;return true;};
    a.Send(host,scope,at,sign,drop,true);b.Send(guest,scope,at,sign,drop,true);
    auto fresh=Opening(0);fresh.name=newTwoHand;fresh.witnessedPair=true;
    Require(lost==2&&!a.Publish(scope,at,fresh)&&!b.Publish(scope,at,fresh),"losing both peers' first ads discards only the unnegotiated opening");
    at+=1999;host.at=guest.at=at;
    a.Send(host,scope,at,sign,drop,true);b.Send(guest,scope,at,sign,drop,true);
    Require(lost==2,"idle capability retry respects its normal interval");
    ++at;host.at=guest.at=at;
    const auto toA=[&](auto p){return a.Receive(p,host,scope,at,verify);};
    const auto toB=[&](auto p){return b.Receive(p,guest,scope,at,verify);};
    a.Send(host,scope,at,sign,toB,true);b.Send(guest,scope,at,sign,toA,true);
    melee::Move got{};
    Require(!a.Take(scope,at,got)&&!b.Take(scope,at,got)&&!a.wireSent&&!b.wireSent,"after the handshake no expired dodge is resurrected");
    Require(a.Publish(scope,at,fresh)!=0&&b.Publish(scope,at,fresh)!=0,"both new peers accept fresh authored evasions once the retry arrives");
    a.Send(host,scope,at,sign,toB);b.Send(guest,scope,at,sign,toA);
    Require(a.Take(scope,at,got)&&got.name==newTwoHand&&b.Take(scope,at,got)&&got.name==newTwoHand,"both signed directions work following packet loss");
}
inline void Run(){
    for(bool sourceGuest:{false,true}){
        for(const auto move:{recorded,newStanding,newTwoHand,exhausted})OneRole(sourceGuest,move);
        Capability(!sourceGuest);
    }
    FirstAdvertisementLost();
    std::puts("PASS r98 authored single-player dodge targets on both observers");
    std::puts("PASS 122 additional authored dodge variants negotiate signed NRD1 without delaying legacy moves");
}
}
