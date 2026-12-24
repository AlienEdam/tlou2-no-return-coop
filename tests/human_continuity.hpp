#pragma once
#include "../src/enemy_motion_file.hpp"
#include <chrono>

namespace human_continuity_tests {
namespace c=standalone::continuity;
namespace em=standalone::enemy_motion;
inline void Playback(){
    using Log=em::HumanPlaybackFile;
    using Row=Log::Row;
    std::array<em::Draw,6> samples{};
    for(unsigned i=0;i<samples.size();++i){
        auto& d=samples[i];
        d.actor={{1,2,3,4},5,6,7,0,0x10001,em::Human,false,100+i,200};
        d.alive=true;d.frame=10+i;d.us=10000+i;d.humanDrawTick=500+i;
        d.humanViewMask=i?0:255;d.humanActiveViews=3;d.visible=d.humanObjectVisible=!i;
        d.layers.completed=i!=3;d.layers.peer=i<2;
    }
    samples[1].layers.fallbacks=standalone::human_layers::Held;
    samples[1].humanVisibilityTick=501;samples[1].humanVisibilityCaller=0x3456;
    samples[2].layers.decision.epoch=8;samples[2].layers.decision.reset=(8ull<<32)|(5<<4)|c::Handback;
    samples[3].actor.host=true;
    samples[4].actor.kind=1;samples[5].actor.handle=0;
    Log log;
    std::array<Row,4> read{};
    auto drops=c::playbackDrops.load();
    log.Save(3,samples,[&](std::string_view bytes){
        Check(bytes.size()==sizeof(read),"four known lives");std::memcpy(read.data(),bytes.data(),bytes.size());return true;
    });
    Check(read[0].generation==0x10001&&read[0].handle==200&&read[0].local==7&&read[3].local==6&&
          read[1].mask==0&&read[1].caller==0x3456&&read[1].body==101&&read[2].reset==samples[2].layers.decision.reset&&
          read[0].owner==Log::Host&&read[1].owner==Log::Held&&read[2].owner==Log::Stock&&read[3].owner==Log::Unknown&&
          c::playbackDrops==drops+1,"full human identity, moves, ownership, handback and request caller");
    log.bytes=Log::limit-sizeof(Row);
    unsigned calls{};
    auto save=[&](auto bytes){++calls;return bytes.size()==sizeof(Row);};
    log.Save(4,samples,save);log.Save(5,samples,save);
    Check(log.bytes==Log::limit&&calls==1&&c::playbackDrops==drops+10,"cap stops on a complete sample");
    Log broken;
    broken.Save(6,samples,save);broken.Save(7,samples,save);
    Check(calls==2&&broken.failed&&broken.bytes==0,"failed write seals prefix");
    c::enabled=false;Log off;off.Save(8,samples,save);c::enabled=true;
    Check(!off.bytes&&calls==2,"disabled recorder calls no sink");
    std::cout<<"PASS r727 human playback file, ownership, visibility, handback, off, failure and cap "<<Log::limit<<" bytes\n";
}
inline void Run(){
    Playback();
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
        // Exercise all 600,000 encodes over successive bounded files. The
        // single-file cap and exact drop count are checked above.
        if(measured.bytes+wave.size()*size>limit)measured=File{};
        measured.Save(frame,wave,[&](auto data){total+=data.size();return true;});
        Check(measured.bytes<=limit,"continuity exceeded file budget");
    }
    const double elapsed=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-begin).count();
    Check(total==600000*size,"full wave bytes");
    std::cout<<"PASS r647 six jobs and record encoding us/frame "<<elapsed/100000<<" bytes/frame "<<total/100000<<"\n";
}
}
