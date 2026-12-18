// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "leg_ground_trace.hpp"
#include "third_party/minhook/include/MinHook.h"
#include "retail_pins.hpp"
namespace standalone::leg_solver {
namespace mj=motion_journal;
namespace pin=retail::leg_ik;
using Id=std::uintptr_t;
using Controller=Id(__fastcall*)(Id,Id,Id);
// Pass the seven outgoing stack slots through as raw Win64 words. The eighth
// argument is a float, the sixth and ninth are bytes. Only XMM0 is returned.
using Solve=float(__fastcall*)(Id,Id,Id,Id,Id,Id,Id,Id,Id,Id,Id);
// The stock check reads both RCX and RDX. Always forward the caller's RDX.
using Check=bool(__fastcall*)(const float*,const void*);
inline Controller controller{};
inline Solve solve{};
inline Check normal{};
inline Id image{};
struct Active {partner_input::Context context{};Id joints{},count{};};
inline thread_local Active active{};
inline Id __fastcall Update(Id self,Id motion,Id surface){
    auto c=partner_input::Job();
    Id actor{};
    if(!c.life.actor||!motion_warning::Copy(&actor,reinterpret_cast<void*>(self+8),8)||actor!=c.life.actor)c={};
    const auto prior=active;
    active={c};
    mj::CallScope scope(c.life.actor!=0);
    mj::Event enter(c,mj::ControllerIn,pin::Controller,motion,self);
    enter.Add(0,reinterpret_cast<void*>(actor+0x100),20);enter.Add(20,&surface,2);enter.Send();
    const auto result=controller(self,motion,surface);
    mj::Frame(c,mj::ControllerOut,pin::Controller,self);
    active=prior;
    return result;
}
inline float __fastcall SolveFeet(Id bound,Id joints,Id poses,Id weights,Id state,Id mode,Id count,Id scale,Id flag,Id offset,Id extra){
    const auto prior=active;
    const auto c=active.context;
    active.joints=joints;active.count=static_cast<unsigned>(count);
    mj::CallScope scope(c.life.actor!=0);
    if(c.life.actor){
        mj::Event e(c,mj::SolverIn,pin::SolveCall,active.count,joints);
        e.Add(0,reinterpret_cast<void*>(bound),8);e.Add(8,reinterpret_cast<void*>(state),7);
        e.Add(16,reinterpret_cast<void*>(offset),4);e.Add(20,&scale,1);
        e.Add(21,reinterpret_cast<void*>(extra),4);
        for(unsigned i=0;i<active.count&&i<4;++i){
            e.Add(25+i*8,reinterpret_cast<void*>(poses+32*i),8);
            e.Add(57+i,reinterpret_cast<void*>(weights+4*i),1);
        }
        e.Send();
    }
    const float result=solve(bound,joints,poses,weights,state,mode,count,scale,flag,offset,extra);
    mj::Event e(c,mj::SolverOut,pin::SolveCall,active.count,joints);
    e.Add(0,&result,1);e.Add(4,reinterpret_cast<void*>(offset),4);e.Send();
    active=prior;return result;
}
inline void* __fastcall Joint(void* context,int index){
    const auto c=active.context;
    if(!c.life.actor)return leg_ground_trace::stockJoint(context,index);
    const auto site=reinterpret_cast<Id>(_ReturnAddress())-image-5;
    const auto raw=reinterpret_cast<Id>(context);
    const auto before=leg_ground_trace::BeforeLookup(raw,index);
    mj::Event entry(c,mj::JointIn,site,static_cast<unsigned>(index),before.address);
    if(before.mask)entry.Add(0,before.pose,8);
    entry.Add(8,&raw,2);entry.Send();
    auto* result=leg_ground_trace::stockJoint(context,index);
    mj::Event done(c,mj::JointOut,site,static_cast<unsigned>(index),reinterpret_cast<Id>(result));
    done.Add(0,result,8);done.Add(8,&raw,2);
    const bool invalid=site==0x1f4d20b&&(done.row.mask&1)&&motion_warning::Bad(static_cast<const float*>(result)+4,4);
    done.Send(invalid?mj::Foot:mj::Rolling);
    return result;
}
extern "C" bool NrAnkleOperands(const float* q,const void* stockSecond);
inline bool Checked(const float* q,const float* operands,Id slot,const void* stockSecond){
    const auto c=active.context;
    if(!c.life.actor)return normal(q,stockSecond);
    const auto leg=slot>=active.joints&&(slot-active.joints)%8==0&&(slot-active.joints)/8<active.count?
        (slot-active.joints)/8:~Id{};
    mj::Event row(c,mj::Ankle,pin::NormalCall,leg,slot);
    row.Add(0,operands,12);row.Add(12,q,4);
    const bool bad=motion_warning::Bad(operands,12)||!(operands[4]>0)||motion_warning::Bad(q,4);
    row.Send(bad?mj::Foot:mj::Rolling);
    const bool ok=normal(q,stockSecond);
    // Both rows are committed before returning to the stock assertion branch.
    mj::Event(c,mj::Checked,pin::NormalCall,leg,ok).Send(ok?mj::Rolling:mj::Foot);
    return ok;
}
template<class Hook> bool Prepare(Id base,Hook hook){
    for(const auto& p:pin::SolverPins)if(!pin_match::Matches(base,p))return false;
    image=base;
    normal=reinterpret_cast<Check>(base+pin::Normal);solve=reinterpret_cast<Solve>(base+pin::Solve);
    const auto call=[&](Id site,Id target,auto replacement){
        return MH_CreateCallHook(reinterpret_cast<void*>(base+site),reinterpret_cast<void*>(base+target),
                                 reinterpret_cast<void*>(replacement))==MH_OK;
    };
    for(auto site:pin::SolverJoints)if(!call(site,pin::ReadJoint,&Joint))return false;
    return hook(pin::Controller,&Update,controller)&&call(pin::SolveCall,pin::Solve,&SolveFeet)&&
        call(pin::NormalCall,pin::Normal,&NrAnkleOperands);
}
}
