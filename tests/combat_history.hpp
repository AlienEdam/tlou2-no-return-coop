// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/combat_history_writer.hpp"
#include "../src/paired_cursor.hpp"
#include "../src/resident_clip.hpp"
#include "../src/rescue_contact.hpp"
#include <vector>
#include <stdexcept>
#include <string_view>

namespace combat_history_tests {
namespace h=standalone::combat_history;
namespace p=standalone::paired_down::native;
namespace c=standalone::coop_revive_play::performers;
namespace contact=standalone::grapple_rescue::contact;
using Id=h::Id;
using Pose=standalone::r97_roots::Pose;
inline void Expect(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
struct Image {
    std::array<unsigned char,20000> bytes{};
    std::vector<Id> tape;
    size_t fault{};
    unsigned clocks{};
    bool drift{};
    template<class T> void Set(Id at,T v){std::memcpy(bytes.data()+at,&v,sizeof v);}
    template<class T> bool Read(Id at,T& v){
        tape.push_back(at*256+sizeof v);
        if(tape.size()==fault||at>bytes.size()-sizeof v)return false;
        if(at==7000+0x78&&drift&&++clocks==2)Set(at,.5f);
        std::memcpy(&v,bytes.data()+at,sizeof v);return true;
    }
    Image(){
        Set(100+0x1b8,Id{600});Set(600+0x20,1u);Set(600+0x28,Id{700});
        Set(700+0x14,std::uint8_t{1});Set(700+8,Id{1000});Set(1008,2u);
        Set(1000+0x640,1u);Set(1000+0x638,Id{3000});Set(3000,Id{3100});
        Set(3100,Id{3200});Set(3100+0x12,std::uint16_t{1});Set(3200,Id{3300});
        Set(3300+0x108,Id{77});Set(4000+0x18,Id{77});Set(4000+0x38,Id{4200});
        Set(4200+0x22,std::uint16_t{61});Set(4200+0x1c,30.f);
        Set(3300+0x130,Id{5000});Set(5000+0xdc,1u);Set(5000+0xd0,Id{8});
        Set(5000+0xc8,Id{6000});Set(6000,Id{7000});Set(7000,Id{8000});
        Set(8000+0x70,Id{9000});Set(7000+0x68,Id{4000});Set(7000+0x78,.25f);
        Set(100+0x1c0,Id{9000});Set(9000+0x28,Id{10000});Set(10000+0x50,Id{11000});
        Set(11004,17u);Set(4204,17u);
    }
};
inline void Walks(){
    auto& methods=standalone::infected_matcher::samplerMethods;
    const auto restore=methods;methods.plainTable=8000;methods.plainLeaf=9000;
    const auto paired=[](const Image& image,bool identity=false){
        auto a=image,b=image;
        bool left{},right{};p::ScanProof proof{};
        const auto sample=[&](Image& m,bool& ok,p::ScanProof* trace){
            return p::SampleWith(100,77,[&](Id at,auto& v){return m.Read(at,v);},&ok,{},identity,trace);
        };
        const auto off=sample(a,left,nullptr),on=sample(b,right,&proof);
        Expect(off==on&&left==right&&a.tape==b.tape,"recorder changed cursor reads or result");
        return std::pair{proof,a.tape.size()};
    };
    Image image{};
    const auto [good,n]=paired(image);
    Expect(n>40&&good.results[0]&&good.results[0]==good.results[1]&&good.results[0]->seconds==2,"two stable clocks");
    for(size_t k=1;k<=n;++k){
        image.fault=k;const auto result=paired(image).first;
        Expect(result.failed&&*result.failed&&result.complete[0]!=result.complete[1],"one failed predicate per walk");
        Expect(result.walk[k>n/2].failure!=nullptr,"wrong walk fault");
    }
    image.fault=0;image.drift=true;
    Expect(std::string_view(paired(image).first.failed)=="phase changed","unstable cursor");
    image.drift=false;image.Set(3300+0x108,Id{78});
    const auto absent=paired(image).first;
    Expect(absent.complete[0]&&absent.complete[1]&&!absent.results[0]&&!absent.results[1],"absent or incomplete");
    image.Set(3300+0x108,Id{77});image.Set(3100+0x12,std::uint16_t{2});image.Set(3208,Id{3300});
    Expect(std::string_view(paired(image,true).first.failed)=="multiple matches","duplicate identity");
    image.Set(3100+0x12,std::uint16_t{129});
    Expect(std::string_view(paired(image).first.failed)=="list budget","oversized walk");
    methods=restore;
    std::printf("PASS r739 two CursorAt results, %zu independent read failures, identical read addresses and decisions\n",n);
}
inline void Clips(){
    const auto inspect=[](Image& m,Id result){
        return c::InspectClip(true,100,77,[&](Id at,auto& v){return m.Read(at,v);},
            [&](Id controller,Id name,const char** why){
                Expect(controller==600&&name==77,"wrong performer lookup");m.tape.push_back(0);
                if(!result)*why="lookup empty";
                return result;
            });
    };
    Image input{};
    const auto run=[&](Image m,Id result,const char* expected){
        auto other=m;
        const bool restore=h::enabled.exchange(false);
        auto a=inspect(m,result);h::enabled=true;auto b=inspect(other,result);
        h::Keep(h::Bite,"fixture resident","clip frames rateBits durationBits",{b.found,b.frames,b.fps,b.seconds},b.why);
        h::enabled=restore;
        Expect(m.tape==other.tape&&a.seconds==b.seconds&&std::string_view(b.why)==expected,"resident cause or reads");
        return m.tape.size();
    };
    Expect(run(input,4000,"")==11,"resident read budget");
    Expect(run(input,0,"lookup empty")==6,"lookup short circuit");
    input.fault=9;Expect(run(input,4000,"read clip hierarchy")==9,"hierarchy short circuit");
    input.fault=0;input.Set(4204,18u);run(input,4000,"invalid hierarchy match");
    input.Set(4204,17u);input.Set(4200+0x1c,0.f);run(input,4000,"invalid rate");
    input.Set(4000+0x18,Id{88});run(input,4000,"invalid clip match");
    std::puts("PASS r739 resident lookup, clip and hierarchy, frames, rate, first failure and read budget");
}
inline void Hands(){
    Image m{};
    struct Tables {unsigned named,total;Id names,world,bits;};
    const Tables table{8,8,12000,13000,14000};
    for(unsigned i=0;i<8;++i){
        m.Set(table.names+16*i,contact::joints[i]);Pose pose{};pose.position[0]=float(i+1);m.Set(table.world+sizeof(Pose)*i,pose);
    }
    m.Set(table.bits,Id{255});
    const auto sample=[&](unsigned role){
        return contact::Measure(role,table,[&](Id at,auto& v){return m.Read(at,v);},[&](Id at,void* ptr,size_t n){
            m.tape.push_back(at*256+n);
            std::memcpy(ptr,m.bytes.data()+at,n);return true;});
    };
    Expect(sample(0).valid==3&&sample(1).valid==3&&sample(2).valid==255&&sample(2).world[7].position[0]==8,"contact mask");
    Expect(m.tape.size()==44&&m.tape.front()==table.names*256+128,"count name blocks, masks and poses");
    m.Set(table.bits,Id{254});Expect(sample(0).valid==2,"unpublished wrist");
    m.Set(table.names+32,contact::joints[1]);Expect(!sample(1).valid,"duplicate symbol");
    unsigned probes{},emitted{},valid{};
    for(unsigned i=0;i<2;++i)contact::CheckCandidates([&]{return probes<3;},[&](Id name){
        Expect(name==contact::candidates[probes%2],"wrong candidate");++probes;return 1;},
        [&](Id,bool current,int){++emitted;if(current)++valid;});
    Expect(probes==3&&emitted==4&&valid==2,"changed rig must invalidate lookup");
    Pose origin{},target{};target.position[0]=4.f;target.rotation={0,.70710678f,0,.70710678f};
    float weight{};
    const auto mid=standalone::grapple_rescue::ApproachPose(origin,target,125,&weight);
    const auto progress=contact::ProgressTo(origin,mid,target);
    Expect(weight==.5f&&progress.valid==3&&std::abs(progress.rotation-.5f)<.001f&&progress.translation==.5f,"approach weights");
    Expect(contact::ProgressTo(origin,mid,origin).valid==0,"undefined root progress");
    std::puts("PASS r739 two wrist pairs, grabber contact, missing and duplicate joints, both interrupt candidates, stale rig, root fractions");
}
inline void Archive(const char* folder){
    const bool previous=h::enabled.exchange(false);
    const auto order=h::sequence.load();
    h::Keep(h::Bite,"off","",{});
    Expect(order==h::sequence&&h::Next()==0,"disabled producer");
    h::enabled=true;
    const auto index=h::lanes[h::Action].claimed.load()%h::lanes[h::Action].capacity;
    if(!folder){h::enabled=previous;return;}
    SetLastError(158);
    {
        h::Batch outer;
        {h::Batch inner;h::Keep(h::Action,"locked","field",{11});}
        Expect(GetLastError()==158&&h::actions[index].state==h::Cell::Reserved,"published under guard");
    }
    Expect(h::actions[index].state==h::Cell::Committed,"batch never committed");
    for(unsigned second=0;second<600;++second){
        const auto t=second*1000;
        h::Keep(h::Action,"swing","scope owner now episode serial move root previous stage end spawner ordinal host guest precedingSwing attackerClip defenderClip generation",
            {1,1,t,second,second,51,1,0,1,0,7,0,88,99,0,11,12,1});
        if(second%3)h::Keep(h::Action,"debit saved","wound now owner victim generation move impact pain",
            {second,t+50,88,42,3,second%2?51:0,true,true});
        for(unsigned k=0;k<120;++k)h::Keep(h::Sound,"traffic","second sequence",{second,k});
        for(unsigned k=0;k<30;++k)h::Keep(h::Bite,"playback","second attempt",{second,k});
        for(unsigned k=0;k<60;++k){
            h::Keep(h::Rescue,"frame","second frame",{second,k});
            for(unsigned i=0;i<12;++i)h::Keep(h::Rescue,"world joint",
                "sample role index joint xBits yBits zBits qxBits qyBits qzBits qwBits",
                {60*second+k,i<2?0:i<4?1:2,i,contact::joints[i<4?i%2:i-4],1.f,2.f,3.f,0.f,0.f,0.f,1.f});
        }
        if(second%4==3)h::Flush(folder,false);
    }
    h::Flush(folder,true);
    const auto closed=h::sequence.load();
    {h::Batch late;h::Keep(h::Bite,"late","",{});}
    Expect(!h::On()&&!h::active&&h::sequence==closed,"history admitted a late producer");
    for(auto& lane:h::lanes)Expect(!lane.lost&&lane.claimed.load()==lane.written.load(),"archive dropped an event");
    Expect(h::bytes&&!h::errors&&!h::capped&&!h::failedBatch,"writer failure");
    h::enabled=previous;
    std::puts("PASS r739 disabled producer, deferred publication and 600 simulated seconds through the production writer");
}
inline void Run(const char* folder){Walks();Clips();Hands();Archive(folder);}
}
