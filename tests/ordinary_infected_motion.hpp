#pragma once
#include "enemy_roots.hpp"
#include <fstream>

namespace ordinary_infected_motion_tests {
namespace motion=standalone::enemy_roots;
namespace en=standalone::enemies;
using Point=std::array<float,3>;
using motion::Pose;
inline Pose At(Point p){return {{p[0],p[1],p[2],1.f},{0,0,0,1}};}
inline bool Same(const std::optional<Pose>& a,const Pose& b){
    return a&&a->position==b.position&&a->rotation==b.rotation;
}

struct Boundary {
    unsigned frame,interval;
    Point rig,bodyBefore,bodyAfter,nextRig,nextHost;
};
// Guest, encounter four. The captured post-job residual includes the native
// motion after the setter. Carry it into the first reconstructed evaluated draw.
inline constexpr Boundary boundaries[]{
    {67556,16,{2.202874f,2.008846f,-241.584885f},{2.202874f,2.008846f,-241.584885f},
     {39.282257f,2.557648f,-269.684998f},{39.281811f,2.597165f,-269.684662f},{39.340202f,2.556353f,-269.600433f}},
    {69625,16,{14.352829f,2.797308f,-217.239349f},{14.352829f,2.797308f,-217.239349f},
     {35.165863f,2.560436f,-261.762238f},{35.165863f,2.560436f,-261.762238f},{35.223694f,2.559896f,-261.786346f}},
    {70190,15,{15.434140f,2.071959f,-263.435303f},{15.434140f,2.071959f,-263.435303f},
     {47.480427f,2.555877f,-260.408875f},{47.481384f,2.535567f,-260.408875f},{47.507721f,2.555877f,-260.408722f}},
    {72008,16,{15.544747f,2.045558f,-264.947845f},{15.544747f,2.045558f,-264.947845f},
     {47.762619f,2.555877f,-257.136780f},{47.762619f,2.555877f,-257.136780f},{47.763123f,2.555877f,-257.140991f}}
};

inline void Replay(const Boundary& b){
    motion::OrdinaryDisplay display;
    const Pose origin=At(b.rig),requested=At(b.bodyAfter),host=At(b.nextHost);
    const auto placed=display.Select(origin,requested,b.frame,1000,false,true);
    Check(placed.has_value(),"the final ordinary writer has an evaluated origin");
    Pose next=*placed;
    for(unsigned i=0;i<3;++i){
        const float residual=(b.nextRig[i]-b.rig[i])-(b.bodyAfter[i]-b.bodyBefore[i]);
        Check(std::abs(residual)<=.05f,"the recorded setter accounts for the next rig");
        next.position[i]=b.rig[i]+(placed->position[i]-b.bodyBefore[i])+residual;
    }
    const float first=motion::Distance(origin,next);
    Check(first<=1.f&&motion::Distance(origin,At(b.nextRig))>30.f,"unsigned first evaluated correction stays within one metre");
    unsigned frames{};
    while(motion::Distance(next,host)>.001f&&frames<256){
        ++frames;
        const auto frame=b.frame+frames,now=1000+frames*b.interval;
        const auto held=display.Select(next,next,frame,now,false,false);
        Check(Same(held,next),"provisional held navigation consumes no distance");
        const auto step=display.Select(next,host,frame,now,false,true);
        Check(step&&motion::Distance(next,*step)<=1.f,"each subsequent evaluated correction has one budget");
        const auto again=display.Select(*step,requested,frame,now+1,false,true);
        Check(again&&motion::Distance(*step,*again)<.0001f,"a second callback cannot spend another budget or reverse the target");
        next=*step;
    }
    Check(motion::Distance(next,host)<=.001f,"converges to the last archived host sample");
    std::cout<<"ordinary setter replay "<<b.frame<<' '<<motion::Distance(origin,At(b.nextRig))<<' '<<first<<' '<<frames<<'\n';
}

inline void Controls(){
    const Pose old=At({0,0,0}),target=At({42,2,9});
    en::Track track{};track.key={3,1,1,71,111,0};track.ordinaryInfected=true;track.ownership=1;
    standalone::enemy_animation::Map map{};map.actor=100;map.id=111;map.scope=7;map.spawner=71;map.generation=3;map.handle=90;
    en::RootHistory h;h.Select(track,map,1000);
    Check(!h.display.Select({},target,10,1000,false,false),"first binding waits for an evaluated rig");
    const auto nav=h.display.Select(old,target,10,1000,false,false);
    Check(nav&&motion::Distance(old,*nav)<=.65f,"navigation begins at the rig");
    ++track.ownership;h.Select(track,map,1001);
    Check(Same(h.display.Select(*nav,target,10,1001,false,true),*nav),"selection to frame writer shares this render's budget");
    Check(Same(h.display.Select({},target,11,1016,false,true),*nav)&&Same(h.display.Select({},target,14,1064,false,true),*nav),
          "missed draws hold the previous verified placement");
    const auto resume=h.display.Select(*nav,target,15,1080,false,true);
    Check(resume&&motion::Distance(*resume,*nav)<=.65f,"reacquisition starts at the visible pose");
    ++map.generation;h.Select(track,map,1081);
    Check(!h.display.Select({},target,15,1081,false,true),"recycled generation has no borrowed pose");
    h.display.Select(target,target,15,1081,false,true);
    ++map.occurrence;++track.key.occurrence;h.Select(track,map,1082);
    Check(!h.display.Select({},target,15,1082,false,true),"a new occurrence does not inherit a draw");
    Check(Same(h.display.Select({},target,16,1096,true,true),target)&&Same(h.display.Select(old,old,16,1097,false,true),target),
          "verified spatial relocation is exact through repeated writes on its landing frame");
    Check(Same(h.display.Select(old,target,17,1112,false,true),target),"delayed evaluation cannot undo the signed landing");
    Check(!en::MayPresentOrdinary(true,en::ClickerPerformer::Committed)&&!en::MayPresentOrdinary(true,en::ClickerPerformer::Unknown),
          "ordinary motion yields to the committed physical defender and unresolved selection");
}
inline void ArchivedControls(){
    wchar_t path[MAX_PATH]{};
    if(!GetEnvironmentVariableW(L"NR_ORDINARY_INFECTED_CONTROLS",path,MAX_PATH))return;
    std::ifstream input(path);
    Check(input.is_open(),"archived ordinary guest controls are readable");
    std::string session,kind,source;
    unsigned frame{},count{};
    Point rig{},body{},desired{},next{};
    while(input>>session>>kind>>source>>frame){
        for(auto* point:{&rig,&body,&desired,&next})
            for(auto& value:*point)Check(bool(input>>value),"complete archived ordinary vectors");
        motion::OrdinaryDisplay display;
        const auto choice=display.Select(At(rig),At(desired),frame,1000,false,true);
        Check(bool(choice),"archived ordinary control resolves a first draw");
        auto result=At(next);
        for(unsigned i=0;i<3;++i)result.position[i]+=choice->position[i]-desired[i];
        const auto original=motion::Distance(At(rig),At(next));
        const auto candidate=motion::Distance(At(rig),result);
        if(source=="setter"){
            for(unsigned i=0;i<3;++i)
                Check(std::abs((next[i]-rig[i])-(desired[i]-body[i]))<=.05f,"identified ordinary setter accounts for the draw");
        }else Check(source=="draw"&&original<=1.f&&Same(choice,At(next)),"short drawn endpoints are preserved exactly");
        Check(candidate<=1.f,"the next reconstructed control draw satisfies the ordinary limit");
        std::cout<<"ordinary archive control "<<session<<' '<<kind<<' '<<source<<' '<<frame<<' '<<original<<' '<<candidate<<'\n';
        ++count;
    }
    Check(input.eof()&&count,"archived controls were consumed");
}
inline void Run(){
    for(const auto& b:boundaries)Replay(b);
    Controls();ArchivedControls();
    std::puts("PASS r305 ordinary infected carry the evaluated rig through four unsigned frame writes with one budget");
}
}
