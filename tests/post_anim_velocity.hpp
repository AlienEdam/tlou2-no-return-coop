// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/partner_post_anim_velocity.hpp"
#include <bit>
#include <iostream>
#include <stdexcept>

namespace post_anim_velocity_tests {
namespace guard = standalone::post_anim_velocity;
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
    const auto check=[&](guard::Controller controller,const Vector* v,bool invalid,bool stop) {
        seen={};
        const auto before=guard::stopped.load();
        SetLastError(17);
        guard::Update(controller,v);
        if(GetLastError()!=(stop?456u:123u)||seen.error!=17||seen.controller!=controller||
           seen.admitted!=unsigned(invalid)||seen.adjusted!=unsigned(!stop)||seen.assigned!=unsigned(stop)||
           guard::stopped.load()!=before+unsigned(stop)||
           (stop ? seen.velocity!=Vector{} : seen.input!=v))
            throw std::runtime_error("post-animation partner controller result");
    };
    const float nan=std::bit_cast<float>(0xffc00000u);
    const Vector captured{nan,nan,nan,nan};
    check(32,&captured,true,true);
    for(auto lane:captured)if(std::bit_cast<unsigned>(lane)!=0xffc00000u)
        throw std::runtime_error("caller displacement modified");
    check(1,&captured,true,false);
    check(0,&captured,true,false);
    for(unsigned i=0;i<3;++i) {
        Vector mixed{1,2,3,0};
        mixed[i]=i==1?-INFINITY:INFINITY;
        check(32,&mixed,true,true);
    }
    const Vector finite{1,2,3,nan};
    check(32,&finite,false,false);
    if(seen.velocity[0]!=60||seen.velocity[1]!=120||seen.velocity[2]!=180)
        throw std::runtime_error("valid movement changed");
    check(32,nullptr,false,false);
    guard::adjust=oldAdjust; guard::assign=oldAssign; guard::ownsPartnerController=oldOwner;
    guard::stopped=oldCount;
    std::cout<<"PASS r516 stock post-animation velocity stops only invalid partner displacement\n";
}
}
