// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "host_motion_measurements.hpp"
#include "lib/method6/enemy/contact_audio.hpp"
#include "third_party/twelve_weeks_anim/anim-effect-rows.hpp"
#include "lib/enemy/pose_wire.hpp"
#include "lib/enemy/native.hpp"

namespace standalone::host_timing {
// Only consume resolved native world rows at the completed draw. The SID and
// active-world bit must still agree on the same rig. No native solve is issued.
struct FootReader {
    std::uintptr_t table{},resource{};
    unsigned count{};
    std::array<int,2> index{-1,-1};
    std::array<std::uint64_t,2> sid{};
    Feet prior{};std::array<bool,2> low{};std::uint64_t frame{};
    void Read(std::uintptr_t rig,std::uint64_t f,float ground,Measurements& row){
        std::uintptr_t art{},names{},world{},bits{};unsigned named{},total{};
        if(!nr_enemy::Read(rig+0x28,art)||!nr_enemy::Read(art+0x68,names)||!nr_enemy::Read(art+0x44,named)||
           !nr_enemy::Read(art+0x48,total)||!named||named>4096||!total||total>4096||
           !nr_enemy::Read(rig+0xe8,world)||!nr_enemy::Read(rig+0xa0,bits))return;
        if(names!=table||art!=resource||count!=named){
            *this={};table=names;resource=art;count=named;
            using nr_contact_audio::Cue;
            constexpr std::uint64_t candidates[2][3]={{Cue("l_ball"),Cue("l_heel"),Cue("l_toe")},{Cue("r_ball"),Cue("r_heel"),Cue("r_toe")}};
            for(unsigned i=0;i<2;++i)for(auto key:candidates[i]){
                unsigned j{};if(effect_row_detail::JointIndex(names,named,key,j)&&j<total){index[i]=static_cast<int>(j);sid[i]=key;break;}
            }
        }
        for(unsigned i=0;i<2;++i){
            if(index[i]<0)continue;
            const auto j=static_cast<unsigned>(index[i]);std::uint64_t name{},active{};nr_enemy::pose::NativePose p{};
            if(j>=total||!nr_enemy::Read(names+16ull*j,name)||name!=sid[i]||!nr_enemy::Read(bits+8ull*(j/64),active)||
               !(active&(std::uint64_t{1}<<(j%64)))||!nr_enemy::Read(world+j*sizeof(p),p))continue;
            Point pos={p.position[0],p.position[1],p.position[2]};
            if(std::all_of(pos.begin(),pos.end(),[](float v){return std::isfinite(v)&&std::abs(v)<100000.f;}))row.feet[i]=pos;
        }
        for(unsigned i=0;i<2;++i){
            const auto& p=row.feet[i];const auto& other=row.feet[1-i];
            const bool down=p&&other&&(*p)[1]<=(*other)[1]+.035f&&(*p)[1]>=ground-.08f&&(*p)[1]<=ground+.18f;
            if(down&&low[i]&&prior[i]&&frame+1==f&&std::abs((*p)[1]-(*prior[i])[1])<=.02f)
                row.footTravel[i]=std::hypot((*p)[0]-(*prior[i])[0],(*p)[2]-(*prior[i])[2]);
            low[i]=down;
        }
        frame=f;prior=row.feet;
    }
};
}
