// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/partner_post_anim_velocity.hpp"
#include <bit>
#include <iostream>
#include <stdexcept>
#include "partner_motion_warning.hpp"

namespace post_anim_velocity_tests {
namespace guard = standalone::post_anim_velocity;
namespace trace = standalone::partner_input;
extern "C" {
    void NrVelocityAdjust(guard::Controller,const guard::Vector*);
    extern void* NrVelocityTargets[7];
}
inline void Run() {
    using Vector = guard::Vector;
    struct Observed {
        unsigned admitted{}, adjusted{}, assigned{};
        guard::Controller controller{};
        const Vector* input{};
        DWORD error{};
        Vector velocity{};
    };
    static Observed seen;
    namespace mem=native_join::native;
    const auto oldGame=mem::game;
    std::array<unsigned char,0x5100> physical{};
    const unsigned generation=3;
    const std::uintptr_t controllerId=1;
    std::memcpy(physical.data()+0x94,&generation,sizeof generation);
    std::memcpy(physical.data()+0x50c0,&controllerId,sizeof controllerId);
    std::uintptr_t physicalSlot[]{0,reinterpret_cast<uintptr_t>(physical.data())};
    mem::Handle seat{reinterpret_cast<uintptr_t>(physicalSlot),generation,0};
    mem::game=reinterpret_cast<uintptr_t>(&seat)-0x41227b0;
    const auto oldAdjust=guard::adjust, oldAssign=guard::assign;
    const auto oldOwner=guard::ownsPartnerController;
    const auto oldCount=guard::stopped.load();
    guard::ownsPartnerController=[](guard::Controller controller) {
        ++seen.admitted;
        SetLastError(99);
        return controller==32;
    };
    guard::adjust=[](guard::Controller c,const Vector* v) {
        ++seen.adjusted; seen.controller=c; seen.input=v; seen.error=GetLastError();
        if(v)for(unsigned i=0;i<4;++i)seen.velocity[i]=(*v)[i]*60.f;
        SetLastError(123);
    };
    guard::assign=[](guard::Controller c,const Vector* v) {
        ++seen.assigned; seen.controller=c; seen.input=v; seen.error=GetLastError();
        seen.velocity=*v;
        SetLastError(456);
    };
    const auto check=[&](guard::Controller controller,const Vector* v,bool stop,unsigned site=0xa9ab5d) {
        seen={};
        const auto before=guard::stopped.load();
        SetLastError(17);
        auto& bucket=guard::For(site);
        const auto oldStops=bucket.stops.load();
        guard::Update(controller,v,site);
        if(bucket.stops.load()!=oldStops+unsigned(stop))
            throw std::runtime_error("wrong caller stop counter");
        if(GetLastError()!=(stop?456u:123u)||seen.error!=17||seen.controller!=controller||
           seen.admitted||seen.adjusted!=unsigned(!stop)||seen.assigned!=unsigned(stop)||
           guard::stopped.load()!=before+unsigned(stop)||
           (stop ? seen.velocity!=Vector{} : seen.input!=v))
            throw std::runtime_error("post-animation partner controller result");
    };
    const float nan=std::bit_cast<float>(0xffc00000u);
    const Vector captured{nan,nan,nan,nan};
    check(32,&captured,true);
    for(auto lane:captured)if(std::bit_cast<unsigned>(lane)!=0xffc00000u)
        throw std::runtime_error("caller displacement modified");
    check(1,&captured,false);
    check(0,&captured,false);
    for(unsigned i=0;i<3;++i) {
        Vector mixed{1,2,3,0};
        mixed[i]=i==1?-INFINITY:INFINITY;
        check(32,&mixed,true);
    }
    const Vector finite{1,2,3,nan};
    check(32,&finite,false);
    if(seen.velocity[0]!=60||seen.velocity[1]!=120||seen.velocity[2]!=180)
        throw std::runtime_error("valid movement changed");
    check(32,nullptr,false);
    // Both dumps retained four identical quiet NaNs. Repeat the next-frame
    // landing conversion after an ordinary stop on the same controller.
    check(32,&captured,true,0xa9ab5d);
    check(32,&captured,true,0xba859c);
    if(guard::For(0xba859c).last.bits!=std::bit_cast<std::array<unsigned,4>>(captured))
        throw std::runtime_error("landing evidence changed");
    for(auto site:guard::sites){
        check(32,&captured,true,site);
        check(1,&captured,false,site); // physical
        check(2,&captured,true,site); // enemy
        check(31,&captured,true,site); // retired binding
        check(32,&finite,false,site);
        if(seen.velocity[0]!=60||seen.velocity[1]!=120||seen.velocity[2]!=180)
            throw std::runtime_error("healthy conversion changed");
    }
    // Exercise the actual x64 entry with a stand-in for the stock trampoline.
    auto* oldTarget=NrVelocityTargets[2];
    const bool oldEnabled=trace::enabled.load();
    NrVelocityTargets[2]=reinterpret_cast<void*>(guard::adjust);
    for(bool tracing:{false,true}){
        trace::enabled=tracing;
        seen={};SetLastError(17);
        NrVelocityAdjust(32,&captured);
        if(seen.assigned!=1||seen.adjusted||seen.velocity!=Vector{}||GetLastError()!=456)
            throw std::runtime_error("native stop failed");
        seen={};SetLastError(17);
        NrVelocityAdjust(1,&captured);
        if(seen.adjusted!=1||seen.assigned||seen.input!=&captured||GetLastError()!=123)
            throw std::runtime_error("native physical pass-through failed");
        seen={};SetLastError(17);
        NrVelocityAdjust(32,&finite);
        if(seen.admitted||seen.adjusted!=1||seen.assigned||seen.input!=&finite||seen.velocity[2]!=180||GetLastError()!=123)
            throw std::runtime_error("native healthy pass-through failed");
    }
    trace::enabled=oldEnabled;NrVelocityTargets[2]=oldTarget;
    trace::Sample early{};early.order=700;early.bad=7;early.field=2;
    auto late=early;late.order=705;late.field=0xba859c;
    trace::RememberFault(71663,trace::Stage::CollisionRead,late);
    trace::RememberFault(71663,trace::Stage::MotionInput,early);
    trace::RememberFault(71663,trace::Stage::Guard,late);
    const auto& slot=trace::frameFaults[71663%trace::frameFaults.size()];
    if(slot.stage!=trace::Stage::MotionInput||slot.sample.order!=700)
        throw std::runtime_error("first bad source hidden by guard");
    trace::RememberFault(71727,trace::Stage::CollisionRead,late);
    trace::RememberFault(71663,trace::Stage::MotionInput,early);
    if(slot.frame!=71727||slot.sample.field!=0xba859c)
        throw std::runtime_error("late frame replaced current evidence");
    std::ostringstream report;
    guard::CallerStatus(report);trace::FrameFaultStatus(report);
    if(report.str().find("\"callerRva\":"+std::to_string(0xba859c))==std::string::npos||
       report.str().find("\"frame\":71727")==std::string::npos)
        throw std::runtime_error("missing caller or frame evidence");
    std::cout<<"PASS r540 landing, ordinary and shared velocity callers preserve healthy and physical movement\n";
    movement_warning_tests::Run();
    mem::game=oldGame;
    guard::adjust=oldAdjust; guard::assign=oldAssign; guard::ownsPartnerController=oldOwner;
    guard::stopped=oldCount;
    std::cout<<"PASS r516 stock post-animation velocity stops invalid non-local displacement\n";
}
}
