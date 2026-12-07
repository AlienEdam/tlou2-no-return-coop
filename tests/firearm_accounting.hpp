#pragma once
#include "wound_contacts.hpp"
#include "enemy_wound_delivery.hpp"
#include "../src/enemy_wound_native.hpp"
#include <algorithm>

namespace r267_firearm_accounting_tests {
namespace t=r267_wound_contact_tests;
namespace gc=standalone::guest_combat;
namespace box=r262_enemy_wound_delivery_tests;
namespace wound=standalone::enemy_wound_native;
namespace net=standalone::enemy_wounds;
using Ptr=std::uintptr_t;
inline void Require(bool value,const char* why){if(!value)throw std::runtime_error(why);}
struct Visuals{
    net::Channel tx,rx;
    const std::uint64_t at=GetTickCount64();
    const net::Room donor=box::Room(false,at);
    Visuals(){tx.Set(donor,at);rx.Set(box::Room(true,at),at);box::Pair(tx,rx,at);}
    void Observe(unsigned index,Ptr owner,Ptr victim){
        const auto* source=standalone::enemy_wound_surface::Current();
        Require(source&&source->shooter==owner&&source->victim==victim&&source->weapon==t::revolver,"gun visual inherited another actor");
        const auto id=0x267a00ULL+index;
        auto data=box::Injury(id);data.weapon=source->weapon;data.changedRegions=0;
        wound::Levels before{},after{};after[index]=1u<<16;
        Require(wound::Observed(data,before,after,2,false),"the stock-selected head or limb wound changed its own region");
        Require(tx.Queue(net::Scope(donor.link),t::Room::Target(0),data,at,96)!=0,"both observed injuries have a signed event");
    }
    void Verify(){
        auto frames=box::Take(tx,at);Require(frames.size()==2,"two independent wound packets");
        std::reverse(frames.begin(),frames.end());box::Deliver(rx,frames,at+1);box::Deliver(rx,frames,at+2);
        std::array<unsigned,2> seen{};
        auto render=[&](const net::Header& h,const net::Outcome& result,net::Id,std::uint32_t& generation){
            const auto* injury=std::get_if<wound::Fields>(&result);
            Require(h.target==t::Room::Target(0)&&injury&&injury->effect>=0x267a00&&injury->effect<=0x267a01,"wound belongs to this enemy");
            const auto index=static_cast<unsigned>(injury->effect-0x267a00);
            Require(injury->changedRegions==(1u<<index)&&injury->weapon==t::revolver,"observed hit/region/weapon identity preserved");
            ++seen[index];generation=96;return net::Decision::Presented;
        };
        rx.Drain(at+2,render);rx.Drain(at+3,render);
        Require(seen==std::array<unsigned,2>{1,1},"each physical shot's chosen wound appears exactly once, including under reversed and duplicate delivery");
    }
};
struct Contact{
    t::Room& game;Visuals& visuals;unsigned index{},loss{},writes{};
    bool pauseAfter{},observeWrite{},recorded{};
    std::unique_ptr<gc::WeaponAttack> event=std::make_unique<gc::WeaponAttack>();
    Contact(t::Room& g,Visuals& vis,unsigned ix,unsigned amount,bool pause,bool observe):
        game(g),visuals(vis),index(ix),loss(amount),pauseAfter(pause),observeWrite(observe){
        event->Put(0,t::image+gc::HitEvent);event->Put(8,g.owner.handle);event->Put(0x18,0u);
        event->Put(0x20,t::revolver);event->Put(0x40,static_cast<float>(amount));event->Put(0x68,this);
    }
    static std::uint8_t __fastcall Stock(void* raw,void* victim){
        Contact* self{};t::mem::Read(reinterpret_cast<Ptr>(raw)+0x68,self);
        auto& g=self->game;auto* own=gc::effectiveContact.Get();
        SwitchToFiber(g.caller);
        Require(own&&gc::effectiveContact.Get()==own&&own->victim==reinterpret_cast<Ptr>(victim),"owner context lost on resume");
        const auto hp=g.Hp(0);int before{};
        Require(t::mem::Read(hp+0x40,before),"stock victim HP before applying");
        self->visuals.Observe(self->index,g.owner.Address(),reinterpret_cast<Ptr>(victim));
        if(self->observeWrite){
            const bool held=self->index?
                gc::CaptureSet(t::room,g.owner.handle,hp,before-static_cast<int>(self->loss),GetTickCount64()):
                gc::CaptureDebit(t::room,g.owner.handle,hp,static_cast<float>(self->loss),GetTickCount64());
            Require(!held,"a physical stock setter was blocked");
        }else{
            // Some NPC responses bypass both outer setters. The stock callback still owns its measured completion.
            own->measuredWrite=true;
        }
        t::mem::Write(hp+0x40,before-static_cast<int>(self->loss));++self->writes;
        if(self->observeWrite)own->firearmHealth.EndWrite(hp);
        if(self->pauseAfter)SwitchToFiber(g.caller);
        return 73;
    }
    static void WINAPI Run(void* data){
        auto& self=*static_cast<Contact*>(data);auto& g=self.game;
        const auto result=gc::RunContact(g.copies,g.channel,t::room,g.owner.handle,t::image,
            reinterpret_cast<Ptr>(self.event->data.data()),g.victims[0].Address(),GetTickCount64(),&Stock,false,{},nullptr,true);
        self.recorded=result==73&&t::Clear();SwitchToFiber(g.caller);
    }
};
inline void Health(void* scheduler,bool overlap,bool reversed,bool observed){
    auto room=std::make_unique<t::Room>(false,scheduler);auto visuals=std::make_unique<Visuals>();
    Contact a{*room,*visuals,0,51,reversed,observed},b{*room,*visuals,1,27,false,observed};
    auto* fa=CreateFiber(0,&Contact::Run,&a);auto* fb=CreateFiber(0,&Contact::Run,&b);
    Require(fa&&fb,"Win32 firearm callback workers");
    SwitchToFiber(fa);
    if(!overlap){SwitchToFiber(fa);SwitchToFiber(fb);SwitchToFiber(fb);}
    else{SwitchToFiber(fb);SwitchToFiber(fa);SwitchToFiber(fb);if(reversed)SwitchToFiber(fa);}
    DeleteFiber(fa);DeleteFiber(fb);
    int final{};Require(t::mem::Read(room->Hp(0)+0x40,final)&&final==72&&a.writes==1&&b.writes==1&&a.recorded&&b.recorded&&
        !gc::firearm_health::occupied.load()&&t::Clear(),"both stock writes must finish, leaving 72 HP and clean accounting");
    const std::string_view label="Standalone-r23-guest-enemy-hit";
    const auto key=encounter_join::Hmac(room->key,{reinterpret_cast<const std::uint8_t*>(label.data()),label.size()});
    std::vector<t::hit::HealthChange> deltas;unsigned total{};
    room->channel.Flush(GetTickCount64(),[&](t::hit::Bytes packet){
        t::hit::Event event{};t::hit::Kind kind{};unsigned age{};
        Require(t::hit::Decode(key,packet,kind,event,age)&&kind==t::hit::Kind::Request&&event.target==t::Room::Target(0)&&
                event.scope==t::room&&event.cause==t::hit::Cause::MeasuredBullet&&event.amount==event.health.before-event.health.after,
                "authenticated stock health readback for the correct body");
        deltas.push_back(event.health);total+=static_cast<unsigned>(event.amount);
    });
    Require(total==78,"the peer cannot debit the same lost HP twice");
    std::sort(deltas.begin(),deltas.end(),[](const auto& lhs,const auto& rhs){return lhs.before>rhs.before;});
    if(observed||!overlap)Require(deltas.size()==2&&deltas[0].before==150&&deltas[0].after==99&&deltas[1].before==99&&deltas[1].after==72,
        "two observed writes must remain exactly 51 and 27 HP, independently of callback completion order");
    else Require(deltas.size()==1&&deltas[0].before==150&&deltas[0].after==72,"opaque overlapping native callbacks must report one observed 78 HP difference");
    visuals->Verify();
}
struct Npc{
    void* caller{};Ptr hp{},other{};bool owned{},clear{},nested{};
    static void __fastcall Child(void*,void* event,void*,Ptr,Ptr){
        const auto& s=*static_cast<Npc*>(event);
        Require(gc::NativeWeaponFrame::Owns(s.other)&&!gc::NativeWeaponFrame::Owns(s.hp),"nested stock callback lost its local component");
    }
    static void __fastcall Next(void*,void* event,void*,Ptr,Ptr){
        auto& s=*static_cast<Npc*>(event);SwitchToFiber(s.caller);
        s.owned=gc::NativeWeaponFrame::Owns(s.hp)&&!gc::NativeWeaponFrame::Owns(s.other);
        gc::NativeWeaponFrame nested{s.other,reinterpret_cast<Ptr>(event),s.other};nested.Run(&Child,nullptr,0,0);
        s.nested=gc::NativeWeaponFrame::Owns(s.hp);
    }
    static void WINAPI Run(void* data){
        auto& s=*static_cast<Npc*>(data);gc::NativeWeaponFrame frame{s.hp,reinterpret_cast<Ptr>(data),s.hp};
        gc::EffectiveContact contact;frame.RunMeasured(contact,&Next,nullptr,0,0);
        s.clear=!gc::NativeWeaponFrame::active;SwitchToFiber(s.caller);
    }
};
inline void Run(){
    const bool converted=!IsThreadAFiber();void* caller=converted?ConvertThreadToFiber(nullptr):GetCurrentFiber();
    Require(caller,"active game worker fiber");
    try{
        Health(caller,false,false,true);Health(caller,true,false,true);Health(caller,true,true,true);Health(caller,true,false,false);
        Npc a{caller,110,220},b{caller,220,110};
        auto* af=CreateFiber(0,&Npc::Run,&a);auto* bf=CreateFiber(0,&Npc::Run,&b);Require(af&&bf,"NPC response workers");
        SwitchToFiber(af);SwitchToFiber(bf);SwitchToFiber(af);SwitchToFiber(bf);
        DeleteFiber(af);DeleteFiber(bf);
        Require(a.owned&&b.owned&&a.clear&&b.clear&&a.nested&&b.nested&&!gc::NativeWeaponFrame::active,
                "normal, nested and completed native weapon responses remain on their original fiber");
    }catch(...){if(converted)ConvertFiberToThread();throw;}
    if(converted)ConvertFiberToThread();
}
}
