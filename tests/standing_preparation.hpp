// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "combat_history.hpp"
#include "standing_bite.hpp"
#include "standing_draw_checks.hpp"
#include "../src/standing_proof.hpp"

namespace standing_preparation_tests {
namespace gr=standalone::grab_replay;
namespace st=gr::standing;
namespace rv=standalone::coop_revive;
namespace bite=standalone::deadly_bite;
namespace sim=grab_replay_checks;
namespace pc=standalone::paired_down::native;
namespace hc=standalone::human_clip;
using sim::Check;
using gr::Id;
using Image=combat_history_tests::Image;

inline void Assets(){
    // The saved role, resident name, length and hierarchies. No source
    // skeleton, map or sampler was present in the saved resident row.
    constexpr Id role=11386280692515484533ULL,local=11971472875485377556ULL;
    constexpr unsigned rig=0x9c0d14d8u,donor=0xc1cca4f4u;
    Image m;
    m.Set(4000+0x18,local);m.Set(4200+0x22,std::uint16_t{62});m.Set(4204,donor);m.Set(11004,rig);
    const auto read=[&](Id at,auto& v){
        if(at==1+standalone::retail::human_clip::RetargetEnabled)at=19750;
        return m.Read(at,v);
    };
    const auto lookup=[&](Id name){
        return standalone::coop_revive_play::performers::InspectClip(true,100,name,read,
            [](Id controller,Id requested,const char**){return controller==600&&(requested==role||requested==local)?Id{4000}:0;});
    };
    const hc::StockTables tables{
        +[](Id,unsigned from,unsigned to)->Id{return from==19&&to==22?12000:0;},
        +[](Id,unsigned from)->Id{return from==19?13000:0;}};
    const auto map=[&](const st::Clip& c,unsigned& source,unsigned& target){
        return st::Map(100,c,source,target,1,read,tables);
    };
    const auto resolve=[&]{return st::Resolve(role,lookup,map);};
    Check(!lookup(role).seconds&&!resolve().Bound(),"saved mismatch accepted without a map");
    // Synthetic positive control, using the real ordered-map validator.
    m.Set(19750,std::uint8_t{1});m.Set(9000+0xd8,Id{11000});
    m.Set(10000+0x34,22u);m.Set(10000+0x48,192u);m.Set(4000+0x50,19u);
    m.Set(4208,128u);m.Set(4212,std::uint16_t{1});m.Set(4200+0x14,0x30u);
    m.Set(12008,19u);m.Set(12012,22u);m.Set(12000+0x18,Id{15000});m.Set(12000+0x40,Id{16000});
    m.Set(12000+0x3c,1.12f);m.Set(13000+0x34,19u);m.Set(13000+0x38,donor);
    m.Set(13000+0x48,208u);m.Set(13000+0x50,Id{14000});m.Set(13000+0x78,Id{15500});
    m.Set(13000+0x94,96u);m.Set(14004,donor);
    m.Set(11000+0x10,hc::Layout{192,192,8,1,0,3});m.Set(14000+0x10,hc::Layout{208,208,10,3,0,4});
    m.Set(16000,Id{17000});m.Set(16008,Id{3});m.Set(16000+0x18,1u);m.Set(17000,Id{1});
    m.tape.clear();
    const auto valid=resolve();
    Check(valid.Bound()==st::Asset{local,4000,4200,role,600,10000,donor,rig,19,22,st::Asset::Mapping::Ordered}&&valid.self&&valid.repeated&&
          valid.map==hc::Decision::Mapped&&valid.seconds==61.f/30.f,"proven resident was rejected");
    const auto reads=m.tape.size();
    // An exact role on its own rig needs no mapping. Either a name or
    // hierarchy change alone must still pass its corresponding checks.
    m.Set(4204,rig);
    Check(resolve().Bound()==st::Asset{local,4000,4200,role,600,10000,rig,rig,19,22,st::Asset::Mapping::Same}&&resolve().map==hc::Decision::Same,
          "resident name on the same rig did not bind");
    m.Set(4000+0x18,role);
    Check(resolve().Bound()==st::Asset{role,4000,4200,role,600,10000,rig,rig,0,0,st::Asset::Mapping::Same}&&!resolve().self,
          "direct name and hierarchy no longer work");
    m.Set(4204,donor);
    Check(resolve().map==hc::Decision::Mapped,"exact name skipped a different hierarchy");
    m.Set(19750,std::uint8_t{0});
    Check(!resolve().Bound(),"disabled mapping admitted");
    m.Set(19750,std::uint8_t{1});m.Set(4000+0x18,local);
    for(size_t i=1;i<=reads;++i){
        m.tape.clear();m.fault=i;
        Check(!resolve().Bound(),"failed resident or mapping read admitted");
    }
    m.fault=0;
    for(unsigned changed=1;changed<=2;++changed){
        unsigned call{};
        const auto drift=st::Resolve(role,[&](Id name){
            auto c=lookup(name);if(call++==changed)++c.art;return c;
        },map);
        Check(!drift.Bound(),"changed lookup identity admitted");
    }
    const auto saved=standalone::infected_matcher::samplerMethods;
    auto& methods=standalone::infected_matcher::samplerMethods;
    methods.plainTable=8000;methods.plainLeaf=9000;
    m.Set(3300+0x108,local);
    const auto scan=[&](bool identity,bool& complete,pc::ScanProof* proof=nullptr){
        return pc::SampleWith(100,role,read,&complete,{},identity,proof,valid.Bound());
    };
    bool complete{};
    Check(!scan(true,complete)&&complete,"identity-only retention borrowed an alias");
    pc::ScanProof proof{};
    m.tape.clear();const auto bound=scan(false,complete,&proof);
    Check(complete&&bound&&bound->art==4000&&bound->state==local&&proof.walk[1].matched==local,
          "resolved sampler did not follow the actor");
    const auto tape=m.tape;m.tape.clear();
    Check(scan(false,complete)==bound&&tape==m.tape,"history changed a cursor decision");
    for(size_t i=1;i<=tape.size();++i){
        m.tape.clear();m.fault=i;
        Check(!scan(false,complete)&&!complete,"a torn cursor became a clean absence");
    }
    m.fault=0;
    m.Set(3300+0x108,role);
    Check(scan(false,complete).has_value()&&complete,"requested state with verified resident rejected");
    m.Set(3100+0x12,std::uint16_t{2});m.Set(3208,Id{3500});m.Set(3500+0x108,local);
    Check(!scan(false,complete)&&!complete,"conflicting logical and resident layers admitted");
    m.Set(3100+0x12,std::uint16_t{1});m.Set(4000+0x38,Id{4300});
    Check(!scan(false,complete)&&!complete,"changed data admitted");
    m.Set(4000+0x38,Id{4200});m.Set(3300+0x108,Id{99});
    pc::ScanProof unrelated{};
    Check(!scan(false,complete,&unrelated)&&complete&&unrelated.walk[0].visited==1&&
          unrelated.walk[0].names[0]==99&&unrelated.walk[1].names[0]==99&&!unrelated.walk[0].matched,
          "unrelated cursor disappeared from history");
    methods=saved;
    std::printf("PASS standing assets, %zu failed mapping reads, %zu failed cursor reads and strict retention\n",reads,tape.size());
}

inline st::Grip Snapshot(const gr::Cast& c){
    st::Grip g{};
    g.actions[0]={c.patientAction,c.move.action,c.lineage,static_cast<unsigned>(c.patientGeneration)};
    g.actions[1]={c.holderAction,c.move.action,c.lineage,static_cast<unsigned>(c.holderGeneration)};
    g.clips={101,102};return g;
}
inline void Changes(const gr::Cast& c){
    for(unsigned changed:{0u,1u}){
        unsigned passes[2]{};
        Check(st::Prepare(c,[&]{return Snapshot(c);},[&](unsigned i,Id){return i!=changed||!passes[i]++;},
                          []{return true;},[]{return true;})!=nullptr,"replaced layer survived placement");
    }
    for(unsigned bits=0;bits<65536;++bits){
        unsigned pass{};
        const auto read=[&]{
            auto g=Snapshot(c);
            for(unsigned i=0;i<2;++i){
                const unsigned faults=bits>>(i*6);
                auto& a=g.actions[i];
                if(faults&1)++a.instance;
                if(faults&2)++a.generation;
                if(faults&4)++a.lineage.step;
                if(faults&8)++a.name;
                if(faults&16)g.clips[i]=0;
                if(pass&&(faults&32))++g.clips[i];
            }
            ++pass;return g;
        };
        const auto why=st::Prepare(c,read,[&](unsigned i,Id){return !(bits&(4096u<<i));},
            [&]{return !(bits&16384);},[&]{return !(bits&32768);});
        Check((why==nullptr)==(bits==0),"invalid action, clock or placement survived preflight");
    }
}

#include "standing_handoffs.inl"

// Independent oracle over event positions. The last VM sample before the
// injury wins only if both clocks had appeared and the cast had not changed
// since that sample. A later VM sample cannot manufacture an earlier decision.
inline void Schedules(){
    const auto sign=[](rv::Bytes){return std::array<std::uint8_t,rv::MacSize>{};};
    const auto oldCapture=gr::capture;const auto oldCan=rv::canPresent;const auto oldSample=sim::sample;
    const bool enabled=gr::enabled,standing=gr::standingPlayback,oldBite=bite::enabled;
    const Id oldPeer=gr::peerScope,oldStanding=gr::standingPeer;
    const auto oldSaved=bite::savedHold.exchange({});
    const bool archive=standalone::combat_history::archive.exchange(false);
    gr::enabled=gr::standingPlayback=bite::enabled=true;
    gr::capture=&sim::Sample;rv::canPresent=&sim::Binding;
    Image image;
    image.Set(4200+0x22,std::uint16_t{62});
    auto& methods=standalone::infected_matcher::samplerMethods;
    const auto savedMethods=methods;
    methods.plainTable=8000;methods.plainLeaf=9000;
    unsigned count{},signedCount{},crossed{},review{};
    enum Event {Victim,Holder,Replace,SampleA,SampleB,Hit};
    for(bool host:{false,true})for(unsigned which=0;which<3;++which)for(unsigned change=0;change<4;++change){
        std::array<Event,6> order{Victim,Holder,Replace,SampleA,SampleB,Hit};
        bool reviewed=false;
        do{
            const auto at=[&](Event e){return std::find(order.begin(),order.end(),e)-order.begin();};
            const auto last=(std::max)(at(SampleA)<at(Hit)?at(SampleA):-1,at(SampleB)<at(Hit)?at(SampleB):-1);
            const bool expected=last>at(Victim)&&last>at(Holder)&&(at(Replace)>at(Hit)||at(Replace)<last);
            sim::rescue::Pair pair(sign);pair.guest.room.generation=pair.host.room.generation;pair.Ready();
            auto& seat=host?pair.host:pair.guest;
            const Id scope=seat.room.generation,binding=seat.See(pair.at).binding;
            gr::peerScope=scope;gr::standingPeer=scope;
            auto& c=sim::sample;
            const Id hold=bite::holds[which].name;
            c={{hold,33,41,42,{},1},seat.physical.entry,83,seat.physical.generation,11,{12,3,1},true};
            c.patientAction=100;c.holderAction=200;c.patientGeneration=8;c.holderGeneration=9;
            c.patientBody=10;c.holderBody=20;
            if(!count)Changes(c);
            bool active[2]{};
            for(auto e:order){
                const auto now=seat.Time(pair.at);
                if(e==Victim||e==Holder)active[e]=true;
                else if(e==Replace){
                    if(change==0)++c.patientAction;
                    if(change==1)++c.holderAction;
                    if(change==2)++c.patientGeneration;
                    if(change==3)++c.holderGeneration;
                }else if(e==Hit){
                    standalone::injuries::Damage damage({"physical hit",77,host?41u:42u,host?42u:41u,33,1,0,12.f});
                    pair.Knock(seat);
                }else{
                    gr::Request plan{};plan.scope=scope;plan.binding=binding;
                    if(!st::Prepare(c,[&]{return Snapshot(c);},[&](unsigned i,Id){return active[i];},
                                    []{return true;},[]{return true;})){
                        plan.local=true;plan.received=now;plan.cast=c;plan.cue.move=c.move;
                        plan.cue.move.action=gr::standingMove;plan.cue.move.clips=gr::standingClips;plan.cue.standing=true;
                        plan.bite={hold,seat.physical.id,0,0,c.playerGeneration,c.enemyGeneration,
                                   static_cast<unsigned>(c.patientGeneration),static_cast<unsigned>(c.holderGeneration),c.lineage,{2.f,2.f}};
                    }
                    seat.channel.PrepareBite(plan);
                }
                ++pair.at;
            }
            auto& gate=seat.channel.Bite();auto ticket=gate.Read();
            Check(gate.Change(ticket,bite::Answered),"stock did not retain priority");
            const auto now=seat.Time(pair.at);
            Check(!seat.channel.Fallback(now).cue.episode,"preparation displaced pending stock");
            gate.Refuse(ticket);
            const auto got=seat.channel.Fallback(now);
            Check(got.cue.standing==expected,"preflight schedule differs from independent event ordering");
            if(expected){
                crossed+=handoff::Cross(image,got);
                if(!change&&!reviewed){review+=handoff::Review(image,got);reviewed=true;}
            }
            Check(seat.See(pair.at).bleedRemainingMs==rv::InitialBleedMs-static_cast<unsigned>(6-at(Hit)),"preparation changed bleed time");
            ++count;signedCount+=got.cue.standing;
        }while(std::next_permutation(order.begin(),order.end()));
    }
    gr::capture=oldCapture;rv::canPresent=oldCan;sim::sample=oldSample;gr::enabled=enabled;
    gr::standingPlayback=standing;gr::peerScope=oldPeer;gr::standingPeer=oldStanding;bite::enabled=oldBite;
    bite::savedHold=oldSaved;standalone::combat_history::archive=archive;
    methods=savedMethods;
    Check(count==17280&&signedCount==1920&&crossed==1920*96*4*2&&review==36,"schedule coverage");
    std::printf("PASS standing command handoffs, %u schedules, %u review cases and borrowed, changed data and replacement controls\n",crossed,review);
    std::printf("PASS r754 standing preparation, 65536 proof combinations, %u orders, %u eligible, unchanged bleed time\n",count,signedCount);
}
inline void DrawChecks(){
    namespace draw=standing_draw_checks;
    namespace trace=standalone::rescue_trace;
    using F=draw::Fault;
    unsigned cases{};
    for(unsigned i:{0u,1u})for(unsigned seat:{0u,1u})for(bool mapped:{false,true})for(bool alias:{false,true}){
        const Id clip=gr::standingClips[i],name=alias?clip+1:clip;
        const trace::Life life{100,21,10,7,2,3};
        draw::Image base;
        base.Emit(life.body,name,mapped,.5f);
        const auto fit=draw::Resolve({base},life.body,clip,name);
        Check(fit&&draw::Draw(base,i,seat,life,fit,.5f,32,16),"fitted clip did not contribute");
        Check(draw::Draw(base,i,seat,life,fit,.5f,32,16,F::None,true)==!mapped,"ordinary hierarchy check changed");
        Check(!draw::Draw(base,i,seat,life,fit,.5f,16,16),"old frame confirmed");
        if(!i)Check(!draw::Draw(base,i,seat,life,fit,.75f,32,16),"wrong victim phase confirmed");
        for(auto fault:{F::Asset,F::Data,F::Name,F::Control,F::Rig,F::Receiver,F::Authored,F::Source,F::Target,
                        F::Disabled,F::JointMap,F::Mask,F::Scale,F::Incomplete,F::Rebuilt,F::Hidden,F::NoOutput,F::DifferentProgram}){
            if(!mapped&&fault>=F::Source&&fault<=F::Scale)continue;
            if(fault<F::Incomplete||fault==F::NoOutput){
                auto before=base;before.Change(fault,life.body,name);
                Check(!draw::Draw(before,i,seat,life,fit,.5f,32,16),"wrong operand or absent contribution credited");
                ++cases;
            }
            auto after=base;
            Check(!draw::Draw(after,i,seat,life,fit,.5f,32,16,fault),"changed or incomplete program credited");
            ++cases;
        }
        for(unsigned k=0;k<4;++k){
            auto wrong=fit;
            if(k==0)wrong.mapping=st::Asset::Mapping::None;
            if(k==1)++wrong.skeleton;
            if(k==2)++wrong.source;
            if(k==3)++wrong.target;
            if(k>=2&&!mapped)continue;
            Check(!draw::Draw(base,i,seat,life,wrong,.5f,32,16),"wrong fit accepted");
            ++cases;
        }
    }
    std::printf("PASS standing draw readers, both roles and seats, mapped and same hierarchy, %u refusals\n",cases);
}
inline void Run(){Assets();DrawChecks();Schedules();}
}
