#pragma once

namespace r59_host_death_tests {
using Id=std::uint64_t;
constexpr Id HostBoot=59101,GuestBoot=59102,Spawner=5901,Origin=10000;
constexpr std::array<Id,7> Hosts{31408,31316,31338,58884,58933,58917,58853};
// Only the host serials and queue offsets are from Jackson. The guest script IDs belong to this fixture.
constexpr std::array<Id,7> Guests{9101,9102,9103,9104,9105,9106,9107};
constexpr std::array<unsigned,7> FirstAge{0,16,16,0,0,16,0},DeathAfterFirstObservation{532,15,1109,641,453,843,16};
constexpr std::array<std::array<unsigned,2>,7> Retries{{{407,0},{0,0},{407,813},{422,0},{406,0},{406,0},{0,0}}};

struct Scene : host_hit_fixture::Roster {
    bool guest{},paused{},holding{};
    std::array<bool,7> dead{};
    unsigned nativeCalls{},lifeReads{};
    const auto& Ids()const{return guest?Guests:Hosts;}
    unsigned Index(Id id)const{
        auto it=std::find(Ids().begin(),Ids().end(),id);
        Check(it!=Ids().end(),"native life check uses this PC's script ID");
        return static_cast<unsigned>(it-Ids().begin());
    }
    bool Paused()const{return paused;}
    ej::EnemyReading ReadEnemy(Id id)const{return dead[Index(id)]?ej::EnemyReading{false,true}:reading;}
    ej::EnemyReading ReadEnemyLife(Id id){++lifeReads;return ReadEnemy(id);}
    template<class Gate> ej::DeathAttempt MirrorPeerDeath(Id id,Id peer,const ej::DeathAction& previous,Gate current){
        Check(guest&&peer==Hosts[Index(id)],"only the guest mirrors these host deaths");
        const auto observe=[&]()->ej::DeathReading{
            return holding?ej::DeathReading{ej::MeleeAtDeath::LocalPair}:ej::DeathReading{ej::MeleeAtDeath::Free,{id,0,0,0,1,0}};
        };
        return ej::SettlePeerDeath(previous,observe,[](const auto&){return false;},
            [&]{Check(!dead[Index(id)],"no stock death after native confirmation");++nativeCalls;return true;},current);
    }
};
inline void Frame(ej::EnemyBook& book,Scene& game,Id tick){
    game.now=tick;book.AfterStandaloneFrame(game,ej::VmCallSite,1);
}
inline void Start(ej::EnemyBook& book,Scene& game){
    book.Configure(game.guest?ej::Role::Join:ej::Role::Host,true,ej::EnemyFollow::Off);
    book.HostAuthority(true);book.Link(59,true);book.EnterStandaloneEncounter();
    for(auto id:game.Ids())book.Spawned(Spawner,17,id,Origin);
    Frame(book,game,Origin);
}
inline ej::EnemyPage Page(ej::EnemyBook& book,const Scene& game,Id tick){
    ej::EnemyPage p;
    Check(book.Build(tick,true,game.guest?GuestBoot:HostBoot,game.guest?HostBoot:GuestBoot,p)&&p.count==Hosts.size(),"complete signed death fixture roster");
    return p;
}
inline void Receive(ej::EnemyBook& book,const ej::EnemyPage& page,Id tick){
    book.Receive(page,tick);
    book.Receive(page,tick); // a network retry cannot create another offer
}
inline std::vector<Id> Queue(ej::EnemyBook& book,Id local){
    std::vector<ej::EnemyEvent> events;book.Drain(events);
    std::vector<Id> ticks;
    for(const auto& e:events)if(e.kind==ej::EnemyEventKind::HostQueued){
        Check(e.id==local&&e.value==ticks.size()+1,"per-enemy queue numbering");
        ticks.push_back(e.tick);
    }
    return ticks;
}
inline void Replay(ej::EnemyBook& book,Scene& game,const ej::EnemyPage& terminal,const ej::EnemyPage& stale,unsigned i){
    const Id begin=20000+4000*i;
    Receive(book,terminal,begin);book.Receive(stale,begin);
    game.holding=i==0||i==2||i==3||i==5;
    Frame(book,game,begin);
    std::vector<Id> expected{begin};
    const Id deadAt=begin+FirstAge[i]+DeathAfterFirstObservation[i];
    for(const auto offset:Retries[i]){
        if(!offset)break;
        Frame(book,game,expected.back()+400);
        Frame(book,game,begin+offset);
        expected.push_back(begin+offset);
    }
    // The native death times are observed inputs. The source does not record every intermediate frame.
    game.dead[i]=true;Frame(book,game,deadAt);Frame(book,game,deadAt+1000);
    Check(book.Local(Guests[i]).killed&&Queue(book,Guests[i])==expected,"recorded guest offer times and positive native death");
}
inline void Units(){
    Scene host,guest;guest.guest=true;
    auto h=std::make_unique<ej::EnemyBook>(),g=std::make_unique<ej::EnemyBook>();
    Start(*h,host);Start(*g,guest);
    auto first=Page(*h,host,Origin);
    g->Receive(first,Origin+5);Frame(*g,guest,Origin+200);
    host.dead[0]=true;Frame(*h,host,Origin+500);
    auto terminal=Page(*h,host,Origin+500);
    const Id start=Origin+550;
    guest.holding=true;Receive(*g,terminal,start);Frame(*g,guest,start);
    for(unsigned n=1;n<=4;++n){
        const Id previous=start+(n-1)*401;
        Frame(*g,guest,previous+400);Frame(*g,guest,previous+401);
    }
    Frame(*g,guest,start+3200);Check(!guest.nativeCalls&&!g->Local(Guests[0]).killed,"held offers cannot kill or advance a wave");
    guest.holding=false;Frame(*g,guest,start+3210);Frame(*g,guest,start+4000);
    guest.dead[0]=true;Frame(*g,guest,start+4300);
    Check(guest.nativeCalls==1&&g->Local(Guests[0]).killed&&Queue(*g,Guests[0])==std::vector<Id>{start,start+401,start+802,start+1203,start+1604},
          "strict 400 ms threshold, four retries and one pending release");
    const auto key=g->OrderedKey(59,1,Spawner,0);
    Check(g->RecordSpawn(key,19,19001,0,false,start+4400),"replace the retired local body");
    terminal.serial+=50;g->Receive(terminal,start+4500);
    // The replacement is now in the book, so use the generic native fixture for discovery.
    host_hit_fixture::Roster replacement;replacement.now=start+4550;
    g->AfterStandaloneFrame(replacement,ej::VmCallSite,1);
    Check(g->Local(19001).alive&&!g->Local(19001).peerKilled,"a previous body's terminal cannot bind to a replacement");
    auto isolated=std::make_unique<ej::EnemyBook>();Scene join;join.guest=true;Start(*isolated,join);
    isolated->Receive(first,Origin+1);Frame(*isolated,join,Origin+200);
    join.paused=true;isolated->Receive(terminal,Origin+401);Frame(*isolated,join,Origin+401);
    Check(join.nativeCalls==0&&join.lifeReads==0,"pausing leaves the native queue untouched");
    auto reboot=terminal;++reboot.sender;isolated->Receive(reboot,Origin+420);
    join.paused=false;Frame(*isolated,join,Origin+605);
    Check(!join.nativeCalls&&Queue(*isolated,Guests[0]).empty(),"a new peer boot cannot finish the prior boot's order");
    isolated->Link(60,true);isolated->EnterStandaloneEncounter();isolated->Receive(terminal,Origin+1000);
    Frame(*isolated,join,Origin+1020);
    Check(!join.nativeCalls,"an old run cannot act in a new encounter");
    // An unprotected live body retries its native call at most five times even with continued duplicate host pages.
    auto freeBook=std::make_unique<ej::EnemyBook>();Scene freeGame;freeGame.guest=true;Start(*freeBook,freeGame);
    freeBook->Receive(first,Origin+1);Frame(*freeBook,freeGame,Origin+200);
    Receive(*freeBook,terminal,start);
    for(unsigned n=0;n<9;++n){Frame(*freeBook,freeGame,start+n*401);Receive(*freeBook,terminal,start+n*401);}
    Check(freeGame.nativeCalls==5&&!freeBook->Local(Guests[0]).killed,"five offers to a living actor do not manufacture a death");
    std::cout<<"PASS r59 host death queue boundaries, native readback and encounter ownership\n";
}
inline void Endpoint(bool guest,unsigned port){
    constexpr unsigned Finished=8;
    WSADATA ws{};Check(!WSAStartup(MAKEWORD(2,2),&ws),"r59 sockets");
    ej::Udp udp(ej::MakeAddress(L"127.0.0.1",port+(guest?2:1)));
    const auto other=ej::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    ej::Digest secret{};secret[0]=59;ej::Signer sign(secret);
    auto book=std::make_unique<ej::EnemyBook>();Scene scene;scene.guest=guest;Start(*book,scene);
    unsigned stage{},nextHost{};ej::EnemyPage outgoing{},lastHost{};
    if(guest)outgoing=Page(*book,scene,Origin);
    auto send=[&](unsigned ordinal,const ej::EnemyPage& p){
        std::array<std::uint8_t,ej::EnemyWireBytes+1> envelope{};
        envelope[0]=static_cast<std::uint8_t>(ordinal);
        const auto signedPage=sign.SignEnemies(p);std::copy(signedPage.begin(),signedPage.end(),envelope.begin()+1);
        Check(udp.Send(other,envelope),"r59 signed roster delivery");
    };
    const auto start=GetTickCount64();Id lastSent{};
    while(GetTickCount64()-start<8500){
        const auto now=GetTickCount64();
        if(guest&&(!lastSent||now-lastSent>=60)){send(stage,outgoing);lastSent=now;}
        sockaddr_in from{};std::array<std::uint8_t,ej::EnemyWireBytes+1> bytes{};
        for(int n=udp.Receive(from,bytes);n>=0;n=udp.Receive(from,bytes)){
            Check(n==static_cast<int>(bytes.size())&&other.Same(from),"known peer and envelope size");
            const unsigned request=bytes[0];
            const auto wire=std::span<const std::uint8_t>(bytes).subspan(1);
            ej::EnemyPage received;
            Check(sign.Authentic(wire)&&ej::DecodeEnemies(wire.first(ej::EnemyPayloadBytes),received)&&!received.guestDeaths&&
                  received.sender==(guest?HostBoot:GuestBoot)&&received.receiver==(guest?GuestBoot:HostBoot)&&
                  received.role==(guest?ej::Role::Host:ej::Role::Join)&&received.seq==59&&received.epoch==1,"both ends verify the signed game roster");
            if(guest){
                if(request!=stage)continue;
                if(stage==Finished){
                    std::cout<<book->Json()<<"\n";return;
                }
                if(!stage){Receive(*book,received,Origin+201);Frame(*book,scene,Origin+202);
                    for(auto id:Guests)Check(book->Local(id).peerAlive,"guest first saw all seven host enemies alive");
                }else Replay(*book,scene,received,lastHost,stage-1);
                lastHost=received;++stage;lastSent=0;
                outgoing=Page(*book,scene,scene.now);
            }else{
                if(request+1==nextHost){send(request,outgoing);continue;}
                if(request!=nextHost||request>Finished)continue;
                const Id tick=Origin+200+1000*request;
                Receive(*book,received,tick);Frame(*book,scene,tick);
                if(request&&request<Finished)scene.dead[request-1]=true;
                Frame(*book,scene,tick+210);
                outgoing=Page(*book,scene,tick+210);
                send(request,outgoing);++nextHost;
                if(request==Finished){
                    for(auto id:Hosts)Check(book->Local(id).killed&&book->Local(id).peerKilled,"host saw both real roster confirmations for this pair");
                    send(request,outgoing);std::cout<<book->Json()<<"\n";return;
                }
            }
        }
        Sleep(1);
    }
    throw std::runtime_error("r59 two independent game rosters timed out");
}
}
