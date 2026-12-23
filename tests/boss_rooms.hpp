#pragma once
#include "../src/arcade_roster.hpp"

namespace boss_room_tests {
namespace br=standalone::boss_rooms;
namespace ar=standalone::arcade;
namespace bi=standalone::boss_infected;
namespace hp=standalone::boss_setup;
namespace es=standalone::encounter_scaling;
namespace saved=boss_infected_tests;
using br::Id;
using br::Sid;
using ar::Member;
constexpr ar::Room room{76101,76103,6,1};
constexpr ar::Epoch hostEpoch{19,12},guestEpoch{39,42};
constexpr bi::Room host{19,room.host,room.guest,br::Arcade,6,1,true,br::Boss,12};
constexpr bi::Room guest{39,room.host,room.guest,br::Arcade,6,1,false,br::Boss,42};
constexpr Id r1=Sid("npc-rog-arcade-runner-reinf-1"),r2=Sid("npc-rog-arcade-runner-reinf-2"),
             r3=Sid("npc-rog-arcade-runner-reinf-3"),c1=Sid("npc-rog-arcade-clicker-reinf-1"),
             sh=Sid("npc-rog-arcade-shambler-reinf-1");
constexpr Id locked[]{r1,r3,r2,r1,sh},unlocked[]{r1,r2,r3,c1,r1,sh};
inline void Table(){
    Check(bi::SupportedRoom(br::Boss,br::Arcade)&&!bi::SupportedRoom(br::Assault,br::Arcade)&&
          !bi::SupportedRoom(br::Boss,br::Rattler)&&!bi::Context(br::Assault,br::Rattler,6,12,true,false).sub&&
          !bi::Context(br::Assault,br::Rattler,6,0,true,true).sub&&
          bi::Context(br::Assault,br::Rattler,6,12,true,true).sub==br::Rattler,"room and attempt admission");
    Check(br::SetupRoute(Sid("ss-super-slaver-fight"))==br::Resort&&
          br::SetupRoute(Sid("ss-theater-infected-fight"))==br::Theater&&
          br::SetupRoute(Sid("ss-t2r-flo-arcade-bloater-fight"))==br::Arcade&&
          !br::SetupRoute(br::Reinforcements)&&!br::SetupRoute(0)&&!hp::Target(br::Rattler)&&
          hp::Target(br::Arcade)==0x2d765d412074fadeULL,"literal owners, no default to captain");
    for(unsigned factor:{1u,2u,8u})for(unsigned issue=0;issue<12;++issue){
        es::EncounterHistory history;
        hp::Key key{11,12,6,9,br::Arcade};
        hp::Agreement a{key,1000,factor,8,false};
        hp::Sample s{key,90,br::Arcade,4,br::Bloater,1200,605};s.alive=true;
        switch(issue){
        case 1:++s.key.host;break;case 2:++s.key.guest;break;case 3:++s.key.attempt;break;
        case 4:++s.key.start;break;case 5:s.key.sub=br::Resort;break;case 6:s.mode=255;break;
        case 7:s.alive=false;break;case 8:a.until=s.tick;break;case 9:s.maximum=Id{INT_MAX}+1;break;
        case 10:s.target=br::Captain;break;default:break;
        }
        Check(history.Setup(s,a,issue!=11)==(issue?1u:factor),"Arcade verified setup or stock");
        if(!issue){
            Check(!history.Setup(s,a,true),"no duplicate setter");
            history.ResetSetup();Check(history.Setup(s,a,true)==factor,"new fight can set HP");
            if(factor>1){s.maximum=INT_MAX;history.ResetSetup();Check(history.Setup(s,a,true)==1,"overflow");}
        }
    }
    std::puts("PASS r793 room table, separate Assault gate, three literal setups, stale settings, overflow and reset");
}
inline ar::State Seat(bool hosting){
    ar::State s{};s.host=hosting;s.room=room;s.until=20000;s.scope=hosting?19:39;s.attempt=hosting?12:42;
    return s;
}
inline void Protocol(){
    ej::Digest key{};key[0]=11;ej::Signer signer(key);
    for(auto branch:{ar::Locked,ar::Unlocked}){
        auto h=Seat(true),g=Seat(false);
        Check(!h.Ready(100)&&!g.Ready(100)&&g.Trigger(0,true,100),"old peers keep stock");
        Check(h.Receive({room,1,false,false,{},guestEpoch,hostEpoch},100)&&h.Choose(branch==ar::Unlocked,101)==branch,"opposite unlock negotiation");
        auto sync=[&](Id now){
            auto wire=ar::Encode(signer,{room,++h.serial,true,false,h.plan,hostEpoch,guestEpoch});
            ar::Update update{};
            Check(ar::Decode(signer,wire,update)&&g.Receive(update,now)&&!g.Receive(update,now+1),"signed monotonic prefix");
            for(auto i:{0u,5u,8u,24u,32u,40u,48u,64u}){
                auto bad=wire;bad[i]^=1;Check(!ar::Decode(signer,bad,update),"altered message");
            }
            wire.pop_back();Check(!ar::Decode(signer,wire,update),"truncated decision");
        };
        sync(101);
        Check(g.Choose(branch!=ar::Unlocked,102)==branch,"guest save cannot choose the schedule");
        const auto expected=branch==ar::Unlocked?std::span<const Id>(unlocked):std::span<const Id>(locked);
        for(unsigned wave=0;wave<3;++wave){
            Id tick=110+80*wave;
            Check(h.Trigger(wave,true,tick+0)&&!h.Trigger(wave,false,tick+0)&&!g.Trigger(wave,true,tick+0),"host owns timer and threshold");
            Check(h.Start(wave,tick+1)==19,"host loop token");
            for(unsigned index=0;index<ar::Width(branch,wave);++index){
                tick+=25;
                const auto m=h.local.Next();
                Check(m.source==expected[h.local.count]&&m.occurrence==unsigned(wave==2&&!index),"ordered sources and second R1");
                auto accept=[](Member)->const char*{return nullptr;};
                Check(h.Prepare(19,wave,index,m.source,m.occurrence,ar::Witness::Missing,tick+2)==ar::Track&&
                      h.Finish(19,m,m.id,true,tick+3,accept)&&!h.Finish(19,m,m.id,true,tick+4,accept),"one host return");
                sync(tick+5);
                if(index==0)Check(g.Trigger(wave,false,tick+17)&&g.Start(wave,tick+17)==39,"guest follows committed host wave");
                Check(g.Prepare(39,wave,index,m.source,m.occurrence,ar::Witness::Missing,tick+18)==ar::Wait&&
                      g.Prepare(39,wave,index,m.source,m.occurrence,ar::Witness::Live,tick+19)==ar::Track&&
                      g.Finish(39,m,m.id,true,tick+20,accept)&&
                      g.Prepare(39,wave,index,m.source,m.occurrence,ar::Witness::Live,tick+21)==ar::Skip,"wait for host, no duplicate");
            }
        }
        Check(g.local.count==expected.size()&&g.local.rows==h.local.rows&&!g.local.Next().source,"only original members");
        auto changed=h.plan;changed.rows[0].id^=1;ar::Update update{};
        Check(!ar::Decode(signer,ar::Encode(signer,{room,100,true,false,changed,hostEpoch,guestEpoch}),update),"signed mismatched ID");
        changed=h.plan;changed.rows[1].index=7;
        Check(!ar::Decode(signer,ar::Encode(signer,{room,100,true,false,changed,hostEpoch,guestEpoch}),update),"signed order mismatch");
        Check(!g.Receive({room,100,true,false,{},hostEpoch,guestEpoch},450)&&
              !g.Receive({room,100,false,false,{},hostEpoch,guestEpoch},450),"rollback or wrong sender");
        for(auto other:{ar::Room{5,room.guest,6,1},ar::Room{room.host,4,6,1},ar::Room{room.host,room.guest,7,1},ar::Room{room.host,room.guest,6,2}})
            Check(!g.Receive({other,100,true,false,h.plan,hostEpoch,guestEpoch},450),"wrong room");
        g.closed=true;
        Check(!g.Ready(450)&&!g.Receive({room,100,true,false,h.plan,hostEpoch,guestEpoch},450),"closed on score");
    }
    ar::Channel sender,receiver;
    sender.Link(room,19,12,true,10000);receiver.Link(room,39,42,false,10000);
    std::vector<std::uint8_t> wire;
    auto echo=[&](auto bytes){wire=std::move(bytes);};
    sender.SendDue(signer,100,echo);receiver.Receive(signer,wire,100);
    Check(receiver.With([](auto& s){return !s.Ready(100);}),"beacon grants no authority");
    receiver.SendDue(signer,101,echo);sender.Receive(signer,wire,101);
    Check(sender.With([](auto& s){return s.Choose(true,105)==ar::Unlocked;}),"signed guest echo");
    sender.SendDue(signer,205,echo);receiver.Receive(signer,wire,206);
    Check(receiver.With([](auto& s){return s.Choose(false,210)==ar::Unlocked;}),"opposite local attempts negotiate");
    receiver.Link(room,39,43,false,10000);receiver.Receive(signer,wire,211);
    Check(receiver.With([](auto& s){return !s.Ready(211)&&!s.plan.branch;}),"same boots, run and epoch but stale local attempt");
    std::puts("PASS r793 Arcade opposite saves, signed five and six member schedules, retries, order, room and closure");
}
inline void Schedules(std::ostream* out){
    ej::Digest key{};key[0]=11;ej::Signer signer(key);
    constexpr Id trigger=9990,absent=60000;
    // Normal frames, a frame spanning the deadline, a stale selection
    // followed by recovery before Begin, and a signed local-only start.
    for(bool unlockedHost:{false,true})for(bool save:{false,true})
    for(Id delay:{0ULL,8ULL,2400ULL,2500ULL,2600ULL,60000ULL})for(unsigned order=0;order<4;++order){
        const auto remote=unlockedHost?ar::Unlocked:ar::Locked;
        const auto own=save?ar::Unlocked:ar::Locked;
        const bool timely=delay<=2500;
        const auto expected=timely?remote:own;
        const auto source=timely?ar::Choice::SignedHost:ar::Choice::GuestSave;
        ar::Channel g;g.Link(room,39,42,false,100000);
        ar::Plan plan{remote};
        Id serial{};
        auto publish=[&](Id now){
            auto wire=ar::Encode(signer,{room,++serial,true,order==3,plan,hostEpoch,guestEpoch});
            g.Receive(signer,wire,now);
            Check(g.With([&](const auto& s){return s.seen==serial&&s.peerAt==now;}),"first agreement delivery");
        };
        g.Receive(signer,ar::Encode(signer,{room,1,true,false,{},hostEpoch,{}}),9600);
        g.With([&](auto& s){
            Check(!s.SelectList(guest,true,save,9800)&&!s.GateWave(0,false,true,9850)&&!s.firstTrigger,
                  "threshold and timer do not start the deadline");
            Check(s.GateWave(0,true,true,trigger)&&s.firstTrigger==trigger,"first local trigger");
        });
        Check(plan.Push(plan.Next()),"host Runner 1 at 9960");
        Id elapsed=2,choice{};
        unsigned frames{};
        for(;;){
            if(!serial&&delay<=elapsed)publish(trigger+delay);
            g.ProcessedThrough(trigger+elapsed); // All reads through this simulated poll were delivered.
            choice=g.With([&](auto& s){
                return s.SelectList(guest,order!=2,save,trigger+elapsed,true);
            });
            if(choice!=ar::PendingList)break;
            Check(elapsed<2500&&!serial&&g.With([](auto& s){return !s.schedule&&!s.local.count&&!s.armed.id;}),
                  "yield before choosing or requesting anything");
            ++frames;
            if(order==1&&elapsed>=2392)elapsed=2608;
            else elapsed=elapsed==2?8:std::min<Id>(2500,elapsed+16);
        }
        Check((choice&~ar::LocalOnly)==expected&&elapsed>=std::min<Id>(2500,delay)&&
              (order==1||elapsed<=2500),"one first list by receipt time");
        if(out)*out<<"B4 "<<unlockedHost<<' '<<save<<' '<<delay<<' '<<order<<' '<<frames<<' '<<elapsed;
        for(unsigned wave=0;wave<3;++wave){
            Id now=wave?trigger+30000*wave:trigger+elapsed;
            if(wave){
                if(delay!=absent){
                    Check(plan.Push(plan.Next()),"next host wave");
                    publish(now);
                }
                g.With([&](auto& s){
                    Check(s.GateWave(wave,true,true,now),"host result or local trigger");
                    choice=wave==1?s.SelectList(guest,true,!save,now):0;
                });
            }
            const auto token=g.With([&](auto& s){return s.BeginWave(guest,true,wave,4,choice,now);});
            const bool compatible=delay!=absent&&remote==expected&&order!=3;
            const bool track=compatible&&(wave?(!timely||order!=2):(serial&&order!=2));
            Check(token==(track?guest.scope:0),"only matching, current choices can track");
            unsigned mask{};
            for(unsigned i=0;i<ar::Width(expected,wave);++i){
                if(i&&ar::Width(remote,wave)>1){
                    Check(plan.Push(plan.Next()),"second host result");
                    if(delay!=absent)publish(now);
                }
                if(token)g.With([&](auto& s){
                    const auto name=ar::Expected(expected,wave,i);
                    const auto action=s.Prepare(token,wave,i,name,unsigned(wave==2&&!i),ar::Witness::Live,now);
                    if(wave==2&&!i&&!timely&&order!=1){
                        Check(action==ar::Stock&&!s.armed.id,"no inferred occurrence after a local first wave");
                    }else{
                        Check(action==ar::Track&&s.armed.source==name&&
                              s.Finish(token,s.armed,s.armed.id,true,now,[](Member)->const char*{return nullptr;}),
                              "matching branch and confirmed member");
                        mask|=1u<<i;
                    }
                });
                if(!serial&&delay!=absent)publish(trigger+delay);
                now+=1500;
            }
            if(ar::Width(remote,wave)>ar::Width(expected,wave))Check(plan.Push(plan.Next()),"longer host list");
            if(delay!=absent)publish(now);
            const auto timer=g.With([&](auto& s){
                Check(s.schedule==expected&&s.chosenBy==source&&!s.armed.id,"immutable schedule and source");
                if(expected!=remote)Check(!s.Ready(now)&&!token,"shared final array cannot override mismatch");
                return s.SelectList(guest,true,!save,now);
            });
            Check((timer&~ar::LocalOnly)==expected&&(wave!=1||choice==timer),"timer and next selection");
            if(out)*out<<' '<<choice<<' '<<token<<' '<<mask<<' '<<timer;
        }
        if(out)*out<<'\n';
        std::ostringstream status;g.Json(status);
        const auto text=status.str();
        Check(text.find(expected==ar::Locked?"\"schedule\":1,":"\"schedule\":2,")!=std::string::npos&&
              text.find(timely?"\"scheduleSource\":\"signed-host\"":"\"scheduleSource\":\"guest-save-timeout\"")
              !=std::string::npos,"status reports actual guest choice");
        g.Link(room,39,43,false,100000);
        Check(g.With([](const auto& s){return !s.schedule&&!s.firstTrigger&&s.chosenBy==ar::Choice::Pending;}),
              "new attempt resets schedule and clock");
    }
    std::puts("PASS r793 Arcade 96 full guest schedules, 0/8/2400/2500/2600 ms or absent, recovery and status");
    for(bool save:{false,true}){
        ar::Channel h;h.Link(room,19,12,true,30000);
        const auto branch=save?ar::Unlocked:ar::Locked;
        h.With([&](auto& s){
            Check(s.SelectList(host,true,save,100)==(ar::LocalOnly|branch)&&s.schedule==branch&&
                  s.chosenBy==ar::Choice::HostSave,"host commits its own save before echo");
            Check(s.SelectList(host,false,!save,125,true)==(ar::LocalOnly|branch)&&s.plan.branch==branch,
                  "host gap cannot replace the schedule");
        });
        std::ostringstream status;h.Json(status);
        Check(status.str().find("\"scheduleSource\":\"host-save\"")!=std::string::npos,"host choice status");
        auto g=Seat(false);
        Check(g.Receive({room,1,true,false,{},hostEpoch,guestEpoch},100)&&g.GateWave(0,true,true,101),
              "empty echo cannot hold the first local trigger");
        g.processedThrough=2601;
        Check(g.SelectList(guest,false,save,2600,true)==ar::PendingList&&
              g.SelectList(guest,false,save,2601,true)==(ar::LocalOnly|branch),"guest deadline survives a link gap");
        Check(g.Receive({room,2,true,false,{branch},hostEpoch,guestEpoch},2602)&&
              !g.BeginWave(guest,true,0,4,ar::LocalOnly|branch,2603)&&!g.armed.id,
              "a matching echo between local choice and Begin cannot promote that wave");
    }
    std::puts("PASS r793 Arcade host save before echo, empty decisions, link gaps and late matching proof");
// A lost Hello can change the link scope twice without advancing the fight.
    for(bool save:{false,true})for(bool timeout:{false,true}){
        ar::Channel g;g.Link(room,39,42,false,50000);
        const auto other=save?ar::Locked:ar::Unlocked;
        const auto expected=timeout?(save?ar::Unlocked:ar::Locked):other;
        ar::Plan plan{other};
        Check(plan.Push(plan.Next()),"scope prefix");
        auto send=[&](Id scope,Id at){
            g.Receive(signer,ar::Encode(signer,{room,1,true,false,plan,hostEpoch,{scope,42}}),at);
        };
        if(!timeout)send(39,9900);
        if(timeout)g.ProcessedThrough(12490);
        g.With([&](auto& s){
            Check(s.GateWave(0,true,true,9990),"first trigger before reconnect");
            const Id tick=timeout?12490:9992;
            const auto chosen=s.SelectList(guest,true,save,tick,true);
            Check((chosen&3)==expected&&s.BeginWave(guest,true,0,4,chosen,tick)==(timeout?0:39),
                  "first list before reconnect");
        });
        auto here=guest;
        g.Link(room,++here.scope,42,false,0);
        g.With([&](auto& s){
            Check(!s.peerAt&&!s.plan.branch&&!s.armed.source&&!s.local.count&&
                  s.SelectList(here,false,save,18000)==(ar::LocalOnly|expected),"lost link keeps only the schedule");
        });
        g.Link(room,++here.scope,42,false,50000);
        send(39,31000);
        Check(g.With([](auto& s){return !s.peerAt&&!s.seen&&!s.plan.branch;}),"old receipt cannot cross scope");
        if(timeout)send(here.scope,31100);
        g.With([&](auto& s){
            Check(s.schedule==expected&&s.chosenBy==(timeout?ar::Choice::GuestSave:ar::Choice::SignedHost)&&
                  s.SelectList(here,true,save,31200)==(ar::LocalOnly|expected)&&
                  !s.BeginWave(here,true,1,4,expected,31200),"same fight cannot restart pairing or switch schedules");
        });
        g.Link(room,here.scope,43,false,50000);
        Check(g.With([](auto& s){return !s.schedule&&!s.firstTrigger&&!s.fallback;}),"separate attempt after reconnect");
    }
    ar::Channel pending;pending.Link(room,39,42,false,30000);
    pending.With([](auto& s){Check(s.GateWave(0,true,true,1000),"start deadline");});
    pending.ProcessedThrough(3500);
    pending.Link(room,40,42,false,0);
    auto offline=guest;++offline.scope;
    pending.With([&](auto& s){
        Check(s.SelectList(offline,false,false,3499,true)==ar::PendingList&&
              s.SelectList(offline,false,false,3500,true)==(ar::Locked|ar::LocalOnly),"scope cannot restart deadline");
    });
    std::puts("PASS r793 Arcade reconnect keeps the attempt schedule and deadline, retires old pairing proof");
}

enum class Delivery {Normal,Before,After,DuringRoom,Invalid,Stalled,Ended};
// A poll at any of these boundaries must see exactly the previous complete
// pass. Use the real source check and signer on either side of the polls.
struct ReadProbe : ej::PairedRunAddress {
    ar::Channel& channel;
    const ej::Signer& signer;
    bool save;
    Delivery order;
    mutable unsigned polls{};
    void Poll()const{
        if(order!=Delivery::After&&order!=Delivery::Invalid)return;
        ++polls;
        channel.With([&](ar::State& s){
            Check(s.SelectList(guest,true,save,12504,true)==ar::PendingList&&
                  !s.schedule&&!s.armed.id&&!s.local.count,"no timeout during a read");
        });
    }
    bool Accept(const sockaddr_in& from,std::span<const std::uint8_t> bytes,const ej::Signer& key,
                const ej::Session& session,ej::RunSocketTrace::Row* row){
        Poll();
        return PairedRunAddress::Accept(from,bytes,key,session,row);
    }
    ej::Digest ExtensionMac(std::span<const std::uint8_t> bytes)const{
        Poll();
        const auto mac=signer.ExtensionMac(bytes);
        Poll();
        return mac;
    }
};
// Keep the socket and the idle queue real. Only the timestamps are supplied.
inline void SocketChoice(ar::Channel& g,const ej::Signer& signer,const ar::Update& update,
                         Id pass,Id readAt,bool queued,bool save,Delivery order){
    static thread_local Id clock;
    static thread_local ReadProbe* reading;
    ReadProbe peer{{},g,signer,save,order};
    reading=&peer;
    clock=readAt;
    ej::Address loop{};
    loop.value.sin_family=AF_INET;loop.value.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    ej::Udp sender(loop),receiver(loop,+[]()->Id{if(reading)reading->Poll();return clock;});
    peer.value=loop.value;peer.value.sin_port=htons(sender.Port());
    receiver.Ingress(&peer);
    if(order==Delivery::After||order==Delivery::Invalid)
        receiver.DirectFilterForSocket(+[](const sockaddr_in&,std::span<const std::uint8_t>,Id){
            reading->Poll();return false;
        });
    ej::Session session(ej::Role::Join,room.guest);
    ej::NetCounters counts{};
    const auto ready=receiver.ReadEvent();
    auto wire=ar::Encode(signer,update);
    if(order==Delivery::Invalid)wire.back()^=1;
    Check(sender.Send(ej::MakeAddress(L"127.0.0.1",receiver.Port()),wire)&&
          WaitForSingleObject(ready,2000)==WAIT_OBJECT_0,"signed Arcade packet arrived");
    if(queued){
        receiver.DrainPaired(peer,[&](auto,const sockaddr_in&){peer.Poll();return false;});
        Check(receiver.KeptCount()==1,"idle read queued exactly once");
        clock=12504;
        peer.Poll();
    }
    const bool stalled=order==Delivery::Stalled||order==Delivery::Ended;
    const bool accepted=order!=Delivery::Invalid&&order!=Delivery::Ended;
    unsigned delivered{};
    ej::Pump(receiver,signer,peer,session,nullptr,counts,pass,false,{},[]{return ej::BoardState{};},
        [](auto){return true;},{},nullptr,ej::IgnoreRules{},nullptr,nullptr,
        [&](auto bytes,const sockaddr_in&,Id stamp){
            Check(stamp==readAt,"the packet retains its own socket time");
            ++delivered;
            peer.Poll();
            if(order==Delivery::DuringRoom){
                // The old room check window now ends at the first lock, with a yield.
                Check(g.With([&](auto& s){return s.ListForAttempt(guest,save,12504,true)==ar::PendingList;}),
                      "interrupted selection yields before room lookup");
            }
            if(stalled){
                if(order==Delivery::Ended)g.Link();
                g.With([&](auto& s){
                    for(Id t:{12490ULL,12504ULL,17489ULL})
                        Check(s.SelectList(guest,false,save,t,true)==ar::PendingList,"wait through deadline plus 4999");
                    Check(s.SelectList(guest,false,save,17490,true)==(ar::LocalOnly|(save?ar::Unlocked:ar::Locked))&&
                          s.fallback&&s.chosenBy==ar::Choice::GuestSaveStalled,"stalled worker cap at deadline plus 5000");
                });
            }
            return g.Receive(peer,bytes,pass,stamp,guest.scope);
        });
    reading=nullptr;
    if(order==Delivery::After||order==Delivery::Invalid)
        Check(peer.polls==(queued?8u:6u),"every read, queue, source, route and signature checkpoint ran");
    Check(delivered==1&&!receiver.KeptCount()&&g.With([&](const auto& s){
        return s.seen==(accepted?update.serial:0)&&s.peerAt==(accepted?pass:0);
    }),"one delivery with the original network lease checks");
    if(!stalled&&(!accepted||readAt>12490)){
        Check(g.With([&](auto& s){return s.SelectList(guest,true,save,12504,true)==ar::PendingList;}),
              "a late or invalid packet does not publish the pass");
    }
    clock=stalled?17491:12504;
    g.ProcessedThrough(receiver.ProcessedThrough());
    if(stalled){
        std::ostringstream status;g.Json(status);
        Check(status.str().find("\"scheduleSource\":\"guest-save-stalled\"")!=std::string::npos,"stalled status");
        g.Link(room,39,42,false,100000);
    }
}

inline void QueueBoundary(const ej::Signer& signer){
    static thread_local Id clock;
    ej::Address loop{};
    loop.value.sin_family=AF_INET;loop.value.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    ej::Udp sender(loop),receiver(loop,+[]()->Id{return clock;});
    ej::PairedRunAddress peer{};
    peer.value=loop.value;peer.value.sin_port=htons(sender.Port());
    receiver.Ingress(&peer);
    ej::Session session(ej::Role::Join,room.guest);
    ej::NetCounters counts{};
    ar::Channel g;g.Link(room,39,42,false,30000);
    g.With([](auto& s){Check(s.GateWave(0,true,true,9990),"queue trigger");});
    auto pass=[&]{
        ej::Pump(receiver,signer,peer,session,nullptr,counts,clock,false,{},[]{return ej::BoardState{};},
            [](auto){return true;},{},nullptr,ej::IgnoreRules{},nullptr,nullptr,
            [&](auto bytes,const sockaddr_in&,Id stamp){return g.Receive(signer,bytes,clock,stamp,guest.scope);});
        g.ProcessedThrough(receiver.ProcessedThrough());
    };
    auto poll=[&](Id tick){return g.With([&](auto& s){return s.SelectList(guest,true,false,tick,true);});};
    clock=12490;
    pass();
    Check(poll(clock)==ar::PendingList,"empty pass cannot close the current clock tick");
    const auto ready=receiver.ReadEvent();
    auto wire=ar::Encode(signer,{room,1,true,false,{ar::Unlocked},hostEpoch,guestEpoch});
    const auto target=ej::MakeAddress(L"127.0.0.1",receiver.Port());
    // The last packet alone has a good signature. It shares its read tick
    // with 256 already queued packets that consume the next pass's budget.
    wire.back()^=1;
    for(unsigned i=0;i<=256;++i){
        if(i==256)wire.back()^=1;
        Check(sender.Send(target,wire)&&WaitForSingleObject(ready,2000)==WAIT_OBJECT_0,"queue delivery");
        receiver.DrainPaired(peer,[](auto,const sockaddr_in&){return false;});
        Check(receiver.KeptCount()==i+1,"all reads retained");
    }
    clock=12504;
    pass();
    Check(receiver.KeptCount()==1&&poll(clock)==ar::PendingList,"last on-time read still queued");
    pass();
    Check(!receiver.KeptCount()&&poll(clock)==ar::Unlocked,"last on-time read wins");
    g.ProcessedThrough(12400);
    g.Link(room,40,42,false,30000);
    Check(g.With([](const auto& s){return s.processedThrough==12503&&s.schedule==ar::Unlocked;}),
          "worker progress cannot go backward on reconnect");
    g.Link(room,40,43,false,30000);
    g.With([](auto& s){
        auto next=guest;++next.scope;++next.attempt;
        Check(!s.schedule&&!s.firstTrigger&&!s.fallback&&s.processedThrough==12503&&
              s.SelectList(next,true,false,12505,true)==ar::PendingList,"new attempt has a new wait");
    });
    g.ProcessedThrough(15005);
    g.With([](auto& s){
        auto next=guest;++next.scope;++next.attempt;
        Check(s.SelectList(next,true,false,15005,true)==(ar::LocalOnly|ar::Locked)&&
              s.chosenBy==ar::Choice::GuestSave&&!s.fallback,"completed deadline permits ordinary timeout");
    });
    std::puts("PASS r793 Arcade equal clock ticks, 257 queued reads across two passes, monotonic progress and new attempt");
}

inline void ConnectionWindows(std::ostream* out){
    WSADATA data{};
    Check(!WSAStartup(MAKEWORD(2,2),&data),"Arcade socket startup");
    struct Cleanup {~Cleanup(){WSACleanup();}} cleanup;
    ej::Signer signer(ej::Digest{11});
    QueueBoundary(signer);
    // Mirror the network worker in order: increment, publish the disconnected
    // link, update Arcade, increment again, publish and update on recovery.
    enum Point {Gate,AfterGate,Poll,BeforeList,AfterList,Begin,FirstLookup,SecondLookup,Timer,End};
    auto play=[&](bool h,bool save,unsigned waveAt,unsigned point,Id age,Id pass,Id readAt,bool queued,
                  Delivery order=Delivery::Normal){
        const bool socket=readAt!=0;
        const auto branch=h?ar::Unlocked:ar::Locked;
        const bool stalled=order==Delivery::Stalled||order==Delivery::Ended;
        const bool timely=!stalled&&order!=Delivery::Invalid&&readAt<=12490;
        const auto expected=timely?branch:(save?ar::Unlocked:ar::Locked);
        ar::Channel g;g.Link(room,39,42,false,100000);
        ar::Plan plan{branch};
        auto here=guest;
        Id serial{};
        auto update=[&]{return ar::Update{room,++serial,true,false,plan,hostEpoch,{here.scope,42}};};
        auto send=[&](Id at){g.Receive(signer,ar::Encode(signer,update()),at,at,here.scope);};
        const auto stale=ar::Encode(signer,update());
        ej::Session session(ej::Role::Join,room.guest);
        ej::Message hello{};hello.type=ej::Type::Hello;hello.role=ej::Role::Host;
        hello.sender=room.host;hello.receiver=room.guest;
        auto beat=[&](Id at){session.Receive(hello,at,nullptr,[]{return ej::BoardState{};},[](auto){});};
        bool changing{},changed{};
        auto lose=[&](unsigned wave,unsigned cut,Id at){
            if(socket||wave!=waveAt||point!=cut)return;
            beat(at-5000);
            Check(session.PeerPresent(at-1)&&!session.PeerPresent(at),"five second Hello timeout");
            ++here.scope;changing=changed=true;
            const auto oldScope=g.With([](const auto& s){return s.scope;});
            const auto late=ar::Encode(signer,{room,serial+1,true,false,plan,hostEpoch,{oldScope,42}});
            g.Receive(signer,late,at,at,here.scope);
            g.With([&](auto& s){
                Check(s.seen!=serial+1&&s.SameAttempt(here)&&!s.Matches(here),
                      "old receipt refused between connection publication and Arcade update");
                if(s.schedule)Check(s.SelectList(here,true,save,at)==(ar::LocalOnly|expected),
                                    "old pairing proof never qualifies a changed connection");
            });
        };
        auto recover=[&](Id at){
            if(!changing)return;
            g.Link(room,here.scope,42,false,0);
            g.With([&](auto& s){
                Check(!s.Ready(at)&&!s.peerAt&&!s.armed.source&&!s.local.branch,"disconnected proof retired");
                if(s.schedule)Check(s.SelectList(here,false,save,at)==(ar::LocalOnly|expected),"disconnected list");
                else Check(s.firstTrigger==9990&&s.SelectList(here,false,save,at,true)==ar::PendingList,"original wait");
            });
            beat(at);Check(session.PeerPresent(at),"Hello recovered");
            ++here.scope;
            g.Link(room,here.scope,42,false,100000);
            g.Receive(signer,stale,at,at,here.scope);
            Check(g.With([&](auto& s){return !s.peerAt&&!s.seen&&!s.Ready(at);}),"recovery needs new proof");
            changing=false;
        };
        if(out)*out<<(order!=Delivery::Normal?"B7 ":socket?"B6 ":"B5 ")<<h<<' '<<save<<' '<<waveAt<<' '<<point<<' '<<age<<' '
                   <<pass<<' '<<readAt<<' '<<queued;
        for(unsigned wave=0;wave<3;++wave){
            Id at=wave==0?9990:wave==1?36100:64100;
            if(wave)send(at-5100);
            lose(wave,Gate,at);
            const auto current=[&]{return !changing||age<=500;};
            g.With([&](auto& s){
                Check(s.GateWave(wave,true,current()&&s.Matches(here),at),"original trigger released");
            });
            lose(wave,AfterGate,at);
            if(!wave){
                Check(g.With([&](auto& s){return s.SelectList(here,current(),save,9992,true)==ar::PendingList;}),
                      "yield before host choice");
                lose(wave,Poll,9993);
                if(changing){
                    Check(g.With([&](auto& s){return s.SelectList(here,current(),save,9994,true)==ar::PendingList;}),
                          "poll in publication gap cannot choose stock");
                    recover(9996);
                }
                Check(plan.Push(plan.Next()),"first result");
                if(socket){
                    for(Id t=10008;t<=12488;t+=16)
                        Check(g.With([&](auto& s){return s.SelectList(here,true,save,t,true)==ar::PendingList;}),
                              "all polls up to 12488 wait");
                    SocketChoice(g,signer,update(),pass,readAt,queued,save,order);
                }else send(10000);
                at=stalled?17504:!socket?10008:order==Delivery::Normal||order==Delivery::Before?12504:12520;
            }
            if(wave&&!changed&&(socket||wave<waveAt||point>BeforeList)){
                while(!plan.Find(wave,0))Check(plan.Push(plan.Next()),"current first result");
                send(at);
            }
            lose(wave,BeforeList,at);
            const auto list=g.With([&](auto& s){return wave==2?Id{}:s.ListForAttempt(here,save,at,!wave);});
            lose(wave,AfterList,at);
            const auto choice=g.With([&](auto& s)->Id{
                return wave==2?0:s.ListReply(list,here,current(),save,at);
            });
            Check((wave==2?!choice:(choice&3)==expected)&&(!changing||wave==2||(choice&ar::LocalOnly)),
                  "the same array through every connection window");
            lose(wave,Begin,at);
            const Id token=g.With([&](auto& s){return s.BeginWave(here,current(),wave,4,choice,at);});
            if(changing||expected!=branch||stalled)Check(!token,"no pairing while the link or list differs or worker stalled");
            unsigned mask{};
            for(unsigned i=0;i<ar::Width(expected,wave);++i){
                lose(wave,i?SecondLookup:FirstLookup,at);
                if(!changing){
                    if(wave||i){
                        while(!plan.Find(wave,i)&&plan.Next().source&&plan.Next().wave<=wave)
                            Check(plan.Push(plan.Next()),"host result in order");
                        send(at);
                    }
                    if(token)g.With([&](auto& s){
                        const auto name=ar::Expected(expected,wave,i);
                        const auto action=s.Prepare(token,wave,i,name,unsigned(wave==2&&!i),ar::Witness::Live,at);
                        if(order==Delivery::Invalid&&wave==2&&!i){
                            Check(action==ar::Stock&&!s.armed.id&&s.refused[1],"no inferred Runner 1 after rejected signature");
                            return;
                        }
                        Check(s.Matches(here)&&action==ar::Track&&
                              s.Finish(token,s.armed,s.armed.id,true,at,[](Member)->const char*{return nullptr;}),
                              "pair only after current proof");
                        mask|=1u<<i;
                    });
                }else Check(!g.With([&](auto& s){return s.Matches(here);}),"old token denied before lookup");
                at+=1500;
            }
            lose(wave,Timer,at);
            const Id timer=g.With([&](auto& s){
                Check(s.schedule==expected&&s.firstTrigger==9990&&s.chosenBy==
                      (stalled?ar::Choice::GuestSaveStalled:timely?ar::Choice::SignedHost:ar::Choice::GuestSave),
                      "immutable schedule and deadline");
                return s.SelectList(here,current(),save,at);
            });
            Check((timer&3)==expected,"same cooldown");
            if(out)*out<<' '<<choice<<' '<<token<<' '<<mask<<' '<<timer;
            recover(at+1);
        }
        Check(socket||changed,"requested interruption occurred");
        if(out)*out<<'\n';
    };
    for(bool h:{false,true})for(unsigned w=0;w<3;++w)for(unsigned p=0;p<End;++p)for(Id age:{15ULL,516ULL}){
        if((p==Poll&&w)||(p==SecondLookup&&!w&&!h))continue;
        play(h,!h,w,p,age,0,0,false);
    }
    for(bool save:{false,true}){
        ar::Channel g;g.Link(room,39,42,false,50000);
        auto split=guest;++split.scope;
        g.ProcessedThrough(12490);
        g.With([&](auto& s){
            Check(s.GateWave(0,true,false,9990)&&s.SelectList(guest,true,save,9992,true)==ar::PendingList&&
                  s.SelectList(split,true,save,10008,true)==ar::PendingList&&
                  s.SelectList(split,false,save,12489,true)==ar::PendingList&&
                  s.SelectList(split,true,save,12490,true)==(ar::LocalOnly|(save?ar::Unlocked:ar::Locked)),
                  "unpublished connection neither ends nor restarts the first wait");
        });
        ar::Channel server;
        server.Link(room,19,12,true,50000);
        auto moved=host;++moved.scope;
        server.With([&](auto& s){
            const auto selected=s.SelectList(moved,true,save,9992,true);
            Check(selected==(ar::LocalOnly|(save?ar::Unlocked:ar::Locked))&&
                  !s.BeginWave(moved,true,0,4,selected,9993),"local first start during connection change");
        });
        server.Link(room,20,12,true,50000);
        Check(server.With([&](auto& s){
            return s.fallback&&s.SelectList(moved,true,!save,11000)==(ar::LocalOnly|(save?ar::Unlocked:ar::Locked));
        }),"a local host start retains fallback and its original schedule");
        auto next=room;++next.encounter;
        g.Link(next,40,42,false,50000);
        Check(g.With([](const auto& s){return !s.schedule&&!s.firstTrigger&&!s.peerAt;}),"new encounter clears choice");
    }
    std::puts("PASS r793 Arcade 98 connection changes across three waves, both saves, Hello expiry and recovery");
    constexpr Id clocks[][2]{{12480,12496},{12496,12480},{12480,12480},{12496,12496},{12490,12490},{12491,12491}};
    for(bool h:{false,true})for(bool save:{false,true})for(auto& c:clocks)for(bool queued:{false,true})
        play(h,save,0,0,0,c[0],c[1],queued);
    std::puts("PASS r793 Arcade 24 deadline cases on both direct and queued UDP reads, 2500 inclusive");
    constexpr Id race[][2]{{12480,12480},{12480,12488},{12488,12488},{12488,12490},{12490,12490},
                           {12496,12480},{12496,12496},{12480,12496}};
    for(bool queued:{false,true})for(bool h:{false,true})for(bool save:{false,true}){
        for(auto& c:race)for(auto order:{Delivery::Before,Delivery::After,Delivery::DuringRoom}){
            if(order==Delivery::DuringRoom&&(h==save||c[0]>12490||c[1]>12490))continue;
            play(h,save,0,unsigned(order),0,c[0],c[1],queued,order);
        }
        for(auto order:{Delivery::Invalid,Delivery::Stalled,Delivery::Ended})
            play(h,save,0,unsigned(order),0,12488,12488,queued,order);
    }
    std::puts("PASS r793 Arcade 74 orders on each UDP path, interrupted reads, invalid signatures, stall cap and session end");
}

// The timing replay also feeds the compiled VM test. Each line gives the
// gate, list decision, token and the exact IDs accepted by the C++ channel.
inline void Timing(std::ostream* out=nullptr){
    ej::Digest key{};key[0]=11;ej::Signer signer(key);
    auto commit=[](ar::State& s,Id token,Id now){
        const auto m=s.local.Next();
        Check(m.source&&s.Prepare(token,m.wave,m.index,m.source,m.occurrence,ar::Witness::Live,now)==ar::Track&&
              s.Finish(token,m,m.id,true,now,[](Member)->const char*{return nullptr;}),"timed member and append");
        return m.id;
    };
    ar::Plan prefix{ar::Unlocked};
    for(unsigned i=0;i<4;++i)Check(prefix.Push(prefix.Next()),"two completed waves");
    // Zero is the no-start control. The guest's own threshold is true for
    // ten seconds while fresh host updates still report just the four rows.
    for(unsigned age:{0u,499u,500u,501u,550u,575u}){
        ar::Channel h,g;
        h.Link(room,19,12,true,30000);g.Link(room,39,42,false,30000);
        h.With([&](auto& s){s.local=s.plan=prefix;s.Commit(prefix.branch,ar::Choice::HostSave);});
        g.With([&](auto& s){s.local=prefix;});
        h.SendDue(signer,9800,[&](const auto& wire){g.Receive(signer,wire,9800);});
        auto publish=[&](Id now){
            g.SendDue(signer,now,[&](const auto& wire){h.Receive(signer,wire,now);});
            h.SendDue(signer,now,[&](const auto& wire){g.Receive(signer,wire,now);});
            Check(h.With([&](const auto& s){return s.peerAt==now;}),"signed guest refresh");
            Check(g.With([&](const auto& s){return s.peerAt==now;}),"signed update accepted");
        };
        publish(10000);
        const nr_enemy::Link link{room.host,room.guest,6,1,10000,true,true,true};
        const Id tick=10000+age;
        const bool current=link.Fresh(tick),stock=age>500;
        Check(h.With([&](const auto& s){return !s.Trigger(2,false,tick)&&!s.fallback;}),"timer still holds host");
        Check(!g.With([&](const auto& s){return s.Trigger(2,true,tick);}),"guest cannot open the final wave early");
        if(!age){
            for(unsigned i=0;i<=600;++i){
                const Id now=10600+i*1000/60;
                if(i%6==0)publish(now);
                Check(g.With([&](const auto& s){return s.Ready(now)&&!s.Trigger(2,true,now);}),"still waiting for host timer");
            }
            continue;
        }
        Check(h.With([&](const auto& s){return s.Trigger(2,true,tick);}),"host starts at 40 percent");
        if(age==575)h.Link(); // Room withdrawn between the gate and Begin.
        const auto ht=h.With([&](auto& s){return s.BeginWave(host,current,2,4,ar::Unknown,tick);});
        Check(ht==(stock?0u:19u),"link age at Begin selects tracked or local wave");
        Id first{},second{};
        if(ht)first=h.With([&](auto& s){return commit(s,ht,tick);});
        h.Link();h.Link(room,19,12,true,30000);
        publish(10600);
        const bool go=g.With([&](const auto& s){
            Check(s.fallback==stock&&s.plan.count==(stock?4u:5u),"published first result or durable fallback");
            return s.Trigger(2,true,10600);
        });
        Check(go,"guest released on first recovered packet");
        const auto gt=g.With([](auto& s){return s.BeginWave(guest,true,2,4,ar::Unknown,10600);});
        Check(gt==(stock?0u:39u),"guest follows host fallback");
        if(gt)Check(g.With([&](auto& s){return commit(s,gt,10600);})==first,"second Runner 1");
        if(ht)second=h.With([&](auto& s){return commit(s,ht,tick+1500);});
        publish(12100);
        if(gt)Check(g.With([&](auto& s){return commit(s,gt,12100);})==second,"final Shambler");
        Check(g.With([&](const auto& s){return s.fallback==stock&&s.plan.count==(stock?4u:6u);}),"same-attempt retry");
        if(out)*out<<"B1 "<<age<<' '<<ht<<' '<<go<<' '<<gt<<' '<<first<<' '<<second<<'\n';
        h.Link(room,19,13,true,30000);
        Check(h.With([](auto& s){return !s.BeginWave(host,false,2,4,0,12200)&&!s.fallback&&!s.plan.count;}),
              "old Begin cannot stop a new attempt");
    }
    for(unsigned change=0;change<8;++change){
        auto here=host;auto s=Seat(true);
        switch(change){
        case 0:++here.scope;break;case 1:++here.attempt;break;case 2:++here.host;break;case 3:++here.guest;break;
        case 4:++here.run;break;case 5:++here.encounter;break;case 6:here.hosting=false;break;default:here.sub=br::Theater;
        }
        Check(!s.BeginWave(here,false,2,4,0,10550)&&!s.fallback,"unrelated local start");
    }
    std::puts("PASS r793 Arcade final wave at 499/500/501/550/575 ms, signed fallback, attempt isolation and 601 timer holds");

    for(auto branch:{ar::Locked,ar::Unlocked})for(bool local:{false,true})for(unsigned advance:{0u,1u,16u,32u}){
        ar::Channel g;g.Link(room,39,42,false,30000);
        ar::Plan plan{branch};
        Check(plan.Push(plan.Next()),"first host result");
        Id serial{};
        auto update=[&](Id at){
            const auto wire=ar::Encode(signer,{room,++serial,true,false,plan,hostEpoch,guestEpoch});
            g.Receive(signer,wire,at);
            Check(g.With([&](const auto& s){return s.seen==serial&&s.peerAt==at;}),"newer signed prefix");
        };
        update(10000);
        const bool go=g.With([](const auto& s){return s.Trigger(0,false,10099);});
        const Id sampled=10100,received=sampled+advance;
        update(received); // Worker posts after the clock read, before Select takes the lock.
        const auto selected=g.With([&](auto& s){return s.Choose(local,sampled);});
        Check(go&&selected==branch,"list uses the locked snapshot");
        update(received+1); // Another copy cannot change the array already selected.
        const auto token=g.With([&](auto& s){return s.BeginWave(guest,true,0,4,selected,received+1);});
        Check(token==39,"Begin accepts the same decision");
        const Id first=g.With([&](auto& s){return commit(s,token,received+1);});
        Id second{};
        if(branch==ar::Unlocked){
            Check(plan.Push(plan.Next()),"Runner 2 result during wait");
            update(received+1500);
            second=g.With([&](auto& s){return commit(s,token,received+1501);});
        }
        Check(g.With([&](const auto& s){return !s.fallback&&s.local.count==plan.count&&s.local.rows==plan.rows&&
              s.Ready(s.peerAt+1799)&&!s.Ready(s.peerAt+1800);}),"exact list and original expiry");
        if(out)*out<<"B2 "<<(branch==ar::Unlocked)<<' '<<local<<' '<<advance<<' '<<go<<' '<<selected<<' '
                   <<token<<' '<<first<<' '<<second<<'\n';
        for(unsigned wave:{0u,1u})for(auto prior:{ar::Unknown,branch==ar::Locked?ar::Unlocked:ar::Locked}){
            auto s=Seat(false);
            Check(s.Receive({room,1,true,false,plan,hostEpoch,guestEpoch},received)&&
                  !s.BeginWave(guest,true,wave,4,prior,received)&&s.fallback&&!s.local.branch,
                  "a later agreement cannot adopt a missing or different list");
        }
    }
    std::puts("PASS r793 Arcade 16 save and receipt orders at 0/1/16/32 ms, bound list and Begin, short list and expiry");

    // Host Select sees the old link. Refresh that same link either immediately
    // before Begin or after it. Even a local wave uses the signed list.
    for(unsigned age:{499u,500u,501u,516u,550u,575u})for(bool renew:{false,true})
    for(auto branch:{ar::Locked,ar::Unlocked})for(bool local:{false,true})for(unsigned wave=0;wave<3;++wave){
        const bool unlockedHost=branch==ar::Unlocked;
        ar::Channel h,g;
        h.Link(room,19,12,true,30000);g.Link(room,39,42,false,30000);
        h.SendDue(signer,9800,[&](const auto& wire){g.Receive(signer,wire,9800);});
        Check(g.With([&](auto& s){return !s.SelectList(guest,true,local,9800);}),"beacon leaves the local save");
        g.SendDue(signer,9900,[&](const auto& wire){h.Receive(signer,wire,9900);});
        ar::Plan prior{branch};
        for(unsigned w=0;w<wave;++w)for(unsigned i=0;i<ar::Width(branch,w);++i)
            Check(prior.Push(prior.Next()),"prior waves");
        const Id hostThreshold=h.With([&](auto& s){
            const auto choice=s.SelectList(host,true,unlockedHost,9900);
            if(wave)s.local=s.plan=prior;
            return choice;
        });
        if(wave)g.With([&](auto& s){s.local=prior;});
        auto publish=[&](Id now){
            g.SendDue(signer,now,[&](const auto& wire){h.Receive(signer,wire,now);});
            h.SendDue(signer,now,[&](const auto& wire){g.Receive(signer,wire,now);});
            Check(g.With([&](const auto& s){return s.peerAt==now&&s.plan.branch==branch;}),"signed host branch");
        };
        publish(10000);
        const Id guestThreshold=g.With([&](auto& s){return s.SelectList(guest,true,local,10000);});
        Check(hostThreshold==branch&&guestThreshold==branch,"agreed threshold");
        nr_enemy::Link link{room.host,room.guest,6,1,10000,true,true,true};
        const Id tick=10000+age;
        Check(!g.With([&](const auto& s){return s.Trigger(wave,true,tick);}),"guest waits for result or fallback");
        const Id hs=h.With([&](auto& s)->Id{
            Check(s.Trigger(wave,true,tick)&&!s.fallback,"host passes original trigger");
            return wave<2?s.SelectList(host,link.Fresh(tick),unlockedHost,tick):0;
        });
        if(renew)link.at=tick;
        const Id ht=h.With([&](auto& s){return s.BeginWave(host,link.Fresh(tick),wave,4,hs,tick);});
        const bool fallback=age>500&&(!renew||wave<2);
        Check(ht==(fallback?0u:host.scope),"stale list cannot become tracked on recovery");
        Id first{},second{};
        if(ht)first=h.With([&](auto& s){return commit(s,ht,tick);});
        publish(10600);
        const bool go=g.With([&](const auto& s){
            Check(s.fallback==fallback&&s.plan.count==prior.count+unsigned(!fallback),"same prefix or first result");
            return s.Trigger(wave,true,10600);
        });
        const Id gs=g.With([&](auto& s)->Id{return wave<2?s.SelectList(guest,true,local,10600):0;});
        const Id gt=g.With([&](auto& s){return s.BeginWave(guest,true,wave,4,gs,10600);});
        const Id expected=wave==2?0u:(unsigned(branch)|(fallback?ar::LocalOnly:0u));
        Check(go&&gs==expected&&hs==expected&&gt==(fallback?0u:guest.scope),"first recovered packet preserves both lists");
        if(gt)Check(g.With([&](auto& s){return commit(s,gt,10600);})==first,"first result");
        if(ht&&ar::Width(branch,wave)==2)second=h.With([&](auto& s){return commit(s,ht,tick+1500);});
        publish(12100);
        if(second)Check(g.With([&](auto& s){return commit(s,gt,12100);})==second,"second result");
        const Id hostTimer=h.With([&](auto& s){return s.SelectList(host,true,unlockedHost,13575);});
        const Id guestTimer=g.With([&](auto& s){return s.SelectList(guest,true,local,13600);});
        Check(hostTimer==guestTimer&&guestTimer==(unsigned(branch)|(fallback?ar::LocalOnly:0u)),"cooldown after repeat");
        for(auto* seat:{&h,&g})seat->With([&](auto& s){
            Check(s.fallback==fallback&&!s.armed.source&&s.local.count==prior.count+(fallback?0:ar::Width(branch,wave)),
                  "no pairing on fallback");
        });
        if(out)*out<<"B3 "<<age<<' '<<renew<<' '<<unlockedHost<<' '<<local<<' '<<wave<<' '<<go<<' '
                   <<hostThreshold<<' '<<hs<<' '<<ht<<' '<<hostTimer<<' '<<guestThreshold<<' '<<gs<<' '<<gt<<' '
                   <<guestTimer<<' '<<first<<' '<<second<<'\n';
    }
    std::puts("PASS r793 Arcade 144 recovery schedules at 499/500/501/516/550/575 ms, both orders, all saves and waves");

    for(auto branch:{ar::Locked,ar::Unlocked}){
        const bool local=branch==ar::Locked;
        auto h=Seat(true);
        Check(h.SelectList(host,true,!local,100)==(ar::LocalOnly|branch)&&
              h.SelectList(host,false,local,101)==(ar::LocalOnly|branch),"before echo the host keeps its own save");
        Check(h.Receive({room,1,false,false,{},guestEpoch,hostEpoch},102)&&
              h.Choose(local,103)==branch&&h.fallback&&!h.Start(0,103),"changed save cannot replace agreed branch");
        ar::Channel g;
        g.Link(room,39,42,false,30000);
        auto update=[&](Id serial,Id now){
            g.Receive(signer,ar::Encode(signer,{room,serial,true,false,{branch},hostEpoch,guestEpoch}),now);
        };
        update(1,100);
        const Id choice=unsigned(branch)|ar::LocalOnly;
        g.With([&](auto& s){
            Check(s.SelectList(guest,true,local,1899)==branch&&s.SelectList(guest,true,local,1900)==choice&&
                  !s.fallback,"expiry keeps the list without granting a token or stopping a timer");
        });
        update(2,1901);
        g.With([&](auto& s){
            Check(!s.BeginWave(guest,true,0,4,choice,1901)&&s.fallback,"late receipt cannot promote a local list");
        });
        g.Link();
        g.With([&](auto& s){
            Check(s.SelectList(guest,false,local,4000)==choice,"temporary room gap keeps the list");
            for(unsigned change=0;change<9;++change){
                auto here=guest;
                switch(change){
                case 0:++here.scope;break;case 1:++here.attempt;break;case 2:++here.host;break;case 3:++here.guest;break;
                case 4:++here.run;break;case 5:++here.encounter;break;case 6:here.hosting=true;break;
                case 7:here.node=br::Assault;break;default:here.sub=br::Theater;
                }
                Check(s.SelectList(here,false,local,4000)==(change?0:choice),
                      "only a connection change within this attempt keeps the list");
            }
        });
        g.Link(room,39,42,false,30000);update(3,4001);
        g.With([&](auto& s){
            for(unsigned wave=0;wave<3;++wave){
                const auto selected=wave<2?s.SelectList(guest,true,local,4001):0;
                Check(selected==(wave<2?choice:0)&&!s.BeginWave(guest,true,wave,4,selected,4001)&&
                      !s.local.count&&!s.armed.source,"later waves retain the list without restarting pairing");
            }
        });
        g.Link(room,39,42,false,30000,true);
        Check(g.With([&](auto& s){return !s.SelectList(guest,false,local,4002);}),"closed attempt");
        g.Link(room,39,43,false,30000);update(4,4003);
        auto next=guest;++next.attempt;
        Check(g.With([&](auto& s){return !s.SelectList(next,true,local,4003);}),"new attempt uses its local save");
    }
    std::puts("PASS r793 Arcade agreed list survives fallback and expiry, no early override, pairing or attempt leak");
    Schedules(out);
    ConnectionWindows(out);
}

inline void Refusals(){
    for(unsigned issue=0;issue<6;++issue){
        auto s=Seat(true);s.peerAt=100;s.Choose(true,100);s.Start(0,101);
        const auto m=s.local.Next();
        Check(s.Prepare(19,0,0,r1,0,ar::Witness::Missing,105)==ar::Track,"host reservation");
        if(issue==3)s.closed=true;
        if(issue==4)s.until=110;
        Check(!s.Finish(19,m,issue==0?0:issue==1?m.id+1:m.id,issue!=2,110,
               [](Member)->const char*{return "roster conflict";})&&s.refused[1]&&!s.plan.rows[0].id,"quarantine failed return");
        if(issue==3||issue==4)continue;
        for(unsigned n=1;n<6;++n){
            const auto next=s.local.Next();
            const auto choice=s.Prepare(19,next.wave,next.index,next.source,0,ar::Witness::Missing,110+n);
            if(next.source==r1){Check(choice==ar::Stock&&next.occurrence==0,"quarantined repeat cannot shift");continue;}
            Check(choice==ar::Track&&s.Finish(19,next,next.id,true,110+n,[](Member)->const char*{return nullptr;}),
                  "unrelated member still enrolls");
        }
        Check(s.plan.count==6&&!s.plan.rows[4].id&&s.plan.rows[5].id,"no ordinal assigned to either refused R1");
    }
    for(unsigned issue=0;issue<5;++issue){
        auto g=Seat(false);g.peerAt=100;g.plan.branch=ar::Unlocked;g.Commit(g.plan.branch,ar::Choice::SignedHost);g.Start(0,100);
        if(issue==0){
            Check(g.Prepare(39,0,0,r1,0,ar::Witness::Missing,101)==ar::Wait,"wait only before stock call");
            g.peerAt=2600;
        }
        if(issue==1){auto m=g.plan.Next();m.id=0;g.plan.Push(m);}
        Check(g.Prepare(39,0,0,issue==2?r3:r1,issue==3?1:0,issue==4?ar::Witness::Terminal:ar::Witness::Missing,
                        issue==0?2601:102)==ar::Stock&&g.refused[1]&&!g.armed.id,"guest quarantine");
    }
    ar::Channel link;link.Link(room,19,12,true,2000);
    link.With([](auto& s){s.peerAt=100;s.Choose(true,100);s.Start(0,100);});
    link.Link(room,19,13,true,2000);
    Check(link.With([](auto& s){return !s.Ready(101)&&!s.plan.branch&&!s.local.count;}),"attempt reset");
    std::puts("PASS r793 Arcade failure, quarantine, late or absent witness, no shifted ordinal, reset");
}
// IDs, first generations and four later redraws from r740 play 2.
// The local handles, descriptors, factions and native polling are fixtures.
struct Life {Id source,id,type;unsigned pc1,pc3,redraw;};
constexpr Life lives[]{
    {br::Bloater,3275908313257409246ULL,Sid("infected-bloater"),693450,835631,0},
    {r1,15588196653370544403ULL,saved::Runner,718319,853833,748605},
    {r2,14969770840688616798ULL,saved::Runner,720352,855696,750306},
    {r3,14286297920094593733ULL,saved::Runner,739662,871923,761175},
    {c1,14264440366639885988ULL,saved::Clicker,741834,873488,791403},
    {r1,15588195553858916192ULL,saved::Runner,841955,953951,0},
    {sh,5668325951685102849ULL,Sid("infected-shambler"),843556,955214,0}
};
inline bi::Row Body(unsigned i,bool hosting){
    const auto& life=lives[i];
    auto r=saved::Draw(life.id,hosting?life.pc1:life.pc3,life.type,true);
    r.body.handle=(hosting?0x6000:0x8000)+16*i;
    r.faction=5;r.playerFaction=3;
    return r;
}
struct Scene : saved::Scene {
    bool hosting{};
    ej::MeleeBody MeleeBinding(Id id,std::uintptr_t)const{
        for(unsigned i=0;i<std::size(lives);++i)if(lives[i].id==id){
            const auto body=Body(i,hosting).body;return {body.handle,body.generation};
        }
        return {};
    }
    void Poll(Id tick){now=tick;roster->AfterStandaloneFrame(*this,ej::VmCallSite,1);}
};
inline void Replay(){
    auto h=std::make_unique<bi::Book>(),g=std::make_unique<bi::Book>();
    saved::Start(*h,true);saved::Start(*g);
    Scene a,b;a.roster=h.get();a.hosting=true;b.roster=g.get();
    ar::Plan plan{ar::Unlocked};
    auto send=[](bi::Book& from,bi::Book& to,bool hosting,Id now){
        ej::EnemyPage p{};
        Check(from.Build(now,true,hosting?room.host:room.guest,hosting?room.guest:room.host,p),"build live roster");
        ej::EnemyPage decoded{};
        Check(ej::DecodeEnemies(ej::EncodeEnemies(p),decoded)&&decoded==p,"ordinary roster exchange");
        to.Receive(decoded,now+1);
    };
    bi::Census census;census.Activate(host);
    for(unsigned i=0;i<std::size(lives);++i){
        const auto& v=lives[i];
        auto x=Body(i,true),y=Body(i,false);
        const Id now=1000+i*1000;
        auto unsolicited=x;unsolicited.constructor=false;
        bi::Admit(*h,host,unsolicited,now);
        Check(!h->Local(v.id).key&&!unsolicited.registered,"a draw cannot enroll");
        auto m=plan.Next();
        if(!i){
            Check(v.id==v.source&&v.id!=bi::ScriptId(v.source,0),"original exact Bloater key");
            for(auto* book:{h.get(),g.get()}){
                const auto key=book->NaturalSpawn(v.source).key;
                Check(book->RecordSpawn(key,0,v.id,0,false,now,false,0,true,book==h.get()?v.pc1:v.pc3),"original constructor");
            }
        }else{
            Check(m.source==v.source&&m.id==v.id&&m.occurrence==unsigned(i==5)&&plan.Push(m),"recorded order and suffix");
            Check(ar::Register(*g,guest,plan.branch,m,y,now)!=nullptr,"no witness yet");
            Check(!ar::Register(*h,host,plan.branch,m,x,now),"host return enters once");
        }
        a.Poll(now+5);send(*h,*g,true,now+10);
        if(i)Check(!ar::Register(*g,guest,plan.branch,m,y,now+12),"matching host life and guest return");
        b.Poll(now+20);send(*g,*h,false,now+25);
        a.Poll(now+260);b.Poll(now+260);
        x.gate=bi::Admit(*h,host,x,now+265);y.gate=bi::Admit(*g,guest,y,now+265);
        Check(x.paired&&y.paired&&x.spawner==v.source&&y.spawner==v.source&&x.peer==v.id&&y.peer==v.id&&
              !x.named&&!y.named&&x.occurrence==unsigned(i==5),"two-way pairing without named fallback");
        census.Offer(host.scope,x.body,true,now);
        if(v.redraw){
            auto retry=Body(i,true);retry.body.generation=v.redraw;retry.constructor=false;
            census.Offer(host.scope,retry.body,false,now+500);
            bi::Admit(*h,host,retry,now+501);
            Check(!retry.registered&&!census.UniqueName(host,retry.body)&&
                  !h->Local(v.id).AdmitsBody(v.id,retry.body.handle,v.redraw)&&
                  ar::Register(*h,host,plan.branch,m,retry,now+502)!=nullptr,"r740 reused ID refuses new generation");
        }
    }
    Check(h->ScriptFree()==ej::MaxEnemies-7&&g->ScriptFree()==ej::MaxEnemies-7&&
          h->PeekNaturalSpawn(r1).occurrence==2&&g->PeekNaturalSpawn(r1).occurrence==2,"only seven roster lives");
    Check(census.Status().find("\"role\":\"bloater\"")!=std::string::npos,"status identifies exact boss");
    std::puts("PASS r793 r740 Arcade exact Bloater, six two-way script bindings, four redraw refusals and R1 0/1");
}
inline void InvalidBodies(){
    const auto m=ar::Plan{ar::Unlocked}.Next();
    for(unsigned issue=0;issue<13;++issue){
        auto h=std::make_unique<bi::Book>();saved::Start(*h,true);
        auto r=Body(1,true);auto here=host;auto member=m;
        switch(issue){
        case 0:r.signature.npcClass=0x2b9c020;break;case 1:r.signature.archetype=saved::Clicker;break;
        case 2:r.faction=r.playerFaction;break;case 3:r.faction=0;break;case 4:r.body.generation=0;break;
        case 5:r.body.handle=0;break;case 6:r.ambiguous=true;break;case 7:here.attempt=0;break;
        case 8:here.node=br::Assault;break;case 9:++member.occurrence;break;case 10:++member.id;break;
        case 11:here.sub=br::Theater;break;
        case 12:for(unsigned i=0;i<ej::MaxEnemies;++i)
            Check(h->RecordSpawn(h->NaturalSpawn(100+i).key,0,1000+i,0,false,100),"fill roster");
            break;
        }
        Check(ar::Register(*h,here,ar::Unlocked,member,r,200)!=nullptr&&!h->Local(m.id).key&&
              h->PeekNaturalSpawn(m.source).occurrence==0,"bad proof leaves roster and occurrence alone");
    }
    std::puts("PASS r793 Arcade class, descriptor, faction, ambiguity, capacity and body refusals");
}
inline void Run(){Table();Protocol();Timing();Refusals();Replay();InvalidBodies();}
}
