#pragma once
#include "../src/victim_roots_native.hpp"

namespace r42_root_tests {
namespace vr=standalone::victim_roots;
namespace ml=standalone::r97_melee;
using vr::Id;
inline nr_enemy::Link Link(bool host,Id now){return {3701,3702,5,1,now,true,host,true};}
inline nr_enemy::View View(bool host){
    return {{5,1,2,1001,host?31386u:27976u,0},100,true,true,true,false,true,0,100,host?27976u:31386u};
}
inline ml::Move Move(bool proposal,Id name){
    auto m=ml::ActionOf(View(proposal),Link(proposal,100),name,true,proposal);return m;
}
struct Book {
    nr_enemy::View v=View(false);
    nr_enemy::View TrialView(Id spawner,unsigned index){return v.key.spawner==spawner&&!index?v:nr_enemy::View{};}
    nr_enemy::View TrialAt(unsigned index){return index?nr_enemy::View{}:v;}
    void TrialMovementLeases(const std::array<nr_enemy::Key,128>&){}
};
struct Stream {
    nr_enemy::Sample sample{};
    std::optional<nr_enemy::Sample> IncomingFor(Id,unsigned){return sample;}
};
struct Game : enemy_fixture::Native {
    bool interested{},refuseRestore{};unsigned restored{};
    bool SetMode(const nr_enemy::Binding& b,unsigned mode,unsigned priority){
        if(!mode&&std::exchange(refuseRestore,false))return false;
        return Native::SetMode(b,mode,priority);
    }
    bool GuestVictim(const nr_enemy::Link& l,const nr_enemy::View& v,Id now){return vr::CanYield(l,v,false,now,true,interested);}
    void VictimHandoff(){++restored;}
    bool Removed(const nr_enemy::Binding&)const{return false;}
    bool Walk(const nr_enemy::Binding&,const std::array<float,3>&,unsigned){return true;}
    bool Teleport(const nr_enemy::Binding&,const std::array<float,3>&){return false;}
    bool OnScreen(const std::array<float,3>&)const{return true;}
};
inline void Handoff(){
    Book book;Stream stream;Game game;game.binding.id=27976;
    auto group=std::make_unique<nr_enemy::Group>();auto& s=stream.sample;
    s.hostBoot=3701;s.joinBoot=3702;s.run=5;s.encounter=1;s.spawner=book.v.key.spawner;
    s.look=game.binding.look;s.poseReady=true;
    auto step=[&](Id now){s.received=book.v.sampled=now;s.capturedUs=static_cast<std::uint32_t>(now*1000);++s.sequence;
        group->Tick(Link(false,now),book,stream,now,false,true,false,true,game,true,true,true);};
    step(1000);Check(game.controlled&&game.protectedBody&&group->ownedCount==1,"host movement owns the initial paired guest body");
    game.interested=true;step(1030);step(1060);
    Check(!game.controlled&&!game.protectedBody&&!group->ownedCount&&game.restored==1,"close guest fight restores ordinary AI and removes both pose and movement leases once");
    game.interested=false;step(1120);Check(game.controlled&&game.protectedBody&&group->ownedCount==1,"the host movement lease resumes after the guest fight");
    game.interested=true;game.refuseRestore=true;step(1150);Check(game.controlled&&game.protectedBody&&game.restored==1,"failed restoration retains responsibility for the body");
    game.interested=false;step(1180);Check(!game.controlled&&!game.protectedBody&&game.restored==2,"a failed handoff is retried even after P2 leaves reach");
    step(1210);Check(game.controlled&&game.protectedBody,"host following reacquires after the recovered handoff");
    const auto runner=standalone::enemy_segments::RunnerSpawner;
    Check(!vr::WantsLocal(book.v,game.binding.id,book.v.key.spawner==runner,false)&&vr::WantsLocal(book.v,0,runner,true),"another enemy type needs a directed stock proposal");
    auto known=book.v;known.key.spawner=runner;
    Check(vr::WantsLocal(known,game.binding.id,known.key.spawner==runner,false)&&!vr::WantsLocal(known,game.binding.id+1,runner,false),"only the local player's actual runner qualifies without a host proposal");
    const auto l=Link(false,1000);auto view=book.v;view.friendly=true;
    Check(!vr::CanYield(l,view,false,1000,true,true)&&!vr::CanYield(l,book.v,false,1000,false,true)&&
          !vr::CanYield(l,book.v,true,1000,true,true)&&!vr::CanYield(l,book.v,false,2000,true,true),"unrelated, distant, practice and stale pairs keep their original movement rules");
    Check(ml::NpcInReach(vr::IdleTell,{0,0,0},{2.18f,0,0})&&!ml::NpcInReach(vr::IdleTell,{0,0,0},{8,0,0}),"Jackson windup is within the native contact range");
}
inline void Units(){
    Handoff();
    auto p=vr::Pair{};p.enemy=View(true).key;p.peer=27976;
    auto m=Move(false,vr::IdleTell);m.episode=3;
    vr::HostRoot host;unsigned runs{},cancels{};vr::Action live{41,m.name};
    const auto apply=[&](const ml::Move& event,const vr::Pair& actors){
        return host.Apply(10,event,actors,[&]{++runs;return vr::Submission{{41,event.name},false};},[&]{return live;},
            [&](vr::Action a){Check(a==live,"only the saved native action is cancelled");++cancels;return vr::EndResult::Ended;});};
    apply(m,p);apply(m,p);Check(runs==1,"duplicate guest openings collapse to one native invocation");
    m.ended=true;live.instance=92;
    Check(apply(m,p)==vr::EndResult::NewerKept&&!cancels,"same move name on a different local instance survives the stale end");
    m.ended=false;m.episode=8;apply(m,p);m.ended=true;auto other=p;++other.attacker.handle.generation;live.instance=41;
    auto wrongMove=m;wrongMove.name=vr::StandingTell;
    Check(apply(wrongMove,p)==vr::EndResult::Unrelated&&!host.closed,"a different move cannot consume the matching end");
    Check(apply(m,other)==vr::EndResult::Unrelated&&!cancels,"recycled actor generation cannot inherit an end");
    Check(apply(m,p)==vr::EndResult::Ended&&cancels==1&&apply(m,p)==vr::EndResult::Unrelated,"end cancels the exact active action once");
    m.episode=16;apply(m,p);m.ended=false;apply(m,p);Check(runs==2,"a delayed start cannot reopen an already ended episode");
    m.episode=32;apply(m,p);m.episode=8;m.ended=true;apply(m,p);Check(cancels==1,"a previous episode cannot close a new opening");
    vr::HostRoot waiting;unsigned tries{};auto fresh=Move(false,vr::IdleTell);fresh.episode=fresh.serial=41;
    auto retry=[&]{++tries;return vr::Submission{tries==1?vr::Action{}:vr::Action{85,fresh.name},tries==1};};
    auto renew=[&]{return waiting.Apply(9,fresh,p,retry,[&]{return live;},[](auto){return vr::EndResult::Refused;});};
    renew();renew();Check(tries==1,"repeated delivery cannot retry a temporarily blocked start");
    ++fresh.serial;renew();++fresh.serial;renew();Check(tries==2&&waiting.action.instance==85,"a fresh owner observation can retry once the script context is ready");
    fresh.episode=fresh.serial=70;auto decline=[&]{++tries;return vr::Submission{};};
    waiting.Apply(9,fresh,p,decline,[&]{return live;},[](auto){return vr::EndResult::Refused;});
    ++fresh.serial;renew();Check(tries==3,"a definitive stock refusal is never duplicated");
    Check(vr::RouteFor(true,1,1,2)==vr::Route::LocalHost&&vr::RouteFor(true,2,1,2)==vr::Route::HostOffer&&
          vr::RouteFor(false,1,1,2)==vr::Route::LocalGuest&&vr::RouteFor(false,2,1,2)==vr::Route::RemoteGuest&&
          vr::RouteFor(false,3,1,2)==vr::Route::Stock,"only the victim's PC can originate an authenticated standing windup");
    unsigned offers{},seen{},calls{};bool refused=true;
    const auto start=[&]()->std::uintptr_t{++calls;return refused?0:77;};
    const auto offer=[&]{++offers;};const auto observe=[&](std::uintptr_t v){Check(v==77,"native return supplied the actual instance");++seen;};
    Check(!vr::CommitForVictim(true,start,offer,observe)&&offers==1&&!calls&&!seen,"P1 declines its competing mirrored choice");
    Check(!vr::CommitForVictim(false,start,offer,observe)&&calls==1&&!seen,"a refused physical P2 start produces no event");
    refused=false;Check(vr::CommitForVictim(false,start,offer,observe)==77&&seen==1,"only a successful physical P2 start authorizes a replay");
    Check(!ml::NativeActors(ml::Playback::PartnerDefender,true,3,1,1,2)&&ml::NativeActors(ml::Playback::PartnerDefender,true,3,2,1,2),"host replay targets only its verified P2 replica");
    NavigationActor npc{2,17},p2{0,23},extra{3,27};std::array<Id,9> descriptor{};
    auto sid=vr::IdleTell;descriptor[0]=reinterpret_cast<Id>(&sid);
    std::memcpy(&descriptor[1],&npc.handle,sizeof npc.handle);std::memcpy(&descriptor[3],&p2.handle,sizeof p2.handle);
    const auto d=vr::ReadDescriptor(descriptor.data());
    Check(d.name==sid&&d.a==npc.Address()&&d.b==p2.Address(),"stock selection resolves the two actual native handles before a shared animation exists");
    vr::Replay check{};check.move.name=sid;check.pair.attackerBody=npc.Address();check.pair.defenderBody=p2.Address();
    unsigned nativeCalls{};auto commit=[&]()->std::uintptr_t{++nativeCalls;return 918;};
    auto mismatch=d;mismatch.name=vr::StandingTell;
    Check(!vr::CommitSelected(check,mismatch,[]{return true;},commit)&&!vr::CommitSelected(check,d,[]{return false;},commit)&&!nativeCalls,
          "a different selected move or changed ownership cannot be committed to the host");
    Check(vr::CommitSelected(check,d,[]{return true;},commit)==918&&check.result==vr::Action{918,sid}&&nativeCalls==1,
          "a matched local descriptor records the exact action instance returned by the host game");
    Check(!vr::CommitSelected(check,d,[]{return true;},commit)&&vr::CommitSelected(check,mismatch,[]{return true;},commit)==918&&nativeCalls==2,
          "a duplicate selected root is ignored while a separate nested action goes through stock");
    std::memcpy(&descriptor[5],&extra.handle,sizeof extra.handle);Check(!vr::ReadDescriptor(descriptor.data()).name,"three-participant selection retains its stock path");
    descriptor[5]=descriptor[6]=0;descriptor[4]++;Check(!vr::ReadDescriptor(descriptor.data()).b,"recycled defender is refused");
    ml::Messages tx(true),rx(true);m=Move(false,vr::IdleTell);tx.Publish(3,1000,m);
    const auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
    const auto verify=[&](auto bytes,auto digest){const auto mac=sign(bytes);return std::equal(mac.begin(),mac.end(),digest.begin());};
    std::vector<std::uint8_t> packet;
    const auto collect=[&](auto bytes){packet.assign(bytes.begin(),bytes.end());return true;};
    tx.Send(Link(false,1000),3,1000,sign,collect);const auto good=packet;packet[44]^=1;
    rx.Receive(packet,Link(true,1000),6,1000,verify);auto wrong=Link(true,1000);++wrong.encounter;
    rx.Receive(good,wrong,6,1000,verify);rx.Receive(good,Link(false,1000),6,1000,verify);
    Check(!rx.Take(6,1000,m)&&!ml::Messages::Marker(good),"altered data, wrong room, wrong sender and old melee transport cannot trigger replay");
    rx.Receive(good,Link(true,1000),6,1000,verify);Check(rx.Take(6,1000,m)&&m.name==vr::IdleTell,"authenticated source survives independent local scope numbers");
    std::cout<<"PASS r42 guest-owned standing windup, exact instance end and native AI handoff\n";
}
inline void Endpoint(bool guest,unsigned port){
    WSADATA ws{};Check(!WSAStartup(MAKEWORD(2,2),&ws),"victim root fixture WinSock");
    ej::Udp udp(ej::MakeAddress(L"127.0.0.1",port+(guest?2:1)));const auto peer=ej::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    ml::Messages channel(true);const Id scope=guest?12:19;
    const auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
    const auto verify=[&](auto bytes,auto digest){const auto mac=sign(bytes);return std::equal(mac.begin(),mac.end(),digest.begin());};
    ml::Move observed=Move(false,vr::IdleTell);auto offer=Move(true,vr::StandingTell);
    vr::HostRoot mirror;vr::Pair pair{};pair.enemy=View(!guest).key;pair.peer=View(!guest).peerId;
    Id began{},done{};unsigned starts{},ends{},offers{},preserved{};bool lost=false;vr::Action live{};
    const auto start=GetTickCount64();
    while(GetTickCount64()-start<6500){
        const Id now=GetTickCount64();const auto link=Link(!guest,now);
        if(!guest&&!offers){
            vr::CommitForVictim(true,[]{return std::uintptr_t{0};},[&]{offer.episode=channel.Publish(scope,now,offer);++offers;},[](auto){});
        }
        std::array<std::uint8_t,256> buf{};sockaddr_in from{};
        for(int n=udp.Receive(from,buf);n>=0;n=udp.Receive(from,buf))
            Check(peer.Same(from)&&channel.Receive(std::span(buf).first(static_cast<unsigned>(n)),link,scope,now,verify),"UDP source and root protocol agree");
        ml::Move m{};
        while(channel.Take(scope,now,m)){
            Check(vr::SameEnemy(m,View(!guest),!guest),"both independently mapped Jackson enemy IDs must match");
            if(guest){
                Check(m.name==vr::StandingTell&&m.partnerTarget&&!offers,"P1 offered its distinct competing tell once");++offers;
                vr::CommitForVictim(false,[]{return std::uintptr_t{0x1122};},[]{},[&](auto){
                    observed.episode=channel.Publish(scope,now,observed);began=now;++starts;});
            }else{
                Check(m.name==vr::IdleTell&&!m.partnerTarget,"P1 receives the guest's actual move");
                if(m.ended)live={917,0x5c4e6ad72d7a3da7ULL};
                const auto result=mirror.Apply(scope,m,pair,[&]{++starts;live={812,m.name};return vr::Submission{live,false};},
                    [&]{return live;},[](auto){return vr::EndResult::Refused;});
                if(m.ended){++ends;if(result==vr::EndResult::NewerKept)++preserved;}
            }
        }
        if(guest&&began&&!ends&&now-began>=406){observed.ended=true;channel.Publish(scope,now,observed);++ends;}
        auto tx=[&](auto bytes){
            if(!guest&&bytes.size()==72&&!lost){lost=true;return true;}
            Check(udp.Send(peer,bytes)&&udp.Send(peer,bytes),"each root datagram and receipt duplicated on actual sockets");return true;};
        channel.Send(link,scope,now,sign,tx);
        if(ends&&channel.wireAcknowledged==(guest?2u:1u)){
            if(!done)done=now;
            if(now-done>210){
                Check(starts==1&&ends==1&&offers==1&&(guest||preserved==1),"events and duplicate UDP receipts converge once");
                std::cout<<"[{\"serial\":1,\"hostId\":31386,\"guestId\":27976,\"move\":\"C9D58241E8868CBF\",\"offer\":\"2C2148BB41BE6B7E\",\"starts\":"<<starts<<",\"ends\":"<<ends<<",\"newerPreserved\":"<<preserved<<"}]\n";return;
            }
        }
        Sleep(3);
    }
    throw std::runtime_error("victim root loopback did not converge");
}
}
