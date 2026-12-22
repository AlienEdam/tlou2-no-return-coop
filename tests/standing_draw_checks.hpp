// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/gunshot_draw_watch.hpp"
#include "../src/rescue_trace.hpp"
#include "../src/standing_proof.hpp"

namespace standing_draw_checks {
namespace gr=standalone::grab_replay;
namespace st=gr::standing;
namespace hc=standalone::human_clip;
namespace npc=standalone::gunshot_draw;
namespace trace=standalone::rescue_trace;
namespace pd=standalone::player_draw;
using gr::Id;
constexpr unsigned receiver=0x9c0d14d8u,donor=0xc1cca4f4u;
constexpr Id start=18000,rig=9000,model=10000;
enum class Fault { None, Asset, Data, Name, Control, Rig, Receiver, Authored, Source, Target,
                   Disabled, JointMap, Mask, Scale, Incomplete, Rebuilt, Hidden, NoOutput, DifferentProgram };

// Platform inputs only. A single ordinary clip produces slot zero. The
// controller lookup, ordered pair and op 7 operand are independently mutable.
struct Image {
    std::array<unsigned char,20000> bytes{};
    template<class T> void Set(Id at,T value){std::memcpy(bytes.data()+at,&value,sizeof value);}
    Image(){
        Set(200,model);Set(250,start);Set(262,10u);
        Set(rig+0x28,model);Set(rig+0xd8,Id{11000});Set(model+0x50,Id{11000});Set(11004,receiver);
        Set(10000+0x34,22u);Set(10000+0x48,192u);Set(4000+0x50,19u);
        Set(4000+0x38,Id{4200});Set(4200+0x22,std::uint16_t{62});Set(4200+0x1c,30.f);
        Set(4208,128u);Set(4212,std::uint16_t{1});Set(4200+0x14,0x30u);
        Set(19750,std::uint8_t{1});Set(12008,19u);Set(12012,22u);
        Set(12000+0x18,Id{15000});Set(12000+0x40,Id{16000});Set(12000+0x3c,1.12f);
        Set(13000+0x34,19u);Set(13000+0x38,donor);Set(13000+0x48,208u);Set(13000+0x50,Id{14000});
        Set(13000+0x78,Id{15500});Set(13000+0x94,96u);Set(14004,donor);
        Set(11000+0x10,hc::Layout{192,192,8,1,0,3});Set(14000+0x10,hc::Layout{208,208,10,3,0,4});
        Set(16000,Id{17000});Set(16008,Id{3});Set(16000+0x18,1u);Set(17000,Id{1});
    }
    void Emit(Id body,Id name,bool mapped,float phase){
        Set(body+0x1b8,Id{600});Set(body+0x1c0,rig);
        Set(4000+0x18,name);Set(4204,mapped?donor:receiver);
        Set(start,std::array<unsigned,10>{0x20003,1,0x60007,0,4000,0,0,std::bit_cast<unsigned>(phase),0x20004,0});
    }
    void Change(Fault fault,Id body,Id name){
        switch(fault){
        case Fault::Asset:Set(4600+0x18,name);Set(4600+0x38,Id{4200});Set(4600+0x50,19u);Set(start+16,4600u);break;
        case Fault::Data:std::memcpy(bytes.data()+4500,bytes.data()+4200,128);Set(4000+0x38,Id{4500});break;
        case Fault::Name:Set(4000+0x18,name+1);break;
        case Fault::Control:Set(body+0x1b8,Id{601});break;
        case Fault::Rig:Set(body+0x1c0,Id{9100});break;
        case Fault::Receiver:Set(11004,receiver+1);break;
        case Fault::Authored:Set(4204,receiver+1);break;
        case Fault::Source:Set(4000+0x50,20u);break;
        case Fault::Target:Set(model+0x34,23u);break;
        case Fault::Disabled:Set(19750,std::uint8_t{0});break;
        case Fault::JointMap:Set(12000+0x18,Id{});break;
        case Fault::Mask:Set(17000,Id{});break;
        case Fault::Scale:Set(12000+0x3c,0.f);break;
        case Fault::NoOutput:Set(start+4,2u);Set(start+24,1u);break;
        case Fault::DifferentProgram:Set(start+28,0x3e800000u);break;
        default:break;
        }
    }
};
struct Read {
    Image& mem;
    hc::StockTables tables{
        +[](Id,unsigned from,unsigned to)->Id{return from==19&&to==22?12000:0;},
        +[](Id,unsigned from)->Id{return from==19?13000:0;}};
    Id ImageBase()const{return 1;}
    bool Bytes(Id at,void* out,size_t n)const{
        if(n>mem.bytes.size()||at>mem.bytes.size()-n)return false;
        std::memcpy(out,mem.bytes.data()+at,n);return true;
    }
    bool operator()(Id at,auto& value)const{
        if(at==ImageBase()+standalone::retail::human_clip::RetargetEnabled)at=19750;
        return Bytes(at,&value,sizeof value);
    }
};
inline st::Asset Resolve(Read read,Id body,Id requested,Id resident){
    return st::Resolve(requested,[&](Id name){
        return standalone::coop_revive_play::performers::InspectClip(true,body,name,read,
            [&](Id ac,Id clip,const char**){return ac==600&&(clip==requested||clip==resident)?Id{4000}:0;});
    },[&](const st::Clip& c,unsigned& from,unsigned& to){
        return st::Map(body,c,from,to,read.ImageBase(),read,read.tables);
    }).Bound();
}

inline bool Draw(Image& image,unsigned role,unsigned seat,trace::Life life,const st::Asset& fit,
                 float phase,Id frame,Id since,Fault after=Fault::None,bool ordinary=false){
    Read read{image};
    if(role){
        npc::Watch w{};w.actor=life.body;w.clip=fit.name;
        Id end{};
        auto g=npc::ReadGraph(w,frame,200,250,start+4,seat!=0,end,nullptr,ordinary?nullptr:&fit,read);
        if(!end||g.contributes!=pd::Fact::Yes)return false;
        if(ordinary)return true;
        constexpr unsigned lane=pd::FirstDynamicProgram;
        g.serial=frame+1;
        const auto oldEnd=pd::NR_ProgramEnd[lane].exchange(end);
        const auto oldSerial=pd::NR_ProgramSerial[lane].exchange(g.serial+(after==Fault::Rebuilt));
        const auto oldDone=pd::NR_CompletedProgram[lane].exchange(after==Fault::Incomplete?0:g.serial);
        image.Change(after,life.body,fit.name);
        const bool ok=after!=Fault::Hidden&&frame>since&&
            npc::ProgramCompleted(lane,g,rig,frame,&fit,life.body,read);
        pd::NR_ProgramEnd[lane]=oldEnd;pd::NR_ProgramSerial[lane]=oldSerial;pd::NR_CompletedProgram[lane]=oldDone;
        return ok;
    }
    std::array<unsigned,10> words{};
    if(!read.Bytes(start,words.data(),sizeof words))return false;
    trace::Program proof{};
    const auto layer=trace::CommandLayer(words,start,life.body,rig,model,receiver,ordinary?nullptr:&fit,proof,
                                         read,[](Id){return false;});
    if(ordinary)return layer.clip==fit.name&&!layer.uncertain;
    const bool enabled=trace::enabled,watching=trace::watchStanding;
    trace::enabled=trace::watchStanding=true;
    const auto oldWatch=trace::watch[seat].exchange(life);
    const auto oldBite=trace::bite[seat].exchange({life,fit,since+450});
    const auto oldVisible=trace::visibleLayer[seat].exchange({});
    const auto attempt=trace::BeginProgram(seat);
    const trace::Graph g{life,frame,frame+1,rig,layer,attempt,proof};
    image.Change(after,life.body,fit.name);
    if(after==Fault::Rebuilt)trace::BeginProgram(seat);
    const bool done=trace::Completed(g,seat,life,frame,rig,g.serial,after==Fault::Incomplete?0:g.serial);
    const bool current=done&&trace::Confirmed(g,seat,frame,read);
    trace::Draw(seat,life,frame,after!=Fault::Hidden,done,g.layer,current?g.program:trace::Program{});
    const auto seen=trace::visibleLayer[seat].exchange(oldVisible);
    trace::watch[seat].store(oldWatch);trace::bite[seat].store(oldBite);
    trace::enabled=enabled;trace::watchStanding=watching;
    return trace::Visible(seen,life,since,fit,phase);
}
}
