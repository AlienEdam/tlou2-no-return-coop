#pragma once
#include "tests_r63_runner_taunts.hpp"
#include "src/enemy_animation_samples.hpp"

namespace r78_frenzy {
namespace melee=standalone::r97_melee;
namespace roots=standalone::victim_roots;
using melee::Id;
using roots::EndResult;

inline void MotionAndRecordingControls(){
    namespace rt=standalone::r97_roots;
    rt::EnableFrameClock(true);
    constexpr rt::Key runner{78,0x74b9395b6091f8aaULL,1};
    constexpr rt::Key clicker{78,0x77ffa853a54d9ac7ULL,0};
    for(unsigned i=0;i<7;++i){
        for(const auto key:{runner,clicker}){
            rt::Pose pose;pose.position[0]=(key==runner?4.f:40.f)+i*.1f;
            Check(rt::Push(key,i+1,1000000+16000*i,pose,14000+16*i,14000000+16000*i),"both infected have independent movement histories");
        }
    }
    rt::Clock clock{},other{};rt::Display stale{},fresh{},selected{};
    Check(rt::Timing(runner,clock)&&rt::Timing(clicker,other)&&clock.timeline!=other.timeline,"distinct infected timelines");
    const rt::Draw held{2001,3,2,clock.first,1,true,clock.timeline,true};
    Check(rt::AtDraw(runner,held,14118,stale)&&stale.pose.position[0]==4.f,"the old draw-time choice repeats the runner's first position");
    Check(rt::Sample(runner,14118000,fresh)&&fresh.sourceUs>held.time&&fresh.pose.position[0]>4.4f,"movement continued while the limbs held");
    const auto advances=rt::HeldInfectedAdvances();
    Check(rt::AtDraw(runner,held,14118,selected,14118000)&&selected.sourceUs==fresh.sourceUs&&selected.pose.position==fresh.pose.position&&
          rt::HeldInfectedAdvances()==advances+1,"a held infected pose follows its own advancing movement clock");
    auto resumed=held;resumed.heldPose=false;
    Check(rt::AtDraw(runner,resumed,14118,selected,14118000)&&selected.sourceUs==held.time,"an authored frame retains its own timing");
    Check(!rt::AtDraw(clicker,held,14118,selected,14118000),"a runner's draw cannot borrow the clicker's clock");
    auto invalid=held;invalid.time=clock.last+1;
    Check(!rt::AtDraw(runner,invalid,14118,selected,14118000),"a future draw cannot establish movement");
    Check(rt::AtDraw(runner,held,14118,selected)&&selected.sourceUs==held.time&&rt::HeldInfectedAdvances()==advances+1,
          "the ordinary untargeted path keeps its behavior");
    rt::EnableFrameClock(false);
    namespace samples=standalone::enemy_animation_samples;
    samples::Journal host,guest;
    unsigned count=0;
    for(std::uint32_t seq=1;count<210;++seq){
        if(!samples::Selected(seq))continue;
        const unsigned who=count<3?count:2;
        samples::Sample s{{17,29,1,1,2},who==2?clicker.spawner:runner.spawner,100+who,500+who,
                           seq+900u,static_cast<std::uint16_t>(who==1),seq,seq*13,1};
        host.Add(s,true);s.stage=2;guest.Add(s,true);s.stage=3;guest.Add(s,true);guest.Add(s,true);
        ++count;
    }
    const auto h=host.Json(),g=guest.Json();
    for(unsigned id:{100u,101u}){
        const auto key="\"hostId\":"+std::to_string(id)+",";
        Check(h.find(key)!=std::string::npos&&g.find(key)!=std::string::npos&&g.find(key,g.find(key)+1)!=std::string::npos,
              "a busy clicker cannot evict the runner's only send, store and draw evidence");
    }
    std::cout<<"PASS r78 infected held-pose movement and per-enemy sample retention\n";
}

inline void TimingControls(){
    auto view=r42_root_tests::View(false);
    NavigationActor npc{2,56},partner{1,12};
    const auto pair=r63_taunts::Actors(view,npc,partner);
    const auto link=r42_root_tests::Link(false,100);
    auto m=melee::ActionOf(view,link,melee::FrenzyPhantom,true,false);
    m.episode=m.serial=10;
    roots::HostRoot mirror;
    roots::Action live{100,m.name,{}};
    unsigned starts{},cancels{};
    const auto apply=[&](melee::Move event,Id at,roots::Pair target){
        return mirror.Apply(4,event,target,[&]{++starts;return roots::Submission{live,false,1000};},
            [&]{return live;},[&](roots::Action exact){Check(exact.Matches(live),"cancel exact clicker action");++cancels;return EndResult::Ended;},{},at);
    };
    auto end=m;end.ended=true;end.playedMs=1281;++end.serial;
    apply(m,1000,pair);
    Check(apply(end,2172,pair)==EndResult::Held,"1172 ms of 1281 ms holds the current phantom");
    auto duplicate=end;++duplicate.serial;
    auto wrongDuration=duplicate;++wrongDuration.playedMs;
    auto wrongPair=pair;++wrongPair.peer;
    Check(apply(wrongDuration,2173,pair)==EndResult::Unrelated&&apply(end,2173,wrongPair)==EndResult::Unrelated,
          "another duration or binding cannot replace a pending end");
    Check(apply(duplicate,2174,pair)==EndResult::Held&&apply(m,2174,pair)==EndResult::Unrelated,
          "a repeated ending keeps the same deadline and a repeated opening stays closed");
    melee::Move due{};
    Check(!mirror.TakeDue(4,2280,due)&&mirror.TakeDue(4,2281,due)&&apply(due,2281,pair)==EndResult::Ended&&
          !mirror.TakeDue(4,2282,due)&&apply(duplicate,2282,pair)==EndResult::Unrelated&&starts==1&&cancels==1,
          "one exact instance ends once when the remaining 109 ms have elapsed");
    mirror={};apply(m,1000,pair);apply(end,2172,pair);
    auto newer=m;newer.name=melee::FrenzyAnnounce;newer.episode=newer.serial=20;
    live={101,newer.name,{}};apply(newer,2173,pair);
    Check(apply(end,2500,pair)==EndResult::Unrelated&&!mirror.TakeDue(4,2500,due)&&cancels==1,
          "a newer clicker action survives the older root's late end");
    mirror={};live={100,m.name,{}};apply(m,1000,pair);apply(end,2172,pair);
    Check(!mirror.TakeDue(5,2281,due)&&!mirror.TakeDue(4,2281,due),"a new encounter retires the held end");
    mirror={};apply(m,1000,pair);apply(end,2172,pair);
    Check(mirror.TakeDue(4,2281,due)&&mirror.TakeDue(4,2290,due)&&apply(due,2290,pair)==EndResult::Ended,
          "a temporarily unavailable binding can be checked on the next eligible tick");
    mirror={};apply(m,1000,pair);apply(end,2172,pair);
    Check(!mirror.TakeDue(4,2782,due),"an unavailable actor cannot keep a held end indefinitely");
    const auto previousCancels=cancels;
    mirror={};apply(m,1000,pair);live={};
    Check(apply(end,2172,pair)==EndResult::AlreadyEnded&&cancels==previousCancels,"a naturally finished move stays finished");
    mirror={};live={100,m.name,{}};apply(m,1000,pair);live={101,m.name,{}};
    Check(apply(end,2172,pair)==EndResult::NewerKept&&cancels==previousCancels,"a different instance playing the same name keeps control");
    for(auto name:{melee::FrenzyAnnounce,melee::FrenzyPhantom}){
        auto event=m;event.name=name;
        Check(melee::ValidVictimPhase(event)&&!melee::OrdinaryNpcAttack(name)&&!melee::RunnerTaunt(name)&&
              !melee::StartFromAttackerFrame(name,melee::Playback::LocalDefender),"only directed playback accepts these independent roots");
        event.phase={melee::FrenzyAnnounce,melee::FrenzyAnnounce,1};
        Check(!melee::ValidVictimPhase(event),"the two roots cannot be joined into an invented combo");
        Check(roots::OfferedMoveTargetsGuest(true,name,12,[](Id& target){target=12;return true;})&&
              !roots::OfferedMoveTargetsGuest(true,name,14,[](Id& target){target=12;return true;}),
              "a remote offer only yields to the physical guest already selected by the game");
    }
}

inline void Endpoint(bool guest,unsigned port,bool hostOwner){
    const bool host=!guest,owner=host==hostOwner;
    auto view=r42_root_tests::View(host);
    const Id hostEnemy=hostOwner?307523:307506,guestEnemy=hostOwner?375738:375719;
    view.key.id=host?hostEnemy:guestEnemy;view.peerId=host?guestEnemy:hostEnemy;
    const Id scope=host?7:14;
    NavigationActor npc{2,56},defender{owner?0u:1u,12},physical{0,92};
    const auto pair=r63_taunts::Actors(view,npc,defender);
    WSADATA ws{};Check(!WSAStartup(MAKEWORD(2,2),&ws),"clicker sockets ready");
    ej::Udp udp(ej::MakeAddress(L"127.0.0.1",port+(guest?2:1)));
    const auto peer=ej::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    const auto sign=[](auto bytes){return ej::Hmac(r41_wound_tests::PairKey(),bytes);};
    const auto verify=[&](auto bytes,auto tag){const auto mac=sign(bytes);return std::equal(mac.begin(),mac.end(),tag.begin());};
    auto& channel=melee::victimRoots;
    const std::array<Id,2> moves{melee::FrenzyAnnounce,melee::FrenzyPhantom};
    const std::array<unsigned,2> durations{719,1281};
    alignas(16) std::array<std::byte,0xd30> action{};
    roots::Action live{};
    roots::HostRoot mirror;
    roots::Owner source{};
    unsigned sent{},received{},starts{},ends{},held{},cancelled{},natural{};
    Id finished{};
    const Id began=GetTickCount64();
    while(GetTickCount64()-began<8500){
        const Id now=GetTickCount64();const auto link=r42_root_tests::Link(host,now);
        if(owner&&sent<4&&channel.wireAcknowledged==sent){
            const auto index=sent/2;
            if(!(sent%2)){
                auto move=melee::ActionOf(view,link,moves[index],true,false);
                roots::CommitForVictim(false,[&]{return reinterpret_cast<std::uintptr_t>(action.data());},[]{},[&](auto instance){
                    move.episode=channel.Publish(scope,now,move);
                    Check(move.episode!=0,"the physical victim's game published its own clicker root");
                    source={scope,now,move,pair,roots::AcceptedAction(instance,move.name),link,now};++starts;
                });
                ++sent;
            }else if(now-source.started>=durations[index]){
                // Observe the same elapsed time regardless of how Windows schedules the socket loop.
                Check(roots::EndOwner(source,source.started+durations[index]),"send the observed owner duration");++sent;++ends;
            }
        }
        std::array<std::uint8_t,256> bytes{};sockaddr_in from{};
        for(int size=udp.Receive(from,bytes);size>=0;size=udp.Receive(from,bytes))
            Check(peer.Same(from)&&channel.Receive(std::span(bytes).first(static_cast<unsigned>(size)),link,scope,now,verify),"recognize peer's clicker message");
        melee::Move m{};
        while(channel.Take(scope,now,m)){
            Check(!owner&&received<4&&roots::SameEnemy(m,view,host)&&m.name==moves[received/2]&&
                  m.ended==bool(received%2)&&!m.phase.index&&!m.partnerTarget&&!m.alignment,"receive each independent move on its own bound enemy");
            const Id started=10000+10000*(received/2);
            const auto apply=[&](const melee::Move& event,Id time){
                return mirror.Apply(scope,event,pair,[&]{
                    roots::Replay request{};request.move=event;request.pair=pair;
                    const roots::Descriptor choice{event.name,pair.attackerBody,pair.defenderBody};
                    const auto submit=[&]()->std::uintptr_t{
                        const bool ownFrame=melee::StartFromAttackerFrame(event.name,melee::Playback::PartnerDefender);
                        const auto stock=[&](auto){
                            return melee::InvokeStockIfOwned(melee::Playback::PartnerDefender,ownFrame,pair.attackerBody,pair.defenderBody,
                                physical.Address(),defender.Address(),[&]{++starts;return true;});
                        };
                        const auto frame=melee::CommitNpcFrame(npc.Address(),ownFrame,[](auto){return false;},stock);
                        return frame==melee::StartResult::Submitted?reinterpret_cast<std::uintptr_t>(action.data()):0;
                    };
                    roots::CommitSelected(request,choice,[]{return true;},submit);
                    roots::CommitSelected(request,choice,[]{return true;},submit);
                    Check(request.result.instance&&request.result.name==event.name,"submit the exact native selection once");
                    live=request.result;return roots::Submission{live,false,started};
                },[&]{return live;},[&](roots::Action exact){
                    Check(exact.Matches(live),"close only the independently accepted local instance");++cancelled;live={};return EndResult::Ended;
                },{},time);
            };
            if(!m.ended)apply(m,started);
            else{
                Check(m.playedMs==durations[received/2],"duration survived peer transport");
                if(m.name==melee::FrenzyPhantom&&hostOwner){
                    Check(apply(m,started+1172)==EndResult::Held,"recorded receive-side end is 109 ms early");++held;
                    melee::Move due{};
                    Check(!mirror.TakeDue(scope,started+1280,due)&&mirror.TakeDue(scope,started+1281,due)&&
                          apply(due,started+1281)==EndResult::Ended,"check the pending end on the next eligible game tick");
                }else{
                    live={};Check(apply(m,started+63)==EndResult::AlreadyEnded,"a locally finished move needs no cancellation");++natural;
                }
                ++ends;
            }
            ++received;
        }
        auto send=[&](auto packet){return udp.Send(peer,packet)&&udp.Send(peer,packet);};
        channel.Send(link,scope,now,sign,send);
        if((owner&&channel.wireAcknowledged==4)||(!owner&&received==4)){
            if(!finished)finished=now;
            if(now-finished>=200){
                Check(starts==2&&ends==2,"both independent roots converged exactly once");
                std::cout<<"{\"hostOwner\":"<<(hostOwner?"true":"false")<<",\"hostEnemy\":"<<hostEnemy<<",\"starts\":"<<starts
                         <<",\"ends\":"<<ends<<",\"held\":"<<held<<",\"cancelled\":"<<cancelled<<",\"natural\":"<<natural<<"}\n";return;
            }
        }
        Sleep(1);
    }
    throw std::runtime_error("Clicker launch and timed-end exchange did not finish");
}
}
