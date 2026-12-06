#pragma once
#include "../src/player_dodge_native.hpp"
#include <fstream>
#include <iostream>

namespace one_start_rule_tests {
namespace pd=standalone::player_dodge;
namespace rule=standalone::signed_stage;
using rule::Branch;
using rule::Id;
using rule::Reading;
using rule::FightReadings;
using rule::Proof;

inline void Rules(){
    constexpr Reading idle{0,0,0,true};
    const Proof clear{true},playing{true,true,false,true,true},previous{true,false,true,true,true};
    FightReadings r{10,20,30,idle,idle,idle};
    Check(rule::Decide(r,clear).branch==Branch::C,"empty bound pair takes C");
    r.local={101,10,40,true};
    Check(rule::Decide(r,clear).branch==Branch::C,"P1 can fight a different infected");
    r.local={101,10,0,true};
    Check(rule::Decide(r,clear).branch==Branch::C,"an unrelated solo P1 move has no authority over this pair");
    r.copy={901,20,0,true};r.enemy={902,30,0,true};
    Check(rule::Decide(r,playing).actor==30&&rule::Decide(r,playing).branch==Branch::Wait,"unknown attacker-only tail wins over a move-name match");
    r.enemy=idle;
    Check(rule::Decide(r,clear).actor==20,"unsigned partner action waits");
    r.copy={901,40,20,true};
    Check(rule::Decide(r,previous).branch==Branch::Wait,"a separate attack on the copy cannot be interrupted by B");
    r.copy={901,30,20,true};
    Check(rule::Decide(r,playing).branch==Branch::Wait&&rule::Decide(r,previous).actor==20,
          "the partner defending against the signed target is a blocker even when the move name matches");
    r.copy={901,20,30,true};r.enemy=r.copy;
    Check(rule::Decide(r,playing).branch==Branch::A&&rule::Decide(r,previous).branch==Branch::B,"verified live signed pair or predecessor");
    r.enemy={903,30,10,true};
    auto d=rule::Decide(r,playing);
    Check(d.branch==Branch::Preserve&&d.action.move==903&&std::string_view(d.physicalRole)=="defender","live P1 defender takes priority");
    Check(rule::PhysicalProof(d,d,false,false).branch==Branch::Wait,"a selected physical target alone cannot preserve");
    Check(rule::PhysicalProof(d,d,false,true).branch==Branch::Preserve,"matching live authored physical role preserves");
    Check(rule::PhysicalProof({},d,true,false).branch==Branch::Preserve,"two linked native controllers prove a physical fight");
    r.enemy=idle;r.copy={904,10,20,true};
    Check(std::string_view(rule::Decide(r,clear).physicalRole)=="attacker","P1 can be the attacker on the partner");
    r.copy=idle;r.local={905,30,10,true};
    Check(rule::Decide(r,clear).branch==Branch::Preserve,"local action itself proves a P1 fight");
    r.local={};
    Check(rule::Decide(r,clear).branch==Branch::Wait,"unreadable local roles cannot authorize start");
    for(const char* why:{"dead","binding","scope","capability"})
        Check(rule::Decide(r,clear,why).reason==why&&rule::Decide(r,clear,why).branch==Branch::Preserve,"failed authority preserves");
}
struct Playback {
    static constexpr Reading idle{0,0,0,true};
    FightReadings reads{10,20,30,idle,idle,idle};
    Proof proof{true};pd::Action playing{},returned{777,0,{},8};
    pd::Mirror play{};pd::Waiting head{};pd::Replay request{};
    pd::ReceivedStage received{};
    Id now{100},advanceOnRead{};unsigned calls{},releases{};bool attach{true};
    Playback(){
        auto m=provisional_flinch_tests::Opening(0);m.episode=m.serial=28;m.witnessedPair=true;
        m.name=nr_runner::Sid("switchblade-light-attack-1");m.hostId=m.guestId=30;
        request.scope=5;request.move=m;request.pair.attacker.id=20;request.pair.defender.id=30;
        request.receivedAt=head.arrival=100;head.move=m;returned.name=m.name;
        Check(pd::PrepareSignedStage(play,head,request,received),"authenticated opening initialized");
    }
    pd::Result Pump(){
        return pd::PlaySignedStage(play,head,request,[&](const pd::Action& expected){
            pd::StageSample s{};s.reads=reads;s.rolesVerified=true;s.playing=playing;s.player=playing;
            s.decision=rule::Decide(reads,proof);
            if(expected.instance&&advanceOnRead)now=advanceOnRead;
            return s;
        },[&](pd::Action){
            ++calls;request.acceptedAt=now;
            if(attach){playing=returned;reads.copy={returned.name,20,30,true};proof={true,true,false,true,true};}
            return standalone::victim_roots::Submission{returned,false};
        },[&]{return now;},[&](const pd::StageSample&){++releases;});
    }
    void Next(){
        auto m=request.move;m.serial++;m.phase={pd::melee::RootName(m),m.name,m.phase.index+1};
        m.name=nr_runner::Sid("switchblade-light-attack-2");head={};head.arrival=request.receivedAt=now;
        head.move=request.move=m;returned.name=m.name;
        Check(pd::PrepareSignedStage(play,head,request,received),"later signed stage retains order after a refusal");
    }
};
inline void Timing(){
    Playback p;p.reads.enemy={311,30,10,true};p.reads.local=p.reads.enemy;
    Check(p.Pump()==pd::Result::Occupied&&!p.calls,"preserve the opening with P1 defending");
    p.Next();p.reads.local=Playback::idle;p.reads.enemy={912337,30,0,true};
    Check(p.Pump()==pd::Result::Wait&&!p.calls,"an unlisted native tail waits after the preserved opening");
    p.now=599;Check(p.Pump()==pd::Result::Wait&&!p.calls,"no constructor during the tail");
    p.now=600;p.reads.enemy=Playback::idle;
    Check(p.Pump()==pd::Result::FreshPhase&&p.calls==1&&p.head.trace.holds.front().released==600&&
          p.head.trace.holds.front().blocker.action.move==912337&&p.play.accepted==p.returned,"later case C confirmed at its original 500 ms");
    pd::Waiting duplicate{};
    Check(!pd::PrepareSignedStage(p.play,duplicate,p.request,p.received),"a duplicate confirmed stage cannot restart");
    auto interrupted=p.play;interrupted.closed=interrupted.bindingInterrupted=true;
    auto skipped=p.request.move;
    ++skipped.serial;skipped.phase={pd::melee::RootName(p.request.move),p.request.move.name,p.request.move.phase.index+1};
    skipped.name=nr_runner::Sid("switchblade-light-attack-3");
    auto resumed=p.request;resumed.move=skipped;++resumed.move.serial;
    resumed.move.phase.previous=skipped.name;++resumed.move.phase.index;resumed.move.name=p.request.move.name;
    auto rebound=interrupted;++rebound.pair.defender.id;
    pd::Waiting recovery{};
    Check(!pd::PrepareSignedStage(rebound,recovery,resumed,p.received,{resumed.scope,skipped,resumed.pair}),"a skipped wire stage cannot authorize a different native defender");
    Check(pd::PrepareSignedStage(interrupted,recovery,resumed,p.received,{resumed.scope,skipped,resumed.pair})&&
          interrupted.closed&&interrupted.last.serial==p.request.move.serial&&recovery.trace.receivedPredecessorSerial==skipped.serial,
          "an interrupted mirror recovers signed order while its native playback stays closed until readback");
    Playback late;late.reads.enemy={88,30,0,true};late.Pump();late.now=601;late.reads.enemy=Playback::idle;
    Check(late.Pump()==pd::Result::Refused&&!late.calls&&late.head.trace.last.branch==Branch::Expired,"release at 501 expires");
    Playback joins;joins.reads.copy={59,20,0,true};joins.Pump();
    joins.now=120;joins.Pump();
    Check(joins.head.trace.holds.size()==1&&!joins.head.trace.holds.front().released,
          "an unchanged native move and performer pair keeps its original wait open");
    joins.now=135;joins.reads.copy={59,20,10,true};
    Check(joins.Pump()==pd::Result::Occupied&&!joins.calls&&joins.head.trace.holds.front().released==135,
          "a new defender on the same move closes the old wait on observation and preserves P1");
    Playback missing;missing.attach=false;
    Check(missing.Pump()==pd::Result::Wait&&missing.calls==1,"stock return alone never counts as playback");
    missing.playing=missing.returned;++missing.playing.generation;missing.proof={true,true,false,true,true};
    Check(missing.Pump()==pd::Result::Wait&&missing.calls==1,"reused returned allocation never starts twice");
    missing.playing=missing.returned;missing.advanceOnRead=601;
    Check(missing.Pump()==pd::Result::Refused&&!missing.play.accepted.instance,"readback crossing the deadline cannot credit a start");
    Playback copy;copy.playing=copy.returned;copy.proof={true,true,false,true,true};
    Check(copy.Pump()==pd::Result::AlreadyPlaying&&!copy.calls,"case A adopts without a constructor");
    Playback pred;pred.proof={true,false,true,true,true};
    Check(pred.Pump()==pd::Result::Started&&pred.calls==1&&pred.head.submittedAs==Branch::B,"case B submits once and confirms");
    rule::History journal;auto m=p.request.move;auto link=p.request.link;
    journal.Put(link,m,100,110,p.head.trace,"waited","blocking actor");journal.Put(link,m,100,600,p.head.trace,"started","read back");
    auto j=journal.Json();
    Check(j.find("\"releaseTick\":600")!=std::string::npos&&j.find("\"startCase\":\"C\"")!=std::string::npos&&
          j.find("\"wireSerial\"")==j.rfind("\"wireSerial\""),"one stage row retains blocker, release and final case");
}
inline void NativeRoles(){
    using namespace provisional_flinch_tests;
    Fixture f;NativeLease route(f,true);
    pd::Pair p{};p.attacker=f.proof.player;p.defender=f.proof.enemy;
    const standalone::guest_combat::Actor physical{f.physical.handle,10};
    selected_impact_tests::SelectedAction storage;
    auto a=storage.Set(f,p,911,0,7,true);
    Put(a.instance+0x1108,p.defender.handle);Put(a.instance+0x1118,mem::Handle{});
    Put(a.instance+0x1128,f.physical.handle);
    Reading native{};
    Check(pd::NativeReading(a,p,physical,native)&&native.attacker==p.defender.id&&!native.defender,
          "a former physical target is not a current native defender");
    Put(a.instance+0x1118,f.physical.handle);
    Check(pd::NativeReading(a,p,physical,native)&&native.defender==physical.id,"current physical defender resolves by generation");
}
inline void Archive(const char* path){
    std::ifstream in(path);std::string key;
    while(in>>key){
        FightReadings r{};Proof proof{};unsigned denied{};
        in>>r.physical>>r.partner>>r.infected;
        for(auto* a:{&r.local,&r.copy,&r.enemy})in>>a->valid>>a->move>>a->attacker>>a->defender;
        in>>proof.stable>>proof.playing>>proof.predecessor>>proof.partnerCompatible>>proof.infectedCompatible>>denied;
        Check(bool(in),"complete archived decision row");
        const auto d=rule::Decide(r,proof,denied?"archived authority failure":nullptr);
        std::cout<<key<<' '<<rule::Name(d.branch)<<' '<<d.actor<<' '<<d.action.move<<' '<<
            (d.physicalRole?d.physicalRole:"-")<<'\n';
    }
    Check(in.eof(),"archive input read to EOF");
}
inline void Run(){
    Rules();Timing();NativeRoles();
    std::puts("PASS r185 one signed stage rule preserves physical fights and confirms released stages before deadline");
}
}
