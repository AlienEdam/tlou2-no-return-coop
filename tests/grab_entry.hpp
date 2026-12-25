#pragma once
#include "../src/grab_entry.hpp"
#include "../src/grab_record.hpp"
#include "signed_predecessor.hpp"
#include <fstream>

namespace grab_entry_tests {
namespace by=standalone::bystander;
namespace entry=by::entry;
namespace gr=standalone::grab_record;
namespace m=standalone::r97_melee;
namespace pd=standalone::player_dodge;
using S=entry::Safety;
using by::Id;
constexpr Id Human=0x96ea0914a59eb223ULL,Infected=0xc16d9d8ccddd0afdULL;
inline by::Pose Origin(float x){return {{x,0,0,1},{0,0,0,1}};}
inline m::Move Signed(const by::Stage& s,bool host,Id episode){
    m::Move a{};
    a.serial=s.ticket.playerWire;a.episode=episode;a.name=s.move;a.witnessedPair=true;
    a.spawner=s.target.spawner;a.hostId=s.target.host;a.guestId=s.target.guest;a.ordinal=s.target.occurrence;
    if(host)a.performers=m::NativePair{{a.name,s.clips[0],s.ticket.generation[0],0},
        {s.enemyMove,s.clips[1],s.ticket.generation[1],1}};
    return a;
}
inline by::Received Sample(bool human,Id at){
    by::Received row{};row.at=at;auto& f=row.frame;auto& s=f.move;
    f.sequence=44;s.action=34;s.stage=39;s.solved=true;s.victim=1;
    s.target={human?90ULL:5454861603677196160ULL,66,77,1};s.move=s.enemyMove=human?Human:Infected;
    s.clips={41,42};s.ticket={39,21,0,{29,30}};s.seconds={2.f,1.6f};
    s.reference=Origin(9);f.infected=Origin(10);
    f.terminalRoles=by::MeasuredTerminal{{Origin(8),Origin(10)},{.3f,.4f},44,121};
    return row;
}
struct Sink {
    unsigned calls{},invoked{};
    Id at{},wire{};float phase{};
    bool Start(entry::Pending& p,const by::Received& row,bool host,Id now,Id lag,S before,S last,bool cancel=false){
        unsigned checks{};
        return p.Start(row,host,now,lag,[&]{return ++checks==1?before:last;},
            [&](Id clip,const by::Pose& ref,float t,auto recheck){
                ++invoked;
                if(cancel)p.End();
                if(!recheck())return false;
                ++calls;at=now;phase=t;wire=row.frame.sequence;
                const auto& f=row.frame;
                Check(clip==f.move.clips[1]&&clip!=f.move.clips[0]&&ref==f.move.reference,"victim only at owner reference");
                const float projected=f.terminalRoles->phase[1]+float(now-row.at+row.queueMs+lag)*.001f/f.move.seconds[1];
                Check(std::abs(projected-t)<.00001f&&before==S::Free&&last==S::Free&&calls==1,
                      "one layer, latest live phase and two free checks");
                return true;
            });
    }
};
inline void Search(){
    unsigned cases{},played{},cancelled{};
    for(bool human:{false,true})for(bool host:{false,true}){
        const auto row=Sample(human,1100);
        const auto& s=row.frame.move;
        const auto a=Signed(s,host,21);
        const entry::Selection choice{a.name,s.clips};
        entry::Pending first{};
        Check(first.Begin(3,a,choice,host,1000)&&!first.Begin(3,a,choice,host,1001),"one shield opening per episode");
        Check(!choice.Matches(a,!host)&&!entry::Selection{}.Matches(a,host),"owner seat, selection and ordered clips required");
        for(Id lag=16;lag<=150;++lag)for(unsigned misses:{0u,1u,2u,5u,12u,27u}){
            for(auto state:{S::Free,S::Unknown,S::Busy,S::ActiveClip,S::Fighting,S::Attached,S::Conflict,S::Replaced,S::Dead})
            for(unsigned edge=0;edge<3;++edge){
                auto p=first;Sink sink{};
                if(misses)p.firstMiss=1001;
                const S before=edge==0?state:S::Free,last=edge==1?state:before;
                const bool end=edge==2;
                const bool allowed=misses&&!end&&state==S::Free;
                p.Bind(row,host,1100,lag);
                Check(sink.Start(p,row,host,1100,lag,before,last,end)==allowed,"fresh sample and final live guard");
                if(before!=S::Free||end)p.End();
                for(unsigned i=0;i<misses+1;++i)sink.Start(p,row,host,1100,lag,S::Free,S::Free);
                Check(sink.calls==unsigned(allowed)&&sink.invoked<=1,"no double start, replay, or busy victim");
                if(allowed)Check(p.End()&&!p.End(),"yield an active layer only once");
                if(end)++cancelled;
                played+=sink.calls;++cases;
            }
            auto p=first;p.firstMiss=1001;
            const Id budget=by::SampleLife(lag)-lag;
            auto delayed=row;delayed.queueMs=unsigned(budget+1);
            Check(!p.Match(delayed,host,1100,lag)&&!p.Match(row,host,1101+budget,lag)&&
                  p.Match(row,host,1100+budget,lag)&&!p.Match(row,host,1100,151),"bounded transit and service");
            Check(!p.Ready(1063)&&p.Ready(1064)&&!p.Ready(1501),"native grace and submission lifetime");
            Check(p.Match(row,host,1100,lag),"valid frame");p.Bind(row,host,1100,lag);
            for(unsigned change=0;change<13;++change){
                auto bad=row;auto& f=bad.frame;auto& q=f.move;
                switch(change){
                case 0:++q.target.guest;break;
                case 1:++q.ticket.generation[1];break;
                case 2:++q.ticket.generation[0];break;
                case 3:++q.ticket.playerWire;break;
                case 4:++q.move;break;
                case 5:++q.clips[0];break;
                case 6:++q.clips[1];break;
                case 7:f.terminalRoles.reset();break;
                case 8:--f.terminalRoles->wire;break;
                case 9:f.released=true;break;
                case 10:--q.ticket.allocation;break;
                case 11:q.victim=0;break;
                case 12:f.terminalRoles->phase[1]=1.f;break;
                }
                Sink sink{};
                Check(!sink.Start(p,bad,host,1100,lag,S::Free,S::Free)&&!sink.calls,"bad or replaced sample rejected");
            }
        }
    }
    std::cout<<"PASS r692 "<<cases<<" schedules at every delay 16-150 ms, "<<played<<" single starts, "
             <<cancelled<<" cancellations, no double, busy or fighting starts\n";
}
inline void Journal(){
    auto log=std::make_unique<gr::Journal>();
    gr::Watch owner{};owner.owner=true;owner.began=17;owner.move=78;owner.selection={14,2,36};
    auto w=log->Select(owner,{"selected"});owner.owner=false;
    auto v=log->Select(owner,{"observer"});
    for(unsigned i=0;i<6200;++i)log->Note(w,{"wait","empty",i+2});
    gr::Event end{"released","stock removal",9000};end.actions[1].address=30;end.actions[1].actual=80;
    log->Note(w,end,true);
    const auto json=log->Json();
    Check(!log->Current(true).record&&log->Current(false).record==v.record&&json.size()<100000&&
        json.find("\"selected\"")!=std::string::npos&&json.find("\"released\"")!=std::string::npos&&
        json.find("\"selectedChain\":[14,2,36]")!=std::string::npos&&json.find("\"actual\":80")!=std::string::npos,
        "separate bounded grab journal preserves selection, actual move and release across wrap");
    std::puts("PASS r692 independent grab records for both seats survive 6200 events");
}
inline void Orders(){
    namespace eg=standalone::engaged;
    nr_enemy::Signer signer{encounter_join::Digest{}};
    const auto sign=[&](by::Bytes data){return signer.Mac(data);};
    const auto verify=[&](by::Bytes data,by::Bytes tag){const auto mac=sign(data);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());};
    for(bool host:{false,true})for(bool human:{false,true}){
        nr_enemy::Link peer{11,22,3,4,1000,true,host,true},owner=peer;owner.host=!host;
        by::Channel tx(!host),rx(!host);
        eg::state.Route(9,true);
        const auto before=eg::state.Snapshot(9,1000);
        auto f=Sample(human,1000).frame;f.measurementOnly=true;
        const auto a=Signed(f.move,host,21);
        entry::Pending p{};Sink sink{};
        Check(p.Begin(9,a,{a.name,f.move.clips},host,921),"signed grab after a miss");p.firstMiss=937;
        for(Id tick:{1000,1033,1066}){
            f.released=tick==1066;++f.sequence;
            if(f.released)f.terminalRoles.reset();else f.terminalRoles->wire=f.sequence;
            tx.Publish(9,tick-3,f,false);
            tx.SendFrames(owner,9,tick,sign,[&](by::Bytes b){
                Check(rx.Receive(b,peer,9,tick+150,verify,true,true,true,true),"measurement delivery");
            },true,true,true,true);
            if(sink.calls)Check(rx.CurrentGrab(9,sink.wire)==!f.released,"queued refresh keeps dispatch until release");
            const standalone::hits::Target target{a.spawner,a.ordinal,a.guestId,a.hostId};
            const auto r=rx.Pop(9,true);
            Check(rx.WoundConflict(9,target,a.serial,nullptr,&r)==!f.released&&!rx.WoundConflict(9,target,a.serial+1,nullptr,&r),"only the live grab can veto a knee");
            Check(r&&r->frame.measurementOnly&&eg::state.Snapshot(9,tick+150)==before,"no ownership from either seat");
            if(f.released)Check(p.Superseded(r->frame)&&p.End()&&!p.playing,"release before player END");
            else if(!p.playing)Check(sink.Start(p,*r,host,tick+155,150,S::Free,S::Free),"queued 150 ms start");
            else{
                const auto held=p.until;
                Check(tick+155<=held&&p.PhaseAt(*r,host,tick+155,150),"the lease reaches the next packet at 150 ms");
                p.Renew(*r,150);Check(p.until>held,"a later packet extends the lease");
            }
        }
        Check(sink.calls==1&&p.closed,"no replay after paired release");
        eg::state.Route(0,false);
    }
    std::puts("PASS r692 signed measurements and releases preserve ownership, renew at 150 ms and stop before END");
    std::puts("PASS r692 same-stage refresh keeps victim dispatch on both seats until release");
}
inline void Run(){Search();Orders();Journal();}
inline by::Received Frame(std::istream& in){
    by::Received row{};auto& f=row.frame;auto& s=f.move;auto& t=s.ticket;
    f.terminalRoles.emplace();auto& roles=*f.terminalRoles;
    in>>row.at>>f.sequence>>s.action>>s.stage>>t.allocation>>t.playerWire>>s.target.spawner>>s.target.occurrence
      >>s.target.host>>s.target.guest>>s.move>>s.enemyMove>>s.clips[0]>>s.clips[1]>>t.generation[0]>>t.generation[1]
      >>f.elapsed>>t.observedVictimPhase>>roles.render;
    for(auto* pose:{&s.reference,&roles.world[0],&roles.world[1]}){
        pose->position[3]=1.f;
        for(unsigned j=0;j<3;++j)in>>pose->position[j];
        for(auto& x:pose->rotation)in>>x;
    }
    // r682 preserved the reference phase, elapsed clock and post rigs. It did
    // not save the moving layer values or clip durations. Model them explicitly.
    s.seconds={2.f,2.f};s.solved=true;s.victim=1;f.infected=roles.world[1];roles.wire=f.sequence;
    roles.phase.fill(t.observedVictimPhase+std::max(0.f,f.elapsed-.016f)/s.seconds[1]);
    Check(in&&by::Valid(f)&&by::ValidTerminalMeasurement(f),"archived measured frame");
    return row;
}
inline void Archive(const char* path){
    struct Wire{Id serial{},index{},move{},arrival{};};
    std::ifstream in(path);std::array<Wire,13> wires{};std::array<Id,27> waits{};
    for(auto& w:wires)in>>w.serial>>w.index>>w.move>>w.arrival;
    for(auto& t:waits)in>>t;
    std::array<by::Received,25> frames{};
    for(auto& f:frames)f=Frame(in);
    const auto& first=frames.front().frame.move;
    auto a=Signed(first,true,181);a.phase={wires[0].move,wires[0].move,1};
    const entry::Selection choice{a.name,first.clips};
    Check(a.hostId==8419401884045833479ULL&&a.serial==182&&a.ordinal==8&&wires[0].serial==181&&
          waits.front()==wires[1].arrival+16&&waits.back()==wires[1].arrival+500,"play1 runner timeline");
    entry::Pending p{};Sink sink{};
    Check(p.Begin(8,a,choice,true,wires[1].arrival),"selected runner");
    p.firstMiss=waits.front();
    for(const auto& f:frames){
        Check(f.frame.move.ticket.playerWire==a.serial,"same archived player stage");
        if(p.Superseded(f.frame))p.End();
        p.Bind(f,true,f.at,16);
        sink.Start(p,f,true,f.at,16,S::Free,S::Free);
    }
    Check(sink.calls==1&&sink.at>=waits.front()&&sink.at<=waits.back(),"one runner start inside native wait");
    for(unsigned i=2;i<wires.size();++i){
        const auto w=wires[i];a.serial=w.serial;a.ended=i==12;
        a.phase={wires[0].move,wires[1].move,static_cast<unsigned>(w.index)};
        Check(w.serial==181+i&&w.move==a.name&&!p.Begin(8,a,choice,true,w.arrival),"no reopening on repeats or END");
        if(p.Repeat(a))p.move=a;
        if(a.ended||w.arrival>p.until)p.End();
        sink.Start(p,frames.back(),true,w.arrival,16,S::Free,S::Free);
    }
    Check(p.closed&&sink.calls==1&&a.serial==193,"runner END");
    Id arrival{},attached{},intro{};in>>arrival>>attached>>intro;
    const auto reverse=Frame(in);const auto& s=reverse.frame.move;
    auto b=Signed(s,false,15);b.phase={intro,intro,1};
    entry::Pending control{};Sink native{};
    Check(b.hostId==14514634894673008242ULL&&b.serial==16&&attached-arrival==47&&
          control.Begin(21,b,{b.name,s.clips},false,arrival),"reverse signed native pair");
    control.firstMiss=arrival;
    native.Start(control,reverse,false,reverse.at,16,S::Free,S::Free);
    control.End();
    native.Start(control,reverse,false,attached+50,16,S::Free,S::Free);
    Check(!native.invoked&&!native.calls,"reverse native control retained");
    std::cout<<"PASS r692 play1 runner 3479 stages 181-193, 27 waits, 25 measurements, one victim start at +"
             <<sink.at-wires[1].arrival<<" ms, frame "<<sink.wire<<", model phase "<<sink.phase
             <<", reverse 8242 native at +47 ms, no victim start\n";
}
}
