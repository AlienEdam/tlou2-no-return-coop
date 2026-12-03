#pragma once
#include "tests_r42_victim_roots.hpp"

namespace r51_combo_tests {
namespace vr=standalone::victim_roots;
namespace ml=standalone::r97_melee;
using vr::Id;
constexpr std::array<Id,4> Moves{0x5ddbc369556b8ed2ULL,0xdfa2ba6576015fd1ULL,0xfdeb2005dd285053ULL,0x7cd5306369fc0f4fULL};
constexpr std::array<unsigned,5> Milliseconds{0,484,1000,1719,2062};
constexpr Id HostChain=0x1a00000000ULL,GuestChain=0x1e00000000ULL;
constexpr Id OtherFighter=58853;
inline nr_enemy::View View(bool host){
    auto v=r42_root_tests::View(host);v.key.id=host?58866:54788;v.peerId=host?54788:58866;return v;
}
inline ml::Move Opening(){
    return ml::ActionOf(View(false),r42_root_tests::Link(false,100),Moves.front(),true,false);
}
inline vr::Pair Actors(){
    vr::Pair p{};p.enemy=View(true).key;p.peer=View(true).peerId;p.attackerBody=501;p.defenderBody=502;return p;
}
struct Receiver {
    alignas(16) std::array<std::array<std::byte,0xd30>,4> actions{};
    alignas(16) std::array<std::byte,0x400> desc{};
    vr::Action live{};unsigned calls{};
    template<class T>void Put(std::byte* addr,const T& val){std::memcpy(addr,&val,sizeof val);}
    vr::Submission Submit(const ml::Move& m,const vr::Action& previous){
        const auto i=m.phase.index;
        Check(i<actions.size()&&m.name==Moves[i],"the local retail descriptor must describe the recorded phase");
        vr::Replay request{};request.move=m;request.pair=Actors();
        const vr::Descriptor d{m.name,request.pair.attackerBody,request.pair.defenderBody};
        const vr::Lineage sentinel{};Put(desc.data()+0x3c0,sentinel);
        const auto invoke=[&]{
            vr::Lineage selected{};std::memcpy(&selected,desc.data()+0x3c0,sizeof selected);
            const vr::Lineage local{HostChain,i,7};
            Check(i?selected==local:!selected.Valid(),"each continuation borrows only the receiver's own local action lineage");
            Put(actions[i].data()+0xd18,local);++calls;
            return reinterpret_cast<std::uintptr_t>(actions[i].data());
        };
        const auto native=[&]{
            if(!i)return invoke();
            return vr::CommitPhase(reinterpret_cast<std::uintptr_t>(desc.data()),previous,[&]()->std::optional<vr::Action>{return live;},invoke);
        };
        vr::CommitSelected(request,d,[]{return true;},native);
        vr::Lineage restored{};std::memcpy(&restored,desc.data()+0x3c0,sizeof restored);
        Check(restored==sentinel,"the engine's temporary descriptor is restored after dispatch");
        if(request.result.instance)live=request.result;
        return {request.result,false};
    }
};
inline ml::Move Next(const ml::Move& current,unsigned index){
    const vr::Action last{100+index-1,Moves.at(index-1),{GuestChain,index-1,9}};
    const vr::Action accepted{100+index,Moves.at(index),{GuestChain,index,9}};
    ml::Move advanced{};
    Check(vr::AdvanceOwner(current,last,accepted.lineage,accepted,advanced),"only a stock continuation committed on physical P2 can advance the episode");
    return advanced;
}
inline void Units(){
    auto root=Opening();root.episode=root.serial=1;auto step=Next(root,1);
    const vr::Action guestStart{100,Moves[0],{GuestChain,0,9}};
    const vr::Action guestNext{101,Moves[1],{GuestChain,1,9}};
    ml::Move out{};
    for(auto bad:std::array{vr::Lineage{GuestChain,2,9},vr::Lineage{GuestChain,1,8},vr::Lineage{HostChain,1,9},vr::Lineage{}}){
        Check(!vr::AdvanceOwner(root,guestStart,bad,guestNext,out),"different branches, contexts and skipped steps cannot borrow a guest attack");
    }
    Check(!ml::ValidVictimPhase(ml::Move{})&&ml::ValidVictimPhase(step),"only known ordinary enemy moves qualify");
    auto hostProposal=step;hostProposal.partnerTarget=true;Check(!ml::ValidVictimPhase(hostProposal),"P1 cannot propose continuation phases");
    auto wrongFirst=step;wrongFirst.phase.previous=Moves[3];Check(!ml::ValidVictimPhase(wrongFirst),"first continuation must follow its root");
    Receiver engine;vr::HostRoot mirror;auto p=Actors();unsigned cancels{};
    const auto apply=[&](const ml::Move& m,const vr::Pair& pair){
        return mirror.Apply(2,m,pair,[&]{return engine.Submit(m,mirror.action);},[&]{return engine.live;},
            [&](vr::Action a){Check(a.Matches(engine.live),"cancel must refer to the exact receiver action");++cancels;return vr::EndResult::Ended;});};
    apply(step,p);Check(!engine.calls,"orphan phase does not fabricate a root");
    apply(root,p);apply(root,p);Check(engine.calls==1,"duplicated native root is replayed once");
    auto skipped=Next(step,2);apply(skipped,p);
    auto recycled=p;++recycled.defender.handle.generation;apply(step,recycled);
    const auto accepted=engine.live;++engine.live.lineage.context;apply(step,p);engine.live=accepted;
    Check(engine.calls==1,"a missing preceding phase, a replaced target or a reowned receiver action cannot accept a continuation");
    apply(step,p);apply(step,p);Check(engine.calls==2&&mirror.stage==1,"a single adjacent stock action is admitted once");
    auto end=step;end.ended=true;engine.live={OtherFighter,Moves[1],{HostChain,1,42}};
    Check(apply(end,p)==vr::EndResult::NewerKept&&!cancels,"the guest's END preserves a counter even with the same move name");
    Check(!vr::SameEnemy(root,View(false),true),"a wrong side's local enemy identity cannot supply a phase");
    unsigned stops{};
    const auto stop=[&]{++stops;return true;};
    Check(vr::EndForPair({Moves[3],502,OtherFighter,true},58866,502,stop)==vr::EndResult::NewerKept&&
          vr::EndForPair({Moves[3],OtherFighter,502,true},58866,502,stop)==vr::EndResult::NewerKept&&
          vr::EndForPair({},58866,502,stop)==vr::EndResult::Refused&&!stops,
          "a counter owned by P2 or another attacker survives even while the original runner still holds its old action");
    Check(vr::EndForPair({Moves[3],58866,502,true},58866,502,stop)==vr::EndResult::Ended&&stops==1,
          "only the original runner's remaining strike can be ended");
    Check(ml::NpcInReach(vr::RunningSwingEntry,{0,0,0},{3.1f,0,0})&&!ml::NpcInReach(vr::IdleTell,{0,0,0},{3.1f,0,0}),
          "the three-metre running entry has its authored approach distance");
    auto v=View(false);vr::GuestTarget focus{};
    const std::array<standalone::guest_combat::Actor,2> players{};
    focus.Observe(v,7,1000,{},players,false,0,0);
    Check(!focus.Recent(v,7,1001,0)&&!vr::WantsLocal(v,OtherFighter,0,false),"fighting another enemy alone cannot invent a second attacker");
    focus.Observe(v,7,1000,{},players,true,0,0);
    Check(vr::WantsLocal(v,OtherFighter,0,false,focus.Recent(v,7,1001,0))&&!focus.Recent(v,8,1001,0)&&!focus.Recent(v,7,1251,0),
        "a second enemy explicitly targeting P2 gets a bounded independent opportunity");
    focus.Observe(v,7,1000,{},players,false,1050,23);
    auto replaced=v;++replaced.peerId;
    Check(focus.Recent(v,7,1049,23)&&!focus.Recent(v,7,1050,23)&&!focus.Recent(v,7,1001,24)&&!focus.Recent(replaced,7,1001,23),
        "signed target evidence expires and cannot follow a different guest, enemy or owner revision");
    std::cout<<"PASS r51 ordered guest attack phases, local lineage and exact terminal ownership\n";
}
inline void Endpoint(bool guest,unsigned port,std::string_view profile){
    const bool retry=profile=="retry";Check(retry||profile=="clean","recognised guest attack profile");
    WSADATA ws{};Check(!WSAStartup(MAKEWORD(2,2),&ws),"guest attack fixture WinSock");
    ej::Udp udp(ej::MakeAddress(L"127.0.0.1",port+(guest?2:1)));const auto peer=ej::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    const auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
    const auto verify=[&](auto bytes,auto digest){const auto mac=sign(bytes);return std::equal(mac.begin(),mac.end(),digest.begin());};
    ml::Messages channel(true);const Id scope=guest?7:14;
    Receiver engine;vr::HostRoot mirror;vr::History history;const auto pair=Actors();
    ml::Move owner=Opening();std::array<Id,4> played{};unsigned phases{},ends{},cancels{},preserved{};bool lost{};
    const auto began=GetTickCount64();Id done{};
    while(GetTickCount64()-began<7000){
        const auto now=GetTickCount64();auto link=r42_root_tests::Link(!guest,now);
        std::array<std::uint8_t,256> buffer{};sockaddr_in from{};
        for(int n=udp.Receive(from,buffer);n>=0;n=udp.Receive(from,buffer)){
            Check(peer.Same(from)&&channel.Receive(std::span(buffer).first(static_cast<unsigned>(n)),link,scope,now,verify),"signed guest-attack event on the paired socket");
        }
        if(guest&&phases<4&&now-began>=Milliseconds[phases]){
            if(!phases){
                vr::CommitForVictim(false,[]{return std::uintptr_t{100};},[]{},[&](auto){owner.episode=channel.Publish(scope,now,owner);});
                Check(owner.episode!=0,"ordinary P2 root can originate without a competing host proposal");
            }else{
                owner=Next(owner,phases);
                Check(channel.Publish(scope,now,owner)==owner.episode,"later guest phases keep the original attack episode");
            }
            history.Note(owner,phases?"guest-phase":"guest-started",link);played[phases++]=owner.name;
        }
        if(guest&&phases==4&&!ends&&now-began>=Milliseconds[4]){
            owner.ended=true;Check(channel.Publish(scope,now,owner)==owner.episode,"physical P2 ends the final phase");history.Note(owner,"guest-ended",link);++ends;
        }
        ml::Move m{};
        while(channel.Take(scope,now,m)){
            Check(!guest&&vr::SameEnemy(m,View(true),true)&&!m.partnerTarget&&m.name==Moves.at(m.phase.index),"host binds only the matching recorded enemy");
            const auto result=mirror.Apply(scope,m,pair,[&]{return engine.Submit(m,mirror.action);},[&]{return engine.live;},
                [&](vr::Action a){
                    const standalone::melee_query::Reading defender=retry?standalone::melee_query::Reading{Moves[3],502,OtherFighter,true}
                        :standalone::melee_query::Reading{Moves[3],58866,502,true};
                    return vr::EndForPair(defender,58866,502,[&]{
                        Check(a.Matches(engine.live),"only the receiver's last owned stage can end");++cancels;return true;
                    });
                });
            if(m.ended){
                ++ends;if(result==vr::EndResult::NewerKept)++preserved;
                Check(result==vr::EndResult::NewerKept||result==vr::EndResult::Ended,"host observed a terminal outcome");
                history.Note(m,result==vr::EndResult::NewerKept?"newer-kept":"host-ended",link);
            }else{
                Check(m.phase.index==phases&&engine.calls==phases+1,"ordered authority reaches the matching native handler exactly once");
                history.Note(m,phases?"host-phase":"host-started",link);played[phases++]=engine.live.name;
            }
        }
        const auto tx=[&](auto bytes){
            if(retry&&!lost&&((guest&&bytes.size()==144)||(!guest&&bytes.size()==72))){lost=true;return true;}
            Check(udp.Send(peer,bytes),"guest-attack loopback delivery");
            if(retry)Check(udp.Send(peer,bytes),"duplicate guest-attack datagram");
            return true;
        };
        channel.Send(link,scope,now,sign,tx);
        if(ends&&(!guest||channel.wireAcknowledged==5)){
            if(!done)done=now;
            if(now-done>=250){
                Check(phases==4&&ends==1&&(guest||(engine.calls==4&&cancels==unsigned(!retry)&&preserved==unsigned(retry)))&&lost==retry,
                    "all four phases and the correct terminal outcome survive retries");
                std::cout<<"{\"hostId\":58866,\"guestId\":54788,\"steps\":[0,1,2,3],\"phases\":"<<phases<<",\"ends\":"<<ends
                    <<",\"nativeCalls\":"<<engine.calls<<",\"cancelled\":"<<cancels<<",\"newerKept\":"<<preserved
                    <<",\"moves\":["<<played[0]<<","<<played[1]<<","<<played[2]<<","<<played[3]<<"],\"acknowledged\":"<<channel.wireAcknowledged.load()<<",\"lineage\":"<<(guest?GuestChain:HostChain)<<",\"history\":"<<history.Json()<<"}\n";return;
            }
        }
        Sleep(3);
    }
    throw std::runtime_error("guest-owned attack phases failed to converge");
}
}
