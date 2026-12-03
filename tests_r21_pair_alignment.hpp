#pragma once
#include <limits>
#include "src/r21_pair_alignment.hpp"
#include "src/r97_command_wire.hpp"
#include "src/world-sync/native-enemy-candidate-v15/wire.hpp"
#include "src/r97_players.hpp"
#include "method6/src/online-multiplayer/world-sync/native-enemy-candidate-v15/anim_replay_core.hpp"
#include "tests_enemies.hpp"

namespace r21_alignment_fixture {
namespace align=standalone::pair_alignment;
namespace cmd=standalone::r97_commands;
namespace wire=standalone::command_wire;
using Pose=standalone::r97_roots::Pose;

inline float Distance(const Pose& a,const Pose& b){
    return std::hypot(a.position[0]-b.position[0],a.position[1]-b.position[1],a.position[2]-b.position[2]);
}
inline float Turn(const Pose& a,const Pose& b){
    double dot{},x{},y{};
    for(unsigned n=0;n<4;++n){const double p=a.rotation[n],q=b.rotation[n];dot+=p*q;x+=p*p;y+=q*q;}
    return static_cast<float>(114.591559*std::acos((std::min)(1.,std::fabs(dot)/std::sqrt(x*y))));
}
inline void ArchivedFrame(std::uint64_t move,std::uint64_t episode,std::uint32_t sourceUs,const Pose& measured,
                          const Pose& priorHost,float minTranslation,float minTurn){
    Check(Distance(measured,priorHost)>minTranslation&&Turn(measured,priorHost)>minTurn,
          "r20 fixture retains its measured cross-screen formation error");
    const cmd::Phase phase{{71,82,2,episode},move,41,51,0x2100,7,true,{91,0x3100,10}};
    const Pose guestPlayer{{15.5f,1,-23,1},{0,.70710678f,0,.70710678f}};
    const Pose displayed{{32,-1,5,1},{0,-.5f,0,.8660254f}};
    Pose guestVictim{},relative{};
    Check(align::Compose(guestPlayer,measured,guestVictim)&&align::Relative(guestPlayer,guestVictim,relative),
          "P2 measures the two current roots in player-local coordinates");

    cmd::Record packet{};
    packet.spawner=phase.key.spawner;packet.ordinal=phase.key.occurrence;packet.sequence=4;
    packet.captureUs=sourceUs-2000;packet.episode=episode;packet.name=move;packet.hostId=phase.hostId;packet.guestId=phase.guestId;
    packet.rootUs=sourceUs;packet.root=relative;packet.playerRelative=true;packet.payload={0x31,0x94,0x74};
    nr_enemy::Link host{11,12,3,4,2000,true,true,true};auto guest=host;guest.host=false;
    encounter_join::Digest key{};key[5]=53;nr_enemy::Signer signer(key);
    auto sign=[&](auto bytes){return signer.Mac(bytes);};
    auto verify=[&](auto bytes,auto tag){const auto wanted=sign(bytes);return std::equal(wanted.begin(),wanted.end(),tag.begin(),tag.end());};
    std::vector<std::uint8_t> datagram;
    auto send=[&](auto bytes){datagram.assign(bytes.begin(),bytes.end());return true;};
    Check(!wire::Emit(packet,host,sign,send)&&wire::Emit(packet,guest,sign,send)&&wire::RelativeVictim(datagram)&&
          datagram.size()==wire::VictimHeader+packet.payload.size()+wire::MacBytes,
          "the full-precision relative frame uses the original victim packet budget and sender role");
    align::Samples samples;unsigned accepted{};
    auto store=[&](const cmd::Record& r){
        if(!cmd::SameWindow(r,phase)||!r.playerRelative)return false;
        samples.Push(r.rootUs,r.root);++accepted;return true;
    };
    const auto signedFrame=datagram;
    auto oldRoom=host;++oldRoom.encounter;
    datagram[92]^=1;
    Check(wire::Read(datagram,host,2001,verify,store)&&wire::Read(signedFrame,guest,2001,verify,store)&&
          wire::Read(signedFrame,oldRoom,2001,verify,store)&&!accepted,"a modified formation, reflected sender or retired room cannot supply either root");
    auto wrong=packet;++wrong.guestId;
    Check(wire::Emit(wrong,guest,sign,send)&&wire::Read(datagram,host,2001,verify,store)&&!accepted,
          "the authenticator alone cannot substitute another victim in the signed action");
    datagram=signedFrame;datagram[3]='V';
    const auto length=datagram.size()-wire::MacBytes;
    const auto mac=sign(std::span<const std::uint8_t>(datagram).first(length));std::copy(mac.begin(),mac.end(),datagram.begin()+length);
    Check(wire::Read(datagram,host,2001,verify,store)&&!accepted,"even a correctly signed old absolute frame cannot enter a relative episode");
    Check(wire::Read(signedFrame,host,2001,verify,store)&&accepted==1,"the current P2 root frame is authenticated and admitted");

    standalone::pair_clock::Presented proof{phase,74};
    cmd::PairDraw result{};
    Check(!align::AtPlayer(proof,phase,samples,2001,result)&&!proof.Record(74,phase.player.actor,11,sourceUs,2002,&displayed),
          "the victim waits for the displayed P2 actor and its exact native generation");
    Check(proof.Record(74,phase.player.actor,10,sourceUs,2002,&displayed)&&align::AtPlayer(proof,phase,samples,2002,result)&&
          result.sourceUs==sourceUs&&align::SamePlayerPose(result.player,displayed),
          "the host places the victim against the actual read-back remote P2 root at the same source timestamp");
    Pose hostRelative{};
    Check(align::Relative(displayed,result.victim,hostRelative)&&Distance(hostRelative,measured)<.0001f&&Turn(hostRelative,measured)<.05f,
          "the guest and host local formation and orientation agree after a different world translation and heading");
    auto liveMoved=displayed;liveMoved.position[0]+=.01f;
    auto nextPhase=phase;++nextPhase.key.episode;
    auto replaced=phase;++replaced.player.generation;
    Check(!align::SamePlayerPose(result.player,liveMoved)&&!align::AtPlayer(proof,replaced,samples,2002,result)&&
          !align::AtPlayer(proof,nextPhase,samples,2002,result)&&!align::AtPlayer(proof,phase,samples,2103,result),
          "movement since readback, a replaced partner, another episode and an expired draw invalidate the old anchor");
    const standalone::r97_roots::Draw drawn{phase.actor,15,9,std::int64_t{sourceUs}+(1LL<<32),1,false};
    auto stale=drawn;stale.time-=40001;auto gap=drawn;gap.gap=true;
    Check(align::CurrentDraw(drawn,phase,sourceUs)&&!align::CurrentDraw(stale,phase,sourceUs)&&!align::CurrentDraw(gap,phase,sourceUs),
          "an old or extrapolated victim clip cannot be paired with the newly displayed player");
    samples.Clear();
    Check(!align::AtPlayer(proof,phase,samples,2002,result),"a released episode cannot reuse its last root sample");
    proof={nextPhase,75};
    Check(!proof.Record(74,phase.player.actor,10,sourceUs,2003,&displayed)&&proof.Record(75,phase.player.actor,10,sourceUs,2003,&displayed)&&
          !align::AtPlayer(proof,nextPhase,samples,2003,result),"a later episode needs its own presentation ticket and measured formation");
    samples.Push(sourceUs,measured);
    Check(align::AtPlayer(proof,nextPhase,samples,2003,result),"the next certified move can immediately display its own measured first frame");
    wrong=packet;wrong.playerRelative=false;
    Check(!wire::Emit(wrong,guest,sign,send),"a named meatshield transition must provide both source roots");
    wrong=packet;wrong.captureUs=sourceUs-40001;
    Check(!wire::Emit(wrong,guest,sign,send),"a formation too far from the captured victim list is refused");
    wrong=packet;wrong.root.position[0]=8.f;wrong.root.position[2]=8.f;
    Check(!wire::Emit(wrong,guest,sign,send),"an out-of-range relative position does not reach the renderer");
    for(const float lane:std::array{0.f,2.f,std::numeric_limits<float>::quiet_NaN()}){
        wrong=packet;wrong.root.position[3]=lane;
        Check(!wire::Emit(wrong,guest,sign,send),"a relative wire pose with a noncanonical W is refused by the sender");
        datagram=signedFrame;wire::Put(std::span(datagram),104,lane);
        const auto signedBad=sign(std::span<const std::uint8_t>(datagram).first(length));
        std::copy(signedBad.begin(),signedBad.end(),datagram.begin()+length);
        Check(wire::Read(datagram,host,2002,verify,store)&&accepted==1,"the receiver refuses noncanonical W even with a genuine MAC");
    }
    wrong=packet;wrong.name=44;wrong.playerRelative=false;wrong.root=guestVictim;
    Check(wire::Emit(wrong,guest,sign,send)&&wire::Victim(datagram)&&!wire::RelativeVictim(datagram),
          "other paired and ordinary reverse reactions keep their original absolute victim frame");
    wrong.episode=0;wrong.name=0;wrong.rootUs=0;
    Check(wire::Emit(wrong,host,sign,send)&&!wire::Victim(datagram)&&datagram.size()==wire::Header+wrong.payload.size()+wire::MacBytes,
          "ordinary P1 traffic resumes immediately with its original packet");
}
inline void ApplicationWindow(){
    enemy_fixture::InfectedActor npc(false);
    const cmd::Actor host{{1,97021,2},npc.Address(npc.body),111,54,npc.generation,false,false,987};
    std::array<std::uint8_t,8> partner{};
    cmd::Participant player{653,reinterpret_cast<std::uintptr_t>(partner.data()),10};
    cmd::Phase phase{{host.key.scope,host.key.spawner,2,103},align::KneeGrabLeft,host.id,host.peerId,host.actor,host.generation,true,player};
    auto bind=[&](const cmd::Phase& current){
        const auto now=GetTickCount64();
        cmd::SetActors(std::span(&host,1),true,host.key.scope,now,player);
        cmd::Refresh(host.key.scope,now,current);
    };
    bind({});
    const auto stamp=standalone::r97_players::Micros();
    cmd::Record packet{};
    packet.episode=phase.key.episode;packet.name=phase.name;packet.hostId=phase.hostId;packet.guestId=phase.guestId;
    packet.spawner=host.key.spawner;packet.ordinal=host.key.occurrence;packet.sequence=1;
    packet.rootUs=packet.captureUs=static_cast<std::uint32_t>(stamp);packet.root.position[0]=1.25f;packet.playerRelative=true;
    const std::array<std::uint32_t,10> graph{nr_census::MakeCmd(nr_census::OpHeader,2),1,nr_census::MakeCmd(nr_census::OpClip,6),
        42,99,0,0,0,nr_census::MakeCmd(nr_census::OpTerm,2),0};
    nr_replay::Table table{};
    Check(nr_replay::BuildTable(graph.data(),10,table)&&nr_replay::Encode(graph.data(),10,table,true,packet.payload),"the replay fixture encodes a valid original clip");
    Check(cmd::ReceiveAuthenticated(host.key.scope,packet,{},GetTickCount64())==cmd::Arrival::Buffered&&!cmd::PlayerWatch(player.actor),
          "an early real victim command stays hidden until the independently signed episode");
    bind(phase);
    const auto ticket=cmd::PlayerWatch(player.actor);
    const standalone::r97_roots::Draw draw{host.actor,15,9,static_cast<std::int64_t>(packet.rootUs)+(1LL<<32),1,false};
    namespace roots=standalone::r97_roots;
    roots::Clock clock{};roots::Display world{};std::int64_t unwrapped{};
    Check(roots::Timing(phase.key,clock)&&roots::Unwrap(phase.key,packet.rootUs,unwrapped)&&unwrapped==draw.time,
          "an admitted relative action exposes its real source clock through Timing and Unwrap");
    const auto playback=static_cast<std::uint64_t>(unwrapped-clock.offset);
    world.pose.position[0]=32.f;
    Check(!roots::Sample(phase.key,playback,world)&&!roots::AtDraw(phase.key,draw,GetTickCount64(),world)&&world.pose.position[0]==32.f&&
          !roots::Push(phase.key,2,packet.rootUs,packet.root,GetTickCount64(),stamp),
          "neither world reader exposes a relative frame, and a world write cannot change the active timeline type");
    Pose absolute{};absolute.position[0]=53.f;
    Check(roots::Push(host.key,1,packet.rootUs,absolute,GetTickCount64(),stamp)&&roots::Timing(host.key,clock)&&
          roots::Unwrap(host.key,packet.rootUs,unwrapped)&&roots::Sample(host.key,static_cast<std::uint64_t>(unwrapped-clock.offset),world)&&
          world.pose.position==absolute.position&&roots::AtDraw(host.key,draw,GetTickCount64(),world)&&world.pose.position==absolute.position&&
          !roots::PushClock(host.key,2,packet.rootUs,GetTickCount64(),stamp),
          "the ordinary world stream for the same victim can still be sampled and drawn while the action uses a clock-only stream");
    cmd::PairDraw out{};Pose playerRoot{};playerRoot.position[0]=15.f;
    Check(ticket&&!cmd::AlignedVictim(phase,draw,GetTickCount64(),out),"admitting the signed move still waits for the drawn player");
    cmd::PresentedPlayerRoot(ticket,player.actor,player.generation,stamp,GetTickCount64(),playerRoot);
    Check(cmd::AlignedVictim(phase,draw,GetTickCount64(),out)&&std::fabs(out.victim.position[0]-16.25f)<.001f,
          "the production receiver releases the buffered clip's measured formation to its matching player draw");
    ++player.generation;auto changed=phase;changed.player=player;bind(changed);
    Check(!cmd::AlignedVictim(phase,draw,GetTickCount64(),out)&&
          cmd::ReceiveAuthenticated(host.key.scope,packet,changed,GetTickCount64())==cmd::Arrival::Refused,
          "a replaced player generation discards the admitted relative history and permanently closes the old episode");
    bind({});++changed.key.episode;changed.name=align::PistolWhip;bind(changed);
    packet.episode=changed.key.episode;packet.name=changed.name;++packet.sequence;
    Check(cmd::ReceiveAuthenticated(host.key.scope,packet,changed,GetTickCount64())==cmd::Arrival::Stored,
          "a separately signed next move can start with a fresh certified player");
    const auto nextTicket=cmd::PlayerWatch(player.actor);
    cmd::PresentedPlayerRoot(ticket,player.actor,player.generation,stamp,GetTickCount64(),playerRoot);
    Check(!cmd::AlignedVictim(changed,draw,GetTickCount64(),out),"an old render-job ticket cannot publish into the new move");
    cmd::PresentedPlayerRoot(nextTicket,player.actor,player.generation,stamp,GetTickCount64(),playerRoot);
    Check(cmd::AlignedVictim(changed,draw,GetTickCount64(),out),"the next move pairs only its own signed participant and draw");
    bind({});
    Check(!cmd::AlignedVictim(changed,draw,GetTickCount64(),out)&&!cmd::Store(host.key.scope,packet,changed),
          "release withdraws both the presentation and the ability to replay a late frame");
    auto ordinaryPair=changed.key;++ordinaryPair.episode;
    Check(roots::Push(ordinaryPair,1,packet.rootUs,absolute,GetTickCount64(),stamp)&&
          !roots::PushClock(ordinaryPair,2,packet.rootUs,GetTickCount64(),stamp)&&
          roots::AtDraw(ordinaryPair,draw,GetTickCount64(),world)&&world.pose.position==absolute.position,
          "a later absolute paired action recovers the victim slot without inheriting clock-only state");
    roots::Retire(ordinaryPair);
    cmd::SetActors({},false,host.key.scope,GetTickCount64());cmd::Refresh(host.key.scope,GetTickCount64());
}
}
inline void R21PairAlignmentUnits(){
    namespace f=r21_alignment_fixture;
    for(const float lane:std::array{1.f,2.f,std::numeric_limits<float>::quiet_NaN()}){
        const auto player=f::align::FromNative({10.f,2.f,7.f,lane},{0,0,0,1});
        const auto victim=f::align::FromNative({11.f,2.f,7.f,lane},{0,0,0,1});
        f::Pose relative{},shown{};
        Check(player.position[3]==1.f&&victim.position[3]==1.f&&f::align::Relative(player,victim,relative)&&
              relative.position[0]==1.f&&f::align::Valid(relative)&&f::align::Compose(player,relative,shown)&&
              f::align::SamePlayerPose(shown,victim),"both native root reads normalize the unused W while keeping XYZ and rotation");
    }
    // r20 Gas Station T15. Each pair is the measured guest formation and the corresponding prior host formation.
    f::ArchivedFrame(f::align::KneeGrabLeft,103,1460565642,
        {{-4.290889f,.415051f,-2.991491f,1},{0,-.9221452f,0,-.3868441f}},
        {{-1.444231f,.326845f,-.530212f,1},{0,-.9406756f,0,-.3393078f}},3.76f,5.8f);
    f::ArchivedFrame(f::align::KneeGrabLeft,103,1460809126,
        {{-.0258005f,.0000014f,.5225559f,1},{0,-.6888813f,0,-.7248743f}},
        {{-.9422415f,.0000014f,-.3214140f,1},{0,-.6925924f,0,-.7213293f}},1.24f,.5f);
    f::ArchivedFrame(f::align::PistolWhip,117,1464544219,
        {{-.0326223f,0,.6129679f,1},{0,.2014959f,0,.9794894f}},
        {{1.4867210f,0,.5946734f,1},{0,.7946765f,0,.6070332f}},1.51f,81.9f);

    f::align::Samples samples;f::Pose a{},b{},out{};b.position[0]=4.f;b.rotation={0,0,0,-1};
    samples.Push(0xfffff000u,a);samples.Push(0x1000u,b);
    Check(samples.At(0,out)&&std::fabs(out.position[0]-2.f)<.001f&&std::fabs(out.rotation[3])>.999f,
          "position and short-arc rotation interpolate between actual measured frames across a 32-bit clock wrap");
    samples.Push(0x1001u+100000u,a);
    Check(!samples.At(0x1001u,out)&&!samples.At(0xffffe000u,out)&&!samples.At(0x1002u+100000u,out),
          "the victim never extrapolates before entry, after release, or across a missing run of samples");
    constexpr std::int64_t wrap=1LL<<32;
    standalone::r97_roots::Clock clock{wrap-4096,wrap+4096,wrap-100000};
    Check(f::align::SelectClock(clock,3*wrap,100000)&&clock.first==wrap&&clock.last==wrap&&clock.offset==wrap-100000,
          "the victim command clock and remote player select exactly the same source frame across different unwrapped epochs");
    f::ApplicationWindow();
}
