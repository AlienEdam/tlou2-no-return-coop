#pragma once
#include "../src/host_motion.hpp"
#include "../src/fit_capture.hpp"
#include "../src/search_capture.hpp"
#include "rescue_capture_controls.hpp"
#include "rescue_event.hpp"
#include <fstream>
#include <iomanip>
#include <thread>

namespace r347_tests {
namespace hm=standalone::host_motion;
namespace sc=standalone::search_capture;
namespace fit=standalone::fit_capture;
inline void Check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
inline hm::Source Source(hm::Time seq,hm::Time us,float x){
    hm::Source s{};s.pose.position={x,0,0};s.pose.rotation={0,0,0,1};
    s.sequence=seq;s.received=us;s.captured=static_cast<std::uint32_t>(us);return s;
}
inline void Run(){
    hm::History stream;hm::Render render;
    auto a=Source(1,1000000,0),b=Source(2,1100000,50);
    b.pose.rotation={0,1,0,0};
    Check(stream.Push(a)&&stream.Push(b)&&!stream.Push(a),"authenticated samples must remain ordered");
    const auto middle=render.Select(stream,1,hm::Owner::Ordinary,1050000,1100000);
    Check(middle.phase==hm::Phase::Interpolated&&std::abs(middle.pose.position[0]-17.f)<.001f&&middle.pose.rotation[1]>0.f&&middle.pose.rotation[1]<.7071f,"host position and orientation interpolate");
    const auto edge=render.Select(stream,2,hm::Owner::Ordinary,1180000,1180000);
    Check(edge.phase==hm::Phase::Fresh&&edge.pose.position[0]==50,"live edge holds the newest authenticated root");
    for(const auto owner:{hm::Owner::Signed,hm::Owner::Attached,hm::Owner::Reaction,hm::Owner::Physics,hm::Owner::Dead,hm::Owner::Space})
        Check(!render.Select(stream,2,owner,1180000,1180000).Ready(),"owner transition suppresses a cached ordinary root");
    Check(stream.Push(Source(3,1200000,53)),"buffer through signed action");
    Check(render.Select(stream,3,hm::Owner::Ordinary,1200000,1200000).pose.position[0]==53,"first ordinary draw uses the current sample");
    Check(render.Select(stream,4,hm::Owner::Ordinary,1350001,1350001).phase==hm::Phase::Expired&&!stream.Latest(),"expiry invalidates the trajectory");
    Check(!render.Select(stream,5,hm::Owner::Ordinary,1360000,1360000).Ready()&&!stream.Push(b),"outage does not freeze or resurrect an old trajectory");
    Check(stream.Push(Source(4,1400000,7))&&render.Select(stream,6,hm::Owner::Ordinary,1400000,1400000).pose.position[0]==7,"clean reacquisition");
    for(unsigned i=1;i<=12;++i)Check(stream.Push(Source(4+i,1400000+140000ull*i,7.f+50.f*i)),"long interval stream");
    auto projected=stream.Draw(3180000,3180000);
    Check(projected.Ready()&&std::abs(projected.pose.position[0]-607.f)<.0001,"zero prediction beyond the last observation");
    std::puts("PASS r347 host pose interpolation signed handback expiry and prediction bounds");

    sc::Press press{19,781,911,2,{101,102,103},{10,20,30}};
    Check(!sc::Enabled()&&!fit::journal.load(),"diagnostic defaults");
    sc::rescue=true;
    const auto x=sc::Begin(12345,press,{});
    const auto y=sc::Begin(12346,{},{});Check(x&&!y&&sc::Lookup(12345)==x&&!sc::Lookup(12346),"each press uses its original params");
    sc::Note(x,[](auto& row){row.total=2;row.groups=1;row.gatherSource="named set";auto* l=row.Entry(301);++l->listed;++l->serial;++l->declined;});
    std::thread worker([&]{
        auto k=sc::Lookup(12345);
        sc::Note(k,[](auto& row){auto* l=row.Entry(302);++l->listed;++l->worker;l->predicate=501;++l->vmYes;++l->accepted;});
    });worker.join();
    sc::End(x,true,true,0);Check(!sc::Lookup(12345),"completed registration retired");
    const auto history=sc::Json();Check(history.find("\"press\":19")!=std::string::npos&&history.find("\"worker\":1")!=std::string::npos&&history.find("\"predicate\":501")!=std::string::npos,"worker belongs to the original rescue press");
    sc::rescue=false;
    rescue_capture_controls::Run();rescue_condition_tests::Run();rescue_route_tests::Run();rescue_event_tests::Run();
    std::puts("PASS r347 search tickets join both rating lanes and retain the original press");
    auto log=std::make_unique<fit::Journal>();fit::journal.store(log.get());
    fit::Fields fields{};fields[5]=x.serial;fields[10]=93;fields[11]=94;fields[12]=302;fields[13]=501;
    auto in=fit::Enter(fields);auto other=fit::Enter(fields);
    Check(in.log==log.get()&&other.serial!=in.serial&&log->outstanding[in.slot].values[12].load()==302,"entry is published before stock returns");
    fit::End(other,true,1);fit::End(in,false,0);
    Check(log->outstanding[in.slot].tag.load()==in.serial*2&&!log->outstanding[other.slot].tag.load(),"outstanding and interrupted entries retained independently");
    wchar_t path[MAX_PATH]{};
    if(GetEnvironmentVariableW(L"NR_FIT_EVIDENCE_FIXTURE",path,MAX_PATH)){
        std::ofstream sink(std::filesystem::path(path),std::ios::binary);
        sink.write(reinterpret_cast<const char*>(log.get()),sizeof(fit::Journal));
        Check(sink.good(),"fit evidence fixture wrote");
    }
    fit::journal.store(nullptr);
    std::puts("PASS r347 fit entries survive an interrupted or outstanding ordinary rating");
}
// The archive adapter supplies observations only. Production History and Render provide every position.
inline void Replay(const char* input,const char* output){
    std::ifstream rows(input);std::ofstream out(output);Check(rows.good()&&out.good(),"open replay files");
    out<<std::setprecision(10);
    hm::History history;hm::Render render;hm::Time now{},age{},seq{},frame{};unsigned reset{},observe{};float x{},y{},z{};
    while(rows>>reset>>observe>>now>>age>>x>>y>>z){
        if(reset){history.Reset(seq);render={};}
        if(observe){auto s=Source(++seq,now,x);s.age=age;s.pose.position={x,y,z};Check(history.Push(s),"ordered archive observation");}
        const auto choice=render.Select(history,++frame,hm::Owner::Ordinary,now,now);
        if(!choice.Ready())out<<"missing\n";
        else{for(float v:choice.pose.position)out<<v<<' ';for(float v:history.Latest()->pose.position)out<<v<<' ';out<<'\n';}
    }
    Check(rows.eof()&&frame&&out.good(),"complete replay stream");
}
}
