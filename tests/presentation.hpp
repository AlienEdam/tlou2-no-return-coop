#pragma once
#include "owner_equipment.hpp"

namespace r257_presentation_tests {
namespace eq=standalone::equipment;
using namespace r256_owner_equipment_tests;

struct Observer {
    Id selected=EllieGun;
    bool active=true,gunReady{},stickReady=true,attached=true;
    unsigned grants{},repairs{};
    std::vector<Id> selections;
    bool Current()const{return active;}
    bool Art(Id id)const{return id==JoelGun?gunReady:id==Stick&&stickReady;}
    bool Has(Id id,bool& present)const{present=id==JoelGun||id==Stick;return active;}
    bool Give(Id){++grants;return false;}
    bool SelectInstant(Id id){
        if(!active||(id&&!Art(id)))return false;
        selected=id;attached=false;selections.push_back(id);return true;
    }
    bool RepairHand(const eq::Observation& item){
        if(!active||!item.id||item.id!=selected||!item.object)return false;
        attached=true;++repairs;return true;
    }
    eq::Observation Sample()const{return {true,false,attached,selected,selected?0x90000u:0u};}
};
inline void SingleDraw(unsigned side){
    eq::Presenter presenter;eq::Model model;
    model.ticket=43+side;model.local=0x20000+0x2000*side;model.partner=0x40000+0x2000*side;
    Observer observer;
    auto tick=[&](Id time,Id target){return presenter.Step(model,{true,target},observer.Sample(),time,observer,true);};
    Require(tick(100,JoelGun)==eq::Result::Holstered&&tick(210,JoelGun)==eq::Result::Loading,
            "the foreign handgun clears while the owner starts the revolver motion");
    observer.gunReady=true;
    Require(tick(400,JoelGun)==eq::Result::Drew&&observer.selected==JoelGun&&
            tick(500,JoelGun)==eq::Result::Settling&&!observer.attached,"late controller selection can precede the real mesh");
    Require(tick(910,JoelGun)==eq::Result::Reattached&&tick(960,JoelGun)==eq::Result::Matched,
            "missing revolver mesh attaches without another selection");
    Require(tick(1000,Stick)==eq::Result::Drew&&observer.selected==Stick&&
            tick(1200,Stick)==eq::Result::Reattached,"a preloaded board goes straight into the typed hand");
    observer.attached=false;
    Require(tick(1400,Stick)==eq::Result::Reattached,"a streamed or rebuilt board repairs only its prop");
    for(unsigned i=1;i<=60;++i)Require(tick(1400+i*50,Stick)==eq::Result::Matched,"a stable hand remains confirmed");
    Require(observer.selections==std::vector<Id>{0,JoelGun,Stick}&&!observer.grants&&observer.repairs==3,
            "only one silent select per intended draw, even with a delayed mesh and repeated samples");
    observer.gunReady=false;
    Require(tick(4500,JoelGun)==eq::Result::Holstered,"old held prop clears before another cold switch");
    tick(4550,Stick);
    Require(tick(4700,Stick)==eq::Result::Drew,"reselect the board when the owner cancels the cold gun draw");
    observer.gunReady=true;
    Require(tick(5250,Stick)==eq::Result::Reattached&&observer.selections.back()==Stick&&observer.selections.size()==5,
            "arrival of abandoned gun art cannot select it after the owner moved on");
    observer.attached=false;observer.active=false;model.generation++;
    tick(5300,Stick);
    Require(tick(5450,Stick)==eq::Result::Blocked&&observer.repairs==4,"a revoked or rebound actor cannot repair the previous item");
}
inline void WornVisibility(){
    Actor joel(JoelGun,true),ellie(EllieGun,false);
    const auto wanted=joel.Read(JoelGun);
    bool shown=false;
    auto seen=[&]{return eq::ObserveCarry(joel.memory,Actor::base,joel.seat,Actor::actor,JoelGun,
        [&](Id id,std::uintptr_t){return id!=Stick||shown;});};
    const auto need=eq::NextCarry(wanted,seen(),JoelGun);
    Require(need.action==eq::CarryAction::Stow&&need.weapon==Stick&&need.socket==Back&&wanted.Socket(Stick)==Back,
            "a correct back socket on a hidden model still requires presenting the owner's board");
    Require(!eq::ObserveCarry(joel.memory,Actor::base,joel.seat,Actor::actor,JoelGun,
            [](Id,std::uintptr_t)->std::optional<bool>{return std::nullopt;}).valid,
            "an unavailable render sample cannot advertise that the owner discarded an attached weapon");
    eq::VisibilityRequests requests;
    eq::mem::Handle object{0x81000,32},seat{0x70000,19};
    Require(requests.NeedsEvent(seat,object,true,false,100)&&!requests.NeedsEvent(seat,object,true,false,200)&&
            requests.NeedsEvent(seat,object,true,false,610),"wait for delayed retail visibility acknowledgement before retry");
    shown=true;
    Require(!requests.NeedsEvent(seat,object,true,true,630)&&eq::NextCarry(wanted,seen(),JoelGun).action==eq::CarryAction::None,
            "rendered, attached board settles without further work");
    eq::Inventory held;
    Require(held.Add({Stick,1,true}),"stock bladed board upgrade is valid");
    held.valid=true;
    auto hidden=wanted;hidden.count=0;hidden.worn={};
    Require(eq::NextCarry(hidden,seen(),JoelGun,[&](Id id){return held.Find(id)!=nullptr;}).action==eq::CarryAction::Hide&&
            eq::NextCarry(hidden,seen(),JoelGun,[](Id){return false;}).action==eq::CarryAction::Remove&&
            !ellie.Read(EllieGun).Socket(Stick),"hiding an owned upgraded item preserves it for later draws and pickups");
    Require(requests.NeedsEvent(seat,object,false,true,700)&&requests.NeedsEvent(seat,object,true,true,730),
            "newer draw intent supersedes a queued hide");
    seat.generation++;
    Require(requests.NeedsEvent(seat,object,true,false,740),"replacing the partner cannot inherit a pending mesh event");
}
inline void Run(){
    SingleDraw(0);SingleDraw(1);WornVisibility();
    std::puts("PASS r257 single owner draw and rendered back attachments on both observers");
}
}
