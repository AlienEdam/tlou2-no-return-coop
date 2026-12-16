// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/partner_item_event.hpp"
#include "../src/player_shot_wire.hpp"
#include "owner_equipment.hpp"

namespace partner_item_tests {
namespace event=standalone::partner_item;
namespace trace=standalone::inventory_trace;
namespace eq=standalone::equipment;
namespace mem=native_join::native;
using event::Address;
using event::Id;
using event::Sid;
using trace::Brick;
using trace::Bottle;
using r256_owner_equipment_tests::Require;
extern "C" void SendItemEvent(Address rows,Address field,void* packet,void* router);
extern "C" unsigned char ItemEventReturn;

struct Actor {
    alignas(16) std::array<unsigned char,0x5530> body{};
    alignas(16) std::array<Id,16> inventory{};
    Address slot[2]{};
    Address Body()const{return reinterpret_cast<Address>(body.data());}
    Address Inv()const{return reinterpret_cast<Address>(inventory.data());}
    Address Rows()const{return Inv()+16;}
    template<class T> void Put(unsigned offset,T value){std::memcpy(body.data()+offset,&value,sizeof(value));}
    mem::Handle Bind(unsigned seat,unsigned generation){
        slot[1]=Body();
        mem::Handle h{reinterpret_cast<Address>(slot),generation};
        Put(0,mem::game+0x2cfc988);Put(0x80,h.slot);Put(0x94,generation);
        Put(0xc0,seat?Sid("player-2"):Sid("player"));Put(0x5528,seat);Put(0x2ec8,Inv());
        inventory[0]=mem::game+0x2cb9600;inventory[1]=Body();
        return h;
    }
};
struct Packet {
    Id kind{event::Given};unsigned char gap[32]{};
    Id item{};unsigned reserved{},tag{7};unsigned char rest[0x128-0x38]{};
    short count{1};
};
static_assert(offsetof(Packet,item)==0x28&&offsetof(Packet,count)==0x128);
struct Frame {
    Address saved=mem::game;
    bool tracing=trace::enabled.load();
    mem::Handle seats[2]{};
    Actor local,copy,other;
    Id wheel{},stock{},hand{},replica{};
    unsigned deliveries{},units{},draws{};
    Address site{};
    bool nest{};
    Frame(){
        mem::game=reinterpret_cast<Address>(seats)-0x41227b0;
        seats[0]=local.Bind(0,11);seats[1]=copy.Bind(1,22);
    }
    ~Frame(){mem::game=saved;trace::enabled=tracing;}
    void Deliver(Packet& p){
        ++deliveries;
        if(nest){nest=false;Send(copy.Rows(),Bottle,true);}
        if(p.kind==event::Given&&(p.item==Brick||p.item==Bottle))wheel=p.item;
    }
    void Send(Address rows,Id id,bool added,Id kind=event::Given,bool foreign=false){
        Packet packet;packet.kind=kind;packet.item=id;
        site=foreign?1:added?event::pins::New:event::pins::Existing;
        // Deliberately put the other inventory in the unused register.
        const auto otherRows=rows==copy.Rows()?local.Rows():copy.Rows();
        SetLastError(137);
        SendItemEvent(added?otherRows:rows,(added?rows:otherRows)+16,&packet,this);
        Require(GetLastError()==137,"router preserves error");
    }
    void Grant(Id id,bool added){replica=id;++units;Send(copy.Rows(),id,added);}
    bool Current(){return true;}
    bool Has(Id id,bool& has){has=id==replica;return true;}
    bool Art(Id id){return eq::VisibleModel(id);}
    bool Give(Id id){Grant(id,true);return true;}
    bool RepairHand(const eq::Observation&){return false;}
    bool SelectInstant(Id id){if(id&&id!=replica)return false;hand=id;if(id)++draws;return true;}
    eq::Observation Observe()const{return {true,false,true,hand,hand?copy.Inv():0};}
};

// Exercise the actual entry's register capture and return address. Only the
// image origin and downstream listener are substituted for this test.
extern "C" void RouteItemEvent(void* router,void* target,void* packet,Address rows,Address field,Address caller){
    auto& f=*static_cast<Frame*>(router);
    const Address pc=reinterpret_cast<Address>(&ItemEventReturn);
    Require(pc==caller&&!target,"stock return and router ABI");
    event::Route(router,target,packet,rows,field,caller,pc-f.site,[&](void* r,void* dst,void* message){
        Require(r==router&&dst==target&&message==packet,"unchanged router arguments");
        f.Deliver(*static_cast<Packet*>(message));
    });
}

struct Sample {unsigned tick,actor,itemLife;Id owned,given;};
inline constexpr Sample samples[]{
    {98447843,205351,0,0,Bottle},
    {100193484,158585,158597,Bottle,Brick},
    {100290609,185667,185679,Bottle,Brick},
    {66758437,201194,201210,Brick,Bottle},
    {66855546,228817,228833,Brick,Bottle}
};
inline void ArchiveAndOrder(){
    for(bool traceOn:{false,true})for(bool added:{false,true})for(auto c:samples){
        Frame f;trace::enabled=traceOn;f.seats[0]=f.local.Bind(0,c.actor);
        f.stock=f.wheel=c.owned;
        f.Grant(c.given,added);
        Require(f.wheel==c.owned&&f.stock==c.owned&&!f.deliveries&&f.units==1&&f.replica==c.given,"archived stock and wheel");
        f.Send(f.local.Rows(),c.given,added);
        Require(f.deliveries==1&&f.wheel==c.given,"positive stock listener control");
    }
    for(bool added:{false,true})for(bool before:{false,true})for(Id id:{Brick,Bottle}){
        Frame f;const Id other=id==Brick?Bottle:Brick;
        f.stock=f.wheel=id;
        if(before)f.Grant(id,added);
        f.stock=f.wheel=0; // local last throw
        if(!before)f.Grant(id,added);
        Require(!f.wheel&&!f.deliveries,"last throw stays empty");
        for(Id choice:{id,other}){
            if(before)f.Grant(id,added);
            f.stock=choice;f.nest=true;f.Send(f.local.Rows(),choice,added);
            if(!before)f.Grant(id,added);
            Require(!f.nest&&f.wheel==choice&&f.stock==choice,"nested grant and local choice");
        }
        Require(f.deliveries==2,"same item and unrelated local pickups both delivered");
        f.Send(f.copy.Rows(),other,added,event::Given,true);
        f.Send(f.copy.Rows(),id,added,Sid("item-removed"));
        Require(f.deliveries==4,"other callers and events pass through");
        f.seats[0]=f.other.Bind(0,87);f.wheel=other;
        f.Grant(id,added);
        Require(f.wheel==other&&f.deliveries==4,"new physical wheel protected");
        f.Send(f.other.Rows(),id,added);
        Require(f.wheel==id&&f.deliveries==5,"new local inventory passes");
        f.seats[1]={};
        f.Send(f.other.Rows(),other,added);
        Require(f.wheel==other&&f.deliveries==6,"partner gone after publication never rolls back local stock");
    }
}
inline void Identity(){
    Frame f;
    auto passes=[&](Address rows){
        const auto n=f.deliveries;f.Send(rows,Brick,true);
        Require(f.deliveries==n+1,"unverified inventory must pass");
    };
    passes(f.other.Rows());passes(0);
    const auto copy=f.seats[1];
    f.seats[1]={};passes(f.copy.Rows());f.seats[1]=copy;
    f.seats[1].generation++;passes(f.copy.Rows());f.seats[1]=copy;
    f.copy.Put(0x0c,1u);passes(f.copy.Rows());f.copy.Put(0x0c,0u);
    f.copy.Put(0x5528,0u);passes(f.copy.Rows());
    f.copy.Put(0x5528,1u);f.copy.Put(0xc0,Sid("player"));passes(f.copy.Rows());
    f.copy.Bind(1,22);f.copy.inventory[1]=f.local.Body();passes(f.copy.Rows());
    f.copy.Bind(1,22);f.local.Put(0x2ec8,f.copy.Inv());passes(f.copy.Rows());
    f.local.Bind(0,11);f.seats[1]=f.seats[0];passes(f.local.Rows());f.seats[1]=copy;
    event::Receiver receiver{};unsigned reads{};
    Require(!event::Verified(f.copy.Rows(),receiver,[&](Address rows,event::Receiver& r){
        if(++reads==2)f.seats[1]=f.copy.Bind(1,23);
        return event::Snapshot(rows,r);
    })&&reads==2,"generation changed between reads");
    f.copy.slot[1]=f.other.Body();passes(f.copy.Rows());
    f.seats[1]=f.other.Bind(1,24);passes(f.copy.Rows());
    const auto n=f.deliveries;f.Send(f.other.Rows(),Bottle,true);
    Require(f.deliveries==n,"new generation accepts its own inventory");
    f.seats[0]=f.copy.Bind(0,25);passes(f.copy.Rows());
}
inline void Hands(){
    for(bool client:{false,true})for(Id id:{Brick,Bottle}){
        Frame f;f.wheel=f.stock=id==Brick?Bottle:Brick;
        join_flow::Bytes32 key{};key[0]=7;native_join::Control tx,rx;
        tx.Start(key,client);rx.Start(key,!client);
        native_join::Presence p;p.scene=native_join::Scene::Encounter;p.look=42;
        p.bodyReady=true;p.body.v={0,0,0,1,0,0,0,1};
        eq::Presenter presenter;eq::Model m{};m.ticket=1;m.local=f.local.Body();m.partner=f.copy.Body();
        for(unsigned level=0;level<2;++level){
            m.node=10+level;m.sub=20;m.start=2+level;m.generation=22+level;m.inventory=f.copy.Inv();
            f.seats[1]=f.copy.Bind(1,m.generation);f.replica=0;
            p.place={m.node,m.sub,m.start};
            for(unsigned dt=0;dt<2500;dt+=50){
                const Id now=1000+3000*level+dt;
                p.held={true,dt<2000?id:0};p.heldAt=now;
                auto wire=tx.Encode(native_join::ControlKind::State,p,now);native_join::ControlMessage msg;
                Require(rx.Receive(wire,now+10,msg)&&msg.presence.held==p.held,"signed held and release");
                presenter.Step(m,msg.presence.held,f.Observe(),now+10,f,true);
                if(dt==1950)Require(f.replica==id&&f.hand==id&&f.draws==level+1,"matching partner hand");
            }
            Require(!f.hand&&!f.deliveries&&f.units==level+1&&f.wheel==f.stock&&!standalone::player_shots::IsThrownItem(id),
                    "holster without local wheel change or generic projectile");
        }
    }
}
inline void Run(){
    Frame f;trace::enabled=true;
    const auto before=trace::Status();trace::enabled=false;f.Grant(Brick,true);trace::enabled=true;
    Require(!f.deliveries&&trace::Status()==before,"trace override leaves suppression active");
    f.Grant(Bottle,true);f.Grant(Bottle,false);
    const auto status=trace::Status();
    Require(status.find("\""+std::to_string(Bottle)+"\":2")!=std::string::npos&&
            status.find("\"partnerSlot\":\""+std::to_string(f.seats[1].slot)+"\",\"generation\":22")!=std::string::npos,
            "per-item totals and identity at publication");
    ArchiveAndOrder();Identity();Hands();
    std::puts("PASS r550 both stock item publishers preserve five archived wheels, local choices, nested events and last throws");
    std::puts("PASS r550 live partner inventory, relocation, travel, lost seats, trace override and signed hands on both roles");
}
}
