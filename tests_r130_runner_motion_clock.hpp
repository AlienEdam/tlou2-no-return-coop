#pragma once
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <world-sync/native-enemy-candidate-v15/wire.hpp>
#include <runner_guest_position.hpp>

namespace runner_motion_clock_tests {
namespace gp=standalone::runner_guest_position;
using Time=gp::Clock;
using XYZ=std::array<float,3>;
using Stage=gp::Action;
inline void Expect(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}

struct Geometry { XYZ local,host;unsigned sourceAge{};Stage stage; };
// The standalone endpoints belong to episode 58 on r121. The Jackson rows
// record the guest body and its latest host sample on that same PC.
inline constexpr Geometry Windup{{400.579468f,1.752658f,233.371414f},{400.873840f,1.741606f,237.106110f},0,Stage::Chase};
inline constexpr Geometry Strike{{402.823486f,1.742709f,235.013397f},{402.786957f,1.741556f,236.171570f},0,Stage::Swing};
inline constexpr Geometry JacksonFirst{{-68.46f,.04f,137.13f},{-68.41f,.04f,137.12f},16,Stage::Chase};
inline constexpr Geometry JacksonSecond{{-68.69f,.04f,137.65f},{-68.53f,.04f,137.55f},110,Stage::Chase};

struct Result {
    unsigned writes{},waiting{},protectedSteps{},refusals{},afterFrame{};
    float initial{},remaining{},peak{};
};

// This same fixture also runs against the published r129 headers. Each
// iteration delivers a signed observation while the script is reading the
// roster. The two processes' absolute clocks need not match.
template<class Follow>
struct Scene {
    Geometry geometry;
    std::unique_ptr<nr_enemy::Channel> stream=std::make_unique<nr_enemy::Channel>();
    nr_enemy::Signer signer{encounter_join::Digest{9,7,21}};
    Follow follow{};
    nr_enemy::View view{};
    nr_enemy::Binding body{1,2,3,4,5,71,43,7};
    nr_enemy::Link link{81,82,1,1,0,true,false,true};
    Time frame{},start{1000},clock{1000},receivedAt{};
    nr_enemy::Pose actual;
    Result result{};
    explicit Scene(Geometry g):geometry(g),actual{g.local}{
        view.key={1,1,1,standalone::runner_swing::Spawner,body.id,4};
        view.peerId=76;view.alive=view.peerAlive=view.paired=true;
        result.initial=result.remaining=Distance();
    }
    float Distance()const{return standalone::enemy_roots::Distance(gp::ToPose(actual),gp::ToPose({geometry.host}));}
    void Packet(unsigned senderAge){
        nr_enemy::Sample sample{};
        sample.sequence=frame;sample.spawner=view.key.spawner;sample.occurrence=view.key.occurrence;
        sample.look=body.look;sample.poseReady=true;sample.pose.position=geometry.host;sample.age=senderAge;
        sample.capturedUs=static_cast<std::uint32_t>((start+5000)*1000);
        nr_enemy::Packet packet{nr_enemy::Kind::Observation,true,link.hostBoot,link.joinBoot,frame,link.run,link.encounter,sample};
        const auto wire=signer.Sign(packet);nr_enemy::Packet decoded{};
        Expect(signer.Read(wire,decoded)&&stream->Receive(decoded,receivedAt),"signed runner pose delivered");
        Expect(!stream->Receive(decoded,receivedAt+1),"a duplicate cannot refresh this runner");
    }
    // Reproduce the work between frame start and the snapshot acquisition.
    struct DuringRead {
        Scene& scene;unsigned arrivalDelay,readDelay,senderAge;bool send;
        std::optional<nr_enemy::Sample> IncomingFor(Time spawner,std::uint16_t occurrence){
            scene.receivedAt=scene.start+arrivalDelay;
            if(send)scene.Packet(senderAge);
            scene.clock=scene.receivedAt+readDelay;
            return scene.stream->IncomingFor(spawner,occurrence);
        }
    };
    gp::Step Tick(unsigned arrivalDelay=0,unsigned readDelay=0,unsigned commitDelay=0,bool send=true){
        ++frame;start=(std::max)(start+50,clock);clock=start;link.at=start;stream->LinkState(link);
        const auto age=geometry.sourceAge>readDelay?geometry.sourceAge-readDelay:0u;
        DuringRead incomingRunner{*this,arrivalDelay,readDelay,age,send};
        const auto uptime=[&]{return clock;};
        const auto probe=[&](gp::Pose& before){before=gp::ToPose(actual);return geometry.stage;};
        const auto commit=[&](const gp::Pose&,const gp::Pose& desired,Stage){
            result.peak=(std::max)(result.peak,standalone::enemy_roots::Distance(gp::ToPose(actual),desired));
            std::copy_n(desired.position.begin(),3,actual.position.begin());actual.rotation=desired.rotation;
            ++result.writes;return true;
        };
        gp::Step step{};
        if constexpr(requires {Follow::ReadForPlacement(incomingRunner,view.key,uptime);}){
            const auto motion=Follow::ReadForPlacement(incomingRunner,view.key,uptime);
            Expect(motion.bindingAt==start&&motion.at==clock,"timestamp must follow the snapshot read");
            const auto checkedCommit=[&](const gp::Pose& from,const gp::Pose& desired,Stage stage){
                clock+=commitDelay;
                return motion.Current(link,view.key,clock)&&commit(from,desired,stage);
            };
            const auto timed=follow.Apply(link,view,body,1,frame,motion.at,motion.sample,probe,checkedCommit,start,motion.bindingAt);
            step=timed;
            if(timed.motionSequence){
                Expect(timed.motionSequence<=frame&&timed.arrivalAfterFrameMs<=timed.frameToReadMs,"valid local decision times");
                if(timed.arrivalAfterFrameMs)++result.afterFrame;
            }
        }else{
            const auto motion=incomingRunner.IncomingFor(view.key.spawner,view.key.occurrence);
            step=follow.Apply(link,view,body,1,frame,start,motion,probe,commit);
        }
        if(step.outcome==gp::Outcome::Waiting)++result.waiting;
        if(step.outcome==gp::Outcome::Protected)++result.protectedSteps;
        if(step.outcome==gp::Outcome::Refused)++result.refusals;
        result.remaining=Distance();return step;
    }
};
inline Result Replay(const Geometry& geometry,unsigned late,bool alternate=false){
    Scene<gp::Follow> scene(geometry);
    for(unsigned i=0;i<16;++i){
        const auto arrival=alternate&&i%2==0?0u:late;
        scene.Tick(arrival,arrival?1u:0u);
    }
    return scene.result;
}
inline void Run(){
    for(const auto& g:{Windup,Strike,JacksonFirst,JacksonSecond}){
        const auto normal=Replay(g,0),crossed=Replay(g,16),alternate=Replay(g,1,true);
        Expect(normal.remaining<.001f&&crossed.remaining<.001f&&alternate.remaining<.001f,
               "an ordinary guest-side runner can reach a fresh host endpoint for all three schedules");
        Expect(crossed.afterFrame>0&&alternate.afterFrame>0&&crossed.writes&&crossed.peak<=.651f,
               "the signed mid-frame source is used with bounded world writes");
    }
    Scene<gp::Follow> lifetime(Windup);
    Expect(lifetime.Tick(16,1).outcome==gp::Outcome::Following,"an arrival during identity acquisition can establish the first native baseline");
    ++lifetime.body.generation;
    Expect(lifetime.Tick(0,1,0,false).outcome==gp::Outcome::Waiting,"a packet from before the replacement binding cannot establish its baseline");
    Expect(lifetime.Tick(16,1).outcome==gp::Outcome::Following,"new identity gets its own baseline");
    Expect(lifetime.Tick(16,1).outcome==gp::Outcome::Corrected,"following resumes after a fresh binding measurement");
    Scene<gp::Follow> protectedRunner(Windup);
    protectedRunner.geometry.stage=Stage::Engaged;
    for(unsigned i=0;i<6;++i)protectedRunner.Tick(16,1);
    Expect(!protectedRunner.result.writes&&protectedRunner.result.protectedSteps,"paired move retains placement");
    protectedRunner.geometry.stage=Stage::Swing;
    Expect(protectedRunner.Tick(16,1).outcome==gp::Outcome::Following,"released actor takes its native baseline");
    Expect(protectedRunner.Tick(16,1).outcome==gp::Outcome::Corrected,"ordinary independent swing reacquires the fresh host endpoint");

    Scene<gp::Follow> ageLimit(Windup);
    for(unsigned i=0;i<4;++i)ageLimit.Tick(1,1);
    Expect(ageLimit.Tick(1,1,149).outcome==gp::Outcome::Corrected,"150 ms old pose eligible at the actual write");
    Scene<gp::Follow> expired(Windup);
    for(unsigned i=0;i<4;++i)expired.Tick(1,1);
    Expect(expired.Tick(1,1,150).outcome==gp::Outcome::Refused,"pose that becomes 151 ms old during native checks is declined");
    Scene<gp::Follow> differentFloor({{142.87f,68.47f,-64.55f},{142.81f,65.83f,-66.02f},31,Stage::Chase});
    for(unsigned i=0;i<4;++i)differentFloor.Tick(16,1);
    Expect(differentFloor.Tick(16,1).outcome==gp::Outcome::Outside&&!differentFloor.result.writes,
           "a new mid-frame packet cannot move the Overlook runner across floors");
    ageLimit.geometry.sourceAge=151;
    Expect(ageLimit.Tick(1,1).outcome==gp::Outcome::Waiting,"sender age remains part of source lifetime");

    Scene<gp::Follow> isolated(Windup);
    for(unsigned i=0;i<4;++i)isolated.Tick(1,1);
    const auto motion=isolated.stream->IncomingFor(isolated.view.key.spawner,isolated.view.key.occurrence);
    Expect(motion&&!gp::Source(*motion,isolated.link,isolated.view.key,isolated.start),
           "a later packet cannot be attributed to an earlier recorded body read");
    ++isolated.link.encounter;
    Expect(isolated.Tick(1,1,0,false).outcome==gp::Outcome::Waiting,"old encounter snapshot cannot move the new body");
    std::puts("PASS r130 runner placement with a signed mid-frame pose, Jackson samples, ordinary swings, paired protection and commit expiry");
}
}
