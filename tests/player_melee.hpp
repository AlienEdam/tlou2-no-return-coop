#pragma once
#include "../src/player_dodge.hpp"

namespace r65_player_melee {
namespace pd=standalone::player_dodge;
namespace ml=standalone::r97_melee;
namespace vr=standalone::victim_roots;
using pd::Action;
using pd::Id;
using pd::Move;
using pd::Result;
inline constexpr Id Swing=0x34442df9701737be,RightFinish=0x18ff2617eb4ac6b4,Provisional=0xbd8a097bf075dfc8;
inline constexpr Id Sprint=0x80ad411d76d55c39,Response=0x65e6e06bc76cd00d,Hit=0x5c4e6ad72d7a3da7;
inline constexpr Id LeftFinish=0xb60db91d30168a1f,LeftSync=0xe77813259e779df5;
inline constexpr Id FaceEntry=0x08867c31789fdc70,FaceFinish=0x736be4121ec7bd7f,FaceSync=0xadd98eaf7b31a955;
struct Case {
    Id host{},guest{};bool hostOwner{};unsigned duration{};std::vector<Id> moves;
};
inline Case Scenario(std::string_view name){
    // The first fixture uses a synthetic guest-local ID. The other two pairs are in the reference.
    if(name=="guest-refused")return {31442,81442,false,1016,{Swing,RightFinish}};
    if(name=="guest-sprint")return {31386,27976,false,2562,{Sprint,Response,Hit,LeftFinish,LeftSync}};
    if(name=="host-face")return {58917,54767,true,2438,{FaceEntry,FaceFinish,FaceSync}};
    throw std::runtime_error("unknown player melee case");
}
inline Move Opening(const Case& c){
    Move m{};m.spawner=31;m.ordinal=2;m.hostId=c.host;m.guestId=c.guest;m.witnessedPair=true;m.name=c.moves.front();return m;
}
struct Receiver {
    pd::Mirror mirror;
    pd::Pair pair{};
    Action current{};
    pd::Occupancy occupancy=pd::Occupancy::Ready;
    bool pairMatches=true,refuse{},retryable{};
    unsigned calls{},cancelled{};
    Id clock=1000;
    std::vector<Id> predecessors;
    Result Apply(const Move& m){
        return mirror.PlayerMelee(7,clock,m,pair,[&]{return std::optional(current);},[&]{return occupancy;},
            [&](const Action& a){return pairMatches&&a.Matches(current);},[&](Action previous){
                ++calls;predecessors.push_back(previous.name);
                if(refuse||retryable)return vr::Submission{{},retryable};
                current={200+calls,m.name,previous.instance?vr::Lineage{previous.lineage.id,previous.lineage.step+1,previous.lineage.context}:vr::Lineage{600ULL+calls,0,13}};
                return vr::Submission{current,false};
            },[&]{return clock;});
    }
    Result Finish(Id now){
        return mirror.Finish(now,[&]{return std::optional(current);},[&](Action exact){
            Check(occupancy==pd::Occupancy::Ready&&current.Matches(exact),"only the copied stock action can end");
            ++cancelled;current={};return true;
        });
    }
};
inline void Units(){
    auto first=Opening(Scenario("guest-refused"));first.episode=1;
    Check(!ml::ValidPlayerDodge(first)&&ml::ValidPlayerMelee(first)&&ml::PlayerMeleeName(RightFinish),"ordinary authored moves extend the dodge-only receiver");
    for(unsigned i=0;i<5;++i){
        auto bad=first;
        if(i==0)bad.name=0x1234;
        if(i==1)bad.npcAttacks=true;
        if(i==2)bad.partnerTarget=true;
        if(i==3)bad.witnessedPair=false;
        if(i==4)bad.alignment=99;
        Check(!ml::ValidPlayerAction(bad),"unrelated definitions, ownership and sender alignment rejected");
    }
    Action opening{100,Swing,{99,0,3}},local{101,RightFinish,{99,1,3}};
    Move follow{};
    Check(pd::NextPlayerMelee(first,opening,opening,local,local.lineage,follow),"a committed stock branch keeps its source root");
    auto replacement=local;++replacement.lineage.context;
    Check(!pd::NextPlayerMelee(first,opening,opening,replacement,replacement.lineage,follow)&&
          !pd::NextPlayerMelee(first,opening,opening,local,replacement.lineage,follow),"an unrelated local action and an unselected branch are excluded");
    using Reading=standalone::melee_query::Reading;
    const Reading idle{0,0,0,true};
    Check(pd::PlayerFight(1,2,3,idle,idle,Reading{8,1,3,true})==pd::Occupancy::OtherFight&&
          pd::PlayerFight(1,2,3,idle,idle,Reading{8,1,4,true})==pd::Occupancy::Ready,
          "a grab only the local player reports is protected, and another opponent can still fight");
    pd::Pair contacted{};contacted.attacker.handle={960,5,0};contacted.defender.id=31386;contacted.defenderBody=800;
    const auto contact=[&](auto source,Id victim,Id applying,Id issuing){
        return pd::OwnsMeleeContact(contacted,source,victim,applying,913,issuing,1,360);
    };
    auto physical=contacted.attacker.handle;physical.slot=777;
    Check(contact(contacted.attacker.handle,800,0,0)&&!contact(physical,800,0,0)&&
          !contact(contacted.attacker.handle,810,0,0)&&!contact(contacted.attacker.handle,800,31386,0)&&
          !contact(contacted.attacker.handle,800,0,913),"the copied swing cannot charge twice and an authorised hit still reaches the game");
    using Cause=standalone::hits::Cause;
    Check(standalone::guest_combat::NativeFinisherMarker(Cause::MeasuredMelee,18000)&&
          !standalone::guest_combat::NativeFinisherMarker(Cause::MeasuredMelee,50000)&&
          !standalone::guest_combat::NativeFinisherMarker(Cause::MeasuredBullet,18000),
          "the animation marker keeps its stock dispatch while its second native health write is guarded");
    Receiver r;
    r.occupancy=pd::Occupancy::OtherFight;
    Check(r.Apply(first)==Result::Occupied&&!r.calls,"physical player's competing melee survives");
    r.current={410,Provisional,{711,2,2}};r.occupancy=pd::Occupancy::Ready;
    ++r.pair.defender.handle.generation;
    Check(r.Apply(follow)==Result::Ignore&&!r.calls,"replacement generation is excluded");
    --r.pair.defender.handle.generation;r.pairMatches=false;
    Check(r.Apply(follow)==Result::Wait&&!r.calls,"a provisional move against a different participant cannot be borrowed");
    r.pairMatches=true;Check(r.Apply(follow)==Result::Advanced&&r.predecessors.back()==Provisional,"stock uses the proven local provisional pair");
    auto end=follow;end.ended=true;end.playedMs=1016;
    Check(r.mirror.End(7,end,r.pair)&&r.Finish(1500)==Result::Newer&&!r.cancelled,"the old source end cannot own a provisional finisher if its opening was refused");
    Check(r.mirror.OwnsCopy(r.current),"preserving a provisional animation still excludes its own duplicate contact");
    r.current={601,LeftFinish,{999,0,8}};
    Check(!r.mirror.OwnsCopy(r.current),"the contact lease ends when that exact animation is over");
    Check(r.Finish(2016)==Result::Ignore&&!r.cancelled,"an unrelated later action survives repeated ENDs");
    Receiver descendant;Check(descendant.Apply(first)==Result::Started&&descendant.Apply(follow)==Result::Advanced,"the opening and signed branch share a local native root");
    descendant.current={660,LeftSync,{descendant.mirror.endRoot.lineage.id,3,13}};
    Check(descendant.mirror.End(7,end,descendant.pair)&&descendant.Finish(1500)==Result::Held&&descendant.Finish(2016)==Result::Ended,"a proven later local phase of the original root can finish at the owner duration");
    Receiver pending;pending.retryable=true;
    Check(pending.Apply(first)==Result::Wait&&!pending.mirror.last.episode,"missing native resources leave the opening pending");
    pending.retryable=false;pending.refuse=true;
    Check(pending.Apply(first)==Result::Refused&&pending.Apply(first)==Result::Ignore&&pending.calls==2,"a native refusal consumes that selection once");
    pending.refuse=false;pending.current={804,RightFinish,{1001,3,1}};
    Check(pending.Apply(follow)==Result::AlreadyPlaying&&pending.calls==2,"the exact local phase can already be playing");
    auto newer=first;newer.episode=4;newer.name=FaceEntry;
    Check(pending.Apply(newer)==Result::Started&&!pending.mirror.End(7,end,pending.pair),"late END cannot terminate a newer episode");
    auto gap=follow;gap.phase.index=3;
    Check(!pending.mirror.End(7,gap,pending.pair)&&pending.Apply(gap)==Result::Ignore,"missing and stale phases cannot start another actor's move");
    std::cout<<"PASS r65 player melee stock decisions, source branches, provisional pairs and competing moves\n";
}
inline void Endpoint(bool guest,unsigned port,std::string_view scenario){
    const Case c=Scenario(scenario);
    const bool source=guest!=c.hostOwner;
    const auto total=c.moves.size()+1;
    WSADATA sockets{};Check(!WSAStartup(MAKEWORD(2,2),&sockets),"player melee fixture WinSock");
    ej::Udp udp(ej::MakeAddress(L"127.0.0.1",port+(guest?2:1)));
    const auto peer=ej::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    const auto sign=[](auto b){return ej::Hmac(r41_wound_tests::PairKey(),b);};
    const auto verify=[&](auto b,auto mac){const auto expected=sign(b);return std::equal(mac.begin(),mac.end(),expected.begin());};
    ml::Messages stream(ml::Stream::PlayerDodges);
    Receiver copy;vr::History observed;
    Move move=Opening(c);Action root{505,move.name,{5004,0,3}},last=root,receiverRoot{};
    std::size_t index{};unsigned refused{},advanced{},held{},preserved{};
    bool ackDropped=false;Id done{};const auto begin=GetTickCount64();
    while(GetTickCount64()-begin<7000){
        const auto now=GetTickCount64();const auto link=r42_root_tests::Link(!guest,now);
        std::array<std::uint8_t,256> bytes{};sockaddr_in from{};
        for(int n=udp.Receive(from,bytes);n>=0;n=udp.Receive(from,bytes))
            Check(peer.Same(from)&&stream.Receive(std::span(bytes).first(n),link,7,now,verify),"signed player action datagram");
        if(source&&index<total&&now-begin>=250+index*65){
            if(!index)move.episode=stream.Publish(7,now,move);
            else{
                if(index==c.moves.size()){move.ended=true;move.playedMs=c.duration;}
                else{
                    const auto step=static_cast<std::uint32_t>(scenario=="guest-sprint"&&index>=2?index-1:index);
                    Action chosen{600+index,c.moves[index],{root.lineage.id,step,root.lineage.context}};
                    Move next{};Check(pd::NextPlayerMelee(move,root,last,chosen,chosen.lineage,next),"source stock accepted each branch");
                    last=chosen;move=next;
                }
                Check(stream.Publish(7,now,move)==move.episode,"reliable stage or end");
            }
            Check(move.episode!=0,"signed physical player root");
            observed.Note(move,move.ended?"owner-ended":index?"owner-transitioned":"owner-started",link);++index;
        }
        Move in{};
        while(stream.Take(7,now,in)){
            Check(!source&&index<total&&in.hostId==c.host&&in.guestId==c.guest&&in.witnessedPair,"same source, episode and paired enemy");
            if(!in.ended){
                Check(in.name==c.moves[index],"ordered physical selections");
                copy.refuse=scenario=="guest-refused"&&!index;
                if(scenario=="guest-refused"&&index==1)copy.current={305,Provisional,{883,2,1}};
                if(scenario=="guest-sprint"&&index==2)copy.current=receiverRoot;
                const bool freshPhase=scenario=="host-face"&&index==1;
                if(freshPhase)copy.current={};
                auto result=copy.Apply(in);
                Check(result==(copy.refuse?Result::Refused:freshPhase?Result::FreshPhase:index?Result::Advanced:Result::Started),"receiver uses the recorded native decision");
                if(!index)receiverRoot=copy.current;
                if(result==Result::Refused)++refused;
                if(result==Result::Advanced||result==Result::FreshPhase)++advanced;
                if(freshPhase)Check(copy.predecessors.back()==0&&copy.mirror.endRoot.lineage.id!=copy.current.lineage.id,"P2 starts the face-smash as a fresh stock root");
                observed.Note(in,pd::Name(result),link);
                if(scenario=="guest-sprint"&&(index==1||index==2))Check(copy.predecessors.back()==Sprint,"two local branches advance from the same opener");
                const auto calls=copy.calls;Check(copy.Apply(in)==Result::Ignore&&copy.calls==calls,"duplicate does not start or charge another strike");
            }else{
                Check(index==total-1&&in.playedMs==c.duration&&copy.mirror.End(7,in,copy.pair),"authenticated full source duration");
                if(scenario=="guest-sprint"){
                    Check(copy.Finish(1500)==Result::Held&&!copy.cancelled,"500 ms receiving end held for 2562 ms");
                    observed.Note(in,"copy-end-held",link,500);++held;
                    Check(copy.Finish(1000+c.duration)==Result::Ended&&copy.cancelled==1,"release exact final native phase after its elapsed time");
                    observed.Note(in,"copy-ended",link,c.duration);
                }else{
                    Check(copy.Finish(1000+c.duration)==Result::Newer&&!copy.cancelled,"preserve a newer stock action");
                    observed.Note(in,"newer-action-preserved",link,c.duration);++preserved;
                }
            }
            ++index;
        }
        const auto tx=[&](auto packet){
            if(!source&&!ackDropped&&packet.size()==72){ackDropped=true;return true;}
            Check(udp.Send(peer,packet)&&udp.Send(peer,packet),"duplicate accepted player melee datagrams");return true;
        };
        stream.Send(link,7,now,sign,tx);
        if(index==total&&(!source||stream.wireAcknowledged==total)){
            if(!done)done=now;
            if(now-done>=210){
                std::cout<<"{\"source\":"<<(source?"true":"false")<<",\"hostId\":"<<c.host<<",\"guestId\":"<<c.guest
                         <<",\"guardedNativeCalls\":"<<copy.calls<<",\"refused\":"<<refused<<",\"advanced\":"<<advanced
                         <<",\"held\":"<<held<<",\"newerPreserved\":"<<preserved<<",\"cancelled\":"<<copy.cancelled
                         <<",\"playerMeleeHistory\":"<<observed.Json()<<"}\n";return;
            }
        }
        Sleep(3);
    }
    throw std::runtime_error("player melee endpoints did not converge");
}
}
