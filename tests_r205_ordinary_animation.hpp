#pragma once
#include "tests_r80_infected_pose.hpp"
#include "tests_r204_rendered_participants.hpp"

namespace r205_tests {
namespace cmd=standalone::r97_commands;
namespace ordinary=standalone::ordinary_animation;
namespace rc=standalone::tw_player_root_commit;
using Id=std::uint64_t;
void Native();
std::vector<std::uint8_t> Encoded(unsigned skeleton,bool includeTable);
inline constexpr char Pass[]="PASS r205 ordinary arrivals by occurrence, same-identity rig hold and opt-in copy pass writes";
inline void Switch(){
    wchar_t exe[MAX_PATH]{};
    Check(GetModuleFileNameW(nullptr,exe,MAX_PATH)>0,"locate offline test executable");
    const auto path=std::filesystem::path(exe).parent_path()/("copy-pass-fixture-"+std::to_string(GetCurrentProcessId())+".ini");
    std::filesystem::remove(path);
    for(const int mode:{-1,0,1}){
        if(mode>=0)Check(WritePrivateProfileStringW(L"NoReturnStandalone",L"CopyPassReassert",mode?L"1":L"0",path.c_str())!=0,"write isolated option");
        rc::ReadCopyPassOption(path.c_str());
        Check(rc::copyPassReassert.load()==(mode==1),"missing and zero observe, one opts in");
        standalone::tw_trace::CopyPassHistory history;
        for(unsigned pass=1;pass<=3;++pass){
            tw_player_locator_tests::Fixture f;
            const native_join::Body target{{12,0,31,1,0,0,0,1}};
            const auto before=f.remote.data,physical=f.local.data;
            f.Select(target);
            standalone::tw_trace::CopyPass row{};row.tick=100+pass;row.pass=pass;row.serial=1;
            row.completed=rc::ReassertPass([&]{row.issued=true;return f.Apply(target);});
            history.Note(row);
            standalone::tw_trace::NativeCopyWriter writer{};writer.tick=row.tick;writer.jobType=32;history.NoteWriter(writer);
            Check(row.completed==(mode==1)&&row.issued==(mode==1)&&f.state.step==(mode==1?4u:0u)&&
                  (mode==1?rc::SameOutput(f.remote.Pose().local,target):f.remote.data==before)&&f.local.data==physical,
                  "all three pass sites observe the displacement, optional setter touches only the copy");
        }
        const auto json=history.Json();
        Check(json.find("\"nativeWriterTotal\":3")!=std::string::npos&&json.find("\"evaluationPass\":3")!=std::string::npos,
              "writer and divergence receipts survive both modes");
    }
    std::filesystem::remove(path);rc::ReadCopyPassOption(path.c_str());
}
inline void Run(){Switch();Native();std::cout<<Pass<<'\n';}

inline void Archive(const char* input,const char* output){
    Switch();
    std::ifstream in(input);unsigned n{};Id scope{};
    Check(bool(in>>scope>>n)&&scope&&n,"archived envelopes header");
    using Body=r80_pose_test::Body;
    std::map<ordinary::Key,std::unique_ptr<Body>> bodies;
    std::map<ordinary::Key,unsigned> clockSequence;
    for(unsigned i=0;i<n;++i){
        Id spawner{},guest{},host{},tick{};unsigned ordinal{},sequence{},generation{},skeleton{};
        char kind{};
        Check(bool(in>>kind>>spawner>>ordinal>>guest>>host>>generation>>tick>>sequence>>skeleton),"archived envelope fields");
        const auto occ=static_cast<std::uint16_t>(ordinal);
        const standalone::r97_roots::Key key{scope,spawner,occ};
        auto& ptr=bodies[{spawner,occ}];if(!ptr)ptr=std::make_unique<Body>(true);
        auto& body=*ptr;
        Body::Put(body.body,0xc0,guest);Body::Put(body.body,0x94,generation);
        Body::Put(body.body,0x1c0,kind=='Z'?std::uintptr_t{}:Body::Address(body.skin));
        Body::Put(body.resource,0x34,skeleton);
        cmd::Actor actor{key,body.map.actor,guest,54,generation,false,kind=='L',host,{81,82,1,1,1},0,true};
        const bool mapped=kind=='Z'||kind=='A'||kind=='D'||kind=='L';
        cmd::SetActors(mapped?std::span(&actor,1):std::span<cmd::Actor>{},false,scope,tick);
        cmd::Refresh(scope,tick);
        cmd::Record packet{};packet.spawner=spawner;packet.ordinal=occ;packet.sequence=sequence;
        packet.payload=Encoded(skeleton,kind!='D');
        if(kind=='D'||kind=='A'){
            const auto next=++clockSequence[{spawner,occ}];
            packet.captureUs=2000000+16000*next;
            Check(standalone::r97_roots::Push(key,next,packet.captureUs,{},tick,tick*1000),"fixture root for archived decoder or storage outcome");
        }
        Check(cmd::ReceiveAuthenticated(scope,packet,{},tick)==(kind=='A'?cmd::Arrival::Stored:cmd::Arrival::Refused),
              "archived occurrence retained its expected receive outcome");
    }
    const auto archive=cmd::Status();Native();
    std::ofstream out(output);out<<"{\"controls\":"<<cmd::Status()<<",\"archive\":"<<archive<<"}\n";
    Check(bool(out),"write r205 replay evidence");
}
}
