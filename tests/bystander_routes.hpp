#pragma once
#include "signed_predecessor.hpp"
#include <fstream>

namespace r224_tests {
namespace pd=standalone::player_dodge;
namespace by=standalone::bystander;
using r195_tests::Observer;
using r195_tests::Observation;
using pd::Id;
inline constexpr char Marker[]="PASS r224 bound bystander receipts advance signed order and P2 attack routing stays exclusive through END";

inline void Performers(pd::Move& m,bool infectedAttacks=false){
    m.performers=pd::melee::NativePair{{m.name,51,8,static_cast<std::uint8_t>(infectedAttacks)},
                                      {m.name,52,9,static_cast<std::uint8_t>(!infectedAttacks)}};
}
inline void Receipts(){
    Observer o;
    const auto opening=o.Opening(225,nr_runner::Sid("switchblade-light-attack-1"));
    pd::Waiting start{opening,100};
    o.Step(start,105,Observation::Playing);
    Check(o.played.lastSignedPlayback==225,"r224 opening plays");
    pd::Waiting pending{r195_tests::Next(opening,nr_runner::Sid("infected-hr-left-horizontal-d")),130};
    Check(o.Step(pending,135,Observation::PendingReadback)==pd::Result::Wait,"r224 phase one awaits its original native allocation");
    auto hit=r195_tests::Next(pending.move,nr_runner::Sid("switchblade-light-attack-1-hit-inf"));Performers(hit);
    pd::Waiting step{hit,145};
    Check(!o.played.PresentedElsewhere(o.scope,hit,o.pair),"r224 mirror is still at the opening");
    auto wrong=o.pair;++wrong.defender.handle.generation;
    Check(!pd::ReceiveBystanderStage(o.received,o.scope,step,wrong)&&
          !pd::ReceiveBystanderStage(o.received,o.scope+1,step,o.pair),"r224 another bound generation or scope cannot extend the receipt");
    Check(pd::ReceiveBystanderStage(o.received,o.scope,step,o.pair)&&!pd::ReceiveBystanderStage(o.received,o.scope,step,o.pair)&&
          o.received.move.serial==227&&o.received.arrival==145&&o.played.lastSignedPlayback==225,"r224 a bystander receipt advances exactly once");
    const auto calls=o.calls;
    Check(o.Step(pending,632,Observation::Playing)==pd::Result::Refused&&o.received.move.serial==227&&
          pending.arrival==130&&pending.trace.receivedPredecessorSerial==225&&o.calls==calls,"r224 an expired native wait retains its own edge and deadline");
    pd::Waiting next{r195_tests::Next(hit,nr_runner::Sid("switchblade-face-slash-back-stab")),680};
    next.move.performers.reset();
    pd::Replay r{};
    Check(o.Admit(next,r)&&next.trace.receivedPredecessorSerial==227,"r224 later native stage names the bystander receipt");
    pd::Waiting later{opening,900};later.move.episode=later.move.serial=250;Performers(later.move);
    auto gap=later;gap.move=r195_tests::Next(later.move,hit.name);Performers(gap.move);
    Check(!pd::ReceiveBystanderStage(o.received,o.scope,gap,o.pair)&&pd::ReceiveBystanderStage(o.received,o.scope,later,o.pair),
          "r224 only a newer opening may change episodes");
    auto tail=r195_tests::Next(later.move,later.move.name);
    auto self=r195_tests::Next(tail,tail.name);
    pd::Waiting merged{self,910};merged.first={tail.serial,tail.phase};
    Check(pd::ReceiveBystanderStage(o.received,o.scope,merged,o.pair)&&o.received.move.serial==self.serial&&o.received.arrival==910,
          "r224 a coalesced stage checks its first signed edge and publishes its tail");
    auto broken=r195_tests::Next(self,self.name);broken.phase.previous=1;pd::Waiting invalid{broken,930};
    Check(!pd::ReceiveBystanderStage(o.received,o.scope,invalid,o.pair),"r224 a missing signed move is refused");
}
inline void Routes(){
    Observer o;by::AttackModeLatch latch{};by::AttackRoutes routes;routes.Reset(o.scope);
    bool option=false;unsigned reads=0;
    const auto read=[&]{++reads;return option;};
    auto m=o.Opening(20,nr_runner::Sid("switchblade-light-attack-1"));Performers(m);
    auto decision=routes.Receive(o.scope,m,{},latch.Sample(o.scope,m.episode,read));
    Check(decision.NativePair()&&!decision.Bystander(),"r224 P2 attacker selects only native at zero");
    by::Frame f{};auto& s=f.move;s.target=by::SignedTarget(m);s.action=180;s.stage=184;s.move=m.name;s.victim=1;s.ticket.playerWire=m.serial;
    using Route=by::FrameRoute;
    Check(routes.Observe(o.scope,f,true).route==Route::Native&&routes.Observe(o.scope,f,true).route==Route::Native,
          "r224 matching frames and repeated service have no bystander writer");
    auto foreign=f;++foreign.move.target.occurrence;
    Check(routes.Observe(o.scope,foreign,false).route==Route::Bystander,"r224 another occurrence cannot adopt a native ticket");
    Check(routes.Observe(o.scope,f,false).route==Route::Native,"r224 the signed occurrence retains its ticket");
    auto release=f;release.move.ticket.playerWire=0;release.released=true;
    Check(routes.Observe(o.scope,release,true).route==Route::Native,"r224 the bystander release inherits this exact action");
    ++release.move.action;release.move.stage=release.move.action;
    Check(routes.Observe(o.scope,release,false).route==Route::Bystander,"r224 unrelated release preserves its own writer");
    option=true;
    auto child=r195_tests::Next(m,m.name);
    Check(routes.Receive(o.scope,child,{},latch.Sample(o.scope,m.episode,read)).NativePair()&&reads==1,"r224 editing the INI within an action keeps the mode");
    auto end=child;++end.serial;end.ended=true;end.performers.reset();
    Check(routes.Receive(o.scope,end,{},latch.Sample(o.scope,end.episode,read)).NativePair(),"r224 a signed END without performers inherits the native route");
    m.episode=m.serial=30;
    Check(routes.Receive(o.scope,m,{},latch.Sample(o.scope,m.episode,read)).Bystander()&&reads==2,"r224 the next signed action samples the INI again");
    s.ticket.playerWire=30;
    Check(routes.Observe(o.scope,f,false).route==Route::Bystander,"r224 default routing remains available after a mid-session change");
    auto grab=m;grab.serial=grab.episode=40;Performers(grab,true);
    option=false;
    Check(routes.Receive(o.scope,grab,{},latch.Sample(o.scope,40,read)).Bystander(),"r224 infected-led grabs keep the bystander route at zero");
    s.victim=0;s.stage=s.action=1305;s.ticket.playerWire=0;
    Check(routes.Observe(o.scope,f,false).route==Route::Bystander&&routes.Observe(o.scope,f,true).route==Route::Bystander,"r224 archived grab 1305 has no player ticket");
    auto future=f;future.move.victim=1;future.move.ticket.playerWire=53;
    Check(routes.Observe(o.scope,future,false).route==Route::AwaitTicket,"r224 a stream arriving before the native-arm ticket cannot take the bodies");
    auto solo=m;solo.serial=solo.episode=53;solo.performers.reset();
    Check(!routes.Receive(o.scope,solo,{},false).NativePair()&&routes.Observe(o.scope,future,false).route==Route::Bystander,
          "r224 a one-body stage does not suppress its existing stream");
    auto old=future.move;old.stage=1304;
    Check(by::SameAttackLease(o.scope,old,o.scope,future.move),"r224 the scoped action can relinquish its earlier lease");
    ++old.action;
    Check(!by::SameAttackLease(o.scope,old,o.scope,future.move)&&!by::SameAttackLease(o.scope,f.move,o.scope,future.move),
          "r224 a different action or an infected-led lease survives");
    pd::Replay request{};request.link.host=true;request.link.run=o.pair.enemy.run;request.link.encounter=o.pair.enemy.encounter;
    request.scope=o.scope;request.pair=o.pair;request.move=m;request.unified=true;request.nativePlayerAttack=true;request.selectedOpening=&request;
    const auto expected=[&](void* args,pd::Pair p){return pd::ExpectedNativePlayerAttack(&request,args,o.scope,m.name,
        p.attacker.handle,p.defender.handle,p.attackerBody,p.defenderBody);};
    Check(expected(&request,o.pair)&&!expected(&o,o.pair),"r224 only the prepared native selection has permission");
    auto physical=o.pair;++physical.attackerBody;
    Check(!expected(&request,physical),"r224 P1's body cannot inherit the signed selection");
    request.move.performers->player.role=1;request.move.performers->infected.role=0;
    Check(!expected(&request,o.pair),"r224 another role order cannot bypass grab arbitration");
}
inline void InterleavedActions(){
    by::AttackRoutes routes;Observer o;routes.Reset(o.scope);
    auto a=o.Opening(100,nr_runner::Sid("switchblade-light-attack-1"));Performers(a);
    auto b=a;b.episode=b.serial=110;
    Check(routes.Receive(o.scope,a,{},false).NativePair(),"r224 first episode enters the native arm");
    by::Frame frame{};auto& s=frame.move;s.target=by::SignedTarget(a);s.action=80;s.stage=82;
    s.move=a.name;s.victim=1;s.ticket={81,100,0,{8,9}};
    Check(routes.Observe(o.scope,frame,false).route==by::FrameRoute::Native,"r224 bystander stage binds this allocation");
    auto recycled=frame;++recycled.move.action;++recycled.move.stage;++recycled.move.ticket.generation[0];
    Check(routes.Observe(o.scope,recycled,false).route==by::FrameRoute::Bystander,"r224 a recycled attacker generation cannot take the signed route");
    auto orphan=frame;orphan.move.ticket.playerWire=0;++orphan.move.stage;
    Check(routes.Observe(o.scope,orphan,true).route==by::FrameRoute::Native,"r224 root-only repeat retains the signed action and allocation");
    by::Frame another=frame;++another.move.action;another.move.stage=90;another.move.ticket.playerWire=110;
    Check(routes.Receive(o.scope,b,{},true).Bystander()&&routes.Observe(o.scope,another,true).route==by::FrameRoute::Bystander,
          "r224 a newer action samples the new setting on the same pair");
    auto delayed=a;delayed.serial=111;delayed.ended=true;delayed.performers.reset();
    Check(routes.Receive(o.scope,delayed,{},true).NativePair(),"r224 an interleaved END retains its own episode and role");
    orphan.released=true;
    Check(routes.Observe(o.scope,orphan,true).route==by::FrameRoute::Native,
          "r224 late release without a player ticket finds only its own bystander action");
    static bool setting=false;static unsigned reads=0;
    static Id scopeCounter=224000;const auto optionScope=++scopeCounter;
    const auto before=by::requestedPlayerAttacks.load();const auto saved=by::readAttackOption;
    by::readAttackOption=[]{++reads;return setting;};reads=0;setting=false;
    Check(!by::ReadAttackMode(optionScope,200,true)&&!by::ReadAttackMode(optionScope,10,false),"r224 either authenticated channel can arrive first");
    setting=true;
    Check(!by::ReadAttackMode(optionScope,200,true)&&!by::ReadAttackMode(optionScope,10,false)&&reads==2,
          "r224 neither current action rereads the setting during playback");
    Check(by::ReadAttackMode(optionScope,201,true)&&by::ReadAttackMode(optionScope,11,false)&&reads==4,
          "r224 ticketless grabs and subsequent player episodes independently resample at their boundary");
    by::readAttackOption=saved;by::requestedPlayerAttacks.store(before);
}
inline void Run(){Receipts();Routes();InterleavedActions();std::cout<<Marker<<'\n';}

// Input contains the ordered host receipts exported by the private archive replay.
inline int Archive(const char* input,const char* output){
    std::ifstream rows(input);std::ofstream result(output);
    Observer o;Id episode{},wire{},name{},arrival{},scope{},spawner{},host{},guest{},root{},previous{};
    unsigned occurrence{},phase{},generation{},paired{},check{};
    while(rows>>scope>>spawner>>occurrence>>host>>guest>>generation>>episode>>wire>>phase>>root>>previous>>name>>arrival>>paired>>check){
        if(!phase){
            o=Observer{};o.scope=scope;o.pair.enemy.spawner=spawner;o.pair.enemy.occurrence=static_cast<std::uint16_t>(occurrence);
            o.pair.enemy.id=host;o.pair.peer=guest;o.pair.defender.id=host;o.pair.defender.handle.generation=generation;
        }
        auto m=o.Opening(episode,name);m.serial=wire;m.phase={root,previous,phase};
        pd::Waiting h{m,arrival};
        if(paired){
            Performers(h.move);
            Check(pd::ReceiveBystanderStage(o.received,scope,h,o.pair),"archived bystander receipt must extend the actual bound chain");
            o.played.PresentedElsewhere(scope,h.move,o.pair);
        }else if(!phase){
            o.Step(h,arrival,Observation::Playing);
            Check(o.played.lastSignedPlayback==wire,"archived native opening");
        }else{
            pd::Replay replay{};
            Check(o.Admit(h,replay),"archived native receipt must pass PrepareSignedStage");
            if(check)result<<wire<<' '<<h.trace.receivedPredecessorSerial<<' '<<o.received.move.serial<<' '<<o.played.lastSignedPlayback<<'\n';
        }
    }
    return rows.eof()&&result.good()?0:1;
}
}
