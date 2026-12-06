#pragma once
#include "clicker_fend_off.hpp"
#include "standing_grab.hpp"

namespace r240_tests {
using namespace standalone;
using namespace standalone::bystander;

inline Pose Offset(const Pose& frame,const Pose& world){
    Pose result{};
    Check(pair_alignment::Relative(frame,world,result)&&ValidPose(result),"measured role in its common frame");
    return result;
}
// Give the native-channel test double the evaluated movement from a different
// runner and session. ClipRoot consumes the engine's twice-composed root delta.
inline auto ChannelAt(Pose zero,Pose target,float phase){
    return [=](float t,Pose& out){
        const float fraction=std::clamp(t/phase,0.f,1.f);
        Pose sample=zero;
        for(unsigned i=0;i<3;++i)sample.position[i]+=fraction*(target.position[i]-zero.position[i]);
        sample.rotation=player_math::BlendRotation(zero.rotation,target.rotation,fraction);
        const auto delta=Offset(zero,sample);
        out=Compose(zero,Compose(delta,delta));
        return true;
    };
}
inline float Bearing(const Pose& from,const Pose& to){
    const auto x=to.position[0]-from.position[0],z=to.position[2]-from.position[2];
    Check(std::hypot(x,z)>.15f,"shove direction has a measurable horizontal displacement");
    return std::atan2(x,z);
}
inline void VictimStream(r21_enemy_evaluation_fixture::State& bodies){
    r84_grab_tests::ExerciseFor(bodies,infected_navigation::ClickerSpawner);
}
inline void Run(){
    ArchivedArchetypes();
    r21_enemy_evaluation_fixture::NativeBoundary(&VictimStream);
    wchar_t path[MAX_PATH]{};
    if(!GetEnvironmentVariableW(L"NR_R240_STANDING",path,MAX_PATH))return;
    std::ifstream input{std::filesystem::path(path)};
    char tag{};
    Check(bool(input>>tag)&&tag=='Z',"archived runner role reference");
    const auto zeroRef=r234_tests::ReadPose(input);
    const Roots zero{Offset(zeroRef,r234_tests::ReadPose(input)),Offset(zeroRef,r234_tests::ReadPose(input))};
    unsigned front{},rear{};
    Pose firstShown{},firstOwner{},lastShown{},lastPlayer{};
    float travelError{},sideError{},maxFront{};
    while(input>>tag){
        if(tag=='E'){
            Id wire{};input>>wire;
            const auto ownerPlayer=r234_tests::ReadPose(input),ownerEnemy=r234_tests::ReadPose(input);
            Check(wire==421&&rear>10,"r228 escape END belongs to the filmed rear grab");
            travelError=Degrees(Bearing(firstShown,lastShown)-Bearing(firstOwner,ownerEnemy));
            sideError=Degrees(Bearing(lastPlayer,lastShown)-Bearing(ownerPlayer,ownerEnemy));
            Check(travelError<=15.f&&sideError<=15.f,"signed travel and final victim-to-infected side agree with the physical owner's release");
            continue;
        }
        Check(tag=='S',"known capture record");
        unsigned revision{},gen0{},gen1{};Id action{},stage{},control{},controlStage{};float phase{};
        input>>revision>>action>>stage>>phase>>control>>controlStage>>gen0>>gen1;
        const auto opening=r234_tests::ReadPose(input),recorded=r234_tests::ReadPose(input);
        const auto player=r234_tests::ReadPose(input),infected=r234_tests::ReadPose(input);
        const auto ref=r234_tests::ReadPose(input);
        const Roots offsets{Offset(ref,r234_tests::ReadPose(input)),Offset(ref,r234_tests::ReadPose(input))};
        Check(control!=action&&controlStage&&phase>0&&phase<1,"independent runner move at the recorded phase");
        auto f=r232_tests::Example();
        auto& s=f.move;
        f.sequence=s.stage=stage;s.action=action;s.move=s.enemyMove=r97_melee::EllieStandingEscape;
        s.clips={12193618163607143349ULL,693949208467659740ULL};s.ticket.generation={gen0,gen1};
        s.target.spawner=infected_navigation::ClickerSpawner;
        f.grabbedPlayer=player;f.infected=infected;s.ticket.observedVictimPhase=phase;
        MoveReference cache;MoveReference::Action a{11,r97_melee::StandingStruggle,{5,0,1},gen0},b=a;
        b.instance=22;b.generation=gen1;cache.Select(a,b);cache.world=opening;
        a.name=b.name=s.move;++a.lineage.step;++b.lineage.step;
        Check(cache.Select(a,b,true)&&!cache.world,"the two witnessed standing roles release the previous move's reference");
        float used=-1;
        Check(!SamplePlacedReference(cache,player,phase,s.seconds[0],used,[](float,Pose&){return false;})&&!cache.world,
              "temporarily missing native alignment cannot send the old facing");
        const auto victimChannel=ChannelAt(zero[0],offsets[0],phase);
        Check(SamplePlacedReference(cache,player,phase,s.seconds[0],used,victimChannel)&&used==phase,"solve from Ellie's evaluated victim role");
        s.reference=*cache.world;s.ticket.referencePhase=used;
        Check(!cache.Select(a,b,true)&&cache.world==s.reference,"duplicate native ticket preserves the new common reference");
        for(bool host:{false,true}){
            const auto received=r232_tests::Exchange(f,host).frame;
            Check(StandingVictimPair(received.move)&&received.move.reference==s.reference,"both observers receive the solved common frame");
            ClipRoot pc{},npc{};Roots shown{};
            Check(pc.World(received.move.reference,phase,victimChannel,shown[0])&&
                  npc.World(received.move.reference,phase,ChannelAt(zero[1],offsets[1],phase),shown[1]),"evaluate both roles on their common frame");
            if(revision==239){
                const auto oldTravel=Degrees(Yaw(recorded)-Yaw(s.reference));
                Check(oldTravel>135.f&&Degrees(Bearing(shown[0],shown[1])-Bearing(player,infected))<=15.f,
                      "both filmed front-shove failures reject the opening frame");
                maxFront=(std::max)(maxFront,oldTravel);
            }else{
                Check(revision==228&&action==53,"the rear-grab control is the requested capture");
                if(!rear){firstShown=shown[1];firstOwner=infected;}
                lastShown=shown[1];lastPlayer=shown[0];
            }
        }
        if(revision==239)++front;else ++rear;
    }
    Check(front==2&&rear>10&&travelError>0.f&&sideError>0.f,"both r239 failures and the independent r228 release were checked");
    std::cout<<"r240 rear stages="<<rear<<" travelDegrees="<<travelError<<" sideDegrees="<<sideError<<" oldFrontDegrees="<<maxFront<<"\n";
    std::cout<<"PASS r240 standing clicker victim roles, signed escape and r228 release direction within 15 degrees on both observers\n";
}
}
