#pragma once
#include "../src/enemy_motion_file.hpp"
#include <chrono>

namespace human_continuity_tests {
namespace c=standalone::continuity;
namespace em=standalone::enemy_motion;
inline void Run(){
    using File=em::ContinuityFile;
    constexpr auto size=sizeof(File::Row);
    constexpr auto limit=File::cap/size*size;
    c::Decision stage{};stage.gap=4;stage.check=c::Required;
    stage.Retry(true,false);Check(stage.check==c::HeldSubmit&&stage.gap==4,"submit after earlier required miss");
    stage.Retry(false,false);Check(stage.check==c::HeldResolve&&stage.gap==4,"resolve keeps busy gap");
    std::atomic<c::Id> cell{17};
    c::PublishReset(cell,0,35);Check(cell.load()==25,"contended stamp unknown");
    c::PublishReset(cell,25,51);Check(cell.load()==51,"next serial stamp");
    std::cout<<"PASS r647 reset contention and independent held retry stages\n";
    std::array<em::Draw,6> wave{};
    for(auto& d:wave){
        d.actor={{1,2,3,4},5,6,7,0,8,em::Human,false};
        d.alive=true;d.us=100;d.frame=9;d.layers.decision.control=11;
    }
    c::Decision pending{11,0,5,c::Controller},found{};
    c::ForControl(11).Publish(1,8,pending);
    for(auto control:{11u,12u}){
        found={control};c::ForControl(11).Read(2,8,found);Check(!found.check,"reconnect");
        c::ForControl(11).Read(1,9,found);Check(!found.check,"next frame");
        c::ForControl(11).Read(1,8,found);Check(bool(found.check)==(control==11),"controller reuse");
    }
    auto& busy=c::ForControl(11);
    busy.busy.test_and_set();busy.Publish(1,8,pending);busy.busy.clear();
    found={11};busy.Read(1,8,found);Check(!found.check,"busy publication hides stale candidate");
    c::ForControl(11).Publish(1,8,pending);found={11};c::ForControl(11).Read(1,8,found);
    Check(!found.check,"two jobs are ambiguous");
    std::cout<<"PASS r647 first job, controller reuse, reconnect, duplicate\n";
    for(unsigned i=0;i<4;++i)wave[i].layers.decision.commands=static_cast<c::Commands>(i);
    File encoded;
    encoded.Save(7,wave,[&](std::string_view data){
        Check(size==48&&data.size()==wave.size()*size,"fixed command record width");
        for(unsigned i=0;i<4;++i)Check(static_cast<unsigned>(data[i*size+45])==i,"command provenance byte");
        return true;
    });
    File f;
    std::string bytes;
    const auto save=[&](std::string_view s){bytes.append(s);return true;};
    auto drops=c::drops.load();
    f.bytes=limit-size;f.Save(8,wave,save);f.Save(9,wave,save);
    Check(f.bytes==limit&&bytes.size()==size&&c::drops==drops+11,"hard limit including next append");
    File broken;int calls=0;
    for(int i=0;i<2;i++)broken.Save(10,wave,[&](auto){++calls;return false;});
    Check(calls==1&&broken.failed&&c::drops==drops+23,"failed writes seal prefix");
    c::enabled=false;File off;off.Save(1,wave,save);Check(!off.bytes,"off emits nothing");
    c::enabled=true;wave[0].alive=false;wave[1].actor.host=true;wave[2].actor.kind=1;
    off.Save(1,wave,save);Check(off.bytes==3*size,"death host and other family filtered");
    auto journal=std::make_unique<em::Journal>();
    journal->SetRoom(wave.back().actor.room);
    for(unsigned i=0;i<=131072;++i)journal->Observe(wave.back());
    Check(c::drops==drops+24,"actual full motion queue counts human drops");
    journal.reset();
    std::cout<<"PASS r647 full motion queue, hard cap, failed append, death and off\n";
    for(auto& d:wave)d=wave.back();
    File measured;std::uint64_t total{};
    const auto begin=std::chrono::steady_clock::now();
    for(unsigned frame=1;frame<=100000;frame++){
        for(unsigned i=0;i<wave.size();i++){
            standalone::human_layers::Trace trace{};
            auto* old=standalone::human_layers::tracing.Set(&trace);
            auto* job=standalone::human_layers::DecisionForJob();
            job->Sample(i,frame);job->check=c::Rig;
            job->control=16ull*(i+1);
            c::ForControl(job->control).Publish(3,frame,*job);
            auto& value=wave[i].layers.decision;value.control=job->control;
            c::ForControl(job->control).Read(3,frame,value);
            wave[i].us=frame;
            standalone::human_layers::tracing.Set(old);
        }
        measured.Save(frame,wave,[&](auto data){total+=data.size();return true;});
    }
    const double elapsed=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-begin).count();
    Check(total==600000*size,"full wave bytes");
    std::cout<<"PASS r647 six jobs and record encoding us/frame "<<elapsed/100000<<" bytes/frame "<<total/100000<<"\n";
}
}
