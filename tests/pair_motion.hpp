#pragma once
#include "human_shared_melee.hpp"

namespace pair_motion_tests {
namespace m=standalone::enemy_motion;
using m::Id;
using m::MotionPair;
inline constexpr MotionPair host{MotionPair::Host,10,11,12,13,14,15,true};
inline constexpr MotionPair guest{MotionPair::Guest,20,21,22,23,24,25,false};
inline constexpr MotionPair freePair{MotionPair::Free};
inline m::Actor Actor(const human_shared_tests::Step& s){
    const auto l=human_shared_tests::Occurrence(s.sample);
    return {{1,2,3,4},l.spawner,l.host,l.guest,l.occurrence,s.generation,m::Human,s.host,7000,8000,9000,10000,1};
}
inline m::Draw Draw(const m::Actor& a,Id frame,Id us,m::Point p,MotionPair pair){
    m::Draw d{a,frame,us,p,{},-1,true,true};
    d.rigRotation=std::array<float,4>{0,0,0,1};d.motionPair=pair;return d;
}
inline void Adjacent(){
    for(const auto& step:human_shared_tests::steps){
        const auto a=Actor(step);
        const auto before=Draw(a,step.frame,step.before,step.from,{});
        const auto after=Draw(a,step.frame+1,step.after,step.to,{});
        m::MotionTrace trace;m::MotionLife state;m::MotionTrace::Queue events;
        trace.Drawn(events,state,a,before);trace.Drawn(events,state,a,after);
        if(step.sample==1){Check(events.empty(),"M001 no metre event on control step");continue;}
        Check(events.size()==1&&events[0].actor==a&&events[0].before.position==step.from&&events[0].after.position==step.to&&
              !events[0].prior.Paired()&&std::string_view(events[0].writer)=="unobserved"&&!trace.summary.jumps,
              "a visible step alone names no writer or future pair");
        trace.Sample(events,state,a,step.frame+2,step.after+1,guest,"later");
        Check(events.size()==1&&!events.front().next.Paired(),"M005 cannot borrow a later fight");
        // Inject a known body or matrix write over the same interval in a second pass.
        for(bool matrix:{false,true}){
            state={};events.clear();trace.Drawn(events,state,a,before);
            m::WriterCall w{a,step.before+1,step.after-1,step.frame+1,step.frame+1,75,
                            matrix?"fixture matrix":"fixture setter",matrix,step.from,step.to};
            w.pairBefore=w.pairAfter=host;
            trace.Written(events,state,w,m::Distance(w.before,w.after));
            trace.Drawn(events,state,a,after);
            Check(events.size()==3&&events.front().matrix==matrix&&events.front().caller==75&&
                  events.front().before.frame==step.frame&&events.front().prior==host&&events.front().next==host&&
                  events.back().first==events.front().order&&events.back().last==events.front().order&&
                  events.back().after.position==step.to&&events.back().after.writer==w.site,"observed writer joined to actual adjacent draws");
        }
    }
    std::puts("PASS r798 M001 control, M005 M008 M011 M026 host and M022 guest visible steps, unknown versus injected writers");
}
inline void Edges(){
    for(bool reverse:{false,true})for(bool takeover:{false,true}){
        auto a=Actor(human_shared_tests::steps[1]);
        m::MotionTrace trace;m::MotionLife s;m::MotionTrace::Queue rows;
        trace.Drawn(rows,s,a,Draw(a,100,1000,{1,2,3},host));
        auto phase=host;++phase.move;
        trace.Sample(rows,s,a,101,1002,phase,"same owner");
        trace.Sample(rows,s,a,101,1003,{},"unknown");
        Check(rows.empty()&&s.pair==phase,"same performer allocation or unreadable sample cannot release");
        const auto exit=[&]{trace.Edge(rows,s,a,101,1004,"joint release","joint",12,13);};
        if(reverse)exit();
        trace.Sample(rows,s,a,101,1004,takeover?guest:freePair,"observed");
        if(!reverse)exit();
        Check(rows.size()==2&&trace.summary.releases==2,"both release orders retained");
        m::WriterCall w{a,1005,1006,101,101,44,"setter",false,{1,2,3},{1,2,3}};
        w.pairBefore=w.pairAfter=takeover?guest:freePair;
        trace.Written(rows,s,w,0);trace.Written(rows,s,w,0);
        Check(trace.summary.returns==unsigned(!takeover),"one first free write including stationary return, no stale transfer");
        auto invisible=Draw(a,101,1007,{70,80,90},w.pairAfter);invisible.visible=false;
        trace.Drawn(rows,s,a,invisible);
        Check(s.firstPending&&s.visible.frame==100,"invisible draw cannot fill an interval");
        trace.Drawn(rows,s,a,Draw(a,103,1010,{3,4,5},w.pairAfter));
        Check(!s.firstPending&&rows.back().before.frame==100&&rows.back().after.frame==103&&
              !trace.summary.drawSteps,"first later visible pose after skipped draw is not an adjacent jump");
        auto newer=a;++newer.generation;
        Check(!m::SameMotionLife(a,newer),"generation separates visible histories");
        trace.Edge(rows,s,a,104,1011,"hand-back","guest stream",77,88);
        trace.Retire(rows,s,a,105,1012,"replacement");
        Check(!rows.back().after.frame&&trace.summary.missing==1,"retirement never invents a following pose");
    }
    m::MotionTrace trace;m::MotionLife s;m::MotionTrace::Queue rows;
    const auto a=Actor(human_shared_tests::steps[1]);
    for(unsigned i=0;i<m::MotionTrace::Limit+3;++i)trace.Edge(rows,s,a,105,1012,"hand-back","test",0,0);
    Check(rows.size()==m::MotionTrace::Limit&&trace.summary.drops==3,"bounded batch and counted loss");
    std::puts("PASS r798 pair release orders, takeover, duplicate observation, stationary hand-back, skipped draws, retirement and bounded drops");
}
inline void Batches(bool emit=false){
    for(unsigned family:{m::Human,1u})for(bool onHost:{false,true}){
        auto a=Actor(human_shared_tests::steps[1]);a.host=onHost;a.kind=family;
        auto journal=std::make_unique<m::Journal>();journal->SetRoom(a.room);
        journal->Observe(Draw(a,3,100,{0,0,0},host));
        a=journal->WatchedRig(a.rigAddress);
        Check(a.handle&&a.host==onHost&&a.kind==family,"both host and guest enroll every family");
        auto drain=[&](){
            std::string encoded;
            journal->Drain([&](const std::string& batch){encoded=batch;return true;});
            if(emit)std::cout<<encoded;
            return encoded;
        };
        journal->PairEdge(a.hostId,a.handle,a.generation,4,101,"joint release","controller",12,13);
        m::WriterCall w{a,102,103,4,4,42,"rig store",true,{0,0,0},{1,0,0}};
        w.pairBefore=w.pairAfter=host;
        journal->Writer(w);
        w.beginUs=104;w.endUs=105;w.before=w.after;w.after={2.01f,0,0};w.pairAfter=freePair;
        journal->Writer(w);
        const auto first=drain();
        Check(first.find("\"event\":\"joint release\"")!=std::string::npos&&
              first.find("\"event\":\"write over 1 m\"")!=std::string::npos&&first.find("\"event\":\"first free write\"")!=std::string::npos,
              "trace includes release, over-metre write and hand-back in the original batch");
        journal->Observe(Draw(a,4,106,w.after,freePair));
        const auto last=drain();
        const auto status=journal->Status();
        if(emit)std::cout<<status<<'\n';
        Check(last.find("\"event\":\"next visible\"")!=std::string::npos&&last.find("\"firstEvent\":1,\"lastEvent\":4")!=std::string::npos&&
              status.find("\"writesOver1m\":1")!=std::string::npos&&status.find("\"intervalsClosed\":1")!=std::string::npos,
              "next visible completes a prior batch, threshold is strictly over one metre");
        journal->SetRoom({});
    }
}
inline void Rows(){
    m::MotionTrace trace;m::MotionLife s;m::MotionTrace::Queue rows;
    const auto a=Actor(human_shared_tests::steps[1]);
    auto first=Draw(a,100,1000,{1,2,3},freePair);first.hostRoot.owner="ordinary";
    trace.Drawn(rows,s,a,first);
    m::WriterCall w{a,1005,1006,101,101,44,"setter",false,{1,2,3},{4,2,3}};w.pairBefore=w.pairAfter=freePair;
    w.pairAfter.move=99;
    trace.Written(rows,s,w,3);
    Check(trace.summary.releases==0,"a solo move is not a release");
    auto second=Draw(a,101,1010,{4,2,3},freePair);second.hostRoot.owner="signed";second.hostRoot.signedBy="grab root";
    trace.Drawn(rows,s,a,second);
    const auto text=[](const m::MotionEvent& e){std::ostringstream out;e.WriteRow(out);return out.str();};
    const m::MotionEvent *wrote{},*stepped{};
    for(const auto& e:rows){
        if(std::string_view(e.event)=="write over 1 m")wrote=&e;
        if(std::string_view(e.event)=="visible step over 1 m")stepped=&e;
    }
    Check(wrote&&text(*wrote).find(",\"setter\",\"setter\",44,[1,2,3],[4,2,3],[1,2,3],")!=std::string::npos,
          "a write row names its writer, site, caller and both positions");
    Check(stepped&&text(*stepped).find("[1,2,3],\"unobserved\",\"ordinary\",null,[4,2,3],\"setter\",\"signed\",\"grab root\",")!=std::string::npos,
          "a visible step row names the owner on both sides");
    std::ostringstream file;m::WriteMoves(file,7,rows);
    const auto line=file.str();
    Check(line.starts_with("{\"batch\":7,\"pairMotion\":[[1,")&&line.find("],[2,")!=std::string::npos&&line.ends_with("]]}\n"),
          "a movement batch is one complete line");
    m::MotionEvent empty{};empty.event="hand-back";
    Check(text(empty).find("null,null,0,null,null,null,null,null,null,null,null,null,null,0,0,0,0]")!=std::string::npos,
          "missing names and positions stay empty");
}
inline void Run(){
    Adjacent();Edges();Batches();Rows();
    std::puts("PASS r798 both seats and both families, release and hand-back JSON across batch boundaries");
}
}
