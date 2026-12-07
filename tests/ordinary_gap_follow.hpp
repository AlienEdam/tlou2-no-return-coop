#pragma once
#include "ordinary_infected_motion.hpp"
#include <map>

namespace ordinary_gap_follow_tests {
using namespace ordinary_infected_motion_tests;
using Step=motion::GapStep;

inline void SourceAndDisplay(){
    motion::GapFollow gap;
    Check(gap.Select(1000,false,true)==Step::None&&!gap.Active(1000),"a missing corroboration cannot start catch-up");
    Check(gap.Select(1000,true,true)==Step::Begin&&gap.Select(1000,true,true)==Step::Continue,
          "one gap starts one transition across repeated callbacks");
    Check(gap.Select(1032,false,true)==Step::None&&gap.Select(1080,true,false)==Step::Continue,
          "missing authority cannot drive the copy and a nearby sample finishes the same hand-back");
    Check(gap.Select(1300,true,false)==Step::None&&gap.Select(1301,true,true)==Step::Begin,
          "settled navigation can enter a genuinely separate recovery");
    Check(!gap.Active(1200),"an earlier clock cannot use the later hand-back");

    motion::Follow follow;
    const Pose local=At({0,0,0}),ownerPose=At({22,0,0}),landing=At({44,0,0});
    bool warped{};
    follow.Next(local,ownerPose,{ownerPose,91,1,10,100000},1000,warped);
    follow.TrackSource(ownerPose,1000,100000);
    auto output=follow.Next(local,ownerPose,{landing,91,1,11,116000},1016,warped,true,100000,true);
    Check(!warped&&motion::Distance(output,ownerPose)<.001f,"ordinary host interpolation continues independently of the partial body");
    output=follow.Next(local,ownerPose,{landing,91,1,12,132000},1032,warped,true,100000,true);
    Check(warped&&motion::Distance(output,landing)<.001f,"two authenticated landing samples interrupt the follow exactly");
}
inline void SameRunnerBoundary(){
    // The same guest rig and wire XYZ were retained on runner 11 at frame
    // 27144. Hold the destination still and let each next rig consume its
    // preceding writer. This isolates the placement rule from stock motion.
    const Pose first=At({321.863312f,-140.115753f,195.759308f});
    const Pose goal=At({333.021820f,-136.385315f,196.437592f});
    nr_enemy::Sample a{},b{};
    a.pose.position=b.pose.position={goal.position[0],goal.position[1],goal.position[2]};
    motion::OrdinaryDisplay display;
    motion::GapFollow gap;
    Pose shown=first;
    unsigned oldRestarts{},starts{},frames{};
    float largestStep{};
    // The earlier runner writer used the corroborated wire as its setter
    // endpoint. Its next rig is at that endpoint under this same control.
    Check(motion::OutsideHostPair(a,b,first,first)&&!motion::OutsideHostPair(a,b,goal,goal),
          "the pre-budget runner writer closes this gap in one full placement");
    while(motion::Distance(shown,goal)>.001f&&frames<128){
        const auto tick=1000+16*frames;
        const bool outside=motion::OutsideHostPair(a,b,shown,goal);
        if(outside)++oldRestarts;
        if(gap.Select(tick,true,outside)==Step::Begin)++starts;
        const auto next=display.Select(shown,goal,27144+frames,tick,false,true);
        Check(next.has_value(),"recovery can use the measured displayed root");
        largestStep=(std::max)(largestStep,motion::Distance(shown,*next));
        shown=*next;++frames;
    }
    Check(oldRestarts>1&&starts==1&&largestStep<=.65f&&motion::Distance(shown,goal)<=.001f,
          "limiting the old per-draw restart repeats it, while a continuing source reaches the identical endpoint");
    std::cout<<"ordinary runner boundary comparison "<<motion::Distance(first,goal)<<" 1 "<<oldRestarts<<' '<<starts
             <<' '<<largestStep<<' '<<frames<<'\n';
}
inline void ArchiveDecisions(){
    wchar_t path[MAX_PATH]{};
    if(!GetEnvironmentVariableW(L"NR_ORDINARY_GAP_EVENTS",path,MAX_PATH))return;
    std::ifstream input(path);
    Check(input.is_open(),"archived ordinary recovery inputs are readable");
    std::string session,kind;
    unsigned activeMs{},births{},count{},total{};
    double stalkerBaseline{};
    while(input>>session>>kind>>activeMs>>births>>count>>stalkerBaseline){
        std::map<unsigned,motion::GapFollow> actors;
        unsigned starts{};
        for(unsigned i=0;i<count;++i){
            unsigned identity{},interveningAction{};
            motion::Clock tick{};
            Check(bool(input>>identity>>tick>>interveningAction),"complete archived gap and ownership evidence");
            auto& state=actors[identity];
            if(interveningAction)state={};
            const auto step=state.Select(tick,true,true);
            Check(step!=Step::None,"every archived fresh discrepancy still receives a placement");
            if(step==Step::Begin)++starts;
        }
        Check(activeMs&&starts<=count,"each recovery start accounts for an actual input");
        const double rate=60000.0*(starts+births)/activeMs;
        if(kind=="runner")Check(rate<=2.0,"runner recovery rate meets the two-per-minute archive criterion");
        if(kind=="stalker")Check(rate<stalkerBaseline,"stalker recovery rate beats the archived baseline");
        std::cout<<"ordinary gap decisions "<<session<<' '<<kind<<' '<<count<<' '<<starts<<' '<<births<<' '<<activeMs<<'\n';
        total+=count;
    }
    Check(input.eof()&&total,"archived correction decisions were consumed");
}
inline void ArchivePlacements(){
    wchar_t path[MAX_PATH]{};
    if(!GetEnvironmentVariableW(L"NR_ORDINARY_GAP_POSES",path,MAX_PATH))return;
    std::ifstream input(path);
    Check(input.is_open(),"archived ordinary placement inputs are readable");
    std::string session,kind;
    unsigned frame{},deltaMs{},linked{},count{};
    while(input>>session>>kind>>frame>>deltaMs>>linked){
        Point rig{},wire{},nextWire{},residual{};
        for(auto* point:{&rig,&wire,&nextWire,&residual})
            for(auto& coord:*point)Check(bool(input>>coord),"complete recorded ordinary placement vectors");
        motion::OrdinaryDisplay display;
        const auto begin=At(rig),destination=At(nextWire);
        const auto first=display.Select(begin,At(wire),frame,1000,false,true);
        Check(first.has_value(),"the recorded rig supplies an origin for the frame writer");
        auto shown=*first;
        for(unsigned axis=0;axis<3;++axis)shown.position[axis]+=residual[axis];
        const float firstStep=motion::Distance(begin,shown);
        Check(firstStep<=1.f,"the first replacement placement fits the evaluated rig budget");
        unsigned extraFrames{};
        while(motion::Distance(shown,destination)>.001f&&extraFrames<512){
            ++extraFrames;
            const auto render=frame+extraFrames,now=1000+extraFrames*deltaMs;
            const auto nav=display.Select(shown,destination,render,now,false,false);
            const auto final=display.Select(shown,destination,render,now,false,true);
            Check(final&&Same(nav,*final)&&motion::Distance(shown,*final)<=1.f,
                  "navigation and the final writer share one advance toward the owner");
            shown=*final;
        }
        Check(motion::Distance(shown,destination)<=.001f,"placement converges to the last measured host position");
        std::cout<<"ordinary gap placement "<<session<<' '<<kind<<' '<<frame<<' '<<linked<<' '<<firstStep<<' '<<extraFrames<<'\n';
        ++count;
    }
    Check(input.eof()&&count,"archived ordinary placements were consumed");
}
inline void Run(){
    SourceAndDisplay();
    SameRunnerBoundary();
    ArchiveDecisions();
    ArchivePlacements();
    std::puts("PASS r310 corroborated ordinary corrections follow one moving host source through navigation hand-back");
}
}
