#pragma once
#include "tests_r207_bystander.hpp"

namespace r209_tests {
using namespace standalone::bystander;
using r207_tests::Root;

inline void ObservedPhase(){
    MoveReference reference;
    float used=-1.f;
    const auto anchor=Root(3,2,-2,82);
    const auto offset=Root(.25f,0,.5f,17);
    unsigned calls{};
    auto query=[&](float phase,Pose& out){
        ++calls;
        Check(std::abs(phase-.4f)<.00001f,"r209 victim's observed clip phase");
        out=offset;return calls>1;
    };
    Check(!reference.SampleAt(anchor,.4f,2,used,query)&&used<0,"r209 failed channel read can retry");
    Check(reference.SampleAt(anchor,.4f,2,used,query)&&used==.4f,"r209 reference recovery on same allocation");
    const Pose world=Compose(*reference.world,offset);
    Check(r207_tests::Distance(world,anchor)<.00001f&&Degrees(Yaw(world)-Yaw(anchor))<.001f,"r209 sampled offset anchors victim");
    Check(reference.SampleAt(Root(19,2,70,155),.9f,2,used,query)&&calls==2&&used==.4f,"r209 preserve first successful reference per allocation");
    MoveReference fresh;
    Check(fresh.SampleAt(anchor,.0001f,2,used,[](float at,Pose& s){s={};return at==0;})&&used==0,
          "r209 Twelve Weeks opening threshold in seconds");
}
inline void SignedStream(){
    auto f=r207_tests::Example();auto& s=f.move;
    s.ticket={5,226,0,{73,0},-1,-1};s.solved=false;s.clips[1]=0;s.enemyMove=0;
    Check(std::string_view(SourceRefusal(s))=="owner clip missing","r209 missing secondary clip");
    s.clips[1]=42;s.seconds[1]=0;
    Check(std::string_view(SourceRefusal(s))=="owner timing missing","r209 missing timing");
    s.seconds[1]=2;
    Check(std::string_view(SourceRefusal(s))=="owner reference not solved","r209 unsolved reference");
    s.clips[1]=0;
    const nr_enemy::Link host{17,28,4,2,100,true,true,true};
    auto packet=Encode(host,f,false,0,true);
    const auto original=packet;
    packet.resize(TicketPayloadBytes+TagBytes);
    const auto verify=[&](Bytes bytes,Bytes mac){
        return std::ranges::equal(bytes,original)&&mac.size()==TagBytes;
    };
    Channel remote;
    Check(!remote.Receive(packet,host,1,100,verify)&&remote.Receive(packet,host,1,100,verify,true),
          "r209 ticket needs capability and authentic payload");
    auto received=remote.Pop(1);
    Check(received&&received->frame.move.ticket==s.ticket,"r209 signed allocation and both wire serials round trip");
    packet[PayloadBytes+8]^=1;
    Check(!remote.Receive(packet,host,1,101,verify,true),"r209 edited player wire fails authentication");
    packet[PayloadBytes+8]^=1;
    auto invalid=f;invalid.move.ticket.allocation=f.sequence+1;
    Received parsed;
    Check(!Decode(Encode(host,invalid,false,0,true),host,parsed),"r209 cannot assign future allocation");
    auto wrong=host;wrong.host=false;
    Check(!remote.Receive(packet,wrong,1,102,verify,true),"r209 victim direction");
    Playback p;p.StageSeen(f);p.Refuse();
    Check(p.Runner(f,nullptr,0)==f.infected,"r209 unopened counterpart still draws signed infected position");
    p.Conflict();Check(!p.Runner(f,nullptr,0),"r209 physical writer takes immediate precedence");
    f.released=true;++f.sequence;
    auto end=Encode(host,f,false,0,true);end.resize(TicketPayloadBytes+TagBytes);
    const auto endVerify=[&](Bytes bytes,Bytes mac){return std::ranges::equal(bytes,Bytes(end).first(TicketPayloadBytes))&&mac.size()==TagBytes;};
    Check(remote.Receive(end,host,1,103,endVerify,true)&&remote.Pop(1)->frame.released&&
          remote.Receive(packet,host,1,104,verify,true)&&!remote.Pop(1),"r209 release fences older signed streams");
    std::ostringstream row;WriteStage(row,s,7);
    for(const char* field:{"\"signedWire\":7","\"playerWire\":226","\"infectedWire\":0","\"nativeMoveToken\":5","\"clips\":[41,0]","\"reference\":null"})
        Check(row.str().find(field)!=std::string::npos,"r209 writer row provenance");
}
inline void ReturnAfterInvalid(){
    const auto oldScope=scopeLive;const auto oldAlive=returnBodyAlive;
    scopeLive=[](Id scope){return scope==17;};returnBodyAlive=[](const ReturnLocator& s){return s.entity==23;};
    Handbacks paths;
    auto slot=ReturnLocator{17,1257,1257,23,123,{},Destination::RunnerAI,{Root(2,0,1,70)}};
    slot.wire=1259;slot.provenance=r207_tests::Example().move;paths.Arm(slot,100.);
    auto bad=Root(0,0,0,0);bad.rotation={};
    Pose shown{};
    Check(!paths.Draw(slot.destination,123,101,OrdinaryLocator(bad),shown)&&paths.Armed(),"r209 invalid xyz/quaternion keeps return armed");
    auto raw=Root(1,0,1,40);raw.position[3]=std::numeric_limits<float>::quiet_NaN();
    Check(paths.Draw(slot.destination,123,110,OrdinaryLocator(raw),shown)&&r207_tests::Distance(shown,slot.glide.from)<.0001f,
          "r209 first actual navigation write starts at the last body pose");
    const auto moving=Root(1.2f,0,1,40);
    Check(paths.Draw(slot.destination,123,420,moving,shown)&&shown.position[0]>moving.position[0]&&shown.position[0]<2.2f,
          "r209 moving ordinary target during handback");
    Check(!paths.Draw(slot.destination,123,1010,moving,shown)&&!paths.Armed()&&shown==moving,"r209 handback arrives on current ordinary root");
    const auto log=paths.Status();
    for(const char* entry:{"waiting for valid ordinary locator","\"tick\":110","\"signedWire\":1259","firstOrdinaryLocator","\"event\":\"complete\""})
        Check(log.find(entry)!=std::string::npos,"r209 journaled first locator and common uptime");
    paths.Arm(slot,1200);
    returnBodyAlive=[](const ReturnLocator&){return false;};
    Check(!paths.Draw(slot.destination,123,1201,OrdinaryLocator(bad),shown)&&!paths.Armed(),"r209 dead or unbound body cannot resume a pending return");
    scopeLive=oldScope;returnBodyAlive=oldAlive;
}
// Archival input is prepared outside the shipped plugin. R rows exercise the
// real return state machine. S rows carry a signed owner stream and a host
// locator. F rows supply independent role placements and the channel offset
// for a reference solve. The caller scores the result against held-out rigs.
inline int Replay(const char* input,const char* output){
    std::ifstream in(input);std::ofstream out(output);
    Check(bool(in)&&bool(out),"r209 archive paths");
    out<<std::setprecision(10);
    const auto readPose=[&](){
        Pose p{};
        for(unsigned i=0;i<3;++i)in>>p.position[i];
        for(float& q:p.rotation)in>>q;
        Check(bool(in)&&ValidPose(p),"r209 archived locator");
        return p;
    };
    const auto writePose=[&](const Pose& p){
        for(unsigned i=0;i<3;++i)out<<' '<<p.position[i];
        for(float q:p.rotation)out<<' '<<q;
    };
    scopeLive=[](Id n){return n==17;};returnBodyAlive=[](const ReturnLocator&){return true;};
    char type{};std::string name;
    while(in>>type>>name){
        out<<type<<' '<<name;
        if(type=='R'){
            Id action{},stage{},tick{};in>>action>>stage>>tick;
            const auto from=readPose(),target=readPose(),moving=readPose();
            Handbacks route;route.Arm({17,action,stage,23,123,{},Destination::RunnerAI,{from}},double(tick));
            Pose bad{},shown{};bad.rotation={};
            Check(!route.Draw(Destination::RunnerAI,123,double(tick),bad,shown)&&route.Armed(),"r209 waits for first valid navigation result");
            auto raw=target;raw.position[3]=0;
            const bool start=route.Draw(Destination::RunnerAI,123,double(tick+16),OrdinaryLocator(raw),shown);
            out<<' '<<start;writePose(shown);
            const bool mid=route.Draw(Destination::RunnerAI,123,double(tick+180),moving,shown);
            out<<' '<<mid;writePose(shown);
            if(!route.Draw(Destination::RunnerAI,123,double(tick+1000),moving,shown)&&!route.Armed()){
                if(!start)shown=moving;
                writePose(shown);
            }else Check(false,"r209 release completes");
        }else if(type=='S'){
            const auto local=readPose(),owner=readPose();
            auto f=r207_tests::Example();f.move.solved=false;f.move.clips[1]=0;f.infected=owner;
            Playback p;p.StageSeen(f);p.Refuse();const auto runner=p.Runner(f,nullptr,0);
            Check(runner.has_value(),"r209 signed runner locator");
            Handback returnToStream{local};Pose shown{};
            if(!returnToStream.Draw(*runner,100,shown))shown=*runner;
            writePose(shown);
            if(!returnToStream.Draw(*runner,1100,shown))shown=*runner;
            writePose(shown);
        }else if(type=='F'){
            float phase{},seconds{},used=-1;in>>phase>>seconds;
            const auto observed=readPose(),zero=readPose(),at=readPose(),infected=readPose(),player=readPose();
            MoveReference ref;
            Check(ref.SampleAt(observed,phase,seconds,used,[&](float p,Pose& c){c=p==0?zero:at;return true;}),"r209 late stock reference");
            out<<' '<<used;writePose(*ref.world);writePose(Compose(*ref.world,infected));writePose(Compose(*ref.world,player));
        }else Check(false,"r209 unknown archive record");
        out<<'\n';
    }
    return 0;
}
inline void Run(){
    ObservedPhase();SignedStream();ReturnAfterInvalid();
    std::cout<<"PASS r209 observed victim phase, signed runner stream and first valid navigation return\n";
}
}
