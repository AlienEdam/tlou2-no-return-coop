#pragma once
// Included by the two-seat root fixture after its actor and rig types are available.
namespace infected_root_replay {
using namespace guest_chase_tests;
namespace loc=standalone::ordinary_locator;
struct Frame {
    unsigned run{},track{};
    Id frame{},us{};
    bool continuous{},fresh{},ordinary{},spatial{},pairedDraw{},twoPackets{},setter{},frameWriter{};
    xyz actual{},wire{},lan{};
};
inline bool Read(std::istream& in,Frame& r){
    if(!(in>>r.run))return false;
    in>>r.track>>r.frame>>r.us>>r.continuous>>r.fresh>>r.ordinary>>r.spatial>>r.pairedDraw>>r.twoPackets>>r.setter>>r.frameWriter;
    for(auto* point:{&r.actual,&r.wire,&r.lan})for(auto& value:*point)in>>value;
    Require(bool(in),"complete two-seat runner frame");
    return true;
}
inline void Run(RunnerScene& s){
    const auto file=enemy_motion_tests::FixtureFolder(L"NR_INFECTED_ROOT_REPLAY");
    if(file.empty())return;
    std::ifstream in(file);
    std::ofstream out(enemy_motion_tests::FixtureFolder()/"runner-root-draws.tsv");
    out<<std::setprecision(9);
    Frame r{},previous{};
    xyz observed{},shown{};
    loc::Return oldGlide{},fallback{};
    en::RootHistory history{};
    unsigned rows{};
    while(Read(in,r)){
        const bool continuous=r.continuous&&previous.run==r.run&&previous.track==r.track;
        if(!continuous){
            shown=observed=r.actual;oldGlide={};fallback={};
            history.rootBlend={};history.display={};history.displayActor=s.map;
        }
        const auto pose=[](const xyz& x){const auto p=BodyAt(x);return loc::Pose{p.position,p.rotation};};
        const auto now=r.us/1000;
        bool oldStarted{},newStarted{};
        auto next=r.actual;
        if(continuous&&r.fresh&&r.ordinary&&!r.spatial){
            loc::Pose result{};
            if(r.frameWriter)loc::GuardJump(oldGlide,pose(observed),pose(r.wire),false,static_cast<double>(now),result,&oldStarted,true);
            if((r.frameWriter||r.setter)&&r.twoPackets){
                s.render.frame=r.frame;s.npc.Evaluated(BodyAt(shown));
                auto target=BodyAt(r.wire);
                const char* origin=nullptr;
                Require(en::OrdinaryPlacement(history,history.display,s.map,r.frame,now,target,false,true,origin,&history.rootBlend),
                        "runner frame uses the measured rig and the production ordinary placement budget");
                std::copy_n(target.position.begin(),3,next.begin());
                fallback={};
            }else if(r.frameWriter){
                history.rootBlend={};
                if(loc::GuardJump(fallback,pose(shown),pose(r.wire),false,static_cast<double>(now),result,&newStarted,true)){
                    auto target=BodyAt(r.wire);target.position=result.position;
                    s.render.frame=r.frame;s.npc.Evaluated(BodyAt(shown));
                    const char* origin=nullptr;
                    Require(en::OrdinaryPlacement(history,history.display,s.map,r.frame,now,target,false,true,origin),
                            "runner fallback retains the existing displayed-root hand-back");
                    std::copy_n(target.position.begin(),3,next.begin());
                }
            }
        }else if(r.spatial||!r.ordinary||!r.fresh){
            history.rootBlend={};oldGlide={};fallback={};
        }
        s.npc.Evaluated(BodyAt(next));
        standalone::tw_movement::Locator completed{};
        Require(standalone::animation::TraceSkeleton(s.body,completed),"read completed runner matrix after placement");
        out<<r.run<<' '<<r.track<<' '<<r.frame<<' '<<oldStarted<<' '<<newStarted;
        for(auto x:completed.position)out<<' '<<x;
        out<<'\n';
        observed=r.actual;shown=completed.position;previous=r;++rows;
    }
    Require(in.eof()&&out.good()&&rows,"runner frames and evaluated destinations saved");
}
}
