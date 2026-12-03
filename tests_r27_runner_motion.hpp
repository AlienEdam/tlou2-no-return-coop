#pragma once
#include "tests_r26_runner_root.hpp"

namespace r27_runner_motion_fixture {
using namespace r26_runner_root_fixture;
namespace alignment=standalone::pair_alignment;
namespace attack=standalone::r27_attack_root;

inline void RecordedRelease(){
    // Adjacent r26 samples around release of the upward windup.
    const auto departure=At(20.996f,2.278f,-269.031f),end=At(19.269f,2.225f,-271.126f);
    roots::Follow follow;bool warped{};
    follow.Local(departure,1000);
    follow.Next(departure,departure,{},1000,warped,true,100000);
    auto target=departure;
    for(unsigned i=1;i<=30;++i){
        const float t=static_cast<float>(i)/30.f;
        for(unsigned axis=0;axis<3;++axis)target.position[axis]=departure.position[axis]+t*(end.position[axis]-departure.position[axis]);
        target.rotation={0,std::sin(.65f*t),0,std::cos(.65f*t)};
        const auto stamp=100000u+16000u*i;
        const auto at=1000u+16u*i;
        const auto first=follow.Next(departure,target,{},at,warped,true,stamp);
        const auto duplicate=follow.Next(departure,target,{},at,warped,true,stamp);
        Check(en::RootMatches(first,target)&&en::RootMatches(first,duplicate)&&!warped,
              "progressive host translation and facing are applied once at the attack source time");
    }
    const auto later=follow.Next(departure,target,{},1491,warped,true);
    Check(!follow.AcceptsSource(550000,1491)&&roots::Distance(later,end)<.002f&&roots::Distance(later,departure)>2.70f,
          "first stock callback cannot return to its 2.7 metre displaced physical locator or an older command draw");
    auto advanced=target;advanced.position[0]+=.08f;
    auto sameTick=follow.Next(departure,advanced,{},1491,warped,true,590000);
    Check(en::RootMatches(sameTick,advanced),"an ordered host sample advances even in the same guest millisecond");
}

inline unsigned hostSamples{};
inline rt::Pose hostRelative{};
inline void RecordHost(const an::Map&,const an::p::NativePose&,const melee::VisualPhase&,
                       const rt::Pose& relative,an::Clock,std::uint32_t){++hostSamples;hostRelative=relative;}

inline void Stages(Rig& r,const an::Map& m,const melee::VisualPhase& earlier,const nr_enemy::Link& link,
                   const en::Track& t,std::uint64_t now){
    const auto originalPlayer=r.player.Get<Pose>(0x100);
    auto phase=earlier;phase.episode=0x2001;phase.name=0x1745;
    paired::channel.Observe({});
    auto& slot=an::slots[0];
    constexpr std::uint64_t hostLook=54;
    std::uint64_t lookSinceSequence=200;std::uint32_t lookSinceUs=200000;
    Check(hostLook!=m.look,"runner fixture has two independently resolved appearances");
    auto update=[&](unsigned step,float travel,float yaw){
        const auto tick=now+4+step*16;
        en::tracks[0]=t;auto& track=en::tracks[0];auto& s=track.current;
        track.observed=tick;s.received=tick;s.sequence=200+10*step;s.capturedUs=200000u+16000u*step;
        s.look=hostLook;s.lookSinceSequence=lookSinceSequence;s.lookSinceUs=lookSinceUs;
        s.pose.position[0]+=travel;s.pose.rotation={0,std::sin(yaw),0,std::cos(yaw)};
        return tick;
    };
    auto pre=[&](std::uint64_t at){
        an::RestoreBeforeRootJob(r.job.bytes.data());
        return en::PresentDefenseRoot(slot,m,r.enemyHandle.Addr(),at,r.job.bytes.data(),true);
    };
    auto post=[&](std::uint64_t at){
        return en::PresentDefenseRoot(slot,m,r.enemyHandle.Addr(),at,r.job.bytes.data(),false);
    };
    constexpr std::array<float,4> hostTravel{0,.22f,.91f,1.34f},guestTravel{0,.06f,.18f,.35f};
    const auto physicalStart=r.enemy.Get<Pose>(0x100);
    const auto initialCount=en::defenseAnimated.load();
    for(unsigned i=0;i<hostTravel.size();++i){
        const auto at=update(i,0,0);
        Check(melee::defense.Observe(phase,at),"current physical defense identifies this runner and local player");
        auto& s=en::tracks[0].current;
        s.attack={phase.episode,phase.name,phase.hostId,phase.guestId,71,s.capturedUs,{{hostTravel[i],0,0},{0,std::sin(.2f*hostTravel[i]),0,std::cos(.2f*hostTravel[i])}}};
        Check(attack::history.Push(m.scope,s,at)&&pre(at),"stationary locator accepts a fresh signed final-joint trajectory");
        r.locals.Set(0,rt::Pose{{guestTravel[i],0,0,1},{0,0,0,1}});r.StockRoot();
        const auto physical=r.enemy.Get<Pose>(0x100);
        rt::Pose expected{};const rt::Pose wanted{{hostTravel[i],0,0,1},s.attack.relative.rotation};
        Check(alignment::Compose({physical.position,physical.rotation},wanted,expected),"authored target is represented in the actor frame");
        Check(post(at)&&alignment::SamePlayerPose(r.worlds.Get<rt::Pose>(0),expected)&&en::RootMatches(physical,physicalStart),
              "actual root joint follows nonlinear authored translation and turn without moving a stationary collision actor");
        Check(post(at)&&alignment::SamePlayerPose(r.worlds.Get<rt::Pose>(0),expected),
              "duplicate final evaluation cannot apply local clip motion or the correction twice");
    }
    Check(en::defenseAnimated.load()==initialCount+2*hostTravel.size(),"each authored draw has real final-joint readback");
    // The host changes A -> B -> A on ordinary body samples before a new final
    // animation sample exists. Both changes land inside the former 35 ms hold.
    for(unsigned pass=1;pass<=2;++pass){
        auto& s=en::tracks[0].current;const auto tick=now+52+2*pass;
        en::tracks[0].observed=tick;s.received=tick;s.attack={};s.look=pass==1?hostLook+1:hostLook;
        ++s.sequence;s.capturedUs+=2000;
        s.lookSinceSequence=lookSinceSequence=s.sequence;s.lookSinceUs=lookSinceUs=s.capturedUs;
        Check(melee::defense.Observe(phase,tick)&&pre(tick),"physical attack remains bound through independent host appearance changes");
        const rt::Pose local{{.09f,0,.02f,1},{0,0,0,1}};r.locals.Set(0,local);r.StockRoot();
        const auto currentJoint=r.worlds.Get<rt::Pose>(0);const auto previousCount=en::defenseAnimated.load();
        Check(post(tick)&&alignment::SamePlayerPose(r.worlds.Get<rt::Pose>(0),currentJoint)&&
              en::defenseAnimated==previousCount&&en::RootMatches(r.enemy.Get<Pose>(0x100),physicalStart),
              "returning to the first host appearance cannot reuse its old streamed joint or its previous visible correction");
    }
    melee::defense.End(m.scope,phase.episode);
    auto at=update(4,.12f,.09f);
    const auto releases=en::defenseHandoffs.load();
    Check(pre(at),"first unconfirmed stock job retains only the fresh same-actor handoff");
    r.StockRoot();Check(post(at)&&en::defenseHandoffs==releases+1,"the first physical and rendered recovery continues from the displayed attacker");
    const auto moved=r.enemy.Get<Pose>(0x100);
    Check(std::fabs(moved.position[0]-physicalStart.position[0]-.12f)<.004f&&std::fabs(moved.rotation[1]-std::sin(.09f))<.004f,
          "the native attacker follows authenticated travel and facing during release");

    auto next=phase;++next.episode;++next.name;
    at=update(5,.25f,.12f);
    Check(melee::defense.Observe(next,at)&&pre(at),"following strike receives its own fresh scoped defense");
    const rt::Pose independent{{.07f,0,.02f,1},{0,0,0,1}};r.locals.Set(0,independent);r.StockRoot();
    const auto nativeStage=r.worlds.Get<rt::Pose>(0);const auto countBefore=en::defenseAnimated.load();
    Check(post(at)&&alignment::SamePlayerPose(r.worlds.Get<rt::Pose>(0),nativeStage)&&en::defenseAnimated==countBefore,
          "a distinct stage with no P1 joint sample keeps its own clip free of the former windup displacement");

    paired::Local grab{};grab.scope=paired::From(link);grab.version=m.scope;grab.actor=m.actor;grab.generation=m.generation;
    grab.pair={m.spawner,m.id,m.peerId,next.name+1,m.occurrence,true};grab.episode=next.episode+1;grab.at=at;grab.observed=true;
    paired::channel.Observe(grab);
    Check(!pre(at),"another protected NPC grab owns its own physical animation even while the previous signed stage remains fresh");
    grab.pair.npcAttacker=false;paired::channel.Observe(grab);
    Check(!pre(at),"a guest-authored victim is never moved by the defensive root path");
    paired::channel.Observe({});melee::defense.End(m.scope,next.episode);
    at=update(6,.3f,.18f);++en::tracks[0].ownership;
    Check(!pre(at),"recycled ownership cannot inherit the last defensive handoff");
    en::tracks[0]=t;Check(!pre(at+200),"expired handoff releases its native actor");
    Check(r.player.Get<Pose>(0x100).position==originalPlayer.position&&r.player.Get<Pose>(0x100).rotation==originalPlayer.rotation,
          "movement, facing and authored animation never overwrite P2's physical defender");

    const auto priorCapture=an::sampleAttackRoot;an::sampleAttackRoot=&RecordHost;hostSamples=0;
    auto* seats=reinterpret_cast<mem::Handle*>(mem::game+0x41227b0);const auto firstSeat=seats[0],secondSeat=seats[1];
    seats[1]=firstSeat;seats[0]={};
    std::array<an::Map,an::Slots> maps{};maps[0]=m;an::MapActors(maps,1,true);
    auto hostPhase=next;hostPhase.host=true;hostPhase.hostId=m.id;hostPhase.guestId=m.peerId;
    an::NoteHostDefense(hostPhase,at,false);
    const auto fixed=r.enemy.Get<Pose>(0x100);
    for(float offset:std::array<float,3>{0.f,.33f,1.16f}){
        const rt::Pose local{{offset,0,0,1},{0,0,0,1}};r.locals.Set(0,local);r.StockRoot();
        an::CaptureAnimatedAttack(slot,0,m,r.enemyHandle.Addr(),at);
        Check(alignment::SamePlayerPose(hostRelative,local)&&en::RootMatches(r.enemy.Get<Pose>(0x100),fixed),
              "P1 samples the evaluated moving root joint independently of its stationary physical attacker");
    }
    Check(hostSamples==3,"only verified host final jobs publish actor-relative animated roots");
    an::NoteHostDefense(hostPhase,at,true);an::CaptureAnimatedAttack(slot,0,m,r.enemyHandle.Addr(),at);
    Check(hostSamples==3,"ended host attack cannot publish later native evaluations");
    seats[0]=firstSeat;seats[1]=secondSeat;an::MapActors(maps,1,false);an::sampleAttackRoot=priorCapture;
}
}
inline void R27RunnerMotionTests(){
    r27_runner_motion_fixture::RecordedRelease();
    r26_runner_root_fixture::GuestDraw(&r27_runner_motion_fixture::Stages);
}
