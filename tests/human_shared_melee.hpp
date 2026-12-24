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
enum class Read { Wait, Inventory, Returned, Issued, Physical, Playing, Ready };
struct Replay : r195_tests::Observer {
    unsigned sample;
    bool host;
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
        return pd::PrepareSignedStage(played,h,r,received,skipped,[&](const pd::Replay&,Id arrival){
            return proof&&rule::InWindow(arrival,now);
        });
    }
    Result Service(Waiting& h,Id now,Read state){
        if(!Bind(h,now))return pd::RejectedStage(h);
        auto r=Request(h);
        const pd::Action action{0x50000+h.move.serial,h.move.name,{},177};
        return pd::PlaySignedStage(played,h,r,[&](const pd::Action& expected){
            ++reads;
            pd::StageSample s{};
            s.rolesVerified=true;
            if(state==Read::Physical)s.decision={rule::Branch::Preserve,"physical fight",pair.enemy.id,{},"target"};
            else if(state==Read::Wait||(expected.instance&&state==Read::Returned))
                s.decision={rule::Branch::Wait,"unverified reach or readback"};
            else if(state==Read::Playing||expected.instance){
                s.player=s.playing=action;s.decision={rule::Branch::A,"confirmed allocation"};
            }else s.decision={rule::Branch::C,"controllers clear"};
            return s;
        },[&](pd::Action){
            if(state==Read::Inventory){
                r.refusal="copy best melee weapon unavailable";
                return standalone::victim_roots::Submission{{},true};
            }
            ++calls;h.nativeStartIssued=true;r.acceptedAt=now;
            return standalone::victim_roots::Submission{state==Read::Issued?pd::Action{}:action,true};
        },[&]{return now;},[](const pd::StageSample&){});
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
inline void Run(){Cases();Boundaries();Priority();}
}
