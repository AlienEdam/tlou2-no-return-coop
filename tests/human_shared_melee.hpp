#pragma once
#include "signed_predecessor.hpp"
#include "enemy_motion_writers.hpp"

namespace human_shared_tests {
namespace pd=standalone::player_dodge;
namespace sp=standalone::stage_priority;
namespace rule=standalone::signed_stage;
using pd::Id;
using pd::Result;
using pd::Waiting;
#include "human_melee_cases.inl"

inline Life Occurrence(unsigned n){
    for(auto a:lives)if(a.sample==n)return a;
    throw std::runtime_error("missing human life");
}
enum class Read { Wait, Inventory, Returned, Issued, Declined, Physical, Playing, Ready, Removed, CopyOnly, TargetOnly };
enum class Relocation { Empty, Pair, Copy, Target, UnknownCopy, UnknownTarget, Other };
// The original proof walks supplied a refusal without a post-call measurement.
enum class After { Unknown, Selector, Constructor, CopyUnreadable, TargetUnreadable, CopyOnly, TargetOnly, Fault, Positive, Created, Transient };
struct Replay : r195_tests::Observer {
    unsigned sample;
    bool host;
    After after{};
    unsigned created{},postReads{};
    bool preview{};
    Relocation relocation{};
    bool onRecheck{};
    unsigned relocationReads{};
    explicit Replay(unsigned n,bool onHost=true):sample(n),host(onHost){
        const auto a=Occurrence(n);
        pair.enemy.spawner=a.spawner;pair.enemy.occurrence=static_cast<std::uint16_t>(a.occurrence);
        pair.enemy.id=pair.defender.id=host?a.host:a.guest;pair.peer=host?a.guest:a.host;
    }
    pd::Move Move(unsigned wire)const{
        for(const auto& x:stages)if(x.sample==sample&&x.wire==wire){
            auto m=Opening(x.episode,x.name);m.serial=x.wire;m.phase={x.root,x.previous,x.index};
            // Older histories have no track IDs. Exercise the signed pair path with
            // fixture tracks only for moves that cannot stand alone in the catalogue.
            if(x.playerClip||!pd::melee::ValidPlayerMelee(m)){
                const auto gen=x.generation?x.generation:1000+x.wire;
                m.performers=pd::melee::NativePair{{m.name,x.playerClip?x.playerClip:61,gen,0},
                                                    {m.name,x.targetClip?x.targetClip:62,gen,1}};
            }
            Check(pd::melee::ValidPlayerMelee(m),"saved action is a valid signed player stage");
            return m;
        }
        throw std::runtime_error("missing human stage");
    }
    void Seed(unsigned wire){received={scope,Move(wire),pair,85,true};}
    pd::Replay Request(const Waiting& h)const{
        pd::Replay r{};r.link.host=host;r.scope=scope;r.pair=pair;r.move=h.move;r.receivedAt=h.arrival;
        r.humanTarget=r.nativePlayerAttack=r.unified=true;
        return r;
    }
    bool Bind(Waiting& h,Id now=100,bool proof=true,const pd::ReceivedStage& skipped={}){
        const auto r=Request(h);
        return pd::PrepareSignedStage(played,h,r,received,skipped,[&](const pd::Replay&,Id arrival,
                    const Waiting::Controllers& saved,pd::HumanStageStart& start){
            if(!proof||!rule::InWindow(arrival,now))return false;
            unsigned readsHere{};
            return pd::VerifyHumanControllers(h.move,start,saved,[&](bool copy)->std::optional<pd::Action>{
                ++relocationReads;
                if(onRecheck&&++readsHere<=2)return pd::Action{};
                if(relocation==(copy?Relocation::UnknownCopy:Relocation::UnknownTarget))return std::nullopt;
                if(relocation==Relocation::Pair||relocation==(copy?Relocation::Copy:Relocation::Target))
                    return pd::Action{0x51000,h.move.name,{},74};
                if(relocation==Relocation::Other)return pd::Action{0x52000,h.move.name+1,{},75};
                return pd::Action{};
            },[](const pd::Action&){return true;});
        });
    }
    Result Service(Waiting& h,Id now,Read state,pd::Action observed={}){
        if(!Bind(h,now))return pd::RejectedStage(h);
        auto r=Request(h);
        r.opensPlacement=h.opensPlacement;
        if(preview&&h.move.partnerRelative)r.placement=&h.trace.placement;
        const pd::Action action{0x50000+h.move.serial,h.move.name,{},177};
        return pd::PlaySignedStage(played,h,r,[&](const pd::Action& expected){
            ++reads;
            pd::StageSample s{};
            s.rolesVerified=true;
            constexpr rule::Reading idle{0,0,0,true};
            s.reads={30,pair.attacker.id,pair.defender.id,idle,idle,idle};
            const rule::Reading active{action.name,pair.attacker.id,pair.defender.id,true};
            const bool post=state==Read::Declined&&r.scriptCalled;
            if(post){
                ++postReads;
                if(after==After::Unknown)s.rolesVerified=false;
                if(after==After::CopyUnreadable)s.reads.copy.valid=false;
                if(after==After::TargetUnreadable)s.reads.enemy.valid=false;
            }
            if(state==Read::CopyOnly||(post&&after==After::CopyOnly)){s.player=action;s.reads.copy=active;}
            if(state==Read::TargetOnly||(post&&after==After::TargetOnly)){s.enemy=action;s.reads.enemy=active;}
            if(state==Read::Physical)s.decision={rule::Branch::Preserve,"physical fight",pair.enemy.id,{},"target"};
            else if(state==Read::Wait||(expected.instance&&state==Read::Returned))
                s.decision={rule::Branch::Wait,"unverified reach or readback"};
            else if(state==Read::Playing||(expected.instance&&state!=Read::Removed)){
                s.player=s.playing=observed.instance?observed:action;s.decision={rule::Branch::A,"confirmed allocation"};
                s.reads.copy=active;
                if(h.move.performers){s.enemy=s.player;s.reads.enemy=active;}
            }else s.decision=rule::Decide(s.reads,{s.rolesVerified,false,false,true,true});
            if(r.placement)return pd::PreviewStage(r,played,s,now,[]{
                standalone::paired_body::Plan plan{};
                plan.kind=standalone::paired_body::Placement::InPlace;
                plan.before=plan.target={{1,0,0,1},{0,0,0,1}};plan.infected={{0,0,0,1},{0,0,0,1}};
                return plan;
            },[](auto&,auto&,const auto*){return true;});
            return s;
        },[&](pd::Action){
            if(state==Read::Inventory){
                r.refusal="copy best melee weapon unavailable";
                return standalone::victim_roots::Submission{{},true};
            }
            Check(standalone::melee_strike_guard::ClaimStart(&h.nativeStartIssued),"one claim per signed start");
            ++calls;r.acceptedAt=now;
            if(state==Read::Declined){
                if(after==After::Transient)r.humanStart->Observe(r.move,action);
                r.scriptCalled=r.decided=true;
                r.entered=r.startEvidence.constructorCalled=after==After::Constructor||after==After::Created;
                r.startEvidence.constructorReturned=after==After::Created;
                r.startEvidence.scriptFault=after==After::Fault;
                r.startEvidence.scriptResult=after==After::Positive?1:0;
                if(r.startEvidence.constructorReturned)++created;
                return standalone::victim_roots::Submission{{},false};
            }
            if(state!=Read::Issued)++created;
            return standalone::victim_roots::Submission{state==Read::Issued?pd::Action{}:action,true};
        },[&]{return now;},[](const pd::StageSample&){},[](pd::Replay&,const pd::StageSample&){});
    }
};
inline void Cases(){
    Replay a(2);a.Seed(127);
    Waiting p128{a.Move(128),100},p129{a.Move(129),100},p130{a.Move(130),126},p131{a.Move(131),150};
    Check(a.Service(p128,102,Read::Wait)==Result::Wait&&a.Service(p129,103,Read::Wait)==Result::Wait&&
          a.Service(p130,132,Read::Playing)==Result::AlreadyPlaying&&a.played.lastSignedPlayback==130,
          "M002 last verified receipt survives two waiting phases");
    Check(a.Service(p128,133,Read::Ready)==Result::Superseded&&a.Service(p129,134,Read::Ready)==Result::Superseded&&
          !a.calls,"M002 P128 and P129 stay superseded");
    Check(a.Service(p131,151,Read::Wait)==Result::Wait&&p131.trace.receivedPredecessorSerial==130&&
          a.Service(p131,651,Read::Ready)==Result::Refused&&!a.calls,"M002 P131 waits for actual contact proof");
    Replay b(5);b.Seed(54);
    Waiting p55{b.Move(55),100};
    Check(b.Service(p55,599,Read::Wait)==Result::Wait&&b.Service(p55,601,Read::Ready)==Result::Refused&&
          !b.calls&&!b.played.lastSignedPlayback,"M005 late notice does not authorize P55");
    Replay c(6,false);
    for(unsigned wire=23;wire<=25;++wire){
        Waiting h{c.Move(wire),100};
        Check(c.Service(h,120,Read::Inventory)==Result::Wait&&c.Service(h,601,Read::Ready)==Result::Refused&&
              c.received.move.serial==wire&&!c.played.lastSignedPlayback&&!c.calls,"M006 guest preserves ordered unplayed receipts");
    }
    Replay d(8);d.Seed(26);
    for(unsigned wire=27;wire<=30;++wire){
        Waiting h{d.Move(wire),100};
        Check(d.Bind(h)&&h.trace.receivedPredecessorSerial==wire-1,"M008 P27-28 are adjacent to the verified P26");
    }
    Waiting p31{d.Move(31),100};++d.pair.defenderBody;
    Replay guest(8,false);Waiting p42{guest.Move(42),100};guest.pair.defenderBody=0;
    Check(!d.Bind(p31)&&!guest.Bind(p42)&&d.received.move.serial==30,"M008 P31 and P42 refuse changed or missing targets");
    Replay e(11);e.Seed(421);
    for(unsigned wire=422;wire<=441;++wire){
        Waiting h{e.Move(wire),100};
        if(wire>=437)Check(e.Service(h,105,Read::Physical)==Result::Occupied,"M011 P437-441 preserve the physical fight");
        else Check(e.Service(h,110,Read::Wait)==Result::Wait&&e.Service(h,601,Read::Ready)==Result::Refused,
                   "M011 P422 P423 P433 missing readback, alignment or allocation");
    }
    Check(!e.calls&&!e.played.lastSignedPlayback,"blocked M011 chain cannot acquire playback credit");
    Replay f(12);
    Waiting hold{f.Move(113),100};
    Check(f.Service(hold,120,Read::Physical)==Result::Occupied&&!f.calls,"M012 protected occupant remains blocked");
    for(unsigned wire:{114u,136u}){
        if(wire==136)f.Seed(135);
        Waiting h{f.Move(wire),100};
        Check(f.Service(h,600,Read::Wait)==Result::Wait&&f.Service(h,601,Read::Ready)==Result::Refused&&!f.calls,
              "M012 contact remains unproved after waiting");
    }
    Replay g(13);
    for(unsigned wire:{55u,57u}){
        Waiting h{g.Move(wire),100};
        Check(g.Bind(h),"M013 separate opening");
        ++g.pair.attackerBody;
        Check(!g.Bind(h,150,false)&&g.received.pair==h.binding.pair&&!g.calls,"M013 failed relocation proof");
        --g.pair.attackerBody;
    }
    for(unsigned n:{16u,18u}){
        Replay x(n);
        const auto first=n==16?219u:125u,last=n==16?224u:135u;x.Seed(first-1);
        for(unsigned wire=first;wire<=last;++wire){
            Waiting h{x.Move(wire),100};
            Check(x.Service(h,200,Read::Wait)==Result::Wait&&x.Service(h,601,Read::Ready)==Result::Refused&&
                  !x.calls&&x.received.move.serial==wire,"M016 and M018 repeated phases require fresh native proof");
        }
    }
    Replay blade(26);Waiting start{blade.Move(1),100};
    Check(blade.Service(start,599,Read::Wait)==Result::Wait&&blade.Service(start,601,Read::Ready)==Result::Refused,
          "M026 reach cannot be waived");
    for(unsigned wire=8;wire<=28;++wire){
        Waiting h{blade.Move(wire),200};
        Check(!blade.Bind(h)&&!blade.calls&&blade.received.move.serial==1,"M026 P8-28 cannot bridge missing edges");
    }
    std::puts("PASS r798 M002 P128-131 M005 P55 M006 P23-25 M008 P27-28 P31 P42 M011 M012 M013 M016 M018 M026");
}
inline void Boundaries(){
    for(bool host:{false,true})for(unsigned age:{499u,500u,501u})for(auto read:{Read::Inventory,Read::Returned,Read::Issued}){
        Replay x(6,host);Waiting h{x.Move(23),100};
        Check(x.Service(h,110,read)==Result::Wait,"await inventory, readback or issued allocation");
        if(read==Read::Inventory){
            ++x.pair.attackerBody;
            Check(x.Bind(h,100+age)==(age<=500)&&h.arrival==100,"one rebind inside original 500 ms only");
            if(age>500)--x.pair.attackerBody;
        }
        const auto outcome=x.Service(h,100+age,Read::Ready);
        const bool ready=age<=500&&read!=Read::Issued;
        Check(outcome==(age>500?Result::Refused:ready?Result::Started:Result::Wait)&&
              x.calls==(read==Read::Inventory&&age>500?0u:1u)&&bool(x.played.lastSignedPlayback)==ready,
              "499/500/501 ms and any issued start is never submitted twice");
    }
    for(unsigned variant=0;variant<19;++variant){
        Replay x(2);x.Seed(128);Waiting h{x.Move(129),100};
        Check(x.Bind(h),"pending P129");const auto saved=x.received;
        ++x.pair.attackerBody;
        switch(variant){
        case 0:++x.pair.attacker.id;break;
        case 1:++x.pair.attacker.handle.slot;break;
        case 2:++x.pair.attacker.handle.generation;break;
        case 3:++x.pair.defender.handle.slot;break;
        case 4:++x.pair.defender.handle.generation;break;
        case 5:++x.pair.defender.id;break;
        case 6:++x.pair.defenderBody;break;
        case 7:++x.pair.enemy.book;break;
        case 8:++x.pair.peer;break;
        case 9:++h.move.phase.root;break;
        case 10:++h.move.performers->player.generation;break;
        case 11:++h.move.performers->infected.clip;break;
        case 12:h.move.performers->player.role=1;h.move.performers->infected.role=0;break;
        case 13:++h.arrival;break;
        case 14:h.nativeStartIssued=true;break;
        case 15:h.submitted.returned.instance=1;break;
        case 16:++x.scope;break;
        case 17:++h.move.phase.previous;break;
        case 18:++x.pair.enemy.occurrence;break;
        }
        Check(!x.Bind(h)&&x.received.move==saved.move&&x.received.pair==saved.pair&&!h.copyRelocated,
              "changed identity, role, track, deadline or issued start cannot transfer");
    }
    Replay x(2);x.Seed(127);
    Waiting a{x.Move(128),100};++x.pair.attackerBody;
    Check(x.Bind(a)&&a.copyRelocated&&a.arrival==100,"first fresh copy rebind");
    ++x.pair.attackerBody;
    Check(!x.Bind(a)&&x.received.pair==a.binding.pair,"second copy transfer refused");
    --x.pair.attackerBody;
    Waiting gap{x.Move(130),200};
    Check(!x.Bind(gap,200,true,{x.scope,x.Move(129),x.pair,110})&&x.received.move.serial==128,
          "unbound skipped predecessor does not displace the verified P128");
    Waiting child{x.Move(129),110};
    Check(x.Bind(child)&&child.trace.receivedPredecessorSerial==128,"verified predecessor retained after refusal");
    auto end=x.Move(128);end.ended=true;end.serial=135;
    Check(!pd::CurrentHumanEnd(x.received,x.scope,end,x.pair),"late END cannot retire a newer phase");
    end=child.move;end.ended=true;
    Check(!pd::CurrentHumanEnd(x.received,x.scope,end,x.pair),"stale END serial");
    ++end.serial;Check(pd::CurrentHumanEnd(x.received,x.scope,end,x.pair),"exact current END accepted");
    Replay y(5);Waiting first{y.Move(54),100};
    Check(y.Service(first,110,Read::Issued)==Result::Wait,"first issue");
    auto same=first.move;++same.serial;Waiting repeat{same,500};
    Check(y.Service(repeat,550,Read::Ready)==Result::Wait&&repeat.arrival==100&&repeat.observeOnly&&
          y.Service(repeat,601,Read::Ready)==Result::Refused&&y.calls==1,"repeat cannot renew or reissue");
    pd::Action player{10,11,{},12},target{30,31,{},32};
    Waiting::Controllers saved{true,player,target};
    Check(saved.Matches(player,target),"same controllers");
    ++player.generation;Check(!saved.Matches(player,target),"new copy action generation");
    --player.generation;++target.instance;Check(!saved.Matches(player,target),"new target action");
    std::puts("PASS r798 inventory and readback 499/500/501 ms, identity, exact END, skipped phase, one transfer, no reissue");
}
inline pd::Move Proof(const pd::Move& original){
    auto m=r195_tests::Next(original,original.name);
    if(!m.performers)m.performers=pd::melee::NativePair{{m.name,61,171,0},{m.name,62,171,1}};
    m.partnerRelative=standalone::paired_body::Anchor{{{1,0,0,1},{0,0,0,1}},m.phase.index,47,29261,original.serial};
    return m;
}
struct WalkResult {unsigned calls;bool movedAgain,played;Id arrival;};
inline WalkResult ProofWalk(bool opening,Id age,bool issued,bool atC,After after=After::Unknown){
    Replay x(2);x.after=after;x.preview=after!=After::Unknown;
    if(!opening){
        x.Seed(127);Waiting prior{x.Move(128),90};
        Check(x.Service(prior,95,Read::Playing)==Result::AlreadyPlaying,"P128 confirmed before P129");
    }
    const auto m=x.Move(opening?127:129);
    const auto now=100+age;
    {
        Waiting first{m,100};
        Check(x.Service(first,100,Read::Inventory)==Result::Wait,"A waits for inventory");
        ++x.pair.attackerBody;
        Check(x.Service(first,145,issued?Read::Declined:Read::Inventory)==(issued?Result::Refused:Result::Wait)&&
              first.copyRelocated&&x.calls==unsigned(issued),"one verified move to B before the original entry leaves");
        if(atC){
            ++x.pair.attackerBody;
            if(!issued)Check(!x.Bind(first,now),"the pending first entry refuses C");
        }
    }
    Waiting proof{Proof(m),now};
    x.Service(proof,now,Read::Ready);
    const bool played=x.played.lastSignedPlayback==proof.move.serial;
    Check(x.created==unsigned(played)&&(!played||(x.played.accepted.instance&&x.played.confirmedPairEnemy==x.played.accepted)),
          "only a confirmed pair plays and at most one allocation was created");
    return {x.calls,atC&&x.received.pair==x.pair,played,proof.arrival};
}
inline void LateProof(){
    unsigned walks{};
    for(bool opening:{true,false})for(Id age:{115u,499u,500u,501u})
        for(bool issued:{false,true})for(bool atC:{false,true}){
            const auto result=ProofWalk(opening,age,issued,atC);
            const bool eligible=!issued&&!atC&&age<=500;
            Check(!result.movedAgain&&result.calls==unsigned(issued||eligible)&&result.played==eligible&&
                  (atC||result.arrival==100),"proof keeps the original transfer, start and 500 ms deadline");
            ++walks;
        }
    Check(walks==32,"all late proof permutations covered");
    std::puts("PASS r798 B1 32 human opening and P129 proof walks at 115/499/500/501 ms, B/C, inventory and declined starts");
}
inline void DeclinedStarts(){
    for(auto cause:{After::Selector,After::Constructor}){
        unsigned confirmed{};
        for(Id age=115;age<=501;++age){
            const auto row=ProofWalk(false,age,true,false,cause);
            Check(row.arrival==100&&!row.movedAgain&&row.calls==(age<=500?2u:1u)&&row.played==(age<=500),
                  "P129 proof must play once through 500 ms and expire at 501");
            confirmed+=row.played;
        }
        Check(confirmed==386,"every millisecond of the remaining window");
        for(bool opening:{true,false})for(Id age:{115u,499u,500u,501u})
            for(bool issued:{false,true})for(bool atC:{false,true}){
                const auto row=ProofWalk(opening,age,issued,atC,cause);
                const bool ready=!atC&&age<=500;
                Check(!row.movedAgain&&row.calls==unsigned(issued)+unsigned(ready)&&row.played==ready&&
                      (atC||row.arrival==100),"a proved refusal changes only the eligible start at B");
            }
    }
    std::puts("PASS r798 B2 P129 selector and null constructor each play 386/386 proofs at 115-500 ms, expire at 501, one transfer");
}
inline void RetryMessages(){
    for(bool anchored:{false,true})for(bool phase:{false,true})for(bool moved:{false,true}){
        Replay x(2);x.Seed(128);x.after=After::Selector;x.preview=true;
        Waiting first{x.Move(129),100};
        if(anchored){
            first.move.partnerRelative=Proof(first.move).partnerRelative;
            first.move.partnerRelative->firstPhase=first.move.phase.index;
            first.move.partnerRelative->proofOf=0;
        }
        Check(x.Service(first,145,Read::Declined)==Result::Refused&&first.nativeStartIssued&&x.postReads==1&&
              x.calls==1&&!x.created&&!x.played.lastSignedPlayback,"decline is final for the original entry");
        Waiting duplicate{first.move,150};
        Check(!x.Bind(duplicate,150),"the original message cannot claim its retry");
        if(moved)++x.pair.attackerBody;
        auto later=first.move;
        if(phase)later=r195_tests::Next(later,later.name);
        else ++later.serial;
        Waiting retry{later,210};
        Check(x.Service(retry,210,Read::Inventory)==Result::Wait&&x.calls==1&&retry.arrival==100&&
              retry.copyRelocated==moved&&!retry.nativeStartIssued,"weapon wait cannot consume the retry or extend its clock");
        Check(x.Service(retry,215,Read::Declined)==Result::Refused&&x.calls==2&&!x.created,
              "the one retry can also be refused");
        auto next=r195_tests::Next(later,later.name);
        Waiting third{next,250};
        Check(x.Service(third,250,Read::Ready)==Result::Wait&&third.nativeStartIssued&&x.calls==2&&!x.created&&
              third.arrival==100&&!x.played.lastSignedPlayback,"a second refusal leaves no third attempt");
        ++x.pair.attackerBody;
        Check(!x.Bind(third,260),"a spent retry cannot move");
    }
    Replay x(2);x.Seed(128);x.after=After::Constructor;
    Waiting original{x.Move(129),100};
    Check(x.Service(original,145,Read::Declined)==Result::Refused,"no action created at A");
    ++x.pair.attackerBody;
    Waiting proof{Proof(original.move),200};
    Check(x.Service(proof,200,Read::Ready)==Result::FreshPhase&&proof.copyRelocated&&proof.arrival==100&&
          x.calls==2&&x.created==1&&x.played.lastSignedPlayback==proof.move.serial,"proof at B creates exactly one action");
    auto end=proof.move;end.ended=true;++end.serial;
    Check(pd::CurrentHumanEnd(x.received,x.scope,end,x.pair)&&x.played.End(x.scope,end,x.pair),"retry has an exact END");
    x.received.move=end;
    Check(x.played.Finish(400,[]{return std::optional<pd::Action>{pd::Action{}};},
          [](pd::Action){return false;})==Result::Natural,"retried action released");
    auto fresh=x.Move(127);fresh.episode=fresh.serial=end.serial+1;
    Waiting swing{fresh,700};
    Check(x.Service(swing,700,Read::Declined)==Result::Refused&&!swing.copyRelocated,"new swing has fresh limits");
    ++x.pair.attackerBody;++fresh.serial;
    Waiting again{fresh,1200};
    Check(x.Service(again,1200,Read::Ready)==Result::Started&&again.arrival==700&&again.copyRelocated&&
          x.calls==4&&x.created==2,"fresh swing keeps its own retry after release");
    std::puts("PASS r798 B2 repeats, phases and proof at the same or moved copy, no third attempt, fresh swing after release");
}
inline void UncertainStarts(){
    for(auto after:{After::Unknown,After::CopyUnreadable,After::TargetUnreadable,After::CopyOnly,After::TargetOnly,
                    After::Fault,After::Positive,After::Created,After::Transient}){
        Replay x(2);x.Seed(128);x.after=after;
        Waiting first{x.Move(129),100};
        Check(x.Service(first,145,Read::Declined)==Result::Refused,"failed or uncertain submission");
        Waiting proof{Proof(first.move),215};
        Check(x.Service(proof,215,Read::Ready)==Result::Wait&&x.calls==1&&!x.played.lastSignedPlayback,
              "an unreadable, matching or ambiguous result is spent even after the controllers clear");
        Check(x.Service(proof,601,Read::Ready)==Result::Refused&&x.calls==1,"expiry cannot restore a spent request");
    }
    for(auto observation:{Read::Returned,Read::Playing,Read::CopyOnly,Read::TargetOnly}){
        Replay x(2);x.Seed(128);x.after=After::Selector;
        Waiting first{x.Move(129),100};
        Check(x.Service(first,145,Read::Declined)==Result::Refused,"retry eligible");
        Waiting proof{Proof(first.move),215};
        const auto result=x.Service(proof,215,observation);
        const bool adopted=observation==Read::Playing;
        Check(result==(adopted?Result::AlreadyPlaying:Result::Wait)&&x.calls==(observation==Read::Returned?2u:1u),
              "only exact independent playback or a pending return may own the action");
        auto repeat=proof.move;++repeat.serial;
        Waiting removed{repeat,245};
        const auto calls=x.calls;
        Check(x.Service(removed,245,Read::Removed)==Result::Wait&&x.calls==calls&&
              x.played.lastSignedPlayback==(adopted?proof.move.serial:0),"creation or observation survives removal");
    }
    std::puts("PASS r798 B2 unknown or occupied controller, script fault, positive result and created then removed action never reissue");
}
// The archived M026 messages and spacing are real. The binding, refusal,
// inventory, controller changes and copy move are supplied by this replay.
inline void RelocationWalk(Relocation seen,bool recheck,Id age,bool refused){
    Replay x(26);x.Seed(2);x.after=After::Selector;x.preview=true;
    const auto phase=[&](unsigned wire){
        auto m=x.Move(wire);
        if(refused)m.partnerRelative=standalone::paired_body::Anchor{{{1,0,0,1},{0,0,0,1}},2,47,29261,0};
        return m;
    };
    const auto original=x.pair;
    {
        Waiting p3{phase(3),100};
        Check(x.Service(p3,100,refused?Read::Declined:Read::Inventory)==(refused?Result::Refused:Result::Wait)&&
              x.calls==unsigned(refused)&&x.received.action->start.CanRetry()==refused,"M026 P3 at A");
        Waiting p4{phase(4),118};
        Check(x.Service(p4,118,Read::Inventory)==Result::Wait&&p4.arrival==100&&x.received.move.serial==4&&
              x.received.action==p3.humanAction&&p4.humanAction==p3.humanAction,"P4 waits at A with P3's strike");
        ++x.pair.attackerBody;
        x.relocation=seen;x.onRecheck=recheck;
        const auto result=x.Service(p4,160,Read::Inventory);
        const bool empty=seen==Relocation::Empty;
        Check(result==(empty?Result::Wait:Result::Ignore)&&p4.copyRelocated==empty&&
              x.received.pair==(empty?x.pair:original)&&x.received.move.serial==4&&
              x.relocationReads>=(recheck?3u:2u)&&x.calls==unsigned(refused),"P4 checks B before leaving the queue");
    }
    const bool match=seen==Relocation::Pair||seen==Relocation::Copy||seen==Relocation::Target;
    const bool uncertain=seen==Relocation::UnknownCopy||seen==Relocation::UnknownTarget;
    const bool spent=match||(refused&&uncertain);
    Check(x.received.action->start.played==spent,"P4 controller observation must survive removal");
    x.relocation=Relocation::Empty;x.onRecheck=false;
    Waiting p5{phase(5),100+age};
    const auto result=x.Service(p5,100+age,Read::Ready);
    const bool plays=!spent&&age<=500;
    Check(x.calls==unsigned(refused)+unsigned(plays)&&x.created==unsigned(plays)&&
          (x.played.lastSignedPlayback==5)==plays&&x.received.arrival==100&&
          (!plays||(result==Result::FreshPhase&&p5.copyRelocated&&x.played.confirmedPairEnemy==x.played.accepted)),
          "M026 P5 can use only an unspent request at B within the original deadline");
    if(spent){
        Check(result==Result::Ignore&&x.received.pair==original,"a spent strike cannot relocate on P5");
        x.pair=original;
        Waiting atA{phase(5),100+age};
        x.Service(atA,100+age,Read::Ready);
        Check(x.calls==unsigned(refused)&&!x.created&&!x.played.lastSignedPlayback,"returning to A cannot revive P5");
    }
}
inline void FailedRelocation(){
    for(bool refused:{true,false})for(bool recheck:{false,true})for(Id age:{272u,499u,500u,501u})
        for(auto seen:{Relocation::Pair,Relocation::Copy,Relocation::Target,Relocation::UnknownCopy,
                       Relocation::UnknownTarget,Relocation::Empty,Relocation::Other})
            RelocationWalk(seen,recheck,age,refused);
    std::puts("PASS r798 B3 M026 P3/P4/P5 at 0/18/272 ms, failed move at 60, both reads, either controller, 112 walks");
}
inline void IndependentStarts(){
    for(bool moved:{false,true}){
        Replay x(26);x.Seed(2);
        const auto a=x.pair;
        ++x.pair.attackerBody;
        x.relocation=Relocation::Target;x.onRecheck=true;
        {
            Waiting first{x.Move(3),100};
            Check(!x.Bind(first,100)&&x.received.move.serial==2&&x.received.pair==a,
                  "seeing the strike while checking the first move cannot publish a rejected binding");
        }
        x.relocation=Relocation::Empty;
        if(!moved)x.pair=a;
        Waiting repeat{x.Move(3),118};++repeat.move.serial;
        Check(x.Service(repeat,118,Read::Ready)==Result::Ignore&&!x.calls&&x.received.move.serial==2,
              "a discarded first binding must not lose the independent strike");
        ++repeat.move.performers->player.generation;
        Check(x.Service(repeat,120,Read::Ready)==Result::FreshPhase&&x.calls==1&&x.created==1,
              "the observation cannot spend a different signed player generation");
    }
    for(bool host:{true,false})for(auto state:{Read::Playing,Read::CopyOnly,Read::TargetOnly}){
        Replay x(26,host);x.Seed(2);
        Waiting p3{x.Move(3),100};
        const auto result=x.Service(p3,100,state);
        const bool adopted=state==Read::Playing;
        Check(result==(adopted?Result::AlreadyPlaying:Result::Wait)&&!x.calls&&p3.humanAction->start.played,
              "an independent start spends the strike before any request");
        if(!adopted)Check(x.Service(p3,112,Read::Ready)==Result::Wait&&!x.calls,"same entry after the action ends");
        Waiting p4{x.Move(4),118},p5{x.Move(5),372};
        Check(x.Service(p4,118,Read::Removed)==Result::Wait&&x.Service(p5,372,Read::Ready)==Result::Wait&&
              !x.calls&&!x.created&&x.played.lastSignedPlayback==(adopted?3u:0u),"a late phase cannot replay an ended strike");
    }
    std::puts("PASS r798 B3 independent pair or either performer before any request, removal and late phases on both seats");
}
inline void ActionHistory(){
    Replay x(2);x.Seed(128);
    Waiting initial{x.Move(129),100};
    Check(x.Service(initial,100,Read::Inventory)==Result::Wait,"initially no weapon");
    ++x.pair.attackerBody;
    Check(x.Service(initial,145,Read::Returned)==Result::Wait,"B returned an allocation, pending readback");
    const auto returned=initial.submitted.returned;
    Waiting proof{Proof(initial.move),215};
    Check(x.Service(proof,215,Read::Ready)==Result::Wait&&proof.submitted.returned==returned&&
          proof.nativeStartIssued&&proof.copyRelocated&&x.calls==1&&!x.played.lastSignedPlayback,
          "a different allocation of the right move cannot confirm the original return");
    Check(!x.Bind(initial,216),"the old entry cannot run after the proof takes over");
    Waiting duplicate{proof.move,217},stale{initial.move,217};
    Check(!x.Bind(duplicate,217)&&!x.Bind(stale,217),"duplicate proof and reordered original are refused");
    auto repeat=proof.move;++repeat.serial;
    Waiting again{repeat,220};
    Check(x.Service(again,220,Read::Playing,returned)==Result::FreshPhase&&x.calls==1&&
          again.arrival==100&&x.played.accepted==returned&&x.played.lastSignedPlayback==repeat.serial,
          "only the exact original allocation confirms through a repeat");
    auto advanced=r195_tests::Next(repeat,repeat.name);
    Waiting phase{advanced,230};
    Check(x.Service(phase,230,Read::Playing,returned)==Result::AlreadyPlaying&&phase.arrival==100&&
          x.calls==1&&phase.copyRelocated,"a confirmed phase can be observed without issuing or crediting a new start");
    auto end=repeat;end.ended=true;end.serial=advanced.serial+1;
    Check(!pd::CurrentHumanEnd(x.received,x.scope,end,x.pair),"stale END cannot retire the current phase");
    end=advanced;end.ended=true;++end.serial;
    Check(pd::CurrentHumanEnd(x.received,x.scope,end,x.pair)&&x.played.End(x.scope,end,x.pair),"exact END accepted");
    x.received.move=end;
    Check(x.played.Finish(400,[]{return std::optional<pd::Action>{pd::Action{}};},
          [](pd::Action){return false;})==Result::Natural,"native release observed");
    auto next=x.Move(127);next.episode=next.serial=end.serial+1;
    Waiting fresh{next,700};
    Check(x.Service(fresh,700,Read::Inventory)==Result::Wait&&!fresh.copyRelocated&&!fresh.nativeStartIssued,
          "the new action has its own limits");
    ++x.pair.attackerBody;
    Check(x.Service(fresh,1200,Read::Ready)==Result::Started&&fresh.copyRelocated&&fresh.arrival==700&&x.calls==2,
          "a new action after release may move and start once at its own deadline");

    Replay y(2);y.Seed(128);
    Waiting original{y.Move(129),100};
    Check(y.Service(original,110,Read::Issued)==Result::Wait,"issued start still pending");
    auto same=original.move;++same.serial;
    Waiting observation{same,130};
    Check(y.Service(observation,130,Read::Ready)==Result::Wait&&y.calls==1,"repeat retains the pending issue");
    auto delayed=Proof(original.move);++delayed.serial;
    Waiting linked{delayed,145};
    Check(y.Service(linked,145,Read::Ready)==Result::Wait&&linked.arrival==100&&y.calls==1,
          "proof can name the original serial across a repeat");
    ++y.pair.attackerBody;
    Check(!y.Bind(linked,150),"even an unused transfer cannot follow an issued start");
    --y.pair.attackerBody;
    Check(y.Service(linked,601,Read::Ready)==Result::Refused&&y.calls==1,"the pending issue expires with its origin");
    for(bool proofFirst:{false,true}){
        Replay z(2);z.Seed(128);
        Waiting stage{z.Move(129),100};
        Check(z.Service(stage,100,Read::Inventory)==Result::Wait,"unspent action");
        auto follow=proofFirst?Proof(stage.move):r195_tests::Next(stage.move,stage.move.name);
        ++z.pair.attackerBody;
        Waiting moved{follow,599};
        Check(z.Service(moved,599,Read::Inventory)==Result::Wait&&moved.arrival==100&&moved.copyRelocated,
              "first transfer may occur on late proof or a same-action phase");
        Check(!z.Bind(stage,599),"older queued observation cannot reuse the transfer");
        auto tail=r195_tests::Next(follow,follow.name);
        Waiting last{tail,600};
        ++z.pair.attackerBody;
        Check(!z.Bind(last,600)&&z.received.move==follow,"later phase refuses a second transfer");
        --z.pair.attackerBody;
        Check(z.Service(last,600,Read::Ready)==Result::FreshPhase&&z.calls==1&&last.arrival==100,
              "first start still allowed on the verified copy at 500 ms");
    }
    Replay overlap(2);overlap.Seed(127);
    Waiting older{overlap.Move(128),100},later{overlap.Move(129),110};
    Check(overlap.Bind(older)&&overlap.Bind(later,110),"two different actions can wait together");
    ++overlap.pair.attackerBody;
    Check(overlap.Bind(later,120),"P129 moved to B");
    const auto b=overlap.pair;
    ++overlap.pair.attackerBody;
    Waiting late{Proof(later.move),140};
    Check(overlap.Bind(older,130)&&overlap.received.pair==b&&!overlap.Bind(late,140),
          "an older queued move to C cannot change P129's binding behind its back");
    Replay updated(2);updated.Seed(128);
    auto anchored=updated.Move(129);
    anchored.partnerRelative=Proof(anchored).partnerRelative;
    anchored.partnerRelative->firstPhase=anchored.phase.index;anchored.partnerRelative->proofOf=0;
    Waiting issued{anchored,100};
    Check(updated.Service(issued,110,Read::Declined)==Result::Refused,"declined on the first signed tracks");
    auto changed=r195_tests::Next(anchored,anchored.name);
    ++changed.performers->infected.clip;++changed.partnerRelative->firstPhase;
    Waiting changedTrack{changed,150};
    Check(updated.Service(changedTrack,150,Read::Ready)==Result::Wait&&updated.calls==1&&changedTrack.arrival==100,
          "a victim track update leaves the same player generation's issue spent");
    std::puts("PASS r798 B1 duplicate and reordered receipts, returned allocation, same-action phases, stale END and fresh release");
}
inline void ProofIdentity(){
    for(unsigned change=0;change<10;++change){
        Replay x(2);x.Seed(128);Waiting original{x.Move(129),100};
        Check(x.Service(original,100,Read::Inventory)==Result::Wait,"bound human action");
        auto proof=Proof(original.move);
        const auto pair=x.pair;
        switch(change){
        case 0:++x.pair.defenderBody;break;
        case 1:++x.pair.defender.handle.generation;break;
        case 2:++x.pair.attacker.handle.generation;break;
        case 3:++x.pair.enemy.book;break;
        case 4:++proof.phase.root;break;
        case 5:++proof.performers->player.generation;break;
        case 6:++proof.performers->infected.clip;break;
        case 7:--proof.partnerRelative->proofOf;break;
        case 8:proof.performers->player.role=1;proof.performers->infected.role=0;break;
        case 9:x.host=false;break;
        }
        Waiting bad{proof,145};
        Check(!x.Bind(bad,145)&&x.received.move==original.move&&x.received.pair==pair&&!x.calls,
              "changed target, identity, owner, role, root or proof cannot take over an action");
        x.pair=pair;x.host=true;
        Waiting good{Proof(original.move),150};
        Check(x.Service(good,150,Read::Ready)==Result::FreshPhase&&x.calls==1&&good.arrival==100,
              "a rejected proof cannot spend a valid action");
    }
    std::puts("PASS r798 B1 late proof verifies the original life, generation, seat, roles, tracks, root and serial");
}
inline void Priority(){
    Replay x(2);const auto a=x.Move(129),b=x.Move(130);
    const standalone::guest_combat::Actor physical{{0x9000,11},30};
    const pd::Action enemy{0x8000,101,{},5};
    const sp::Target target{a.spawner,a.ordinal,a.guestId,a.hostId};
    for(unsigned k=0;k<13;++k){
        auto decisions=std::make_unique<sp::Decisions>();decisions->Route(x.scope,true);
        auto edge=pd::ContestEdge(a,x.pair,physical,enemy,true);
        const auto decide=[&](pd::Move m,sp::Edge e,Id enemyStart){
            return decisions->Decide(x.scope,target,m.serial,m.episode,m.phase.index,m.name,7,enemy.name,enemyStart,350,12,e);
        };
        const auto expected=k==1||k==2?sp::Winner::Enemy:k==3?sp::Winner::Unknown:sp::Winner::Partner;
        decisions->Received(x.scope,target,a.episode,a.phase.index,a.name,105,0,k==3?0:5);
        const auto first=decide(a,edge,k==1?100:k==2?90:120);
        Check(first.winner()==expected,"earliest proven order, enemy tie, unknown preserves physical");
        if(k==3)continue;
        auto changed=edge;
        if(k==4)++changed.tracks.targetGeneration;
        if(k==5)++changed.tracks.playerClip;
        if(k==6)++changed.root;
        if(k==7)++changed.previous;
        if(k>=4&&k<=7)Check(decide(a,changed,90).winner()==sp::Winner::Unknown,"repeat needs exact signed action");
        Check(decide(a,edge,k?190:80)==first,"exact repeat keeps first timestamps");
        ++x.pair.attackerBody;
        auto next=pd::ContestEdge(b,x.pair,physical,enemy,true);
        if(k==8)++next.identity.physicalGeneration;
        if(k==9)++next.identity.copyId;
        if(k==10)++next.identity.targetBody;
        if(k==11)++next.identity.generation;
        if(k==12)++next.identity.action;
        decisions->PlayerEnded(x.scope,target,a.episode,a.serial-1,a.phase.index,a.name,edge.root);
        decisions->Received(x.scope,target,b.episode,b.phase.index,b.name,305,0,5);
        const auto result=decide(b,next,200);
        Check(result.winner()==(k>=8?sp::Winner::Enemy:expected)&&
              result.partnerStart==(k>=8?300:first.partnerStart),"next signed phase inherits only the same fight");
    }
    std::puts("PASS r798 exact human comparison, phase continuation, tie, unknown order, action and actor turnover");
}
inline void Run(){Cases();Boundaries();LateProof();DeclinedStarts();RetryMessages();UncertainStarts();FailedRelocation();IndependentStarts();ActionHistory();ProofIdentity();Priority();}
}
