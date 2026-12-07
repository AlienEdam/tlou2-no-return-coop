#pragma once
#include "../src/knife_chain_placement.hpp"
#include "stalker_chest.hpp"

namespace stalker_motion_chain_tests {
namespace pd=standalone::player_dodge;
namespace by=standalone::bystander;
namespace motion=standalone::enemy_roots;
using pd::Id;

// Episode 149 opened as a witnessed player windup, before either native clip was registered.
inline void Opening(bool host){
    r244_tests::Recording row{};
    row.run=2;row.encounter=1;row.spawner=5454861603677196160ULL;row.occurrence=1;
    row.host=14514634894673008242ULL;row.guest=row.host-1;
    row.arrival=421568515;row.decisionTick=row.arrival+219;row.episode=row.wire=149;
    row.partner={2390881404679526655ULL,92109,0x2000,0x1e80};
    row.infected={host?row.host:row.guest,98977,0x3000,0x3000};
    row.physical={5008278420455340480ULL,80258,0x4000,0x4000};
    r244_tests::Case f(row);
    auto prior=f.play.pair;
    if(!host){
        f.request.link.host=false;
        f.fresh.enemy.id=prior.enemy.id=row.guest;f.fresh.peer=prior.peer=row.host;
        f.roster.key=f.fresh.enemy;f.roster.peerId=row.host;f.mapped.id=row.guest;
    }
    pd::Move open{};open.serial=open.episode=row.wire;open.spawner=row.spawner;open.ordinal=1;
    open.hostId=row.host;open.guestId=row.guest;open.name=nr_runner::Sid("fist-light-attack-left-1");open.witnessedPair=true;
    f.play={};f.received={};f.request.pair=prior;f.request.move=open;f.request.nativePlayerAttack=false;
    f.pending={open,row.arrival};
    Check(f.Prepare()&&!f.lookups&&f.pending.binding.pair==prior,"opening receipt captures the partner before relocation");
    f.request.pair=f.fresh;
    f.time=row.arrival+501;
    Check(!f.Prepare()&&f.received.pair==prior,"late resolution cannot replace the opening's bound partner");
    f.time=row.decisionTick;f.pending.nativeStartIssued=true;
    Check(!f.Prepare()&&f.pending.binding.pair==prior,"a submitted selector cannot be issued on a relocated copy");
    f.pending.nativeStartIssued=false;++f.request.pair.attacker.handle.generation;
    Check(!f.Prepare()&&f.received.pair==prior,"a new partner generation cannot inherit the opening");
    f.request.pair=f.fresh;
    Check(f.Prepare()&&f.received.pair==f.fresh&&f.pending.binding.pair==f.fresh&&
          f.pending.arrival==row.arrival&&!f.play.lastSignedPlayback,"the original receipt rebinds without declaring a played move");
    unsigned calls{};const pd::Action exact{0x12340,open.name,{},7};
    const auto sample=[&](const pd::Action& returned){
        pd::StageSample s{};s.reads={row.physical.id,row.partner.id,row.infected.id,{0,0,0,true},{0,0,0,true},{0,0,0,true}};
        standalone::signed_stage::Proof proof{};proof.stable=true;proof.playing=returned.instance!=0;
        if(returned.instance)s.playing=s.player=exact;
        s.decision=standalone::signed_stage::Decide(s.reads,proof);return s;
    };
    const auto result=pd::PlaySignedStage(f.play,f.pending,f.request,sample,[&](pd::Action){
        ++calls;f.request.acceptedAt=f.time;return pd::vr::Submission{exact,false};
    },[&]{return f.time;},[](const pd::StageSample&){});
    Check(result==pd::Result::Started&&calls==1&&f.play.lastSignedPlayback==149&&!f.Prepare(),
          "one read-back native opening and a duplicate cannot start again");

    // A received, unplayed opening may still supply the predecessor. The normal native
    // decision after preparation continues to protect a physical fight.
    pd::Move hit=open;hit.serial=150;hit.name=nr_runner::Sid("fist-light-attack-left-1-hit-inf");hit.phase={open.name,open.name,1};
    hit.performers=pd::melee::NativePair{{hit.name,12010359890029254798ULL,17,0},{hit.name,14283141772959711420ULL,17,1}};
    f.request.nativePlayerAttack=true;f.request.move=hit;f.pending={hit,row.arrival+328};f.time=f.pending.arrival;
    f.received={f.scope,open,prior,row.arrival};f.play={};
    Check(f.Prepare()&&f.pending.trace.receivedPredecessorSerial==149&&f.received.pair==f.fresh&&!f.play.lastSignedPlayback,
          "a proven player-to-infected successor retains received order after the unplayed opening");
    const auto occupied=[&](const pd::Action& returned){
        auto s=sample(returned);s.reads.enemy=s.reads.local={91,row.infected.id,row.physical.id,true};
        standalone::signed_stage::Proof proof{};proof.stable=true;s.decision=standalone::signed_stage::Decide(s.reads,proof);return s;
    };
    const auto refused=pd::PlaySignedStage(f.play,f.pending,f.request,occupied,[&](pd::Action){++calls;return pd::vr::Submission{};},
                                         [&]{return f.time;},[](const pd::StageSample&){});
    Check(refused==pd::Result::Occupied&&calls==1&&!f.play.lastSignedPlayback,"a physical defender retains the stalker");
}
inline by::Pose Pose(float x=0.f){return {{x,0,0,1},{0,0,0,1}};}
inline void ChainTransport(){
    namespace melee=standalone::r97_melee;
    nr_enemy::Link host{11,22,3,4,1000,true,true,true},guest=host;guest.host=false;
    melee::Messages hostStream{melee::Stream::PlayerDodges},guestStream{melee::Stream::PlayerDodges};
    nr_enemy::Signer auth{ej::Digest{}};
    auto sign=[&](by::Bytes data){return auth.Mac(data);};
    auto verify=[&](by::Bytes data,by::Bytes tag){const auto mac=sign(data);return std::equal(mac.begin(),mac.end(),tag.begin(),tag.end());};
    using Packets=std::vector<std::vector<std::uint8_t>>;
    Packets hostOffers,guestOffers;
    const auto capture=[](Packets& saved){return [&saved](by::Bytes data){saved.emplace_back(data.begin(),data.end());return true;};};
    auto fromHost=capture(hostOffers),fromGuest=capture(guestOffers);
    hostStream.Send<melee::PlayerCatalogue::IncludeTerminalRoles>(host,1,1000,sign,fromHost,true);
    guestStream.Send<melee::PlayerCatalogue::IncludeTerminalRoles>(guest,1,1000,sign,fromGuest,true);
    for(const auto& row:hostOffers)if(row[6]!=0xa9)guestStream.Receive(row,guest,1,1000,verify);
    for(const auto& row:guestOffers)if(row[6]!=0xa9)hostStream.Receive(row,host,1,1000,verify);
    Check(!hostStream.SupportsChainPlacement(1)&&!guestStream.SupportsChainPlacement(1),"a peer with only terminal-role support keeps its existing route");
    for(const auto& row:hostOffers)if(row[6]==0xa9)guestStream.Receive(row,guest,1,1000,verify);
    for(const auto& row:guestOffers)if(row[6]==0xa9)hostStream.Receive(row,host,1,1000,verify);
    Check(hostStream.SupportsChainPlacement(1)&&guestStream.SupportsChainPlacement(1)&&!guestStream.SupportsChainPlacement(2),
          "both authenticated peers also require the chain feature in this scope");
    melee::Move move{};move.serial=150;move.episode=149;move.spawner=5454861603677196160ULL;move.ordinal=1;
    move.hostId=66;move.guestId=77;move.witnessedPair=true;
    const auto opening=nr_runner::Sid("fist-light-attack-left-1");move.name=nr_runner::Sid("fist-light-attack-left-1-hit-inf");
    move.phase={opening,opening,1};
    const melee::NativePair roles{{move.name,12010359890029254798ULL,17,0},{move.name,14283141772959711420ULL,18,1}};
    by::Frame frame{};frame.sequence=772;auto& stage=frame.move;
    stage.target=by::SignedTarget(move);stage.action=stage.stage=770;stage.move=move.name;stage.enemyMove=roles.infected.move;
    stage.solved=true;stage.victim=1;stage.seconds={1.f,1.f};stage.clips={roles.player.clip,roles.infected.clip};
    stage.ticket.allocation=770;stage.ticket.playerWire=150;stage.ticket.generation={17,18};stage.reference=frame.infected=Pose();
    frame.terminalRoles=by::MeasuredTerminal{{Pose(),Pose(.5f)},{.3f,.4f},772,99};
    for(bool ownerHost:{false,true}){
        if(ownerHost)move.performers.reset();else move.performers=roles;
        by::Channel ownerWire(ownerHost),observerWire(ownerHost);
        auto& ownerLink=ownerHost?host:guest;auto& observerLink=ownerHost?guest:host;
        ownerWire.Publish(1,1000,frame,true);
        bool accepted=false;
        ownerWire.SendFrames(ownerLink,1,1000,sign,[&](by::Bytes bytes){
            accepted=observerWire.Receive(bytes,observerLink,1,1000,verify,true,true,true,true);
        },true,true,true,true);
        const auto received=observerWire.Pop(1);
        Check(accepted&&received&&by::ValidTerminalMeasurement(received->frame)&&
              by::ChainTicket(move,received->frame.move,observerLink.host),"each initiating seat joins its signed move to the same measured role packet");
    }
    Check(!by::ChainTicket(move,stage,true),"the guest-origin native ticket requires both signed performer generations");
    move.performers=roles;++stage.ticket.generation[1];
    Check(!by::ChainTicket(move,stage,true),"a different owner victim allocation cannot reuse the ticket");
}
inline void Controls(){
    using Decision=by::ChainEntry::Decision;
    const by::Roots shown{Pose(),Pose(2.f)};by::MeasuredTerminal owner{{Pose(),Pose(.5f)},{.3f,.4f},17,22};
    by::ChainEntry entry{};
    Check(entry.Select(3,8,owner,shown,.4f,1.f)==Decision::Place,"matched native phase and attacking rig authorize the infected only");
    Check(entry.Select(3,8,owner,shown,.5f,1.f)==Decision::Wait&&entry.Select(3,8,owner,{Pose(1.f),Pose()},.4f,1.f)==Decision::Wait,
          "a different phase or displaced attacker cannot authorize correction");
    entry.Handled(3,8);
    Check(entry.Select(3,8,owner,shown,.4f,1.f)==Decision::Wait&&entry.Select(3,7,owner,shown,.4f,1.f)==Decision::Wait&&
          entry.Select(4,1,owner,owner.world,.4f,1.f)==Decision::Aligned,"duplicate, old and new encounter and already aligned controls");
    standalone::enemies::ReleasedSlot released;
    released.motion.frame=19;released.BeginDeath();
    Check(released.death&&released.armed&&!released.motion.frame,"stock death re-arms a previously consumed navigation return");
    released.armed=false;released.motion.frame=22;released.BeginDeath();
    Check(!released.armed&&released.motion.frame==22,"later terminal samples keep the same death transition");
    motion::OrdinaryDisplay display;
    motion::Pose from{{9,0,0,1},{0,0,0,1}},to{{1,0,0,1},{0,0,0,1}};
    display.Place(to,to,101,1000,false);
    const auto limited=display.Place(from,to,101,1001,false,true);
    Check(motion::Distance(limited,from)<=.65f&&motion::Distance(limited,to)>7.f&&
          motion::Distance(display.Place(limited,to,101,1010,false,true),limited)<.0001f,"the measured frame gets at most one clock advance");
    Check(motion::Distance(display.Place(from,to,102,1016,true,true),to)<.0001f&&
          motion::Distance(display.Place(from,to,102,1016,false,true),to)<.0001f,
          "a verified host spatial reposition retains the whole landing frame");
    using namespace standalone::ordinary_transition;
    auto drawJournal=std::make_unique<Journal>();standalone::r97_commands::Actor a{};
    a.key={11,5,0};a.actor=101;a.id=123;a.peerId=124;a.nativeHandle=90;a.generation=13;a.room={1,2,3,4,5};a.ordinaryTwin=true;
    drawJournal->Publish(std::span(&a,1),11,{},"fixture");
    standalone::enemy_animation::Map map{};map.actor=a.actor;map.id=a.id;map.scope=11;map.generation=13;map.spawner=5;
    const XYZ prior{4,0,0},next{4.5f,0,0};
    drawJournal->Post(11,101,123,13,70,prior,prior);
    drawJournal->Recovery(map,70,111,1,70,110,1,{},"rig at ordinary frame write");
    drawJournal->PosePass(11,101,123,13,71,0,next);drawJournal->Post(11,101,123,13,71,next,next);
    const auto result=drawJournal->RecoveriesJson();
    Check(result.find("\"nextDrawFrame\":71,\"nextDrawStepM\":0.5")!=std::string::npos&&
          result.find("\"nextDrawWriter\":\"unresolved between jobs\"")!=std::string::npos,"draw N+1 measures the step without naming an unobserved setter");
}
inline by::Pose ReadPose(std::istream& in){
    auto pose=Pose();for(unsigned k=0;k<3;++k)in>>pose.position[k];for(auto& q:pose.rotation)in>>q;return pose;
}
inline void Replay(const std::filesystem::path& archive){
    std::ifstream knife(archive/"knife.tsv");unsigned wire{},mode{},entries{},beforePass{},afterPass{},available{};
    float phase{};
    while(knife>>wire>>mode>>phase){
        by::Roots shown{ReadPose(knife),ReadPose(knife)},reference{ReadPose(knife),ReadPose(knife)},source{ReadPose(knife),ReadPose(knife)};
        Check(bool(knife),"complete matched archived body window");
        by::MeasuredTerminal owner{source,{phase,phase},wire,1};by::ChainEntry entry{};
        const auto decision=mode==1?entry.Select(1,wire,owner,shown,phase,1.f):by::ChainEntry::Decision::Wait;
        const auto candidate=decision==by::ChainEntry::Decision::Place?source[1]:shown[1];
        float before{},turn{},after{},afterTurn{},playerM{},playerDeg{};
        standalone::paired_body::Difference(shown[0],reference[0],playerM,playerDeg);
        standalone::paired_body::Difference(shown[1],reference[1],before,turn);
        standalone::paired_body::Difference(candidate,reference[1],after,afterTurn);
        beforePass+=(before<=.3f&&turn<=15.f)+(playerM<=.3f&&playerDeg<=15.f);
        afterPass+=(mode!=2&&after<=.3f&&afterTurn<=15.f)+(playerM<=.3f&&playerDeg<=15.f);
        available+=1+(mode!=2);++entries;
        std::cout<<"STALKER_CHAIN "<<wire<<' '<<mode<<' '<<playerM<<' '<<playerDeg<<' '<<before<<' '<<turn<<' '<<after<<' '<<afterTurn<<'\n';
    }
    Check(knife.eof()&&entries==18&&beforePass==26&&available==35&&afterPass==35,"identical archived windows, independent owner draw and missing source");
    std::ifstream motionFile(archive/"motion.tsv");std::string version,kind;Id frame{};float observed{};
    unsigned rows{};
    while(motionFile>>version>>frame>>kind>>observed){
        auto origin=Pose(),target=Pose();for(unsigned k=0;k<3;++k)motionFile>>origin.position[k];for(unsigned k=0;k<3;++k)motionFile>>target.position[k];
        Check(bool(motionFile),"complete archived navigation transition");++rows;
        if(kind=="diagnosis"){std::cout<<"STALKER_MOTION "<<version<<' '<<frame<<' '<<observed<<" unresolved\n";continue;}
        auto output=target;
        if(kind=="release"||kind=="death"){
            standalone::ordinary_locator::ReleasedMotion release{};
            Check(release.Place(origin,target,frame,1000,output),"stock return starts from the measured rig");
        }else{
            motion::OrdinaryDisplay display;
            const motion::Pose goal{target.position,target.rotation},start{origin.position,origin.rotation};
            if(kind=="setter")display.Place(goal,goal,frame,1000,false);
            const auto selected=display.Place(start,goal,frame,1000,false,kind=="setter");
            output={selected.position,selected.rotation};
        }
        const auto step=standalone::ordinary_locator::Metres(origin,output);Check(step<=1.f,"unsigned placement stays within a metre of the last draw");
        std::cout<<"STALKER_MOTION "<<version<<' '<<frame<<' '<<observed<<' '<<step<<'\n';
    }
    Check(motionFile.eof()&&rows==7,"seven distinct archived motion transitions");
}
inline void Run(){
    Opening(false);Opening(true);
    std::puts("PASS r289 signed opening and chain rebind on both seats with original deadline and one native start");
    ChainTransport();
    std::puts("PASS r289 negotiated chain role packets join signed player stages from both seats");
    Controls();
    wchar_t path[MAX_PATH]{};
    if(GetEnvironmentVariableW(L"NR_STALKER_REPLAY",path,MAX_PATH)){
        Replay(path);
        std::puts("PASS r289 archived episode 149 entry geometry and seven stalker motion transitions");
    }
    std::puts("PASS r289 measured stalker frame origin, navigation and death hand-back, verified chain victim and next draw");
}
}
