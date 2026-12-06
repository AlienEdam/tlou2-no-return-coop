#pragma once
#include "../src/runner_trace.hpp"
#include <thread>

static void RunnerTraceUnits(){
    namespace t=standalone::runner_trace;
    const auto folder=std::filesystem::temp_directory_path()/("NoReturn-r14-trace-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
    t::Configure(folder,0x100000,false);t::Vm(0x1230);
    Check(!t::total&&!std::filesystem::exists(folder),"an ordinary session never opens the practice trace");
    t::Configure(folder,0x100000,true);t::Vm(0x5320);
    AcquireSRWLockExclusive(&t::eventLock);t::State(true,911,true,11,12,1,1);ReleaseSRWLockExclusive(&t::eventLock);
    Check(t::publishedHost==0,"a contended encounter marker remains eligible for retry");
    t::State(true,911,true,11,12,1,1);
    Check(t::Runner(911)&&!t::Runner(910),"only the room's bound runner has actor-level recording");
    auto dispatch=[](){for(unsigned i=0;i<150;++i)t::Vm(0x1230);};
    std::thread peer(dispatch);dispatch();peer.join();
    t::Vm(0);t::Vm(0x100000);t::Vm(0x5320);
    t::Push(t::Kind::Melee,1,12,911,13);
    t::Flush(2000);
    t::State(false,0,true);t::Flush(3100);
    Check(t::total==304&&t::otherModule==2&&!t::tableFull&&!t::ioFailed&&t::dropped==1&&t::saved==5,
          "concurrent native dispatches, stop boundaries and event readback");
    t::events.close();t::functions.close();
    const auto path=folder/(t::fileStem+".bin"),csv=folder/(t::fileStem+"-functions.csv");
    std::ifstream binary(path,std::ios::binary);std::array<t::U64,5> header{};t::Record records[5]{};
    binary.read(reinterpret_cast<char*>(header.data()),sizeof(header));
    binary.read(reinterpret_cast<char*>(records),sizeof(records));
    Check(binary.good()&&header[0]==0x0033315254524eULL&&header[1]==sizeof(t::Record)&&
          records[0].kind==static_cast<unsigned>(t::Kind::Clock)&&records[0].a==11&&records[0].b==12&&
          records[3].kind==static_cast<unsigned>(t::Kind::Melee)&&records[3].b==911,"paired offline reader receives the room and runner event");
    binary.close();
    std::ifstream names(csv);const std::string contents{std::istreambuf_iterator<char>(names),{}};
    Check(contents.find(",1230,300")!=std::string::npos&&contents.find(",5320,2")!=std::string::npos,"all observed in-image dispatch counts are preserved");
    names.close();std::filesystem::remove(path);std::filesystem::remove(csv);std::filesystem::remove(folder);
    t::Configure({},0,false);
}
