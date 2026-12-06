#pragma once
#include "../src/victim_roots.hpp"

namespace r88_swing_tests {
namespace ml=standalone::r97_melee;
namespace vr=standalone::victim_roots;
using Id=vr::Id;
using Packet=std::vector<std::uint8_t>;
constexpr Id Opening=0xbcb3723ffe2af5a5ULL,Strike=0x5771dde51b8a3c62ULL;
constexpr Id OwnerMs=969,ObserverMs=891;

struct Endpoint {
    bool host;
    Id scope,now;
    unsigned encounter=4;
    ml::Messages wire{true};
    nr_enemy::Link Link()const{return {111,222,6,encounter,now,true,host,true};}
    std::vector<Packet> Send(bool advertise=true){
        std::vector<Packet> packets;
        auto sign=[](auto data){return encounter_join::Hmac(encounter_join::Digest{},data);};
        auto collect=[&](auto bytes){packets.emplace_back(bytes.begin(),bytes.end());return true;};
        wire.Send(Link(),scope,now,sign,collect,advertise);
        return packets;
    }
    void Receive(const Packet& p){
        auto verify=[](auto data,auto mac){
            const auto digest=encounter_join::Hmac(encounter_join::Digest{},data);
            return std::equal(mac.begin(),mac.end(),digest.begin());
        };
        Check(wire.Receive(p,Link(),scope,now,verify),"victim transport recognized the test packet");
    }
    ml::Move TakeOne(){
        ml::Move result{},extra{};
        Check(wire.Take(scope,now,result)&&!wire.Take(scope,now,extra),"deliver the signed move once");
        return result;
    }
};
inline ml::Move OpeningMove(){
    ml::Move m{};m.spawner=standalone::runner_swing::Spawner;m.hostId=61;m.guestId=72;
    m.npcAttacks=true;m.name=Opening;return m;
}
inline ml::Move Deliver(Endpoint& sender,Endpoint& receiver,const ml::Move& m,bool advertise){
    Check(sender.wire.Publish(sender.scope,sender.now,m)!=0,"publish the measured move");
    for(const auto& p:sender.Send(advertise)){receiver.Receive(p);receiver.Receive(p);}
    const auto result=receiver.TakeOne();
    for(const auto& p:receiver.Send(advertise)){sender.Receive(p);sender.Receive(p);}
    return result;
}
inline void Wire(bool host){
    Endpoint a{host,11,100000},b{!host,17,8000};
    const auto adverts=b.Send();
    Check(adverts.size()==1&&adverts.front().size()==72&&adverts.front()[6]==2,"signed standalone capability");
    auto broken=adverts.front();broken.back()^=1;a.Receive(broken);
    auto m=Deliver(a,b,OpeningMove(),false);
    auto end=m;end.ended=true;end.playedMs=OwnerMs;
    auto invalid=m;invalid.playedMs=OwnerMs;
    Check(!a.wire.Publish(a.scope,a.now,invalid),"a windup cannot carry an ending time");
    auto other=end;other.spawner=123;
    Check(!a.wire.Publish(a.scope,a.now,other),"other archetypes cannot borrow runner timing");
    other=end;other.partnerTarget=true;
    Check(!a.wire.Publish(a.scope,a.now,other),"a target offer cannot carry an ending time");
    Check(Deliver(a,b,end,false).playedMs==0,"unadvertised or corrupt capability preserves the legacy ending");
    a.Receive(adverts.front());a.Receive(adverts.front());
    Check(a.wire.wireAcknowledged==2,"capability did not acknowledge a move");
    m=Deliver(a,b,OpeningMove(),false);
    auto strike=m;strike.phase={Opening,Opening,1};strike.name=Strike;
    strike=Deliver(a,b,strike,false);
    end=strike;end.ended=true;end.playedMs=OwnerMs;
    Check(a.wire.Publish(a.scope,a.now,end)!=0,"queue measured ending once");
    auto changed=end;++changed.playedMs;
    Check(!a.wire.Publish(a.scope,a.now,changed),"retries preserve the first measured duration");
    const auto tx=a.Send(false);Check(tx.size()==1,"one signed duration packet");
    b.Receive(tx[0]);b.Receive(tx[0]);const auto got=b.TakeOne();
    Check(got.playedMs==OwnerMs&&got.phase==strike.phase&&got.name==Strike,"strike ending retains its opening duration");
    for(const auto& p:b.Send(false))a.Receive(p);
    ++a.scope;++b.scope;++a.encounter;++b.encounter;
    a.Receive(adverts.front());
    m=Deliver(a,b,OpeningMove(),false);
    end=m;end.ended=true;end.playedMs=OwnerMs;
    Check(Deliver(a,b,end,false).playedMs==0,"a prior encounter capability cannot affect a new peer");
    // A lost first capability is advertised again independently of gameplay messages.
    b.now+=2001;
    for(const auto& p:b.Send())a.Receive(p);
    m=Deliver(a,b,OpeningMove(),false);end=m;end.ended=true;end.playedMs=OwnerMs;
    Check(Deliver(a,b,end,false).playedMs==OwnerMs,"freshly negotiated duration after a new encounter");
}
enum class Outcome {Matching,Natural,Replaced,Later,NewOpening,Expired,Legacy};
inline void Playback(Outcome mode,bool host){
    using R=vr::EndResult;
    vr::Pair pair{};pair.enemy.spawner=standalone::runner_swing::Spawner;
    pair.enemy.id=host?61:72;pair.peer=host?72:61;pair.attackerBody=111;pair.defenderBody=222;
    vr::HostRoot mirror{};
    auto m=OpeningMove();m.episode=m.serial=3;
    auto now=Id{90000};const Id start=now+7;
    vr::Action windup{1001,Opening,{19,2,3}},strike{1002,Strike,{19,3,3}},live=windup;
    unsigned cancels{};
    auto apply=[&](const ml::Move& move,vr::Action selected={},vr::Action witness={}){
        return mirror.Apply(14,move,pair,[&]{return vr::Submission{selected,false,start};},
            [&]{return std::optional<vr::Action>{live};},[&](const vr::Action& wanted){
                Check(wanted.Matches(live),"cancel only the verified current action");++cancels;return R::Ended;
            },witness,now);
    };
    apply(m,windup);Check(mirror.startedAt==start,"time from the native opening");
    now=start+469;
    if(mode!=Outcome::Later){
        ++m.serial;m.name=Strike;m.phase={Opening,Opening,1};
        apply(m,strike);Check(mirror.action==strike&&mirror.startedAt==start,"the strike keeps the original opening time");
    }
    live=strike;
    auto end=m;++end.serial;end.ended=true;end.playedMs=mode==Outcome::Legacy?0:OwnerMs;
    now=start+ObserverMs;
    const auto result=apply(end,{},mode==Outcome::Later?strike:vr::Action{});
    if(mode==Outcome::Legacy){Check(result==R::Ended&&cancels==1,"legacy untimed end");return;}
    Check(result==R::Held&&!cancels,"hold the matching action at the School 891 ms readback");
    Check(apply(end)==R::Held&&!cancels,"repeated end cannot restart the remaining duration");
    ml::Move due{};
    Check(!mirror.TakeDue(14,start+OwnerMs-1,due),"the copy can play the remaining 78 ms");
    if(mode==Outcome::NewOpening){
        auto next=OpeningMove();next.serial=next.episode=14;
        live={2000,Opening,{91,0,7}};apply(next,live);
        Check(mirror.action==live&&!mirror.TakeDue(14,start+OwnerMs,due)&&!cancels,"new swing supersedes the prior held end");
        return;
    }
    if(mode==Outcome::Expired){
        Check(!mirror.TakeDue(14,start+OwnerMs+501,due)&&mirror.closed&&!cancels,"stale held end cannot cancel");
        return;
    }
    if(mode==Outcome::Natural)live={};
    if(mode==Outcome::Replaced)live={2000,Strike,{42,3,3}};
    now=start+OwnerMs;
    Check(mirror.TakeDue(14,now,due)&&due.playedMs==OwnerMs,"owner duration reached on observer clock");
    const auto actual=apply(due);
    if(mode==Outcome::Natural)Check(actual==R::AlreadyEnded&&!cancels,"natural School ending stays finished");
    else if(mode==Outcome::Replaced)Check(actual==R::NewerKept&&!cancels,"a different target or sequence keeps its action");
    else Check(actual==(mode==Outcome::Later?R::LaterEnded:R::Ended)&&cancels==1,"matching action ends once at the deadline");
    Check(apply(due)==R::Unrelated&&!mirror.TakeDue(14,now,due),"the same completed ending cannot run again");
}
inline void Units(){
    for(const bool host:{false,true}){
        Wire(host);
        for(const auto outcome:{Outcome::Matching,Outcome::Natural,Outcome::Replaced,Outcome::Later,
                                Outcome::NewOpening,Outcome::Expired,Outcome::Legacy})Playback(outcome,host);
    }
    std::cout<<"PASS r88 School runner end at 969 vs 891 ms on both roles, natural end, new target and legacy peer\n";
}
}
