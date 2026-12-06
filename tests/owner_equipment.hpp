#pragma once
#include "../src/equipment_native.hpp"
#include <iostream>
#include <map>
#include <stdexcept>

namespace r256_owner_equipment_tests {
namespace eq=standalone::equipment;
using Id=std::uint64_t;
constexpr Id EllieGun=0x226cdcf298320a8cULL,JoelGun=0x21d2b5c6f7ea3877ULL,Stick=0xcae096b9f46d66d0ULL;
constexpr Id Back=native_join::menu::Sid("back"),Hip=native_join::menu::Sid("hip"),Right=native_join::menu::Sid("rightHand");
inline void Require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
struct Memory {
    std::map<std::uintptr_t,std::vector<std::uint8_t>> data;
    template<class T>void Put(std::uintptr_t address,T value){
        auto& b=data[address];b.resize(sizeof value);std::memcpy(b.data(),&value,sizeof value);
    }
    template<class T>bool operator()(std::uintptr_t address,T& out)const{
        const auto it=data.find(address);
        if(it==data.end()||it->second.size()!=sizeof out)return false;
        std::memcpy(&out,it->second.data(),sizeof out);return true;
    }
};
struct Actor {
    static constexpr std::uintptr_t base=0x10000000,actor=0x10000,inv=0x20000,table=0x30000,
        group=0x40000,sockets=0x50000,types=0x60000;
    native_join::native::Handle seat{0x70000,19};
    Memory memory;
    Actor(Id gun,bool hasStick){
        memory.Put(seat.slot+8,actor);memory.Put(actor+0x94,seat.generation);
        memory.Put(actor+0x2ec8,inv);memory.Put(inv,base+eq::InventoryVtable);
        memory.Put(inv+0x10,eq::InventoryHead{hasStick?2u:1u,8,table});
        memory.Put(inv+0x3f8,8u);memory.Put(base+0x4194b68,1u);memory.Put(types+0x28,Id{2});
        memory.Put(actor+0x1f0,group);memory.Put(group,3u);memory.Put(group+8,sockets);
        memory.Put(sockets+0x20,Right);memory.Put(sockets+0x40+0x20,Back);memory.Put(sockets+0x80+0x20,Hip);
        for(unsigned i=0;i<eq::HolsterSlots;++i)memory.Put(inv+0x48+0x28*i,i==0?gun:Id{0});
        Add(0,gun,0);if(hasStick)Add(1,Stick,1);
    }
    void Add(unsigned n,Id id,std::uint8_t socket){
        const auto slot=std::uintptr_t(0x80000+n*0x1000),obj=std::uintptr_t(0x90000+n*0x2000),part=std::uintptr_t(0xb0000+n*0x100);
        native_join::native::Handle item{slot,31+n};
        memory.Put(table+n*0x38+0x28,item);memory.Put(slot+8,obj);memory.Put(obj+0x94,item.generation);
        memory.Put(obj+0x40,types);memory.Put(obj+0x840,id);memory.Put(obj+0x4b0,part);
        memory.Put(part+0x10,seat.slot);memory.Put(part+0x18,seat.generation);memory.Put(part+0x28,socket);
    }
    eq::Carry Read(Id hand){return eq::ObserveCarry(memory,base,seat,actor,hand);}
};
struct Hand {
    Id selected=EllieGun,available{};
    bool art{},inScope=true,attached=true;
    unsigned holsters{},draws{},gives{};
    bool Current()const{return inScope;}
    bool Art(Id)const{return art;}
    bool Has(Id id,bool& answer)const{answer=available==id;return inScope;}
    bool Give(Id id){if(!inScope)return false;available=id;++gives;return true;}
    bool SelectInstant(Id id){
        if(!inScope||(id&&available!=id))return false;
        selected=id;attached=id!=0;
        if(id)++draws;else ++holsters;
        return true;
    }
    bool RepairHand(const eq::Observation& item){if(!inScope||item.id!=selected)return false;attached=true;return true;}
    eq::Observation Seen()const{return {true,false,attached,selected,0};}
};
inline void CaptureAndReconcile(){
    Actor ellie(EllieGun,false),joel(JoelGun,true);
    const auto ellieLayout=ellie.Read(EllieGun),joelLayout=joel.Read(JoelGun);
    Require(ellieLayout.Sane()&&joelLayout.Sane()&&ellieLayout.count==0&&joelLayout.count==1&&
            joelLayout.Socket(Stick)==Back,"only Joel owns the visible board");
    const auto first=eq::NextCarry(ellieLayout,joelLayout,EllieGun);
    Require(first.action==eq::CarryAction::Remove&&first.weapon==Stick,"an unrelated gun still loading cannot keep a foreign board visible");
    auto cleared=joelLayout;cleared.count=0;cleared.worn={};
    Require(eq::NextCarry(ellieLayout,cleared,EllieGun).weapon==EllieGun,"each owner supplies the holster selection");
    auto corrected=joelLayout;corrected.holsters=ellieLayout.holsters;
    Require(eq::NextCarry(ellieLayout,corrected,EllieGun).action==eq::CarryAction::Remove,"Ellie's copy retires the foreign board");
    corrected=ellieLayout;corrected.holsters=joelLayout.holsters;
    const auto stow=eq::NextCarry(joelLayout,corrected,JoelGun);
    Require(stow.action==eq::CarryAction::Stow&&stow.socket==Back&&stow.weapon==Stick,"Joel's copy attaches its board at the owner's back socket");
    unsigned sideCalls{},lastSide{};
    auto make=[&](unsigned side){++sideCalls;lastSide=side;return side?Hip:Back;};
    Require(eq::BuildMatchingStow(1,Back,make)&&lastSide==0&&sideCalls==2&&
            eq::BuildMatchingStow(0,Back,make)&&sideCalls==3&&!eq::BuildMatchingStow(1,Right,make),
            "asymmetric holster unlocks use the matching native descriptor and reject arbitrary socket names");
    auto stale=ellieLayout;stale.valid=false;
    Require(eq::NextCarry(stale,joelLayout,EllieGun).action==eq::CarryAction::None,"a failed read cannot remove an item");
    joel.memory.Put(0xb0100+0x28,std::uint8_t{2});
    Require(joel.Read(JoelGun).Socket(Stick)==Hip,"re-attaching the same item to another socket is observable");
    joel.memory.Put(0xb0100+0x28,std::uint8_t{99});
    Require(!joel.Read(JoelGun).valid,"invalid attachment index cannot announce an empty back");
    joel.memory.Put(0xb0100+0x28,std::uint8_t{1});joel.memory.Put(0xb0100+0x18,42u);
    Require(!joel.Read(JoelGun).Socket(Stick),"same slot reused by another generation cannot own Joel's prop");
    joel.memory.Put(0xb0100+0x18,joel.seat.generation);
    joel.memory.Put(Actor::inv+0x10,eq::InventoryHead{1,8,Actor::table});
    Require(!joel.Read(JoelGun).Socket(Stick)&&joel.Read(JoelGun).valid,"breaking or dropping the stick produces explicit absence");
    for(unsigned side=0;side<2;++side){
        eq::Model m;m.ticket=10+side;m.partner=0x50000+side;m.local=0x60000+side;
        Hand receiver;eq::Presenter presenter;
        const eq::Held target{true,JoelGun};
        auto tick=[&](Id now){return presenter.Step(m,target,receiver.Seen(),now,receiver,true);};
        Require(tick(100)==eq::Result::Holstered&&!receiver.selected,"stale 9mm leaves Joel's hand while revolver art is missing");
        receiver.art=true;tick(200);
        Require(tick(1200)==eq::Result::Granted&&tick(1250)==eq::Result::Drew&&receiver.selected==JoelGun&&
                tick(1300)==eq::Result::Matched,"resident revolver attaches after a verified grant on either role");
        receiver.selected=EllieGun;receiver.available=JoelGun;
        Require(tick(1310)==eq::Result::Drew,"a competing draw after a verified match is repaired on the next stable sample");
        m.partner+=16;receiver.selected=EllieGun;receiver.available=JoelGun;
        Require(tick(1400)==eq::Result::Drew&&receiver.holsters==1,"rebound partner draws the available revolver directly");
    }
    std::puts("PASS r256 owner equipment clears a wrong hand gun and reconciles both players' worn weapons");
}
inline void Wire(){
    for(bool client:{false,true}){
        join_flow::Bytes32 key{},different{};key[0]=4;different[0]=9;
        native_join::Control tx,rx,foreign;tx.Start(key,client);rx.Start(key,!client);foreign.Start(different,!client);
        native_join::Presence p;p.scene=native_join::Scene::Encounter;p.look=42;p.place={10,20,2};
        p.bodyReady=true;p.body.v={0,0,0,1,0,0,0,1};p.held={true,JoelGun};p.heldAt=p.carryAt=1000;
        Actor joel(JoelGun,true);p.carry=joel.Read(JoelGun);
        auto state=tx.Encode(native_join::ControlKind::State,p,1000),gear=tx.EncodeCarry(p,1000);
        native_join::ControlMessage message;
        auto bad=gear;bad.back()^=1;
        Require(!gear.empty()&&!foreign.ReceiveCarry(gear,9000)&&!rx.ReceiveCarry(bad,9000)&&
            rx.ReceiveCarry(gear,9000)&&!rx.Peer().carry.valid&&rx.Receive(state,9001,message)&&rx.Peer().carry==p.carry,
            "worn gear arriving before its signed owner state binds only to the matching encounter");
        Require(!rx.ReceiveCarry(gear,9002)&&rx.Peer().carryUntil==9350,"replay cannot refresh old equipment");
        const auto firstGear=gear;
        p.carry.worn={};p.carry.count=0;p.carryAt=p.heldAt=1040;
        state=tx.Encode(native_join::ControlKind::State,p,1040);gear=tx.EncodeCarry(p,1040);
        Require(rx.Receive(state,9040,message)&&rx.ReceiveCarry(gear,9041)&&rx.Peer().carry.valid&&!rx.Peer().carry.Socket(Stick)&&
            !rx.ReceiveCarry(firstGear,9042),"explicit empty after a dropped board supersedes the old message");
        Require(tx.EncodeCarry(p,1050).empty()&&tx.EncodeCarry(p,1400).empty(),"unchanged active gear is throttled and stale owner reads cannot refresh it");
        p.heldAt=1450;state=tx.Encode(native_join::ControlKind::State,p,1450);
        Require(rx.Receive(state,9450,message)&&!rx.Peer().carry.valid,"owner sampling expires independently of ongoing presence");
        rx.Clear();rx.Start(different,!client);
        Require(!rx.ReceiveCarry(gear,9500)&&!rx.Peer().carry.valid,"reconnect refuses the old session's carried gear");
    }
    std::puts("PASS r256 signed carried equipment handles empty slots, stale snapshots and reconnects");
}
inline void Run(){CaptureAndReconcile();Wire();}
}
