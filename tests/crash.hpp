#pragma once
#include "../src/coop_revive_target_policy.hpp"
#include <array>
#include <cstdio>
#include <stdexcept>

namespace r254_crash_tests {
namespace ai=standalone::coop_revive_target;
struct Handle{std::uintptr_t slot{};unsigned generation{},padding{};bool operator==(const Handle&)const=default;};
inline void Check(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}
inline void Run(){
    using R=ai::HeldResult;
    constexpr std::uintptr_t base=0x43000000;
    for(unsigned patient:{0u,1u}){
        const std::array<Handle,2> seats{{{100,4,73},{200,8,91}}};
        const auto stock=seats[patient],other=seats[1-patient];
        auto apply=[&](Handle& out,std::uintptr_t inner,std::uintptr_t outer,bool readable=true,bool hostile=true){
            return ai::FilterHeld(&out,&out,[&](const Handle& h){return h.slot==stock.slot&&h.generation==stock.generation;},
                [&]{return hostile;},[&]{return ai::PatientTargetUse(base,inner,[&](std::uintptr_t& saved){saved=outer;return readable;});});
        };
        auto h=stock;
        Check(apply(h,base+ai::RawTargetReturn,base+ai::StrafePoseReturn)==R::KeptForStrafe&&h==stock,
              "known strafe must keep all words of the observed stock target");
        h=stock;Check(apply(h,base+ai::RawTargetReturn,0,false)==R::KeptForUnknownRawCaller&&h==stock,"unknown raw consumer lost its body");
        for(auto [inner,outer]:std::array<std::array<std::uintptr_t,2>,2>{{
              {base+ai::RawTargetReturn+1,base+ai::StrafePoseReturn},{base+ai::RawTargetReturn,base+ai::StrafePoseReturn+1}}}){
            h=stock;Check(apply(h,inner,outer)==R::Released&&h==Handle{},"ordinary getter kept the patient");
        }
        h=other;Check(apply(h,base+ai::RawTargetReturn,0)==R::Unchanged&&h==other,"standing player changed");
        h=stock;++h.generation;const auto reused=h;Check(apply(h,0,0)==R::Unchanged&&h==reused,"reused generation changed");
        h={};Check(apply(h,base+ai::RawTargetReturn,base+ai::StrafePoseReturn)==R::Unchanged&&h==Handle{},"null stock target was fabricated");
        h=stock;Check(apply(h,0,0,true,false)==R::Unchanged&&h==stock,"friendly AI changed");
        const Handle enemy{300,12,0};
        auto directed=[&](const Handle& who){
            return ai::DirectedPatient<Handle>(2,[&](unsigned i,auto& role,auto& actor){
                role=static_cast<std::uint8_t>(i?2:1);actor=i?who:enemy;return true;
            },[&](const Handle& actor){return actor==stock;},[&](const Handle& actor){return actor==enemy;});
        };
        Check(directed(stock)&&!directed(other),"fresh attack against patient escaped or standing survivor was shielded");
    }
    std::puts("PASS r254 committed melee strafe keeps the stock patient pose while normal selection and new attacks exclude both seats");
}
}
