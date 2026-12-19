#pragma once
#include "../src/infected_continuity.hpp"
#include <thread>
#include <vector>

namespace infected_continuity_tests {
namespace ih=standalone::infected_history;
inline void Run(){
    using namespace ih;
    namespace c=standalone::continuity;
    Writer writer{issued.load()};
    std::vector<Row> rows;
    const auto take=[&](std::string_view bytes){
        const auto start=rows.size();
        rows.resize(start+bytes.size()/sizeof(Row));
        std::memcpy(rows.data()+start,bytes.data(),bytes.size());
        for(size_t i=start;i<rows.size();++i)Check(rows[i].seal==rows[i].Hash(),"sealed rows");
        return true;
    };
    const auto key=Owner(42,3);
    owners[2]=key;
    const auto begin=[&]{Observation o;o.Begin(2,owners[2]);return o;};
    const Layout first{1,10,20,30,40,50,60},second{2,10,20,31,40,50,61};
    const auto job=[&](Observation o,Id stream,unsigned seq,Id frame,Layout layout){
        o.selected=seq?stream:0;o.selectedBinding=o.owner>>32;
        o.Finish(stream,frame,seq,0,true,!seq,seq!=0,layout);
    };
    for(unsigned i=1;i<60;++i)job(begin(),6,1,i,first);
    Check(issued==writer.saved,"steady host jobs stay in memory");
    auto late=begin();late.selected=6;late.selectedBinding=3;
    {Changes reset(2);reset.Note(7,c::Denied,3);}
    late.Finish(7,60,1,0,true,false,true,first);
    job(begin(),7,0,61,second);job(begin(),7,0,61,second);
    {Changes q(2);q.Note(8,c::Clear,374);}
    owners[2]=Owner(42,4);
    {Changes q(2);q.Note(9,c::Clear,0);}
    job(begin(),9,0,62,first);
    {Changes setup(2,4);setup.Note(10,c::Identity,0);setup.Note(11,c::RigChange,0);setup.assigned=12;}
    auto melee=begin();melee.handback=12;
    melee.Finish(12,63,0,0,true,true,false,first);
    job(begin(),12,4,64,first);
    writer.Drain(take);
    auto count=[&](Kind k){return std::count_if(rows.begin(),rows.end(),[&](const auto& r){return r.kind==k;});};
    Check(count(Move)==1&&count(Stock)==1&&std::count_if(rows.begin(),rows.end(),[](const auto& r){return r.layout&moved;})==2&&count(Fresh)==1&&count(Unknown)==1,"first stock and two moves");
    Check(rows.back().seq==4&&rows.back().frames==3&&rows.back().stream==12&&rows.back().binding==4,"new stream and binding");
    Check(rows[rows.size()-2].op==melee.start&&rows[rows.size()-3].layout==12,"actual assignment and handback job");
    Check(first.Compare(second)==(1+4+32+64+512)&&first.Compare({})==0,"known fields and unavailable buffers");
    std::cout<<"PASS r664 first loss survives re-enrollment and delayed selection, handback identity and assigned stream\n";
    auto retired=begin();retired.handback=13;
    owners[2]=Owner(43,5);
    retired.Finish(13,65,0,0,true,true,false,first);writer.Drain(take);
    Check(rows.back().life==42&&rows.back().kind==Unknown&&!lives[43].open,"late owner cannot charge replacement");
    auto& held=ring[(issued+1)%ring.size()];
    held.busy.test_and_set();lives[43].busy.test_and_set();
    std::thread competitor([&]{Put({0,Move,43});job(begin(),13,0,66,first);});
    competitor.join();lives[43].busy.clear();held.busy.clear();
    writer.Drain(take);
    Check(count(Gap)==1&&rows.back().kind==Unknown&&drops==2,"busy producers never wait");
    for(unsigned seq=7;seq<=9;++seq)begin().Finish(13,66,seq,7,false,false,false,{});
    job(begin(),13,0,67,first);
    Stop();writer.Drain(take);
    Check(rows.back().kind==Summary&&rows.back().life==43&&rows.back().frame==1&&rows.back().seq==1,"partial second on exit");
    unsigned refused{};
    for(const auto& r:rows)if(r.kind==Summary&&r.life==43)refused+=r.op;
    Check(count(Refusal)==1&&refused==3,"identical refusals retain total");
    unsigned total{};
    for(const auto& r:rows)if(r.kind==Summary&&r.life==42)total+=r.frame;
    Check(total==65,"all ordinary jobs counted");
    const auto final=issued.load();job(begin(),13,4,68,first);writer.Drain(take);
    Check(!begin().owner&&issued==final,"exit stays closed");
    std::cout<<"PASS r664 forced writer overlap, changed identity, summaries and exit\n";
    ending=false;
    {Changes store(2,23);store.Note(14,c::RigChange,22);store.assigned=15;
     auto back=begin();back.handback=15;job(back,15,0,68,first);}
    job(begin(),15,23,69,second);writer.Drain(take);
    Check(rows.back().kind==Fresh&&rows.back().seq==23,"late Store cannot rewind handback");
    Writer fail{issued.load()};
    Put({0,Stock,43});fail.Drain([](auto){return false;});
    Check(fail.failed&&!enabled&&!begin().owner,"write failure stops probes");
    enabled=true;
    writer.saved=issued=maxRows-2;
    Put({0,Stock,43});Put({0,Stock,43});writer.Drain(take);
    const auto clock=lives[43].clock.load();
    for(unsigned i=0;i<100;++i){Changes q(2);q.Note(14,c::Clear,5);job(begin(),15,4,68,first);}
    Check(issued==maxRows&&rows.back().kind==Limit&&writer.saved==maxRows&&
          lives[43].clock==clock&&!enabled&&maxRows*sizeof(Row)<=32000000,"cap ends probing");
    std::cout<<"PASS r664 write failure and 32 MB cap stop all observations\n";
}
}
