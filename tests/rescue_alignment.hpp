#pragma once
#include "../src/rescue_alignment_file.hpp"
#include <chrono>
namespace rescue_alignment_tests {
namespace a=standalone::rescue_alignment;
namespace g=standalone::grapple_rescue;
inline void Run(){
    auto& j=a::journal;
    const g::Attempt id{{{18,35,71,2},6,g::Variant::Open,true},19};
    const g::Pose pose{{2,3,4,1},{0,0,0,1}};
    const auto now=GetTickCount64();
    j.Bind({17,6,18,2,now,true,true,{1,2,3},{4,5,6}});
    a::Value("body",2,pose);
    auto run=[&](bool on){
        a::enabled=on;
        nr_enemy::Link link{11,22,3,4,1000,true,true,true};
        g::Channel channel;
        g::RescueDraws draws{};
        for(unsigned i=0;i<3;++i)draws[i]={id.grab.Stock().clips[i],.35f,pose};
        channel.Publish(17,1000,id,g::Step::Started,draws,true);
        channel.Publish(17,1020,id,g::Step::Phase,draws);
        auto packet=g::Encode(link,channel.Published(17,3),15);
        auto plan=g::PlanCopies(draws,draws,true);
        Check(!plan.refusal&&plan.proposed[0]==pose&&plan.proposed[1]==pose,"same pair placement");
        grapple_rescue_tests::PhysicalHelperLayer();
        channel.Publish(17,1040,id,g::Step::Released,draws,true);
        Check(channel.Published(17,3).step==g::Step::Released,"release lane unchanged");
        return packet;
    };
    const auto off=run(false);
    Check(!j.Take(),"no capture while off");
    Check(off==run(true),"identical packet and placement with capture");
    auto* b=j.Take();
    Check(b&&b->size==13&&b->rows[0].press==19&&(b->rows[0].flags&8)&&b->rows[0].role==1,"pre-roll and three role messages");
    auto channels=[]{
        g::alignment::Channels(g::Moves[0],[](unsigned role,a::U,float& p,g::Pose* out){
            if(out){out->position[0]=float(role);return role!=2;}
            p=.30f;return role==0;
        });
    };
    channels();b=j.Take();
    Check(b&&b->size==7&&b->rows[3].role==1&&b->rows[3].phase==0&&
        !std::strcmp(b->rows[3].reason,"opening reference"),"saved channel before registration, missing infected value skipped");
    {a::Journal::Guard guard(j.lock);j.Add(a::Row("busy"));}
    Check(j.busy==1,"busy drops once");
    for(unsigned i=0;i<j.Capacity;++i)j.Add(a::Row("fill"));
    Check(off==run(true)&&j.full==12,"full recorder preserves signed packet and counts every loss");
    b=j.Take();Check(b&&b->size==j.Capacity,"bounded queue");
    std::puts("PASS r639 rescue placement, layer, release and bytes off/on/full, history, channels and busy loss");
    // Synthetic clock and pose getters. No native calls or game process.
    for(unsigned mode=0;mode<3;++mode){
        j.watching=mode?6:0;
        constexpr unsigned frames=10000;
        auto start=std::chrono::steady_clock::now();
        for(unsigned i=0;i<frames;++i){
            if(i%500==0){j.Take();j.until=GetTickCount64()+10000;}
            for(unsigned k=0;k<100;++k)(void)j.Match(30+k,true);
            if(!a::Watching())continue;
            j.Add(a::Row("script"));
            for(unsigned k=1;k<=3;++k){
                a::Value("body",k,pose);a::Value("draw",k,pose);
                a::Value("rig input",k,pose);a::Value("rig commit",k,pose);
            }
            if(mode==2){
                channels();
                for(unsigned k=0;k<16;++k)a::Value("writer",1,pose);
            }
        }
        const auto us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();
        std::printf("alignment mode %u %.4f us/frame\n",mode,us/frames);
    }
    j.Take();j.watching=0;
    Check(j.full==12,"benchmark within capacity");
}
}
