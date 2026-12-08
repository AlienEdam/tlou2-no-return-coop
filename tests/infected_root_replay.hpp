#pragma once
// Included by the two-seat root fixture after its actor and rig types are available.
namespace infected_root_replay {
using namespace guest_chase_tests;
namespace loc=standalone::ordinary_locator;
struct Frame {
    unsigned run{},track{};
    Id frame{},us{},activeMs{};
    bool continuous{},fresh{},ordinary{},spatial{},pairedDraw{},twoPackets{},setter{},frameWriter{};
    xyz actual{},wire{},lan{},frameDestination{};
};
inline bool Read(std::istream& in,Frame& r){
    if(!(in>>r.run))return false;
    in>>r.track>>r.frame>>r.us>>r.continuous>>r.fresh>>r.ordinary>>r.spatial>>r.pairedDraw>>r.twoPackets>>r.setter>>r.frameWriter;
    for(auto* point:{&r.actual,&r.wire,&r.lan,&r.frameDestination})for(auto& value:*point)in>>value;
    in>>r.activeMs;
    Require(bool(in)&&r.run>=2&&r.run<=4&&r.activeMs,"complete two-seat runner frame");
    return true;
}
struct SlideCounts {unsigned all{},away{};};
struct PairedWindow {
    xyz lan{},recorded{},revised{};
    bool open{},crossedRecorded{},crossedRevised{};
    void Observe(bool consecutive,const Frame& r,const xyz& drawn,SlideCounts& oldCounts,SlideCounts& newCounts){
        if(!consecutive||!r.pairedDraw||r.spatial)open=false;
        if(!r.pairedDraw||r.spatial)return;
        const auto distance=standalone::enemy_motion::Distance;
        if(!open||distance(lan,r.lan)>.30f){
            lan=r.lan;recorded=r.actual;revised=drawn;open=true;crossedRecorded=crossedRevised=false;
        }
        const auto movement=[&](const xyz& origin,const xyz& current,bool& crossed,SlideCounts& counts){
            if(crossed||distance(origin,current)<=1.f)return;
            crossed=true;++counts.all;
            // Hold the independent host endpoint constant to isolate guest motion.
            if(distance(current,r.lan)>distance(origin,r.lan)+.30f)++counts.away;
        };
        movement(recorded,r.actual,crossedRecorded,oldCounts);
        movement(revised,drawn,crossedRevised,newCounts);
    }
};
inline void Run(RunnerScene& s){
    const auto file=enemy_motion_tests::FixtureFolder(L"NR_INFECTED_ROOT_REPLAY");
    if(file.empty())return;
    std::ifstream in(file);
    const bool enabled=en::RootLocatorEnabled(standalone::infected_archetype::Kind::Runner);
    std::ofstream out(enemy_motion_tests::FixtureFolder()/(enabled?"runner-root-draws.tsv":"runner-default-draws.tsv"));
    out<<std::setprecision(9);
    Frame r{},previous{};
    xyz observed{},shown{};
    loc::Return oldGlide{},fallback{};
    en::RootHistory history{};
    struct Totals {Id activeMs{};unsigned legacy{},revised{},buffered{},largeEntrance{};SlideCounts recorded{},candidate{};};
    PairedWindow stationary;
    std::array<Totals,5> runs{};
    unsigned rows{};
    while(Read(in,r)){
        const bool continuous=r.continuous&&previous.run==r.run&&previous.track==r.track;
        if(!continuous){
            shown=observed=r.actual;oldGlide={};fallback={};
            history.rootBlend={};history.display={};history.displayActor=s.map;
        }
        const auto pose=[](const xyz& x){const auto p=BodyAt(x);return loc::Pose{p.position,p.rotation};};
        const auto now=r.us/1000;
        bool oldStarted{},newStarted{},takeover{};
        bool corrected{};
        float priorError{};
        auto next=r.actual;
        if(continuous&&r.ordinary&&!r.spatial&&(r.frameWriter||(r.fresh&&r.setter))){
            loc::Pose result{};
            const auto& oldTarget=r.fresh?r.wire:r.frameDestination;
            if(r.frameWriter)loc::GuardJump(oldGlide,pose(observed),pose(oldTarget),false,static_cast<double>(now),result,&oldStarted,true);
            const auto source=loc::SelectRootSource(enabled,r.frameWriter,r.fresh,r.twoPackets);
            if(source==loc::RootSource::HostPair||source==loc::RootSource::HostPresentation){
                // The original frame object setter is the independent proof that the ordinary
                // presenter already selected a destination. Single-packet input never grants
                // permission to replace a retail root setter.
                const auto& destination=source==loc::RootSource::HostPair?r.wire:r.frameDestination;
                takeover=!history.rootBlend.Recent(r.frame,now);
                priorError=r.pairedDraw?standalone::enemy_motion::Distance(shown,r.lan):0;
                corrected=true;
                s.render.frame=r.frame;s.npc.Evaluated(BodyAt(shown));
                auto target=BodyAt(destination);
                const char* origin=nullptr;
                Require(en::OrdinaryPlacement(history,history.display,s.map,r.frame,now,target,false,true,origin,&history.rootBlend),
                        "runner frame uses the measured rig and the production ordinary placement budget");
                std::copy_n(target.position.begin(),3,next.begin());
                fallback={};
            }else if(enabled&&source==loc::RootSource::FrameTimeline){
                // With the feature off, r.actual is the completed output of this archived legacy route.
                history.rootBlend={};
                if(loc::GuardJump(fallback,pose(shown),pose(oldTarget),false,static_cast<double>(now),result,&newStarted,true)){
                    auto target=BodyAt(oldTarget);target.position=result.position;
                    s.render.frame=r.frame;s.npc.Evaluated(BodyAt(shown));
                    const char* origin=nullptr;
                    Require(en::OrdinaryPlacement(history,history.display,s.map,r.frame,now,target,false,true,origin),
                            "uncorroborated frame timeline keeps its measured legacy readback");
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
        const bool largeEntrance=corrected&&takeover&&history.rootBlend.largeEntrance;
        out<<' '<<corrected<<' '<<takeover<<' '<<priorError<<' '<<largeEntrance<<'\n';
        auto& total=runs[r.run];
        Require(!total.activeMs||total.activeMs==r.activeMs,"same guest active clock throughout each runner replay");
        total.activeMs=r.activeMs;total.legacy+=oldStarted;total.revised+=newStarted;
        total.buffered+=corrected;total.largeEntrance+=largeEntrance;
        stationary.Observe(continuous,r,completed.position,total.recorded,total.candidate);
        observed=r.actual;shown=completed.position;previous=r;++rows;
    }
    Require(in.eof()&&out.good()&&rows,"runner frames and evaluated destinations saved");
    for(unsigned i=2;i<=4;++i){
        const auto& t=runs[i];
        if(!enabled){
            Require(!t.buffered && t.recorded.all==t.candidate.all && t.recorded.away==t.candidate.away,
                    "default runner uses the captured timeline output in every stationary-LAN interval");
            continue;
        }
        std::cout<<"Archived runner run "<<i<<" active ms "<<t.activeMs<<" legacy starts "<<t.legacy
                 <<" revised legacy starts "<<t.revised<<" buffered frames "<<t.buffered<<" buffered entrances over 1 m "<<t.largeEntrance
                 <<" stationary-LAN stock slides "<<t.recorded.all<<" away "<<t.recorded.away
                 <<" revised slides "<<t.candidate.all<<" away "<<t.candidate.away<<"\n";
        Require(t.buffered&&t.legacy&&Id{60000}*t.revised<2*t.activeMs,"runner fallback glide starts below two per guest-active minute");
        Require(t.recorded.all&&Id{60000}*t.candidate.away<2*t.activeMs,
                "runner completed-rig slides away from stationary LAN below two per guest-active minute");
    }
    if(!enabled){
        std::cout<<"PASS r330 default runner keeps the archived rig across all three runs\n";
        return;
    }
    std::cout<<"PASS r330 archived runner glide starts and slides away from the LAN draw stay below two per guest-active minute\n";
}
}
