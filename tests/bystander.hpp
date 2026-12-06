#pragma once
#include "../src/bystander_wire.hpp"
#include "../src/bystander_lease.hpp"
#include <fstream>
#include <iomanip>

namespace r207_tests {
using namespace standalone::bystander;
inline Pose Root(float x,float y,float z,float yaw){
    const float radians=yaw*std::numbers::pi_v<float>/360.f;
    return {{x,y,z,1},{0,std::sin(radians),0,std::cos(radians)}};
}
inline float Distance(const Pose& a,const Pose& b){
    return std::hypot(a.position[0]-b.position[0],a.position[1]-b.position[1],a.position[2]-b.position[2]);
}
inline float VectorError(const Roots& a,const Roots& b){
    std::array<float,3> diff{};
    for(unsigned i=0;i<3;++i)diff[i]=(a[0].position[i]-a[1].position[i])-(b[0].position[i]-b[1].position[i]);
    return std::hypot(diff[0],diff[1],diff[2]);
}
inline Frame Example(){
    Frame f{};auto& m=f.move;
    f.sequence=7;m.action=5;m.stage=6;m.target={123,44,55,3};
    m.move=31;m.enemyMove=32;m.clips={41,42};m.victim=0;m.seconds={1.8f,2.f};
    m.reference=Root(20,3,18,103);m.solved=true;f.infected=Root(20,3,19,-74);f.elapsed=.21f;
    return f;
}
inline void ReferenceChanges(){
    MoveReference cache;
    MoveReference::Action a{10,20,{30,0,9},8},b=a;
    unsigned calls{};
    auto sample=[&](Pose& p){++calls;p=Root(.25f,0,-.5f,25);return true;};
    auto solve=[&](float x){cache.Select(a,b);return cache.Sample(Root(x,2,3,45),sample);};
    Check(solve(1)&&calls==1,"r207 first native move solves");
    const Pose first=*cache.world;
    ++a.name;++b.name;
    Check(solve(8)&&calls==1&&*cache.world==first,"r207 segments share reference even with new clip names");
    ++a.lineage.step;
    Check(solve(8)&&calls==2&&*cache.world!=first,"r207 new lineage on same allocation solves again");
    ++a.instance;Check(solve(9)&&calls==3,"r207 new native allocation with equal lineage solves again");
    ++b.generation;Check(solve(10)&&calls==4,"r207 reused participant allocation changes move");
    ++b.instance;cache.Select(a,b);
    Check(!cache.Sample(first,[](Pose&){return false;})&&!cache.world,"r207 failed new move cannot borrow old reference");
}
inline void ControlChanges(){
    std::uint8_t colliderByte=0xb5,reactionByte=0xdc;
    const auto initial=ReadRunnerFlags(colliderByte,reactionByte);
    WriteRunnerFlags(colliderByte,reactionByte,PresentationFlags(1,0,initial));
    Check(colliderByte==0xb4&&reactionByte==0xd4,"r207 native runner attacker keeps contact and disables reactions");
    colliderByte^=0x20;reactionByte^=0x40;
    WriteRunnerFlags(colliderByte,reactionByte,initial);
    Check(colliderByte==0x95&&reactionByte==0x9c,"r207 restore preserves intervening updates to other native flags");
    for(unsigned victim:{0u,1u}){
        for(unsigned exit=0;exit<3;++exit){
            std::array<BodyFlags,2> flags{{{true,true},{exit!=2,true}}};
            const auto ordinary=flags;
            PerformerControls controls;
            unsigned restored{};
            const auto set=[&](unsigned i,BodyFlags wanted,bool restore){
                flags[i]=wanted;
                if(restore)++restored;
                return true;
            };
            Check(controls.Take(victim,ordinary,set)&&controls.owned,"r207 acquired performer controls");
            Check(!flags[0].reactions&&!flags[1].reactions&&!flags[victim].collider&&flags[1-victim].collider,
                  "r207 both reactions off, victim collider off, attacker punchable");
            Playback p;p.StageSeen(Example());p.writer=Writer::Authored;
            if(exit==0)p.Release();             // signed release
            else if(exit==1)p.Refuse();         // unplayable clip
            else p={};                          // scope retired
            controls.Release(set);
            Check(!controls.owned&&flags==ordinary&&restored==2,"r207 release, refusal and scope restore original performer controls");
            Check(p.writer==(exit==1?Writer::OwnerStream:Writer::AI),"r207 restored controls and correct next locator writer");
            controls.Release(set);Check(restored==2,"r207 repeated release is idempotent");
        }
    }
    PerformerControls partial;std::array<BodyFlags,2> flags{{{true,true},{false,false}}};const auto before=flags;
    Check(!partial.Take(0,before,[&](unsigned i,BodyFlags wanted,bool restore){
        flags[i]=wanted;return restore||!i;
    })&&flags==before&&!partial.owned,"r207 partial performer takeover unwinds both roles");
}
inline void ReturnGlides(){
    const auto savedScope=scopeLive;const auto savedAlive=returnBodyAlive;
    scopeLive=[](Id scope){return scope==17;};returnBodyAlive=[](const ReturnLocator& s){return s.entity==23;};
    for(auto dest:{Destination::RunnerStream,Destination::RunnerAI,Destination::PlayerStream}){
        Handbacks paths;
        const auto net=Root(1,1,-2,-170),from=Root(4.4f,1,-2,170),moving=Root(1.5f,1,-1.8f,-160);
        paths.Arm({17,8,9,23,123,{},dest,{from}},35.);
        Pose shown{};
        Check(paths.Draw(dest,123,40,net,shown)&&Distance(shown,from)<1e-5f&&Degrees(Yaw(shown)-Yaw(from))<.01f,
              "r207 first hand-back frame equals displayed locator");
        Check(paths.Draw(dest,123,490,moving,shown)&&std::abs(shown.position[0]-3.2f)<.0001f&&
              Degrees(Yaw(shown)-Yaw(Root(0,0,0,-170)))<.01f,"r207 moving stream plus half the initial translation and shortest rotation");
        Check(!paths.Draw(dest,123,940,moving,shown)&&shown==moving&&!paths.Armed(),"r207 exact moving target after 900 ms");
        const auto journal=paths.Status();
        Check(journal.find("\"glideDistanceM\":3.4")!=std::string::npos&&journal.find("\"glideDurationSeconds\":0.9")!=std::string::npos&&
              journal.find("\"event\":\"complete\"")!=std::string::npos,"r207 hand-back journals initial distance and elapsed duration");
    }
    const auto neutral=Root(0,0,0,0);
    Handback onTarget{Root(.009f,0,0,.4f)},teleport{Root(4.001f,0,0,20)},shortGlide{Root(0,.5f,0,0)};
    Pose shown{};
    Check(!onTarget.Draw(neutral,100,shown)&&shown==neutral&&!teleport.Draw(neutral,100,shown)&&shown==neutral,
          "r207 already-aligned and teleport exceptions");
    Check(shortGlide.Draw(neutral,100,shown)&&std::abs(shortGlide.seconds-.575f)<.00001f,"r207 three-dimensional distance sets glide window");
    Lease prior{};prior.writer=Writer::OwnerStream;prior.scope=17;prior.action=8;prior.infectedHandle={100,20};
    Check(!EntersRunnerStream(&prior,17,8,{100,20})&&EntersRunnerStream(&prior,17,8,{100,21}),
          "r207 successive refusals keep one glide and a replacement binding starts from its own body");
    Handbacks scoped;
    scoped.Arm({18,8,9,23,123,{},Destination::RunnerAI,{neutral}});
    Check(!scoped.Draw(Destination::RunnerAI,123,40,neutral,shown)&&!scoped.Armed(),"r207 scope change cancels hand-back before writing");
    scoped.Arm({17,8,9,24,123,{},Destination::PlayerStream,{neutral}});
    Check(!scoped.Draw(Destination::PlayerStream,123,40,neutral,shown)&&!scoped.Armed(),"r207 terminal or recycled body yields to the ordinary writer");
    scoped.Arm({17,8,9,23,123,{},Destination::RunnerStream,{Root(2,0,0,0)}},80.);
    Check(scoped.Draw(Destination::RunnerStream,123,100.,neutral,shown),"r207 refusal starts before scope retirement");
    scopeLive=[](Id){return false;};
    Check(!scoped.Draw(Destination::RunnerStream,123,350.,neutral,shown)&&
          scoped.Status().find("\"glideDurationSeconds\":0.25")!=std::string::npos,"r207 interrupted hand-back records actual duration");
    scopeLive=savedScope;returnBodyAlive=savedAlive;
}
inline void Run(){
    ReferenceChanges();ControlChanges();ReturnGlides();
    const auto f=Example();
    const auto offset=Root(.8f,.1f,-.3f,86);
    const auto victim=Compose(f.move.reference,offset);
    const auto solved=Solve(victim,offset);
    Check(Distance(solved,f.move.reference)<1e-4f&&Degrees(Yaw(solved)-Yaw(f.move.reference))<.01f,
          "r207 solves the victim clip reference with a nonzero authored rotation and translation");
    Roots local{Root(21,3,19,-60),Root(19,3,17,80)};
    for(const unsigned victimIndex:{0u,1u}){
        for(const bool segment:{false,true}){
            Roots expected{victim,Compose(solved,Root(-.38f,0,1.15f,-74))};
            auto entry=Begin(local,expected,victimIndex,segment);
            Roots result{};
            for(unsigned i=0;i<2;++i){
                Check(entry.Draw(i,expected[i],0)==local[i],"r207 zero-weight entrance preserves both observed roots");
                auto mid=entry.Draw(i,expected[i],entry.seconds*.5f);
                Check(Distance(mid,expected[i])<Distance(local[i],expected[i])&&Distance(mid,local[i])>0,"r207 blend progresses");
                result[i]=entry.Draw(i,expected[i],entry.seconds);
                Check(Degrees(Yaw(result[i])-Yaw(expected[i]))<.001f,"r207 both endpoint yaws");
            }
            Check(VectorError(result,expected)<.0001f,"r207 world direction and spacing");
        }
    }
    nr_enemy::Link receiver{17,28,4,2,100,true,true,true};
    auto packet=Encode(receiver,f,false,3);
    Check(packet.size()==PayloadBytes,"r207 bounded wire size");
    auto signedPacket=packet;signedPacket.resize(PayloadBytes+TagBytes);
    const auto verify=[](Bytes a,Bytes b){return a.size()==PayloadBytes&&b.size()==TagBytes&&b.front()==0;};
    Channel remote;
    Check(remote.Receive(signedPacket,receiver,1,100,verify),"r207 authentic owner on host");
    const auto got=remote.Pop(1);Check(got&&got->frame.move.reference==f.move.reference&&got->frame.infected==f.infected&&
        got->frame.move.clips==f.move.clips&&got->queueMs==3,"r207 full clip and world data round trip");
    auto wrong=receiver;wrong.host=false;
    Check(!remote.Receive(signedPacket,wrong,1,100,verify),"r207 a host cannot sign a guest stage");
    wrong=receiver;++wrong.encounter;
    Check(!remote.Receive(signedPacket,wrong,1,100,verify),"r207 scope fence");
    signedPacket[PayloadBytes]=1;
    Check(!remote.Receive(signedPacket,receiver,1,100,verify),"r207 authentication fence");
    signedPacket[PayloadBytes]=0;
    signedPacket[5]=8;
    Check(!remote.Receive(signedPacket,receiver,1,100,verify),"r207 invalid flags");
    signedPacket[5]=packet[5];
    Playback p;p.StageSeen(f);
    Check(p.MayPlay(f,.4f)&&!p.MayPlay(f,2.1f),"r207 expired stage refuses");
    auto unavailable=f;unavailable.move.solved=false;
    Check(!p.MayPlay(unavailable,0.f),"r207 missing clip or reference refuses");
    p.Refuse();Check(p.writer==Writer::OwnerStream,"r207 refusal relinquishes both clips, P2 owns the runner");
    auto release=f;release.released=true;++release.sequence;
    auto end=Encode(receiver,release,false,0);end.resize(PayloadBytes+TagBytes);
    Check(remote.Receive(end,receiver,1,101,verify)&&remote.Pop(1)->frame.released,"r207 signed release");
    Check(remote.Receive(signedPacket,receiver,1,102,verify)&&!remote.Pop(1),"r207 old frame cannot reopen after release");
    p.Release();Check(p.writer==Writer::AI,"r207 ordinary AI handback");
    p.Conflict();Check(!p.MayPlay(f,.1f),"r207 physical fight fences same remote action");
    std::cout<<"PASS r207 signed world reference, two-body bystander blend and refused runner owner stream\n";
    std::cout<<"PASS r207 per-move references, moving locator hand-backs and performer combat restoration\n";
}
// The external archive fixture supplies the expected world endpoints separately
// from the simulated engine's doubled-align samples. Only the owner solves the
// reference. The receiver drives the same ClipRoot and Playback used in-game.
inline int Replay(const char* path,const char* result){
    std::ifstream in(path);std::ofstream out(result);
    Check(bool(in)&&bool(out),"r207 archive replay paths");
    out<<std::setprecision(9);
    const nr_enemy::Link host{17,28,4,2,100,true,true,true};
    const auto transport=[&](const Frame& frame){
        Channel receiver;
        auto bytes=Encode(host,frame,false,0);bytes.resize(PayloadBytes+TagBytes);
        const auto verify=[](Bytes body,Bytes mac){return body.size()==PayloadBytes&&mac.size()==TagBytes;};
        Check(receiver.Receive(bytes,host,1,100,verify),"r207 replay owner packet");
        const auto row=receiver.Pop(1);Check(row.has_value(),"r207 replay signed stage delivered");
        return row->frame;
    };
    const auto pose=[&]{
        Pose p{};
        for(unsigned i=0;i<3;++i)in>>p.position[i];
        for(float& value:p.rotation)in>>value;
        Check(bool(in)&&ValidPose(p),"r207 archive pose input");
        return p;
    };
    std::string key;unsigned victim{},mode{},ended{},rows{};Id serial{},move{};
    MoveReference archiveReference;
    while(in>>key>>victim>>mode>>ended>>serial>>move){
        auto f=Example();f.sequence=serial;f.move.action=1;f.move.stage=serial;
        f.move.move=move;f.move.victim=victim;f.released=ended!=0;
        if(mode==3){
            unsigned phase{},paired{};in>>phase>>paired;
            unsigned solves{};
            if(!f.released){
                // r205 recorded accepted native transitions and phase ordinals,
                // but no allocation addresses. Reuse one allocation and advance lineage.
                const MoveReference::Action a{1,move,{196,phase,3},1};
                const auto b=paired?a:MoveReference::Action{};
                archiveReference.Select(a,b);
                Check(!archiveReference.world,"r207 every accepted native transition invalidates the preceding reference");
                if(paired){
                    const auto align=[&](Pose& result){++solves;result=Root(.3f,0,.1f,35);return true;};
                    for(unsigned segment=0;segment<3;++segment){
                        archiveReference.Select(a,b);
                        Check(archiveReference.Sample(Root(float(phase+segment),0,1,10),align),"r207 archive reference sample");
                    }
                }
            }
            Check(solves==unsigned(paired&&!f.released),"r207 episode 196 one reference per authored native move");
            out<<key<<" reference "<<solves<<" 0 0 0\n";
        }else if(mode==2){
            const auto received=transport(f);
            Check(received.move.move==move&&received.released==f.released,"r207 retained decision without endpoints");
            out<<key<<" wire 0 0 0 0\n";
        }else if(mode==1){
            const Pose from=pose();f.infected=pose();
            auto received=transport(f);
            Playback playback;playback.StageSeen(received);playback.Refuse();
            const auto first=playback.Runner(received,nullptr,0);
            Handback glide{from};Pose shown{};
            const bool applied=first&&glide.Draw(*first,100,shown);
            Check(first&&Distance(shown,applied?from:*first)<.0002f,"r207 refusal starts from current rendered location");
            ++f.sequence;f.infected=pose();received=transport(f);
            const auto newer=playback.Runner(received,nullptr,.016f);
            Check(first&&newer&&*newer==f.infected,"r207 newest refused runner root");
            if(applied){
                const double mid=100.+glide.seconds*500.;
                Check(glide.Draw(*newer,mid,shown)&&Distance(shown,*newer)<=glide.metres*.51f+.0001f,"r207 refusal glides with the moving signed sample");
                Check(!glide.Draw(*newer,101.+glide.seconds*1000.,shown)&&shown==*newer,"r207 refusal reaches the owner's stream");
            }
            Check(playback.writer==Writer::OwnerStream,"r207 no host AI before owner release");
            ++f.sequence;f.released=true;received=transport(f);
            Check(received.released,"r207 signed fixture release");
            playback.Release();
            Check(playback.writer==Writer::AI&&!playback.Runner(received,nullptr,.032f),"r207 release hands runner to host");
            out<<key<<" stream "<<(applied?glide.seconds:0.f)<<' '<<glide.metres<<" 0 0\n";
        }else{
            const Roots local{pose(),pose()},target{pose(),pose()},zero{pose(),pose()};
            const Pose victimAtZero=pose();
            f.move.reference=Solve(victimAtZero,zero[victim]);
            const auto received=transport(f);
            Roots authored{},shown{};
            for(unsigned i=0;i<2;++i){
                const auto channelQuery=[&](float p,Pose& sample){
                    const Pose delta=i?Root(-.52f*p,.09f*p,.34f*p,-103.f*p):Root(.73f*p,-.04f*p,.82f*p,139.f*p);
                    sample=Compose(zero[i],Compose(delta,delta));
                    return true;
                };
                ClipRoot placement;
                Check(placement.World(received.move.reference,1.f,channelQuery,authored[i]),"r207 late phase yaw unwrapping");
            }
            const auto entrance=Begin(local,authored,victim,false);
            Playback playback;playback.StageSeen(received);playback.writer=Writer::Authored;playback.entrance=entrance;
            for(unsigned i=0;i<2;++i){
                Check(entrance.Draw(i,authored[i],0)==local[i],"r207 archive start weight zero");
                shown[i]=entrance.Draw(i,authored[i],entrance.seconds);
            }
            shown[1]=playback.Runner(received,&authored,entrance.seconds).value();
            out<<key<<" authored "<<entrance.seconds<<' '<<VectorError(shown,target)<<' '
               <<Degrees(Yaw(shown[0])-Yaw(target[0]))<<' '<<Degrees(Yaw(shown[1])-Yaw(target[1]))<<'\n';
        }
        ++rows;
    }
    Check(in.eof()&&rows>0,"r207 complete archive input");
    return 0;
}
}
