// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/trace_options.hpp"
#include "../src/camera_history_writer.hpp"
#include "../src/continuous_fire_trace.hpp"
#include "../src/lib/join-run/join_observation.hpp"
#include "../src/session_evidence.hpp"
#include "../src/wave_trace.hpp"
#include "../src/wound_decisions.hpp"
#include "../src/clicker_reaction.hpp"
#include <locale>
#include <sstream>

namespace trace_writing_tests {
namespace h=standalone::camera_history;
namespace cf=standalone::continuous_fire;
namespace jo=native_join::join_observation;
namespace opt=standalone::trace_options;
namespace obs=standalone::combat_observation;
namespace hist=standalone::combat_history;
namespace wave=standalone::wave_trace;
template<class Emit> void Same(Emit emit){
    std::ostringstream reference;
    reference.imbue(std::locale::classic());
    standalone::TraceText bytes;
    emit(reference);emit(bytes);
    Check(!bytes.text.empty()&&reference.str()==bytes.text,"integer trace bytes changed");
}
inline void Encodings(){
    h::Event e{};
    e.at=e.order=e.row.serial=UINT64_MAX;e.extra.flags=UINT32_MAX;
    e.row.cast.ids={UINT64_MAX,9223372036854775808ull};
    e.extra.axes={-0.f,1.f,-1.f,std::bit_cast<float>(0x7fc01234u)};
    e.row.after.valid=true;e.row.after.rotation=e.extra.axes;e.row.after.fov=-0.f;
    for(unsigned k=0;k<h::names.size();++k)for(unsigned j=0;j<standalone::impact::Names.size();++j){
        e.kind=h::Kind(k);e.row.site=h::Site(j);
        e.trigger=k%2!=0;e.contact=j%2!=0;e.row.after.lens=e.contact;e.row.host=e.trigger;
        Same([&](auto& out){h::Encode(out,e);});
    }
    cf::Journal<8> log;
    for(unsigned i=0;i<11;++i)log.Add(600+i,"probe","i bits",i,UINT64_MAX);
    log.slots[2].stamp=0;
    Same([&](auto& out){Check(log.Write(out),"missing and overflowed rows must mark incomplete");});
    auto snap=std::make_unique<jo::Snapshot>();
    snap->rows[0]={7,11,UINT64_MAX,"raw","private",jo::Control,8,2,515,91,-1};
    snap->written=1;snap->attempts[0].ticket=7;snap->attempts[0].routes[jo::Control].raw=1;
    Same([&](auto& out){snap->Write(out,UINT64_MAX,1);});
}
inline void Switches(){
    constexpr std::array<std::wstring_view,5> keys{
        L"TraceSpawnPlacement",L"TraceWaveGate",L"TraceBite",L"TraceKnee",L"TraceWoundDecisions"};
    opt::Configure([](auto){return 0;});
    Check(!opt::placement&&!opt::wave&&!opt::bite&&!opt::knee&&!opt::wound,"public recording defaults");
    for(unsigned i=0;i<=keys.size();++i){
        opt::Configure([&](std::wstring_view key){return i==keys.size()||keys[i]!=key;});
        standalone::evidence::Spawns spawns;
        spawns.Note({1,2,3,4,5,6,0,true});
        wave::Row row{};row.event=wave::Event::Construction;
        const auto n=wave::journal.Size();
        wave::journal.Note(row);
        Check(spawns.count==unsigned(i!=0)&&wave::journal.Size()==n+unsigned(i!=1),"independent placement and wave recording");
        const auto bites=obs::rings[obs::Bite].total.load(),knees=obs::rings[obs::Knee].total.load();
        const auto sounds=obs::rings[obs::Sound].total.load(),history=hist::lanes[hist::Bite].claimed.load();
        obs::Note(obs::Bite,"controller","value",{1});
        hist::Keep(hist::Bite,"direct","value",{2});
        obs::Note(obs::Knee,"sample","value",{3});
        obs::Note(obs::Sound,"sound","value",{4});
        Check(obs::rings[obs::Bite].total==bites+unsigned(i!=2)&&hist::lanes[hist::Bite].claimed==history+(i==2?0:2),"bite observation and archive");
        Check(obs::rings[obs::Knee].total==knees+unsigned(i!=3)&&obs::rings[obs::Sound].total==sounds+1,"knee switch isolated");
        const auto token=standalone::wd::Reserve();
        Check(token&&token<=standalone::wd::Capacity,"retained correlation for knee and stun observations");
        const standalone::clicker_reaction::Key hit{{11,12,13,14},{111,3,8888,9001},token,true};
        standalone::wd::Commit(token,hit,true,9,1,1000,standalone::clicker_reaction::Sample{},0,345,false,false,{});
        Check(standalone::wd::records[token-1].ready.load()==(i!=4),"independent wound publication");
        if(i==4)Check(standalone::wd::Json().find("\"hits\":[]")!=std::string::npos,"disabled wound snapshot empty");
    }
}
inline void Run(){
    Encodings();Switches();
    std::puts("PASS camera and impact bytes, fire loss and holes, join snapshot, five isolated trace switches and defaults");
}
}
