#pragma once
#include "tests_r42_victim_roots.hpp"

namespace r62_host_victim {
namespace vr=standalone::victim_roots;
namespace ml=standalone::r97_melee;
using vr::Id;
using Reading=standalone::melee_query::Reading;
constexpr Id Swing=0x09fb8fc5557ba51bULL, NextSwing=0xb95b3c9ad7f94698ULL;
constexpr Id LocalPlayer=7001,Partner=7002;

inline nr_enemy::View Enemy(bool host){
    auto view=r42_root_tests::View(host);
    view.key.id=host?58933:58235;view.peerId=host?58235:58933;
    return view;
}
inline void Units(){
    const Reading idle{0,0,0,true},ownGrab{Swing,LocalPlayer,58235,true},ownDefense{Swing,58235,LocalPlayer,true};
    const Reading remoteSwing{Swing,58235,Partner,true},otherOpponent{Swing,LocalPlayer,9999,true};
    const auto free=[&](Reading enemy,Reading player){return vr::MayMirrorAttack(enemy,player,58235,LocalPlayer,Partner);};
    Check(free(idle,idle)&&free(remoteSwing,otherOpponent),"the partner's swing leaves unrelated P2 combat playable");
    Check(!free(ownDefense,idle)&&!free(idle,ownGrab)&&!free(remoteSwing,ownDefense),
          "either participant can identify P2's physical melee with the same enemy");
    Check(!free({},idle)&&!free(idle,{})&&!vr::MayMirrorAttack(idle,idle,58235,LocalPlayer,LocalPlayer),
          "missing ownership or an unreadable participant cannot start or cancel a mirror");
    Check(vr::RouteFor(true,LocalPlayer,LocalPlayer,Partner)==vr::Route::LocalHost&&
          vr::RouteFor(false,Partner,LocalPlayer,Partner)==vr::Route::RemoteGuest,
          "only the defending host can originate the recorded swing");
    Check(ml::VictimAttack(Swing)&&ml::VictimAttack(NextSwing),"the Jackson opening and following swing are supported");
    auto v=Enemy(false);const auto m=ml::ActionOf(v,r42_root_tests::Link(false,1),Swing,true,false);
    Check(vr::SameEnemy(m,v,false),"both game identities must match");
    ++v.peerId;Check(!vr::SameEnemy(m,v,false),"a recycled host identity cannot animate another enemy");
    v=Enemy(false);v.alive=false;Check(!vr::SameEnemy(m,v,false),"a dead guest copy cannot start an older attack");
    const vr::Action before{11,Swing,{391,0,4}},after{12,NextSwing,{391,1,4}};
    auto first=m;first.episode=4;ml::Move phase{};
    Check(vr::AdvanceOwner(first,before,after.lineage,after,phase)&&phase.name==NextSwing&&!phase.partnerTarget,
          "a confirmed physical P1 continuation keeps its episode and target");
}
inline void Endpoint(bool guest,unsigned port,std::string_view scenario){
    const bool busy=scenario=="busy";Check(busy||scenario=="clean","known host victim test case");
    WSADATA ws{};Check(!WSAStartup(MAKEWORD(2,2),&ws),"host victim WinSock");
    ej::Udp udp(ej::MakeAddress(L"127.0.0.1",port+(guest?2:1)));
    const auto peer=ej::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    const auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
    const auto verify=[&](auto bytes,auto digest){const auto mac=sign(bytes);return std::equal(mac.begin(),mac.end(),digest.begin());};
    const Id scope=guest?34:21;const auto view=Enemy(!guest);
    ml::Messages channel(true);vr::History history;vr::HostRoot mirror;
    const auto begin=GetTickCount64();auto owner=ml::ActionOf(view,r42_root_tests::Link(!guest,begin),Swing,true,false);
    const vr::Pair actors{view.key,view.peerId,{},{},501,502};
    alignas(16) std::array<std::byte,0xd30> action{};
    const auto body=reinterpret_cast<std::uintptr_t>(action.data());
    const Reading idle{0,0,0,true},held{Swing,LocalPlayer,58235,true};
    vr::Action live{};unsigned starts{},ends{},protect{},cancelled{},preserved{},seat{};bool refreshed{},dropped{};
    Id done{};
    while(GetTickCount64()-begin<6500){
        const Id now=GetTickCount64();const auto link=r42_root_tests::Link(!guest,now);
        if(!guest&&!owner.episode){
            const auto route=vr::RouteFor(true,LocalPlayer,LocalPlayer,Partner);
            Check(route==vr::Route::LocalHost,"P1's real player is the victim");
            const auto commit=[&](std::uintptr_t result){
                return vr::CommitForVictim(route==vr::Route::HostOffer,[&]{return result;},[]{},[&](auto){
                    owner.episode=channel.Publish(scope,now,owner);Check(owner.episode!=0,"P1 publishes a committed opening");
                    history.Note(owner,"host-owner-started",link);++starts;
                });
            };
            Check(!commit(0)&&!starts&&commit(23)==23&&starts==1,"a refused action cannot be reported as a host start");
        }
        std::array<std::uint8_t,256> buffer{};sockaddr_in from{};
        for(int n=udp.Receive(from,buffer);n>=0;n=udp.Receive(from,buffer))
            Check(peer.Same(from)&&channel.Receive(std::span(buffer).first(static_cast<unsigned>(n)),link,scope,now,verify),"paired victim packet");
        ml::Move m{};
        while(channel.Take(scope,now,m)){
            Check(guest&&vr::SameEnemy(m,view,false)&&!m.partnerTarget&&m.name==Swing,"P2 receives P1's confirmed swing for the same enemy");
            const bool physicalBusy=busy&&m.serial==m.episode;
            if(busy&&m.ended)live={body+16,NextSwing};
            const auto submit=[&]{
                if(!vr::MayMirrorAttack(idle,physicalBusy?held:idle,58235,LocalPlayer,Partner)){
                    ++protect;history.Note(m,"guest-copy-waiting",link);return vr::Submission{{},true};
                }
                vr::Replay request{};request.move=m;request.pair=actors;
                vr::Descriptor selected{m.name,actors.attackerBody,actors.defenderBody};
                const auto dispatch=[&]{
                    const bool isPartner=ml::NativeActors(ml::Playback::PartnerDefender,true,501,502,503,502);
                    Check(isPartner,"stock handler targets P1's local on-screen copy");seat=1;++starts;return body;
                };
                vr::CommitSelected(request,selected,[]{return true;},dispatch);
                vr::CommitSelected(request,selected,[]{return true;},dispatch);
                live=request.result;Check(live.instance==body&&live.name==Swing,"local engine result observed once");
                history.Note(m,"guest-copy-started",link);return vr::Submission{live,false};
            };
            const auto result=mirror.Apply(scope,m,actors,submit,[&]{return live;},[&](vr::Action saved){
                const Reading remote{Swing,58235,Partner,true};
                return vr::EndForPair(remote,58235,Partner,[&]{Check(saved.Matches(live),"end the copy's exact action");++cancelled;return true;});
            });
            if(m.ended){
                ++ends;preserved+=result==vr::EndResult::NewerKept;
                Check(result==(busy?vr::EndResult::NewerKept:vr::EndResult::Ended),"a newer action survives the owner's end");
                history.Note(m,busy?"guest-copy-newer-kept":"guest-copy-ended",link);
            }
        }
        if(!guest&&busy&&!refreshed&&channel.wireAcknowledged==1&&now-begin>=120){
            Check(channel.Publish(scope,now,owner)==owner.episode,"only a newer confirmation can retry after P2's local melee");refreshed=true;
        }
        if(!guest&&!ends&&channel.wireAcknowledged==(busy?2u:1u)){
            owner.ended=true;Check(channel.Publish(scope,now,owner)==owner.episode,"P1 closes the same move");
            history.Note(owner,"host-owner-ended",link);++ends;
        }
        const auto send=[&](auto bytes){
            if(busy&&!dropped){dropped=true;return true;}
            Check(udp.Send(peer,bytes)&&udp.Send(peer,bytes),"duplicate host victim datagram");return true;
        };
        channel.Send(link,scope,now,sign,send);
        if(ends&&(guest||channel.wireAcknowledged==(busy?3u:2u))){
            if(!done)done=now;
            if(now-done>230){
                Check(starts==1&&ends==1&&dropped==busy,"host victim starts and ends exactly once per PC");
                std::cout<<"{\"hostId\":58933,\"guestId\":58235,\"move\":\"09FB8FC5557BA51B\",\"starts\":"<<starts
                         <<",\"ends\":"<<ends<<",\"protected\":"<<protect<<",\"newerKept\":"<<preserved<<",\"cancelled\":"<<cancelled
                         <<",\"copyDefenderSeat\":"<<seat<<",\"history\":"<<history.Json()<<"}\n";return;
            }
        }
        Sleep(3);
    }
    throw std::runtime_error("host victim peers did not finish");
}
}
