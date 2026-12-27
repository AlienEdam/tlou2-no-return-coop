#pragma once
#include "../src/player_dodge_native.hpp"
#include <iostream>
#include <map>

namespace r195_tests {
namespace pd=standalone::player_dodge;
namespace rule=standalone::signed_stage;
using pd::Id;
using pd::Result;
enum class Observation { Approach, PendingReadback, Playing, Physical };

struct Observer {
    pd::Mirror played{};
    pd::ReceivedStage received{};
    pd::Pair pair{};
    Id scope{9};
    unsigned calls{},reads{};

    Observer(){
        pair.enemy={1,1,1,8646814886783720135ULL,17821508523882670250ULL,0};
        pair.peer=pair.enemy.id;
        pair.attacker={{0x1000,47},20};
        pair.defender={{0x2000,29261},pair.enemy.id};
        pair.attackerBody=0x4000;pair.defenderBody=0x5000;
    }
    pd::Move Opening(Id episode,Id move=15289550639979920879ULL)const{
        pd::Move m{};
        m.episode=m.serial=episode;m.name=move;m.witnessedPair=true;
        m.spawner=pair.enemy.spawner;m.ordinal=pair.enemy.occurrence;m.hostId=pair.enemy.id;m.guestId=pair.peer;
        return m;
    }
    bool Admit(pd::Waiting& h,pd::Replay& r){
        r.scope=scope;r.pair=pair;r.move=h.move;r.receivedAt=h.arrival;r.unified=true;
        return pd::PrepareSignedStage(played,h,r,received);
    }
    Result Step(pd::Waiting& h,Id now,Observation observation){
        pd::Replay request{};
        if(!Admit(h,request))return pd::RejectedStage(h);
        const pd::Action returned{static_cast<std::uintptr_t>(0x10000+h.move.serial),h.move.name,{},27};
        return pd::PlaySignedStage(played,h,request,[&](const pd::Action& expected){
            ++reads;
            pd::StageSample sample{};
            switch(observation){
            case Observation::Approach:
                sample.decision={rule::Branch::Wait,"waiting for bound contact reach"};break;
            case Observation::Physical:
                sample.decision={rule::Branch::Preserve,"enemy action targets the physical player",pair.enemy.id,{},"target"};break;
            case Observation::PendingReadback:
                sample.decision=expected.instance?rule::Decision{rule::Branch::Wait,"waiting for exact signed native readback"}:
                                                    rule::Decision{rule::Branch::C,"clear pair"};
                break;
            case Observation::Playing:
                sample.playing=returned;sample.player=returned;
                sample.decision={rule::Branch::A,"exact returned action playing"};break;
            }
            return sample;
        },[&](pd::Action){
            ++calls;request.acceptedAt=now;return standalone::victim_roots::Submission{returned,false};
        },[&]{return now;},[](const pd::StageSample&){});
    }
};
inline pd::Move Next(pd::Move prior,Id move){
    prior.phase={pd::melee::RootName(prior),prior.name,prior.phase.index+1};
    ++prior.serial;prior.name=move;
    return prior;
}
inline void Approaches(){
    Observer o;
    std::array<pd::Waiting,5> queue{};
    constexpr std::array<Id,5> arrivals{144937343,144937362,144937377,144937440,144937499};
    for(unsigned i=0;i<queue.size();++i){
        auto& h=queue[i];h.move=o.Opening(4+2*i);h.arrival=arrivals[i];
        for(unsigned j=0;j<=i;++j)
            Check(o.Step(queue[j],arrivals[i],Observation::Approach)==Result::Wait,
                  "a newer opening on the same bodies cannot displace an approaching opening");
        auto end=h.move;++end.serial;end.ended=true;
        Check(pd::PendingSignedEnd(h,o.scope,end,o.pair),"matching END stays with the pending opening");
        ++end.episode;
        Check(!pd::PendingSignedEnd(h,o.scope,end,o.pair),"another episode cannot adopt a pending END");
    }
    Check(!o.played.last.serial&&!o.calls&&o.received.move.serial==12&&o.reads==15,"five received openings remain unplayed");
    for(auto& h:queue){
        Check(o.Step(h,h.arrival+500,Observation::Approach)==Result::Wait,"approach is sampled at its own 500 ms boundary");
        const auto reads=o.reads;
        Check(o.Step(h,h.arrival+501,Observation::Playing)==Result::Refused&&o.reads==reads&&
              h.trace.last.branch==rule::Branch::Expired&&!o.played.last.serial,"time expiry cannot grant native playback");
    }
    Observer release;pd::Waiting first{release.Opening(4),100},later{release.Opening(6),140};
    release.Step(first,110,Observation::Approach);release.Step(later,150,Observation::Approach);
    Check(release.Step(first,600,Observation::Playing)==Result::AlreadyPlaying&&release.played.last.serial==4&&
          release.received.move.serial==6,"the older bound opening can still confirm at its own deadline");
    Check(release.Step(later,605,Observation::Physical)==Result::Occupied&&release.played.last.serial==4&&
          !release.calls,"a later receipt gives no authority over a physical performer");
    Observer dodge;
    pd::Waiting evasion{dodge.Opening(179,2879417780099698660ULL),100},newEpisode{dodge.Opening(181),200};
    Check(dodge.Step(evasion,105,Observation::Playing)==Result::AlreadyPlaying&&dodge.played.signedEvasionAt&&
          dodge.Step(newEpisode,210,Observation::Approach)==Result::Wait&&dodge.played.last.serial==179&&
          dodge.played.witnessedLocatorEnded&&!dodge.played.signedEvasionAt,
          "retaining the last played stage cannot extend its dodge placement into a new episode");
}
inline void Successors(){
    Observer o;pd::Waiting open{o.Opening(179,2879417780099698660ULL),100};
    Check(o.Step(open,115,Observation::Playing)==Result::AlreadyPlaying,"opening confirmed");
    pd::Waiting parent{Next(open.move,334919401158758918ULL),980};
    Check(o.Step(parent,995,Observation::Playing)==Result::VictimReacting,"first transition confirmed");
    pd::Waiting a{Next(parent.move,7376963928221484420ULL),1000};
    pd::Waiting b{Next(a.move,a.move.name),1035};
    Check(o.Step(a,1010,Observation::PendingReadback)==Result::Wait&&
          o.Step(b,1040,Observation::PendingReadback)==Result::Wait&&o.calls==2,"each returned stage awaits its exact allocation");
    for(auto* h:{&a,&b}){
        Check(o.Step(*h,1080,Observation::PendingReadback)==Result::Wait&&o.calls==2&&o.played.last.serial==180&&
              h->trace.receivedPredecessorSerial==h->move.serial-1&&h->trace.lastReceivedSerial==182&&h->trace.lastPlayedSerial==180,
              "a retry uses its pinned predecessor while later receipts retain their own edge");
    }
    Check(o.Step(a,1120,Observation::Playing)==Result::FreshPhase&&o.played.last.serial==181&&
          o.Step(b,1130,Observation::Playing)==Result::FreshPhase&&o.played.last.serial==182&&o.calls==2,
          "both exact returns confirm in order without a second constructor");
    pd::Waiting c{Next(b.move,b.move.name),1160},d{Next(c.move,c.move.name),1170};
    Check(o.Step(c,1165,Observation::Approach)==Result::Wait&&o.Step(d,1175,Observation::Playing)==Result::AlreadyPlaying&&
          d.trace.receivedPredecessorSerial==c.move.serial&&d.trace.lastPlayedSerial==b.move.serial,
          "an in-reach successor can confirm while its signed predecessor still awaits approach");
    const auto reads=o.reads;
    Check(o.Step(c,1180,Observation::Playing)==Result::Superseded&&
          std::string_view(pd::Name(Result::Superseded))=="copy-phase-superseded-unplayed"&&c.trace.predicate==pd::ConfirmedSuccessor&&
          o.reads==reads&&o.played.last.serial==d.move.serial,
          "an older pending stage cannot rewind a newer confirmed native action");
}
inline void MergedWait(){
    Observer o;
    auto m=o.Opening(300);m.performers=pd::melee::NativePair{{m.name,51,8,0},{m.name,52,9,1}};
    pd::Waiting start{m,100},tail{Next(m,m.name),120};
    o.Step(start,105,Observation::Approach);
    Check(o.Step(tail,130,Observation::Approach)==Result::Wait,"first self-edge bound");
    const auto repeat=Next(tail.move,m.name);
    Check(pd::MergeWaiting(tail,repeat,{},200)&&o.Step(tail,220,Observation::Approach)==Result::Wait&&
          tail.arrival==120&&tail.trace.receivedPredecessorSerial==300&&o.received.move.serial==302,
          "coalescing a bound wait keeps its first edge and receipt time and publishes the newest tail");
    pd::Waiting next{Next(repeat,m.name),225};
    Check(o.Step(next,230,Observation::Approach)==Result::Wait&&next.trace.receivedPredecessorSerial==302&&
          o.Step(tail,621,Observation::Playing)==Result::Refused&&!o.calls,"only the distinct successor has a later deadline");
}
inline void Bindings(){
    Observer original;
    pd::Waiting root{original.Opening(40),100};
    original.Step(root,100,Observation::Approach);
    const auto changed=[&](auto change){
        Observer o=original;auto pending=root;change(o);
        pd::Waiting child{Next(pending.move,nr_runner::Sid("switchblade-light-attack-2")),150};
        Check(o.Step(pending,151,Observation::Playing)==Result::Ignore&&
              o.Step(child,151,Observation::Playing)==Result::Ignore&&!o.calls&&!o.played.last.serial,
              "neither a pinned retry nor its successor can transfer to a different binding");
    };
    changed([](auto& o){++o.pair.defender.handle.generation;});changed([](auto& o){++o.pair.attacker.handle.generation;});
    changed([](auto& o){++o.pair.defenderBody;});changed([](auto& o){++o.pair.attackerBody;});
    changed([](auto& o){++o.pair.attacker.handle.slot;});changed([](auto& o){++o.pair.peer;});
    changed([](auto& o){++o.pair.enemy.occurrence;});changed([](auto& o){++o.scope;});
    auto successor=Next(root.move,nr_runner::Sid("switchblade-light-attack-2"));
    const auto rejected=[&](auto change){
        Observer o=original;pd::Waiting next{successor,130};change(next.move);
        Check(o.Step(next,140,Observation::Playing)==Result::Ignore&&o.received.move.serial==40,
              "a gap, wrong move, target or duplicate cannot advance received order");
    };
    rejected([](auto& m){++m.phase.index;});rejected([](auto& m){++m.phase.previous;});
    rejected([](auto& m){++m.hostId;});rejected([](auto& m){--m.serial;});
    Observer o=original;pd::Waiting next{successor,125};pd::Replay r{};
    Check(o.Admit(next,r)&&!pd::NativePredecessor(o.played,r).accepted.instance,"signed receipt cannot supply a native parent");
}
// Read only the order, local timing and binding values extracted from the saved paired session.
// The fixture supplies native outcomes explicitly; an archived wait never implies playback.
inline void Archive(){
    Observer o;std::map<Id,pd::Waiting> rows;
    char event{};Id tick{},arrival{},episode{},serial{},name{},root{},previous{},host{},spawner{},body{};
    unsigned phase{},ordinal{},generation{};
    while(std::cin>>event>>tick>>arrival>>episode>>phase>>serial>>name>>root>>previous>>host>>spawner>>ordinal>>body>>generation){
        o.pair.peer=o.pair.defender.id=o.pair.enemy.id=host;o.pair.enemy.spawner=spawner;
        o.pair.enemy.occurrence=static_cast<std::uint16_t>(ordinal);
        o.pair.defenderBody=body;o.pair.defender.handle.generation=generation;
        auto& h=rows[serial];
        if(!h.arrival){
            h.arrival=arrival;h.move=o.Opening(episode,name);h.move.serial=serial;
            if(phase)h.move.phase={root,previous,phase};
        }
        const auto mode=event=='A'?Observation::Playing:event=='R'?Observation::PendingReadback:Observation::Approach;
        const auto result=o.Step(h,tick,mode);
        std::cout<<serial<<' '<<tick<<' '<<(result==Result::Wait?"wait":result==Result::Superseded?"superseded":result==Result::Ignore?"refused":
            h.trace.last.branch==rule::Branch::Expired?"expired":"played")<<' '<<h.trace.receivedPredecessorSerial<<' '
            <<o.received.move.serial<<' '<<o.played.last.serial<<' '<<o.calls<<'\n';
    }
    Check(std::cin.eof()&&!rows.empty(),"complete archived stage samples");
}
inline void UnplayedHumanRelocation(){
    Observer o;
    auto prior=o.Opening(410);
    prior.serial=446;prior.phase={prior.name,prior.name,36};
    auto next=Next(prior,15460542542445078029ULL);
    pd::Waiting waiting{next,100};
    o.received={o.scope,prior,o.pair,85};
    pd::Replay r{};
    r.link.host=true;r.scope=o.scope;r.humanTarget=r.nativePlayerAttack=r.unified=true;
    r.pair=o.pair;r.move=next;
    const auto verify=[&](const pd::Replay&,Id original){return original==100;};
    Check(pd::PrepareSignedStage(o.played,waiting,r,o.received,{},verify),"original human receipt binds");
    r.pair.attackerBody+=128;
    const auto saved=o.received.pair;
    waiting.nativeStartIssued=true;
    Check(!pd::PrepareSignedStage(o.played,waiting,r,o.received,{},verify),"issued human action cannot be rebound");
    waiting.nativeStartIssued=false;
    Check(!pd::PrepareSignedStage(o.played,waiting,r,o.received,{},[](const auto&,Id){return false;})&&
          o.received.pair==saved,"failed live identity proof leaves the original receipt intact");
    ++r.pair.attacker.handle.generation;
    Check(!pd::PrepareSignedStage(o.played,waiting,r,o.received,{},verify),"changed human partner generation refused");
    --r.pair.attacker.handle.generation;
    Check(pd::PrepareSignedStage(o.played,waiting,r,o.received,{},verify)&&waiting.arrival==100&&
          o.received.pair==r.pair&&!o.played.lastSignedPlayback,"unissued human phase retains its clock after relocation");
    r.move=Next(next,4260117231421288169ULL);
    r.move.performers=pd::melee::NativePair{{r.move.name,51,8,0},{r.move.name,52,9,1}};
    pd::Waiting child{r.move,140};
    r.pair.attackerBody+=128;
    Check(pd::PrepareSignedStage(o.played,child,r,o.received,{},[](const auto&,Id arrival){return arrival==140;})&&
          child.trace.receivedPredecessorSerial==447&&o.received.move.serial==448&&!o.played.lastSignedPlayback,
          "next ordered human phase reaches arbitration without crediting a native start");
    auto end=r.move;end.ended=true;++end.serial;
    Check(pd::EndOfUnplayedEpisode(o.received,o.played,o.scope,end,r.pair),"END identifies the exact unplayed receipt");
    ++end.episode;
    Check(!pd::EndOfUnplayedEpisode(o.received,o.played,o.scope,end,r.pair),"unrelated END stays unknown");
}
inline void ConfirmedHumanRelocation(){
    Observer o;
    auto root=o.Opening(147,5450999780754023009ULL);
    pd::Waiting opening{root,58340515};
    Check(o.Step(opening,58340530,Observation::Playing)==Result::AlreadyPlaying,"confirmed human opening");
    pd::Replay r{};
    r.link.host=true;r.scope=o.scope;r.humanTarget=r.nativePlayerAttack=r.unified=true;
    r.pair=o.pair;r.pair.attackerBody+=128;r.move=Next(root,2070159019354991649ULL);
    pd::Waiting next{r.move,58340796};
    auto verify=[](const auto&,Id arrival){return arrival==58340796;};
    auto refuse=[&]{return !pd::PrepareSignedStage(o.played,next,r,o.received,{},verify)&&
        o.received.move.serial==147&&o.played.pair==o.pair;};
    next.nativeStartIssued=true;Check(refuse(),"issued successor cannot relocate");next.nativeStartIssued=false;
    ++r.pair.attacker.handle.generation;Check(refuse(),"recycled attacker refused");--r.pair.attacker.handle.generation;
    // Both bodies can move at once. Only the live proof of both may follow them.
    ++r.pair.defenderBody;
    Check(!pd::PrepareSignedStage(o.played,next,r,o.received,{},[](const auto&,Id){return false;})&&
        o.received.move.serial==147&&o.played.pair==o.pair&&!next.copyRelocated,"simultaneous unverified defender change refused");
    ++r.pair.defender.handle.generation;Check(refuse(),"recycled defender refused with a moved partner");--r.pair.defender.handle.generation;
    {
        auto played=o.played;auto received=o.received;pd::Waiting both{r.move,58340796};
        Check(pd::PrepareSignedStage(played,both,r,received,{},verify)&&received.pair==r.pair&&played.pair==r.pair&&
            both.copyRelocated&&both.arrival==58340796&&played.lastSignedPlayback==147,"proved move of both bodies keeps the fight and its clock");
        ++r.pair.attackerBody;
        Check(!pd::PrepareSignedStage(played,both,r,received,{},verify),"second partner move refused after both moved");
        --r.pair.attackerBody;
    }
    --r.pair.defenderBody;
    Check(!pd::PrepareSignedStage(o.played,next,r,o.received,{},[](const auto&,Id){return false;}),
        "a failed roster, seat or deadline proof keeps the old binding");
    Check(pd::PrepareSignedStage(o.played,next,r,o.received,{},verify)&&o.received.move.serial==148&&
        o.played.lastSignedPlayback==147&&o.played.pair==r.pair&&next.trace.receivedPredecessorSerial==147,
        "relocated human successor reaches arbitration with the original receipt and no new playback credit");
    o.pair=r.pair;
    Check(o.Step(next,58340812,Observation::Physical)==Result::Occupied&&o.played.lastSignedPlayback==147&&
        !o.calls,"relocated human successor still preserves the physical fight");
}
inline void InfectedRelocation(){
    for(bool host:{false,true}){
        Observer o;
        o.pair.enemy.spawner=5454861603677196160ULL;
        o.pair.enemy.id=o.pair.peer=o.pair.defender.id=14514635994184636453ULL;
        pd::Waiting waiting{o.Opening(26,7411017368737249061ULL),100};
        pd::Replay r{};r.scope=o.scope;r.move=waiting.move;r.pair=o.pair;
        r.link.host=host;r.nativePlayerAttack=r.unified=true;
        const auto admit=[&](bool bound){
            return pd::PrepareSignedStage(o.played,waiting,r,o.received,{},[&](const pd::Replay&,Id at){return bound&&at==100;});
        };
        Check(admit(true),"M012 original player opening");
        r.pair.attackerBody+=128;r.pair.defenderBody+=128;
        Check(!admit(false)&&o.received.pair==o.pair,"unverified copy relocation");
        waiting.nativeStartIssued=true;Check(!admit(true),"no relocation after issue");waiting.nativeStartIssued=false;
        ++r.pair.attacker.handle.generation;Check(!admit(true),"replaced copy generation");--r.pair.attacker.handle.generation;
        Check(admit(true)&&waiting.arrival==100&&o.received.pair==r.pair&&!o.played.lastSignedPlayback,
              "M012 relocated copy retains original deadline without credit");
        const auto validated=r.pair;
        ++r.pair.attackerBody;
        Check(!admit(true)&&waiting.binding.pair==validated&&o.received.pair==validated,
              "a waiting opening cannot transfer a second time");
    }
    std::puts("PASS r796 M012 same-life infected copy relocation before submission on both seats");
}
inline void Run(){
    InfectedRelocation();
    ConfirmedHumanRelocation();
    UnplayedHumanRelocation();
    Approaches();Successors();MergedWait();Bindings();
    std::puts("PASS r195 bound signed predecessors survive approach and native readback waits");
}
}
