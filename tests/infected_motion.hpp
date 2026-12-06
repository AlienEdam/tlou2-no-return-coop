#pragma once
#include "../src/evaluated_pose_runs.hpp"
#include "../src/wound_observation.hpp"
namespace r266_tests {
inline void Run(){
    using namespace standalone;
    using P=enemies::ClickerPerformer;
    using Event=infected_motion_counts::Event;
    infected_motion_counts::Counts counts;
    for(auto id:{"infected-runner","infected-stalker","infected-clicker","infected-shambler","infected-bloater"}){
        const auto kind=infected_archetype::FromActor(encounter_start::Sid(id));
        Check(kind!=infected_archetype::Kind::Unknown&&enemies::MayPresentOrdinary(true,P::Free)&&
              !enemies::MayPresentOrdinary(true,P::Committed)&&!enemies::MayPresentOrdinary(true,P::Unknown),
              "ordinary infected performer authority");
        counts.Note(kind,Event::Relocation);counts.Note(kind,Event::Glide);counts.Note(kind,Event::SignedBirth);
    }
    const auto waveShambler=infected_archetype::FromActor(encounter_start::Sid("infected-shambler-wave-manager"));
    Check(waveShambler==infected_archetype::Kind::Shambler,"wave-manager birth retains its shambler archetype");
    counts.Note(waveShambler,Event::Relocation);
    Check(counts.Json().find("\"shambler\":{\"relocations\":2")!=std::string::npos,"wave-manager correction belongs to the shambler");
    counts.Time(5,100);counts.Time(5,700);counts.Time(0,900);counts.Time(8,1200);counts.Time(8,1600);
    const auto counted=counts.Json();
    Check(counted.find("\"guestActiveMs\":1000")!=std::string::npos&&
          counted.find("\"stalker\":{\"relocations\":1,\"glides\":1,\"signedBirths\":1}")!=std::string::npos,"guest observation interval");
    evaluated_pose_runs::Journal runs;
    evaluated_pose_runs::Key key{1,2,3,4,5,6,0,7,8,8,9,10,1,1};
    for(unsigned frame=1;frame<=16;++frame)runs.Draw(key,frame,frame*16,.4f,441);
    runs.Draw(key,18,400,.5f,441);runs.Draw(key,19,416,.6f,772);
    const auto pose=runs.Json();
    Check(pose.find("\"longestHeldMs\":240")!=std::string::npos&&pose.find("\"firstRender\":18")!=std::string::npos&&
          pose.find("\"lastPose\":772")!=std::string::npos,"held core pose, render gap and changed pose");
    wound_observation::Journal wounds;
    clicker_reaction::Key wound{{1,2,1,1},{9,0,44,55},1,false};
    clicker_reaction::Sample sample{};sample.body=9;sample.controller=10;sample.descriptor=11;sample.symbol=12;
    sample.committed=true;sample.onset=100;sample.selectedQpc=800;
    wounds.Record(wound,9,10,11,sample,100);
    auto zero=[](const auto&,bool&)->std::optional<float>{return 0.f;};
    wounds.Poll(wound.scope,100,1,zero,[]{return 901u;});
    wounds.Poll(wound.scope,116,2,[](const auto&,bool& ended)->std::optional<float>{ended=true;return {};},[]{return 917u;});
    ++wound.serial;sample.onset=140;wounds.Record(wound,9,10,11,sample,140);
    wounds.Poll(wound.scope,145,4,[](const auto&,bool&)->std::optional<float>{return .4f;},[]{return 944u;});
    const auto reactions=wounds.Json();
    Check(reactions.find("never evaluated")!=std::string::npos&&reactions.find("\"firstQpc\":944")!=std::string::npos,
          "scoped wound selection, terminal absence and evaluated onset");
    std::cout<<"PASS r266 infected performer authority, correction counts, evaluated pose runs and wound observations\n";
}
}
