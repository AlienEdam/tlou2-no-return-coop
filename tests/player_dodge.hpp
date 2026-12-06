#pragma once
#include "../src/player_dodge.hpp"

namespace r53_dodge_tests {
namespace pd=standalone::player_dodge;
namespace ml=standalone::r97_melee;
using pd::Id;
using pd::Move;
using pd::Action;
using pd::Result;
inline Move Opening(Id enemy,Id localEnemy){
    Move m{};m.hostId=enemy;m.guestId=localEnemy;m.spawner=127;m.ordinal=3;m.name=ml::PlayerDodgeRoot;return m;
}
struct Stock {
    pd::Mirror mirror;
    pd::Pair actors{};
    Action current{};
    unsigned starts{},adopted{},cancels{};
    Id clock{1000},localChain{22};
    Result Apply(const Move& m){
        auto r=mirror.StartOrAdvance(7,clock,m,actors,[&]{return std::optional(current);},[&](Action previous){
            ++starts;
            Action result{100+starts,m.name,{localChain,previous.instance?previous.lineage.step+1:0,3}};
            current=result;return result;
        },[&]{return clock;});
        if(r==Result::AlreadyPlaying)++adopted;
        return r;
    }
    Result Finish(Id now){
        return mirror.Finish(now,[&]{return std::optional(current);},[&](Action exact){
            Check(exact.Matches(current),"the exact local action is still running");++cancels;current={};return true;
        });
    }
};
inline void Units(){
    auto root=Opening(31338,508);root.episode=10;Move left{},back{},counter{};
    Check(pd::Next(root,ml::DodgeLeft,left)&&pd::Next(root,ml::DodgeBack,back)&&pd::Next(back,ml::DodgeBackCounter,counter),"recorded Jackson branches");
    Move rejected{};Check(!pd::Next(left,ml::DodgeBackCounter,rejected)&&!pd::Next(root,4444,rejected),"unrelated actions cannot be requested");
    auto forged=left;forged.npcAttacks=true;Check(!ml::ValidPlayerDodge(forged),"enemy-owned packets cannot start a player dodge");
    Stock s;Check(s.Apply(left)==Result::Ignore&&s.Apply(root)==Result::Started,"native root precedes every direction");
    auto identity=s.actors;++s.actors.defender.handle.generation;
    Check(s.Apply(left)==Result::Ignore,"a replaced enemy cannot borrow the move");s.actors=identity;
    s.current={202,ml::DodgeForwardLeft,{s.localChain,1,3}};
    Check(s.Apply(left)==Result::Advanced&&s.current.name==ml::DodgeLeft,"a source-selected left replaces the receiver's provisional forward");
    Check(s.Apply(left)==Result::Ignore&&s.starts==2,"duplicate left has one native start");
    auto end=left;end.ended=true;end.playedMs=562;
    Check(s.mirror.End(7,end,s.actors)&&s.Finish(1266)==Result::Held&&!s.cancels,"recorded 562 versus 266 ms is deferred");
    ++s.current.lineage.context;
    Check(s.Finish(1555)==Result::Newer&&!s.cancels,"a later move survives the retried end");
    Stock backCopy;s=backCopy;Check(s.Apply(root)==Result::Started,"fresh root");
    s.current={203,ml::DodgeBack,{s.localChain,1,3}};
    Check(s.Apply(back)==Result::AlreadyPlaying&&s.starts==1&&s.Apply(counter)==Result::Advanced,"matching local back is adopted before the recorded counter");
    end=counter;end.ended=true;end.playedMs=562;
    Check(s.mirror.End(7,end,s.actors)&&s.Finish(1531)==Result::Held&&s.Finish(1532)==Result::Ended&&s.cancels==1,"same action releases at the owner's elapsed time with the measured 30 ms tolerance");
    Check(!s.mirror.End(7,end,s.actors)&&s.Finish(1600)==Result::Ignore,"repeated END cannot cancel twice");
    Check(!pd::HasPlayed(1000,1199,0)&&pd::HasPlayed(1000,1200,0),"minimum local play is 200 ms");
    Stock dead;dead.Apply(root);dead.Apply(left);auto finished=left;finished.ended=true;
    dead.mirror.End(7,finished,dead.actors);dead.current={};
    Check(dead.Finish(1100)==Result::Natural&&!dead.cancels,"local natural end needs no cancel");
    pd::Pair actors{};actors.attacker.handle={100,3,0};actors.defender.id=42;actors.defenderBody=500;
    const auto contact=[&](auto source,Id victim,Id applying,Id issuing,unsigned type,float amount){
        return pd::OwnsMeleeContact(actors,source,victim,applying,800,issuing,type,amount);
    };
    auto partner=actors.attacker.handle,physical=partner,recycled=partner;physical.slot=95;++recycled.generation;
    Check(contact(partner,500,0,0,1,10)&&!contact(physical,500,0,0,1,10)&&!contact(recycled,500,0,0,1,10)
        &&!contact(partner,502,0,0,1,10)&&!contact(partner,500,42,0,1,10)&&!contact(partner,500,0,800,1,10)
        &&!contact(partner,500,0,0,0,10),"the duplicate counter contact is scoped to the copy, its target and a local stock melee debit");
    using R=standalone::melee_query::Reading;using O=pd::Occupancy;
    Check(pd::WhoIsFighting(91,92,42,R{1,92,42,true},R{2,42,92,true})==O::Ready
        &&pd::WhoIsFighting(91,92,42,R{1,92,42,true},R{2,42,91,true})==O::OtherFight
        &&pd::WhoIsFighting(91,92,42,R{1,92,99,true},R{})==O::OtherFight
        &&pd::WhoIsFighting(91,92,42,R{1,0,0,true},R{})==O::Unknown,
        "a simultaneous attack on the physical player and a third-party fight are preserved");
    std::cout<<"PASS r53 player dodge directions, action ownership and peer-relative end timing\n";
}
inline void Endpoint(bool guest,unsigned port,std::string_view profile){
    const bool guestOwner=profile=="guest-counter";
    const bool natural=profile=="host-natural",changed=profile=="host-changed",held=profile=="host-held";
    Check(guestOwner||natural||changed||held,"known Jackson dodge comparison");
    const bool source=guestOwner==guest;const Id hostId=guestOwner?58866:natural?58933:changed?58884:31338;
    // Only the counter's guest-local entity ID is established by the paired trace.
    auto m=Opening(hostId,guestOwner?54788:hostId+100);
    const Id direction=natural||guestOwner?ml::DodgeBack:ml::DodgeLeft;
    const unsigned played=guestOwner?0:natural?656:changed?563:562;
    WSADATA data{};Check(!WSAStartup(MAKEWORD(2,2),&data),"dodge fixture WinSock");
    ej::Udp udp(ej::MakeAddress(L"127.0.0.1",port+(guest?2:1)));const auto peer=ej::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    const auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
    const auto verify=[&](auto bytes,auto mac){const auto expected=sign(bytes);return std::equal(mac.begin(),mac.end(),expected.begin());};
    ml::Messages stream(ml::Stream::PlayerDodges);Stock s;unsigned count{};bool dropped{},observedHold{};Id done{};
    const auto began=GetTickCount64();const unsigned total=3;
    while(GetTickCount64()-began<5000){
        const auto now=GetTickCount64();const auto link=r42_root_tests::Link(!guest,now);
        std::array<std::uint8_t,256> bytes{};sockaddr_in from{};
        for(int n=udp.Receive(from,bytes);n>=0;n=udp.Receive(from,bytes))
            Check(peer.Same(from)&&stream.Receive(std::span(bytes).first(n),link,7,now,verify),"two signed dodge endpoints");
        if(source&&count<total&&now-began>=280+count*75){
            if(count==0)m.episode=stream.Publish(7,now,m);
            else{
                if(count==1||guestOwner){Move next{};Check(pd::Next(m,count==1?direction:ml::DodgeBackCounter,next),"stock directional/counter branch");m=next;}
                else{m.ended=true;m.playedMs=played;}
                Check(stream.Publish(7,now,m)==m.episode,"same scoped dodge episode");
            }
            Check(m.episode!=0,"scoped player episode");++count;
        }
        Move sent{};
        while(stream.Take(7,now,sent)){
            Check(!source&&sent.hostId==m.hostId&&sent.guestId==m.guestId&&sent.spawner==m.spawner&&sent.ordinal==m.ordinal,"same enemy pair across both PCs");
            if(!count)Check(s.Apply(sent)==Result::Started,"native root reached receiving player copy");
            else if(!sent.ended){
                if(count==1)s.current={222,guestOwner?ml::DodgeForwardRight:ml::DodgeForwardLeft,{s.localChain,1,3}};
                Check(s.Apply(sent)==Result::Advanced,"locally chosen forward yields to the actual direction or counter");
            }else{
                Check(sent.playedMs==played&&s.mirror.End(7,sent,s.actors),"terminal preserves source's played duration");
                if(natural)s.current={};
                if(changed)++s.current.lineage.context;
                const auto first=s.Finish(1266);observedHold=first==Result::Held;
                Check(natural?first==Result::Natural:changed?first==Result::Newer:observedHold,"measured Jackson terminal order");
                if(held){++s.current.lineage.context;Check(s.Finish(1562)==Result::Newer,"new move begins before the held end retries");}
            }
            ++count;
        }
        const auto tx=[&](auto packet){
            if(!source&&!dropped&&packet.size()==72){dropped=true;return true;}
            Check(udp.Send(peer,packet)&&udp.Send(peer,packet),"duplicate signed dodge datagrams");return true;
        };
        stream.Send(link,7,now,sign,tx);
        if(count==total&&(!source||stream.wireAcknowledged==total)){
            if(!done)done=now;
            if(now-done>=225){
                Check(source||(s.starts==(guestOwner?3u:2u)&&s.cancels==0),"each observed stage commits once with no unrelated cancellation");
                std::cout<<"{\"source\":"<<(source?"true":"false")<<",\"enemy\":"<<hostId<<",\"phases\":"<<count<<",\"nativeStarts\":"<<s.starts
                  <<",\"held\":"<<(observedHold?"true":"false")<<",\"sourceDuration\":"<<played<<",\"direction\":"<<direction<<",\"cancelled\":"<<s.cancels<<"}\n";return;
            }
        }
        Sleep(3);
    }
    throw std::runtime_error("player dodge endpoints failed to converge");
}
}
