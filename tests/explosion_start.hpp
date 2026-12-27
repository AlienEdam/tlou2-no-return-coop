#pragma once
#include "../src/explosion_start.hpp"
#include <sstream>
#include <stdexcept>
#include <cstdio>

namespace explosion_start_tests {
namespace ex=standalone::explosion_start;
inline void Check(bool ok,const char* what){if(!ok)throw std::runtime_error(what);}
inline void Run(){
    using P=ex::Path;
    constexpr ex::Id Charge=1,Moving=2,Standing=3,Chained=4;
    const auto ask=[](const ex::HostReports& host,P path,ex::Id move,ex::Id now){return ex::Allowed(path,host.Find(9,50,1),move,now);};
    // r828, run 2: the host's chained explosion ended 9.5 s before the copy chose its own.
    {
        ex::HostReports host;
        for(ex::Id t=57906;t<=61187;t+=100)host.Note(9,50,1,Chained,t);
        for(auto path:{P::Ai,P::Script,P::Continuation,P::Signed})
            Check(!ask(host,path,Chained,70640),"an old host explosion admits nothing");
        Check(!ask(host,P::Ai,Chained,59000)&&!ask(host,P::Script,Chained,59000),"the copy never chooses, even beside the host's own");
    }
    // Same run: twelve new episodes of one standing explosion. The start came 2.4 s after the first.
    {
        ex::HostReports host;host.Note(9,50,1,Standing,98422);
        Check(ask(host,P::Signed,Standing,98482)&&ask(host,P::Signed,Standing,98822),"a prompt signed start plays");
        for(ex::Id t=98500;t<=100828;t+=60)host.Note(9,50,1,Standing,t);
        Check(!ask(host,P::Signed,Standing,100859),"new episodes of the same explosion do not make it young again");
        Check(!ask(host,P::Signed,Chained,98450),"another explosion is not the signed one");
    }
    // The charge ends in the explosion on both PCs, a little earlier or later on the copy.
    {
        ex::HostReports host;
        for(ex::Id t=1000;t<=2600;t+=100)host.Note(9,50,1,Charge,t);
        Check(ask(host,P::Continuation,Moving,2660),"copy first: the host is still charging");
        host.Note(9,50,1,Moving,2700);
        Check(ask(host,P::Continuation,Moving,2760),"host first");
        Check(ask(host,P::Signed,Moving,2760),"a new move counts from its own start");
        // r828, run 3: the host's shambler was stopped in its charge and never exploded.
        ex::HostReports stopped;stopped.Note(9,50,1,Charge,81268);
        Check(ask(stopped,P::Continuation,Moving,81700)&&!ask(stopped,P::Continuation,Moving,81800),"a stopped charge ends without an explosion");
    }
    // Rooms, lives and other enemies stay separate, and a full table reuses the oldest row.
    {
        ex::HostReports host;host.Note(9,50,1,Standing,1000);
        Check(!host.Find(8,50,1).move&&!host.Find(9,51,1).move&&!host.Find(9,50,2).move,"one life in one room");
        host.Note(9,50,1,Standing,3000);
        Check(host.Find(9,50,1).first==3000,"the same move after a silence is a new explosion");
        for(unsigned i=0;i<16;++i)host.Note(9,60+i,0,Standing,4000+i);
        Check(!host.Find(9,50,1).move&&host.Find(9,60,0).move&&host.Find(9,75,0).move,"oldest row is reused");
    }
    ex::Journal log;
    for(ex::Id t=0;t<900;t+=16)log.Note({t,5,Standing,0,0,0,P::Ai,false});
    log.Note({901,5,Standing,Standing,890,901,P::Signed,true});
    std::ostringstream out;log.Json(out);const auto text=out.str();
    Check(text.find("\"AI\":{\"refused\":57,\"allowed\":0}")!=std::string::npos&&
          text.find("\"signed\":{\"refused\":0,\"allowed\":1}")!=std::string::npos,"counts every answer");
    std::size_t rows{};for(std::size_t at=0;(at=text.find("\"tick\"",at))!=std::string::npos;++at)++rows;
    Check(rows==2,"repeated answers share a row");
    std::puts("PASS r831 a shambler copy explodes only with the host's shambler");
}
}
