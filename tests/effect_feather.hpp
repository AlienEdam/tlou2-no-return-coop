// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/third_party/twelve_weeks_anim/anim-effect-feather.hpp"
#include <array>
#include <limits>
#include <stdexcept>

namespace effect_feather_tests {
inline void Require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct Entry {std::uint32_t index;float value;};
template<class T> inline void Put(void* object,std::size_t offset,const T& value){
    std::memcpy(static_cast<std::byte*>(object)+offset,&value,sizeof(value));
}
struct Fixture {
    alignas(16) std::array<std::uint32_t,12> command{};
    alignas(16) std::array<std::byte,0x60> skeleton{};
    alignas(16) std::array<std::byte,0x20> hierarchy{};
    alignas(16) std::array<Entry,130> first{},second{};
    alignas(16) std::array<std::uint32_t,4> counts{};
    alignas(16) std::array<std::uintptr_t,2> tables{};
    Fixture(){
        command[0]=0x000c0009;
        tables={reinterpret_cast<std::uintptr_t>(first.data()),reinterpret_cast<std::uintptr_t>(second.data())};
        Put(command.data(),24,reinterpret_cast<std::uintptr_t>(counts.data()));
        Put(command.data(),32,reinterpret_cast<std::uintptr_t>(tables.data()));
        Put(skeleton.data(),0x50,reinterpret_cast<std::uintptr_t>(hierarchy.data()));Groups(2);
    }
    void Groups(std::uint16_t n){Put(hierarchy.data(),0x18,n);}
    void Default(float value){Put(command.data(),20,value);}
    FeatherEffectBounds Range(unsigned& budget)const{
        return FeatherEffectRange(command.data(),reinterpret_cast<std::uintptr_t>(skeleton.data()),budget);
    }
    void Check(float lo,float hi,const char* message)const{
        unsigned budget=1024;const auto range=Range(budget);Require(range.min==lo&&range.max==hi,message);
    }
};
inline void Run(){
    Fixture f;
    f.Default(0.f);f.Check(0,0,"resolved empty overrides preserve the zero default");
    f.Default(.75f);f.Check(.75f,.75f,"empty overrides retain the actual nonzero scalar across groups");
    f.counts={2,1};f.first[0]={127,.375f};f.first[1]={0,.375f};f.second[0]={23,.375f};
    f.Default(.375f);f.Check(.375f,.375f,"nonempty rows can still be a uniform feather");
    f.first[0]={127,.125f};f.second[0]={127,.875f};f.Default(0.f);
    f.Check(0,.875f,"nonzero sparse overrides replace a zero default and use group-local indices");
    f.Default(1.f);f.first[0]={0,0.f};f.first[1]={0,1.f};f.second[0]={1,1.f};
    f.Check(1,1,"the last assignment of a duplicate lane wins");
    f.first[1]={0,0.f};f.Check(0,1,"a zero override preserves the mixed mask's full range");
    f.Groups(1);f.Default(0.f);f.counts[0]=128;
    for(unsigned i=0;i<128;++i)f.first[i]={i,.25f};
    f.Check(.25f,.25f,"a fully overwritten group has no lane left at the default");
    f.first[127]={0,.25f};f.Check(0,.25f,"a missing final lane retains the wider conservative result");
    f.counts[0]=1;f.first[0]={128,.25f};f.Check(0,1,"out-of-range local channel fails open");
    f.first[0]={0,-.1f};f.Check(0,1,"negative final channel factor fails open");
    f.first[0]={0,std::numeric_limits<float>::quiet_NaN()};f.Check(0,1,"nonfinite final factor fails open");
    f.first[0]={0,.5f};f.Default(std::numeric_limits<float>::infinity());f.Check(0,1,"invalid default fails open");
    f.Default(.5f);
    ++f.tables[0];f.Check(0,1,"unaligned native factor list fails open");--f.tables[0];
    const auto saved=f.tables[0];f.tables[0]=0x10;f.Check(0,1,"unreadable native factor storage fails open");f.tables[0]=saved;
    f.counts[0]=65536;f.Check(0,1,"oversized per-group count cannot become an unbounded walk");
    f.counts[0]=2;f.first[1]={1,.5f};unsigned shared=4;
    auto range=f.Range(shared);Require(shared==1&&range.min==.5f&&range.max==.5f,"first reachable feather consumes one group and two rows");
    range=f.Range(shared);Require(!shared&&range.min==0&&range.max==1,"next reachable feather shares the bounded work allowance");
    f.Groups(0);f.Check(0,1,"unidentified hierarchy groups fail open");f.Groups(2);
    f.command[0]=0x000c0008;f.Check(0,1,"a non-feather command does not identify a resolved mask");
}
} // namespace effect_feather_tests
