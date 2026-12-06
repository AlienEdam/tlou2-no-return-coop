// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/coop_revive_track_render.hpp"
#include "../src/coop_revive_track_data.hpp"
#include <cstdio>
#include <stdexcept>

namespace r263_revive_timing_tests {
namespace tracks=standalone::revive_tracks;
inline void Check(bool ok,const char* label){if(!ok)throw std::runtime_error(label);}
inline void Run(){
    const tracks::Catalogue assets{tracks::Clips,tracks::StageRoles};
    const auto plan=tracks::Prepare(assets);
    Check(plan.has_value(),"published Twelve Weeks rescue clips");
    for(unsigned role:{0u,1u}){
        tracks::HoldClock clock;
        float prior=-1.f;
        unsigned realAdvances{},packetAdvances{};
        unsigned prevOwner{};
        for(unsigned ms=0;ms<=800;ms+=8){
            const unsigned progress=75*(ms/75);
            const float at=clock.Observe(progress,5000,20000+ms);
            const auto sample=plan->AtTime(assets,.001f*at);
            const auto clip=sample.id[role];
            const auto& asset=assets.clips[clip];
            tracks::Frame f{};
            f.stamp=20000+ms;f.expires=f.stamp+250;f.weight=1;f.mix=1;f.clip=f.prior=clip;
            f.phase=sample.phase[role];f.phaseLimit=tracks::MaxPhase(*plan,assets,sample,role,.001f*at,.001f*clock.Ceiling());
            f.clipSeconds=tracks::Seconds(asset);
            const auto resolve=[](unsigned index){return std::uintptr_t{0x12000}+index;};
            const auto first=tracks::Overlay(assets,f,f.stamp,3,resolve);
            const auto second=tracks::Overlay(assets,f,f.stamp+4,3,resolve);
            Check(first.count==6&&second.count==6,"reached the real ClipTo pose command");
            const auto frame=std::bit_cast<float>(first.words[5]);
            const auto next=std::bit_cast<float>(second.words[5]);
            if(ms&&frame>prior+.001f)++realAdvances;
            if(progress!=prevOwner)++packetAdvances;
            Check(next>frame&&frame>=prior&&next-frame<=.6f,"smooth authored render frames inside a VM publication");
            prior=frame;prevOwner=progress;
            f.fadeStart=f.stamp+2;
            Check(f.Phase(f.stamp+8)==f.Phase(f.stamp+32),"fade cannot rewind or advance the released clip");
        }
        Check(realAdvances==100&&packetAdvances==10,"100 distinct render steps from ten signed progress changes");
        const auto held=clock.Observe(750,5000,30000);
        Check(held==900&&clock.Observe(749,5000,31000)==held,"a lost or old update cannot extend the hold indefinitely");
        Check(clock.Observe(825,5000,31008)==held&&clock.Read(31016)>held,"late progress resumes without repeating a prior pose");
        Check(clock.Observe(2200,5000,31100)==2200,"late join or elapsed pause catches up to confirmed time");
        Check(clock.Observe(4980,5000,33000)==4980&&clock.Read(40000)==5000,"visual hold ends at the rescue window");
        tracks::HoldClock nextAttempt;
        Check(nextAttempt.Observe(0,5000,40001)==0,"cancelled attempt cannot leak into another rescue");
        const float enter=plan->duration[tracks::Enter];
        const auto seam=plan->AtTime(assets,enter-.03f);
        const auto limit=tracks::MaxPhase(*plan,assets,seam,role,enter-.03f,enter+.12f);
        Check(std::abs(seam.phase[role]-limit)<.0001f,"preserve the 90 ms authored stage hold");
        const auto finish=plan->AtTime(assets,5.f,.1f);
        Check(finish.stage==tracks::Finish&&tracks::MaxPhase(*plan,assets,finish,role,5.f,5.f)==1.f,"finish advances only after a confirmed transition");
        tracks::Frame blend{};blend.stamp=200;blend.weight=.3f;blend.entrySeconds=.3f;
        blend.mix=.1f;blend.mixLimit=.7f;blend.mixSeconds=.35f;
        Check(blend.Weight(224)>blend.Weight(220)&&blend.Mix(224)>blend.Mix(220)&&blend.Mix(522)==.7f,
              "entry and transition weights progress between VM samples and respect the published seam");
        blend.fadeStart=230;blend.expires=530;
        Check(blend.Weight(231)<blend.Weight(230)&&blend.Mix(231)==blend.Mix(300),"released transition holds and blends out continuously");
    }
    std::puts("PASS r263 revive helper and patient advance between signed updates and render frames with bounded loss and authored transitions");
}
}
