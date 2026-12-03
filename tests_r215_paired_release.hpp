#pragma once
#include "src/bystander_performers.hpp"
#include "tests_r210_session_evidence.hpp"

namespace r215_tests {
using namespace standalone::bystander;
using r207_tests::Root;
namespace ev=standalone::bystander::evidence;
inline constexpr char Marker[]="PASS r215 evaluated paired release, signed runner hand-back and verified second performer";

inline void Layers(){
    LayerClock player{},infected{};
    Check(player.Placement(.267f,.51f,1)==.267f&&infected.Placement(.44f,.51f,2)==.44f,
          "each body follows its own evaluated clip phase");
    Check(player.Placement(0,.1f,1)==0&&infected.Placement(-1,.1f,2)<0,"early zero and missing layer remain distinct");
    Check(std::abs(player.Placement(0,.51f,1)-.51f)<.00001f,"lost layer uses shared move time after the grace window");
    Check(infected.Placement(.76f,.8f,2)==.76f&&std::abs(infected.Placement(.13f,.9f,2)-.45f)<.00001f,
          "shorter half dropping its layer continues on its own clock");
    auto f=r207_tests::Example();Playback playing;playing.StageSeen(f);
    Check(!playing.MayPlay(f,2.04f)&&playing.PlayingTail(f,2.04f)&&!playing.PlayingTail(f,2.13f),
          "already playing pair keeps the Twelve Weeks end pad without admitting late starts");
}
inline void Performers(){
    using O=standalone::tw_player_paired::detail::Observation;
    using S=standalone::tw_player_paired::State;
    const standalone::victim_roots::Action action{700,800,{9,2,3},41};
    std::array<ActorRow,2> order{{{100,55,300,15},{200,66,400,29}}};
    O seen{};seen.state=S::Paired;seen.action={500,41,700};
    for(unsigned i=0;i<2;++i){
        auto& row=seen.rows[i];const auto& a=order[i];
        row.address=900+i;row.id=a.id;row.process={a.slot,a.generation,a.body};
    }
    Check(RegisteredPair(seen,action,order),"ordered live rows of the same allocation promote");
    auto changed=seen;changed.rows[1]={};
    Check(!RegisteredPair(changed,action,order),"a two-track definition without the second row waits");
    changed=seen;++changed.rows[1].process.generation;
    Check(!RegisteredPair(changed,action,order),"recycled infected handle refused");
    changed=seen;++changed.action.generation;
    Check(!RegisteredPair(changed,action,order),"recycled native move refused");
    changed=seen;changed.rows[2]=changed.rows[1];
    Check(!RegisteredPair(changed,action,order),"extra performer refused");
    std::swap(order[0],order[1]);
    Check(!RegisteredPair(seen,action,order),"opposite order is a different pair");
    std::swap(seen.rows[0],seen.rows[1]);
    Check(RegisteredPair(seen,action,order),"verified infected-first order");
    alignas(8) std::array<std::uintptr_t,48> def{},track{};
    const auto address=reinterpret_cast<std::uintptr_t>(def.data());
    def[0x68/8]=reinterpret_cast<std::uintptr_t>(track.data());track[0x20/8]=913;
    Id clip{};
    Check(DefinitionTrack(address,0,clip)==TrackState::Authored&&clip==913&&
          DefinitionTrack(address,1,clip)==TrackState::Empty&&clip==0,"actual authored and empty tracks");
    Check(DefinitionTrack(0,1,clip)==TrackState::Unreadable,"unreadable definition cannot prove one role");
}
inline void Stream(){
    auto f=r207_tests::Example();f.released=true;
    Lease prior{};prior.scope=51;prior.action=f.move.action;prior.stage=f.move;prior.wire=f.sequence-1;
    prior.writer=Writer::Authored;
    Check(!FinalStreamSample(prior,51,f),"authored END keeps the displayed poses");
    prior.writer=Writer::OwnerStream;
    Check(FinalStreamSample(prior,51,f),"signed stream's last locator is consumed");
    Received received{f,1000,40};
    Check(FreshRunnerSample(received,1280,30,350)&&!FreshRunnerSample(received,1281,30,350)&&
          !FreshRunnerSample(received,999,5,350),"arrival, in-queue and transit age fence the terminal locator");
    ++f.move.target.guest;Check(!FinalStreamSample(prior,51,f),"other remote identity refused");--f.move.target.guest;
    Check(!FinalStreamSample(prior,52,f),"another encounter scope refused");
    f.sequence=prior.wire;Check(!FinalStreamSample(prior,51,f),"duplicate signed sample refused");
    f.sequence+=3;++f.move.stage;f.move.solved=false;f.move.clips[1]=0;
    Check(FinalStreamSample(prior,51,f),"coalesced unavailable stage still gives its fresh final runner sample");
    Check(PresentationFlags(1,0,{}).collider&&!PresentationFlags(1,0,{}).reactions&&
          !MayRestoreRunner(false,true,0)&&!MayRestoreRunner(true,true,1),"punchable grabber and terminal or downed restore");
}
inline void Draws(){
    const ev::Bodies bodies{{{101,301,501,2},{102,302,502,3}}};
    ev::Journal log;auto f=r207_tests::Example();f.released=true;
    log.Writer(9,500,f,false,bodies,"authored-pair displayed release","signed release",1,false,{.23f,-1.f},{{.2f,.53f},{490,491}});
    const auto post=[&](unsigned i,Id frame,Id tick,unsigned generation){
        log.After(9,tick,frame,i,bodies[i].actor,[&](const ev::Body& actual,standalone::tw_trace::Pose& pose){
            pose.position={float(frame),0,float(i)};return actual.generation==generation;
        });
    };
    post(0,90,501,75);post(0,91,508,2);post(0,91,509,2);post(1,91,509,3);
    post(1,92,521,3);post(0,92,522,2);
    auto json=log.Json();
    Check(json.find("\"releaseDrawState\":[\"two distinct draws\",\"two distinct draws\"]")!=std::string::npos&&
          json.find("\"evaluatedExitPhases\":[0.23")!=std::string::npos&&json.find(",null]")!=std::string::npos&&
          json.find("\"lastPlacementTicks\":[490,491]")!=std::string::npos&&
          json.find("\"renderFrame\":90,")==std::string::npos,"exit phases, missing layer and two distinct same-generation draws");
    ++f.sequence;++f.move.stage;log.Writer(9,600,f,false,bodies,"final P2 runner stream","signed release",-1);
    f.released=false;++f.sequence;++f.move.stage;
    log.Writer(9,601,f,false,bodies,"P2-stream","next move",-1);
    Check(log.Json().find("another signed writer")!=std::string::npos,"intervening action cannot supply a prior release draw");
}
inline void Run(){Layers();Performers();Stream();Draws();std::cout<<Marker<<'\n';}

// Independent upright rigid-transform oracle for controlled layer inputs.
inline Pose RotateFrom(const Pose& a,const Pose& b){
    const float ay=2.f*std::atan2(a.rotation[1],a.rotation[3]),by=2.f*std::atan2(b.rotation[1],b.rotation[3]);
    return Root(a.position[0]+std::cos(ay)*b.position[0]+std::sin(ay)*b.position[2],
                a.position[1]+b.position[1],a.position[2]-std::sin(ay)*b.position[0]+std::cos(ay)*b.position[2],
                (ay+by)*180.f/std::numbers::pi_v<float>);
}
inline int LayerReplay(const char* input,const char* output){
    std::ifstream in(input);std::ofstream out(output);out<<std::setprecision(9);
    const auto readPose=[&]{Pose p{};for(unsigned j=0;j<3;++j)in>>p.position[j];for(float& q:p.rotation)in>>q;
        Check(bool(in)&&ValidPose(p),"controlled layer fixture origin");return p;};
    std::string key;unsigned victim{},count{};
    while(in>>key>>victim){
        const Pose ap=readPose();const Roots local{readPose(),readPose()};
        const Roots zero{Root(.62f,.10f,.15f,24),Root(-.27f,0,-.19f,-104)};
        std::array<ClipRoot,2> clips{};std::array<LayerClock,2> clocks{};
        const auto motion=[](unsigned i,float phase){
            return i?Root(-.91f*phase,.18f*phase,1.74f*phase*phase,-141.f*phase):
                     Root(2.61f*phase,-.08f*phase,.96f*phase*phase,149.f*phase);
        };
        const auto oracle=[&](unsigned i,float phase){return RotateFrom(ap,RotateFrom(zero[i],motion(i,phase)));};
        const auto draw=[&](unsigned i,float phase,float time,Pose& result){
            const float used=clocks[i].Placement(phase,time,i?2.7f:2.2f);
            Check(used>=0&&clips[i].World(ap,used,[&](float x,Pose& sample){
                const auto m=motion(i,x);sample=RotateFrom(zero[i],RotateFrom(m,m));return true;
            },result),"r215 phase-to-display placement");
        };
        const auto errors=[&](const Roots& expected,const Roots& shown){
            return std::array<float,3>{r207_tests::VectorError(expected,shown),
                Degrees(Yaw(expected[0])-Yaw(shown[0])),Degrees(Yaw(expected[1])-Yaw(shown[1]))};
        };
        Roots start{},full{},end{},expectedFull{},expectedEnd{},wrong{};
        LayerPhases atFull{},atEnd{};
        const auto entrance=Begin(local,{oracle(0,0),oracle(1,0)},victim,false);
        for(unsigned i=0;i<2;++i){
            start[i]=entrance.Draw(i,oracle(i,0),0);
            Check(start[i]==local[i],"weight zero preserves actual local roots");
            in>>atFull[i]>>atEnd[i];
            draw(i,atFull[i],.72f,full[i]);full[i]=entrance.Draw(i,full[i],entrance.seconds);
            draw(i,atEnd[i],.87f,end[i]);
            expectedFull[i]=oracle(i,atFull[i]);expectedEnd[i]=oracle(i,atEnd[i]);
            wrong[i]=oracle(i,Phase(.21f,i?2.7f:2.2f));
        }
        Roots first{},next{};
        for(unsigned i=0;i<2;++i){
            Handback glide{end[i]};auto target=RotateFrom(end[i],Root(i?-.59f:.83f,.03f,.25f,i?33.f:-47.f));
            Check(glide.Draw(target,1000,first[i]),"first ordinary target measured");
            target.position[0]+=.008f;Check(glide.Draw(target,1016,next[i]),"next moving ordinary target");
        }
        out<<key;
        for(const auto& e:{errors(expectedFull,full),errors(expectedEnd,end),errors(expectedEnd,first),errors(expectedEnd,next)}){
            Check(e[0]<=.30f&&e[1]<=15.f&&e[2]<=15.f,"controlled vector and both yaws");
            for(float value:e)out<<' '<<value;
        }
        const auto stale=errors(expectedEnd,wrong);
        Check(stale[0]>.3f||stale[1]>15.f||stale[2]>15.f,"control detects old shared END clock");
        out<<' '<<stale[0]<<' '<<stale[1]<<' '<<stale[2]<<'\n';++count;
    }
    Check(in.eof()&&out.good()&&count>0,"controlled layer rows read");return 0;
}

// Inputs are measured on the old observer and owner independently. This exercises
// the first ordinary write from a supplied displayed locator. It cannot recover an
// exit layer phase that the recording never sampled.
inline int Replay(const char* input,const char* output){
    std::ifstream in(input);std::ofstream out(output);out<<std::setprecision(9);
    const auto pose=[&]{
        Pose p{};for(unsigned i=0;i<3;++i)in>>p.position[i];for(auto& q:p.rotation)in>>q;
        Check(bool(in)&&ValidPose(p),"finite archived release fixture");return p;
    };
    std::string key;unsigned count=0;
    while(in>>key){
        const Roots prior{pose(),pose()},ordinary{pose(),pose()},owner{pose(),pose()};
        Roots first{};bool gliding[2]{};
        for(unsigned i=0;i<2;++i){Handback hand{prior[i]};gliding[i]=hand.Draw(ordinary[i],1000,first[i]);}
        out<<key<<' '<<r207_tests::VectorError(owner,first)<<' '<<Degrees(Yaw(first[0])-Yaw(owner[0]))<<' '
           <<Degrees(Yaw(first[1])-Yaw(owner[1]))<<' '<<r207_tests::Distance(first[0],prior[0])<<' '
           <<r207_tests::Distance(first[1],prior[1])<<' '<<gliding[0]<<' '<<gliding[1]<<'\n';
        ++count;
    }
    Check(in.eof()&&count>0&&out.good(),"all archived release fixtures processed");return 0;
}
}
