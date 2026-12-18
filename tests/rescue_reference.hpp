#pragma once
#include "rescue_event.hpp"
#include "../src/rescue_reference_native.hpp"

namespace rescue_reference_tests {
using namespace rescue_condition_tests;
using rescue_route_tests::Require;
namespace rr=standalone::rescue_reference;
namespace rn=standalone::rescue_event_native;
namespace mem=native_join::native;
template<class T> W Address(T& v){return reinterpret_cast<W>(&v);}
inline W actor{};
inline W __fastcall Resolve(W cursor,unsigned type,unsigned flags){
    Require(cursor==13&&type==7&&!flags,"argument forwarding");SetLastError(811);return actor;
}
inline W __fastcall Definition(W action){SetLastError(812);return action+17;}
inline W __fastcall Player(){SetLastError(813);return actor;}
inline void Lookup(){
    Require(rc::frames.Prepare(),"reference fiber");
    rc::Frame f{};auto* ptr=&f;
    auto* previous=rc::frames.Current();rc::frames.Set(&ptr);++rc::NrRescueFrameCount;
    const auto resolve=std::exchange(rn::attackActor,&Resolve);
    const auto definition=std::exchange(rn::attackDefinition,&Definition);
    const auto player=std::exchange(rn::contextPlayer,&Player);
    std::array<W,32> body{};actor=Address(body);body[24]=702;
    const unsigned gen=54;std::memcpy(reinterpret_cast<char*>(body.data())+0x94,&gen,4);
    auto& r=f.reference;r.seed.host=true;r.seed.ids={701,707,702};r.seed.sample=[](rr::Row&){};
    auto enter=[&](unsigned pc){
        for(unsigned i=0;i<std::size(rc::Calls);++i)if(rc::Calls[i].pc==pc){f.callIndex=i;return;}
        throw std::runtime_error("reference PC");
    };
    enter(401);
    Require(rn::AttackActor(13,7,0)==actor&&!r.first.id,"unverified root ignored");
    f.obs.rootMatched=true;
    Require(rn::AttackActor(13,7,0)==actor&&GetLastError()==811&&r.first.id==702&&r.first.generation==54,"resolved enemy return");
    Require(rn::AttackDefinition(150)==167&&GetLastError()==812&&r.first.instance==150&&r.first.definition==167,"native definition");
    enter(406);actor=0;Require(!rn::AttackActor(13,7,0)&&r.second.resolved==0&&!r.second.id,"second lookup null");
    enter(416);actor=Address(body);
    for(W id:{701,707}){
        body[24]=id;
        Require(rn::ContextPlayer()==actor&&GetLastError()==813&&r.playerId==id&&r.playerGeneration==gen,"context return");
        Require(std::string_view(r.seed.Role(id))==(id==701?"player":"partner copy"),"player classification");
    }
    enter(421);body[24]=701;rn::ContextPlayer();Require(r.playerId==707,"unrelated player read ignored");
    rn::attackActor=resolve;rn::attackDefinition=definition;rn::contextPlayer=player;
    --rc::NrRescueFrameCount;rc::frames.Set(previous);
}
inline void Controllers(){
    namespace paired=standalone::tw_player_paired;
    namespace getter=standalone::melee_getter;
    std::array<std::array<W,0x3200/8>,3> bodies{};
    std::array<std::array<W,2>,4> slots{};
    std::array<W,0x1200/8> action{};
    std::array<W,0xf00/8> table{};
    std::array<W,32> npcTable{},agent{},data{},definition{},resource{};
    std::array<std::array<W,64>,3> controllers{},rows{};
    std::array<mem::Handle,2> seats{};
    const auto old=std::exchange(mem::game,Address(seats)-0x41227b0);
    const auto put=[](W at,auto v){std::memcpy(reinterpret_cast<void*>(at),&v,sizeof v);};
    rr::Row r{};auto& k=r.seed;k.host=true;k.ids={701,707,702};
    const W a=Address(action);slots[3][1]=a;put(a+0x94,77u);
    const mem::Handle actionHandle{Address(slots[3]),77,0};
    for(unsigned i=0;i<3;++i){
        const auto b=Address(bodies[i]),c=Address(controllers[i]);
        slots[i][1]=b;k.handles[i]={Address(slots[i]),41+i,0};put(b+0x94,41+i);put(b+0xc0,k.ids[i]);
        if(i<2){
            seats[i]=k.handles[i];put(b,mem::game+standalone::tw_player_locator::PlayerVtable);
            put(b+0x3108,c);put(c,mem::game+paired::ControllerTable);put(c+0x118,b);
            if(i)put(c+0x130,actionHandle);
        }else{
            put(b,Address(table));put(Address(table)+getter::Slot,mem::game+getter::NpcGetter);
            put(b+0x1bc8,Address(agent));agent[1]=Address(data);data[5]=c;put(c,Address(npcTable));
            put(Address(npcTable)+0xe8,mem::game+getter::NpcControllerAction);put(c+0x18,actionHandle);
        }
        if(i){
            const W row=Address(rows[i]);put(row,mem::game+(i==2?paired::CharacterRow:paired::PlayerRow));
            put(row+0x10,a);put(row+0x40,k.ids[i]);put(row+(i==2?0x1c0:0xd0),k.handles[i]);
            put(a+0x10e8+(2-i)*8,row);put(a+0x1108+(2-i)*16,k.handles[i]);
        }
    }
    definition[0]=123;definition[2]=g::Symbol("melee-npc-grab-struggle-one-shot");
    put(a+0xe90,Address(definition));put(a+0xe98,Address(resource));put(a+0xea0,W{1});
    rr::Native(r);Require(r.bound==1&&r.nativeGrab==1&&r.shared==1&&r.actions[2].move==123,"registered grab");
    const auto observe=[&]{rr::Row x{};x.seed=k;rr::Native(x);return x;};
    std::swap(seats[0],seats[1]);k.host=false;
    Require(observe().nativeGrab==1&&std::string_view(k.Role(707))=="player","guest owner view");
    put(a+0x10e8,W{});Require(observe().nativeGrab==0,"role handles alone insufficient");
    put(a+0x10e8,Address(rows[2]));resource[11]=1;Require(!observe().nativeGrab,"stale cache unknown");
    put(Address(controllers[2])+0x18,mem::Handle{});Require(observe().nativeGrab==0,"enemy empty");
    ++k.handles[2].generation;Require(observe().bound==0,"changed generation");
    mem::game=old;
}
inline void Offers(){
    g::Channel channel;
    const g::Grab grab{{9,10,11,1},g::HoldGenerations(33,44),g::Variant::Wall,false};
    channel.Publish(8,100,{grab,0},g::Step::Offer,{},false,g::Family::Knife,g::ClipDecision{1},{},{},false,true);
    const auto offer=channel.TraceOffer(8,false);
    Require(offer&&offer->ownerEvent&&offer->sequence==1&&!channel.TraceOffer(9,false)&&
        channel.Published(8,0).sequence==1,"observation cannot advance channel scope");
    rr::LeaseView view;
    standalone::bystander::Lease lease{};
    lease.action=lease.stage.action=446;lease.scope=8;lease.wire=76;lease.copy=101;lease.infected=102;
    lease.enemyId=10;lease.copyId=707;lease.stage.target=grab.target;lease.stage.move=1;lease.stage.enemyMove=2;
    lease.stage.ticket.playerWire=71;lease.stage.ticket.generation={33,44};
    lease.playerHandle={81,99,0};lease.infectedHandle={82,100,0};
    rr::Row r{};r.bound=1;r.offerMatches=1;r.tick=101;r.seed.scope=8;r.seed.ids={701,707,10};
    r.seed.handles[1]=lease.playerHandle;r.seed.handles[2]=lease.infectedHandle;r.bodies={100,101,102};
    const auto old=standalone::bystander::leasedEnemy.exchange(102);
    view.Publish(&lease);view.Read(r,offer);
    Require(r.leaseMatches==1&&r.lease==446&&r.wire==76,"signed lease pair");
    lease.grabReturnStarted=true;view.Publish(&lease);view.Read(r,offer);
    Require(r.leaseMatches==0&&r.returning==1,"released lease");
    {std::lock_guard guard(view.lock);std::thread busy([&]{view.Publish(nullptr);});busy.join();}
    rr::Row skipped{};view.Read(skipped,offer);Require(!skipped.lease,"missed lease cannot reuse prior");
    view.Publish(nullptr);view.Read(skipped,offer);Require(skipped.lease==0,"empty lease");
    standalone::bystander::leasedEnemy=old;
}
inline void Run(){
    Lookup();Controllers();Offers();
    standalone::rescue_turn::Ring<rr::Row,2> ring;
    rr::Row r{};r.seed.ids={1,2,3};r.seed.host=true;r.ticket=12;r.first.reached=true;r.first.result=0;
    ring.Add(r);ring.Add(r);ring.Add(r);
    {std::lock_guard guard(ring.lock);std::thread busy([&]{ring.Add(r);});busy.join();}
    std::ostringstream s;ring.Json(s);
    Require(s.str().find("\"missed\":1,\"overwritten\":1")!=std::string::npos&&
        s.str().find("\"playerApRef\":null")!=std::string::npos&&s.str().find("\"returned\":0")!=std::string::npos,
        "reference contention and null versus skipped");
    std::puts("PASS r591 rescue reference preserves native returns, distinguishes both seats, registration, stale and absent actions, and bounds losses");
}
}
