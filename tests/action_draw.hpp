// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/gunshot_draw_watch.hpp"
#include "../src/grab_record.hpp"

namespace action_draw_tests {
using Id=std::uint64_t;
namespace mem=native_join::native;
namespace gunshot_draw=standalone::gunshot_draw;
namespace player_draw=standalone::player_draw;
namespace grab_record {
using namespace standalone::grab_record;
inline Journal journal;
inline std::atomic<Id> drawn[2]{};
}
namespace hits {struct Scope{};}
namespace bystander {struct Target{};}
namespace tw_trace {struct Pose{};}
namespace enemies {inline std::atomic<Id> scopeVersion{1};inline std::atomic<bool> worldActive{true};}
namespace enemy_animation {struct Map {Id actor,scope,generation,handle;};}
namespace animation {inline bool TraceSkeleton(Id,tw_trace::Pose&){return true;}}
struct Binding {Id actor,slot;unsigned generation;};
inline bool Current(Binding b,Id entity){return b.actor==b.slot&&b.generation==1&&b.actor==entity;}
inline Id fixtureFrame=1,tick=1;
inline Id RenderFrame(){return fixtureFrame;}
inline Id GetTickCount64(){return tick;}
struct Visibility {bool known=true,visible=true;unsigned mask=1,views=1;std::int64_t frame;};
inline Visibility QueryVisibility(Id,Id&){return {true,true,1,1,static_cast<std::int64_t>(fixtureFrame)};}
#include "../src/action_draw.inl"

namespace draw=runner_finish_draw;
using gunshot_observer_tests::Check;
struct Body {
    std::array<Id,58> body{};std::array<Id,28> rig{};std::array<Id,11> resource{};
    std::array<unsigned,2> hierarchy{0,7};std::array<Id,8> art{};
    std::array<unsigned,10> words{0x20003,1,0x60007,0,0,0,0,0,0x20004,0};
    Id id=reinterpret_cast<Id>(body.data()),model=reinterpret_cast<Id>(resource.data());
    struct List {Id start;unsigned reserved,count;} list{reinterpret_cast<Id>(words.data()),0,10};
    Body(){
        body[16]=body[55]=id;body[56]=reinterpret_cast<Id>(rig.data());
        rig[5]=model;rig[27]=resource[10]=art[7]=reinterpret_cast<Id>(hierarchy.data());
        const auto ptr=reinterpret_cast<Id>(art.data());words[4]=unsigned(ptr);words[5]=unsigned(ptr>>32);
    }
    void Build(Id clip){
        art[3]=clip;
        draw::Built(id,reinterpret_cast<Id>(&model),reinterpret_cast<Id>(&list),list.start+4,false);
    }
    void Post()const{draw::Post({id,1},tick);}
    void Finish()const{
        std::array<std::uint16_t,4> block{5};std::array<Id,5> ctx{};
        ctx[4]=reinterpret_cast<Id>(block.data());
        Check(gunshot_observer_tests::NR_TestCompletedPass(reinterpret_cast<Id>(ctx.data()),list.start+32)==0x3344,
              "finalizer result changed");
        Post();
    }
    draw::Watch Bite()const{
        draw::Watch w{1,7,0,8,0,91,id,id,id,id,body[56],1,{},false,true};
        w.fit={91,reinterpret_cast<Id>(art.data()),art[7],91,id,model,7,7,0,0,
               standalone::paired_down::RoleAsset::Mapping::Same};
        return w;
    }
    auto Grab(bool owner)const{
        grab_record::Watch g{};g.scope=1;g.owner=owner;g.began=tick;g.bodies[1]=id;g.actors[1]={id,1};g.clips[1]=92;
        return grab_record::journal.Select(g,{"selected"});
    }
};
inline void SharedJob(Body& body){
    namespace p=player_draw;
    const auto w=body.Bite();
    for(unsigned i=0;i<32;++i){
        const auto occupied=~(1u<<i);
        Check(!p::claimedPrograms.exchange(occupied),"unexpected existing claims");
        for(unsigned mode=0;mode<6;++mode){
            ++fixtureFrame;tick+=16;
            auto grab=body.Grab(bool(i&1));
            if(mode==4)grab.clips[1]=w.clip;
            draw::ArmGrab(grab);
            if(mode==0){
                draw::CancelGrab(grab);draw::ArmGrab(grab);
                Check(!draw::primary.current.load().scope&&!gunshot_draw::runnerFinisher,"refused grab retained or retried");
            }
            Check(draw::ObserveBite(w,tick+418),"shared registration");
            const bool wound=mode>=2;
            const auto serial=++p::NR_ProgramSerial[4];
            const auto ctx=reinterpret_cast<Id>(&body.model),list=reinterpret_cast<Id>(&body.list);
            const auto result=body.list.start+4;
            body.art[3]=mode==3?92:91;
            draw::Built(body.id,ctx,list,result,false,wound?draw::Receipt{body.id,serial,fixtureFrame,4,1}:draw::Receipt{});
            Check(draw::bite.lane==67+i,"wrong dynamic slot");
            if(wound){p::NR_ProgramEnd[4]=body.list.start+32;p::NR_WoundPrograms=4;}
            body.Post();
            Check(!draw::biteDraw.load().frame&&grab_record::drawn[grab.owner]!=grab.record,"unfinished shared job");
            if(mode==5)++p::NR_ProgramSerial[67+i];
            body.Finish();
            const bool bite=mode!=3&&mode!=5;
            Check((draw::biteDraw.load().frame==fixtureFrame)==bite&&
                  (grab_record::drawn[grab.owner]==grab.record)==(mode==3||mode==4),"shared draw took another clip or serial");
            if(wound)Check(p::NR_CompletedProgram[4]==serial,"wound completion lost");
            if(bite)Check(p::NR_CompletedProgram[67+i]==p::NR_ProgramSerial[67+i],"missing dynamic completion");
            draw::EndBite(w);draw::primary.Close();p::NR_WoundPrograms=0;p::NR_ProgramEnd[4]=0;
            Check(p::claimedPrograms==occupied,"leaked shared job");
        }
        p::claimedPrograms=0;
    }
    std::puts("PASS r710 shared draw in 32 slots, refusal, wound, own clips and serials only");
}
inline void Run(){
    namespace p=player_draw;
    const auto saved=p::NR_StockProgramEnd;
    const auto caller=p::NR_ProgramCaller.exchange(reinterpret_cast<Id>(&gunshot_observer_tests::NR_TestEndReturn));
    p::NR_StockProgramEnd=&gunshot_observer_tests::End;
    Body attacker,shield;const auto w=attacker.Bite();
    SharedJob(attacker);
    Check(p::ClaimProgram(31),"unavailable human fixture slot");
    for(bool owner:{false,true})for(bool grabFirst:{false,true})for(bool grabDrawFirst:{false,true}){
        ++fixtureFrame;tick+=16;
        const auto g=shield.Grab(owner);
        if(grabFirst)draw::ArmGrab(g);
        Check(draw::ObserveBite(w,tick+418),"grab blocked single bite request");
        if(!grabFirst)draw::ArmGrab(g);
        attacker.Build(92);shield.Build(91);attacker.Finish();shield.Finish();
        Check(draw::bite.lane==97&&!p::ClaimProgram(30),"dynamic slot collision");
        Check(!draw::biteDraw.load().frame&&grab_record::drawn[owner]!=g.record,"opposite clip credited");
        ++fixtureFrame;tick+=16;
        attacker.Build(91);shield.Build(92);attacker.Post();shield.Post();
        Check(!draw::biteDraw.load().frame&&grab_record::drawn[owner]!=g.record,"unfinished jobs counted");
        (grabDrawFirst?shield:attacker).Finish();
        Check((grab_record::drawn[owner]==g.record)==grabDrawFirst&&
              (draw::biteDraw.load().frame==fixtureFrame)!=grabDrawFirst,"one draw counted twice");
        if(!grabDrawFirst)draw::EndBite(w);
        Check(gunshot_draw::runnerFinisher.load()!=0,"closing one action disabled the other");
        (grabDrawFirst?attacker:shield).Finish();
        Check(draw::biteDraw.load().watch==w&&draw::biteDraw.load().frame==fixtureFrame&&grab_record::drawn[owner]==g.record,
              "independent completed draws missing");
        draw::EndBite(w);
        Check(!gunshot_draw::runnerFinisher&&p::claimedPrograms==(1u<<31),"draw slot leaked");
    }
    for(unsigned i=0;i<31;++i)Check(p::ClaimProgram(i),"full pool setup");
    Check(draw::ObserveBite(w,tick+418),"pool pressure lost registration");
    attacker.Build(91);attacker.Finish();
    Check(!draw::biteDraw.load().frame&&!draw::bite.lane,"busy slot was stolen");
    p::ReleaseProgram(3);
    ++fixtureFrame;tick+=16;attacker.Build(91);attacker.Finish();
    Check(draw::biteDraw.load().frame==fixtureFrame&&draw::bite.lane==70,"free slot not retried");
    draw::EndBite(w);
    for(unsigned i=0;i<32;++i)if(i!=3)p::ReleaseProgram(i);
    auto f=w;f.bite=false;
    draw::ArmGrab(shield.Grab(true));Check(draw::ObserveBite(w,tick+418),"bite unavailable");
    attacker.Build(91);draw::StartFinisher(f,tick+4000);attacker.Finish();
    draw::ArmGrab(shield.Grab(false));
    Check(draw::primary.current.load()==f&&!draw::ObserveBite(w,tick+418)&&!draw::biteDraw.load().frame&&
          !p::claimedPrograms,"finisher lost priority or late bite job received credit");
    draw::primary.Close();
    p::NR_StockProgramEnd=saved;p::NR_ProgramCaller=caller;
    std::puts("PASS r710 separate grab and bite draws in both orders, completed jobs only, finisher first");
}
}
