#pragma once

namespace r57_binding_tests {
namespace en=standalone::enemies;
namespace w=standalone::wave_spawns;
using r40_wave_tests::Runner;
using r40_wave_tests::Stalker;
constexpr w::Scope Room{57101,57102,12,1};
constexpr w::Signature RunnerType{0x02b9e658,0x9ac5fba6ad7337b9ULL,0xcde3f9e01b8bb326ULL};
constexpr std::array<w::Id,6> Hosts{58853,58866,58884,58900,58917,58933};
constexpr std::array<unsigned,6> Selected{0,4,2,5,3,6};
constexpr std::array<float,6> Distances{3.2f,1.6f,4.8f,4.6f,9.9f,.6f};
constexpr w::Point Current(unsigned host){return {static_cast<float>(20*host),.4f,125.f};}
inline w::Birth Birth(unsigned i){
    return {Runner,901+i,Hosts.at(i),static_cast<std::uint16_t>(7+i),static_cast<std::uint16_t>(i),r56_claim_tests::Points.at(i+3),true};
}
inline void Units(){
    using namespace w;
    const Point origin{0,0,0};
    const auto exact=CompareBody(RunnerType,origin,RunnerType,{150,0,0});
    Signature other=RunnerType;++other.sourceId;
    const auto alternate=CompareBody(RunnerType,origin,other,origin);
    Check(exact.kind==Match::Identity&&alternate.kind==Match::Archetype&&Better(exact,{Match::Indexed,0})&&Better({Match::Indexed,100},alternate)&&!Better(exact,exact),
          "exact native identity outranks a closer same-archetype body and ties retain the first");
    ++other.npcClass;
    Check(CompareBody(RunnerType,origin,other,origin).kind==Match::None&&CompareBody(RunnerType,origin,RunnerType,{150.01f,0,0}).kind==Match::None,
          "native class and 150 metre boundary");
    other=RunnerType;++other.archetype;
    Check(!Better(CompareBody(RunnerType,origin,other,origin),{})&&!Better(CompareBody(RunnerType,origin,RunnerType,{NAN,0,0}),{}),
          "different archetype and invalid native roots cannot match");
    Ledger ledger;ledger.Link(Room,false);auto birth=Birth(0);birth.slot=1;
    const LocalBody body{700,640,9,16};
    Message msg{Room,birth,1,false,true};
    Check(ledger.RememberEarly(Room,Runner,body,100)&&ledger.Receive(msg,110),"untyped host birth may precede its class");
    msg.expectSignature=true;
    Message waiting{};
    Check(Decode(Encode(msg),waiting)&&waiting.expectSignature&&ledger.Receive(waiting,111),"host can announce a native actor whose archetype is loading");
    auto original=ledger.Peek(Room);
    Check(ledger.AwaitingSignature(Room,original,152)&&ledger.Maintain(Room,152).job==Job::None&&
          !ledger.AwaitingSignature(Room,original,110+RepairGraceMs),"a loading native identity gets a bounded grace period");
    Check(!ledger.BindOrdinal(Room,original,body,154,[]{return true;}),"an ordinal maintenance job waits when a typed birth is in flight");
    msg.expectSignature=false;msg.signature=RunnerType;
    const auto encoded=Encode(msg);Message decoded{};
    Check(Decode(encoded,decoded)&&decoded.signature==RunnerType&&ledger.Receive(decoded,160),"typed evidence enriches an immutable birth");
    Check(!ledger.BindOrdinal(Room,original,body,163,[]{return true;}),"an ordinal job cannot race the incoming native identity");
    auto choice=ledger.Peek(Room);ledger.ReserveNominal(Room,choice);
    std::array<LocalBody,Capacity> candidates{};
    Check(ledger.Candidates(Room,choice,candidates)==1&&candidates[0]==body,"a reservation remains available to its own host");
    auto bad=msg;++bad.signature.archetype;Check(!ledger.Receive(bad,166),"conflicting native identity refused");
    bad=msg;bad.signature={};Check(ledger.Receive(bad,167)&&ledger.Peek(Room).signature==RunnerType,"old unsigned identity cannot erase a current one");
    Check(!ledger.Bind(Room,choice,body,exact,[]{return false;})&&ledger.Candidates(Room,choice,candidates)==1,"failed roster verification leaves candidate pending");
    Check(ledger.Terminal(Room,birth)&&!ledger.Bind(Room,choice,body,exact,[]{return true;}),"a terminal slot cannot take an actor after selection");
    bool registered=false;
    Check(!ledger.FinishAndRecord(Room,birth,body,Ledger::Use::Backfill,[&]{registered=true;return true;})&&!registered,
          "a terminal arriving during allocation leaves both the roster and wave ledger closed");
    ledger.RetireUnassigned(Room,{702,641,3,32},Runner,164);
    ledger.Forget(Room,body,false);
    Check(ledger.Receive(msg,8200),"refresh host presence for deferred surplus cleanup");
    const auto surplus=ledger.Maintain(Room,8201);
    Check(surplus.job==Job::Retire&&surplus.pending.body.id==702,"a refused allocation can only retire after the normal surplus delay");
    auto next=Room;++next.encounter;ledger.Link(next,false);Check(!ledger.Receive(msg,172),"an old encounter cannot reuse a reservation");
    const auto oldBase=en::base;en::base=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
    NavigationActor npc(3,39);
    native::Write(npc.Address(),en::base+RunnerType.npcClass);
    native::Write(npc.Address()+0xc0,w::Id{991});native::Write(npc.Address()+0x48,RunnerType.sourceId);
    std::array<w::Id,4> descriptor{0,0,0,RunnerType.archetype};
    native::Write(npc.Address()+0x35d0,reinterpret_cast<std::uintptr_t>(descriptor.data()));
    const auto token=en::WaveBody(npc.Address());
    Check(en::WaveSignature(token)==RunnerType,"reads the descriptor archetype when the actor override is absent");
    native::Write(npc.Address()+0x94,40u);
    Check(!en::WaveSignature(token),"a recycled local actor cannot own the previous binding");
    en::base=oldBase;
    ej::EnemyBook roster;roster.Configure(ej::Role::Join,true,ej::EnemyFollow::On);roster.Link(Room.run,true);roster.EnterStandaloneEncounter();
    const auto ticket=roster.OrderedKey(Room.run,Room.encounter,Runner,0);
    const auto nextTicket=roster.OrderedKey(Room.run,Room.encounter,Runner,1);
    ej::EnemyPage page;page.sender=Room.host;page.receiver=Room.guest;page.seq=Room.run;page.epoch=Room.encounter;page.serial=1;page.total=page.count=1;
    auto& row=page.entries[0];row.spawner=Runner;row.id=Hosts[0];row.location=18;row.flags=ej::EnemyAlive;row.recipe=ej::WaveSpawnRecipe;row.x=11;
    roster.Receive(page,1000);
    Check(!roster.RecordSpawn(ticket,18,700,ej::WaveSpawnRecipe,false,1001,true,Hosts[1])&&
          !roster.RecordSpawn(ticket,18,700,ej::WaveSpawnRecipe,false,1001+ej::EnemyFreshMs,true,Hosts[0]),"another host ID or a stale position cannot commit");
    Check(roster.RecordSpawn(ticket,18,700,ej::WaveSpawnRecipe,false,1002,true,Hosts[0])&&
          !roster.RecordSpawn(nextTicket,19,700,ej::WaveSpawnRecipe,false,1003,true),"one guest ID cannot be recorded for two wave enemies");
    page.serial=2;row.flags=ej::EnemyDead;roster.Receive(page,1004);
    Check(!roster.RecordSpawn(ticket,18,700,ej::WaveSpawnRecipe,false,1005,true,Hosts[0],false),"a death received during the native read blocks commit");
    std::cout<<"PASS r57 wave combat bindings, native identity, reservation scope and recycled actors\n";
}

struct Fixture {
    std::array<std::unique_ptr<NavigationActor>,7> actors{};
    std::array<w::LocalBody,7> bodies{};
    unsigned backfills{};
    static inline Fixture* current{};
    struct Life {
        ej::EnemyReading ReadEnemy(w::Id){ej::EnemyReading r{};r.alive=true;return r;}
        w::Id Faction(w::Id id){return id==ej::PlayerSymbol?10:20;}
        bool Faulted()const{return false;}
        w::Id WaveActor(w::Id)const{return 0;}
    } game;
    explicit Fixture(bool guest){
        for(unsigned i=0;i<(guest?7u:6u);++i){
            auto& npc=actors[i]=std::make_unique<NavigationActor>(i+2,51+i);
            native::Write(npc->Address(),en::base+RunnerType.npcClass);
            native::Write(npc->Address()+0x48,RunnerType.sourceId);native::Write(npc->Address()+0x3da0,w::Id{1});
            native::Write(npc->Address()+0x3d98,RunnerType.archetype);
            native::Write(npc->Address()+0xc0,guest?(i==4?w::Id{54788}:8000+i):Hosts[i]);
            bodies[i]=en::WaveBody(npc->Address());
            unsigned host=i;float distance=0;
            if(guest){
                const auto found=std::find(Selected.begin(),Selected.end(),i);
                host=found==Selected.end()?5:static_cast<unsigned>(found-Selected.begin());
                distance=found==Selected.end()?.1f:Distances[host];
            }
            auto point=Current(host);point[0]+=distance;
            nr_enemy::pose::NativePose pose{};pose.position={point[0],point[1],point[2],1};pose.rotation={0,0,0,1};
            native::Write(npc->Address()+0x130,pose);
            if(guest&&i<6){const auto original=Birth(i).point;
                Check(en::waveOrders.RememberEarly(Room,Runner,bodies[i],GetTickCount64(),&original,&original),"remember a genuine earlier guest call");}
        }
        current=this;
    }
    static w::Id* __fastcall SpawnMissing(w::Id* out,w::Id n,const w::Id* args,void*){
        auto& f=*current;
        Check(n==5&&args[0]==Runner&&args[1]==Birth(5).location&&!f.backfills,"one missing runner reaches the stock constructor");
        ++f.backfills;*out=f.bodies[6].actor;return out;
    }
    void Publish(unsigned i){
        const auto birth=Birth(i);const auto key=en::book.NaturalSpawn(Runner).key;
        Check(key.occurrence==i&&en::book.RecordSpawn(key,birth.location,Hosts[i],ej::WaveSpawnRecipe,false,GetTickCount64()),"host registered its physical enemy");
        w::Placement p{};p.spawner=Runner;p.captured=true;p.point=birth.point;p.result=bodies[i].actor;
        en::PublishWaveBirth(key,Room,birth.location,Hosts[i],bodies[i].actor,p);
    }
    ej::EnemyPage Page(bool guest,unsigned serial){
        ej::EnemyPage page;page.role=guest?ej::Role::Join:ej::Role::Host;page.sender=guest?Room.guest:Room.host;page.receiver=guest?Room.host:Room.guest;
        page.seq=Room.run;page.epoch=Room.encounter;page.serial=serial;page.total=page.count=6;
        for(unsigned i=0;i<6;++i){
            const auto birth=Birth(i);const auto view=en::book.TrialView(Runner,birth.occurrence);
            auto& row=page.entries[i];row.location=birth.location;row.spawner=Runner;row.occurrence=birth.occurrence;
            row.id=guest?view.key.id:Hosts[i];row.flags=ej::EnemyAlive;row.health=100;row.recipe=ej::WaveSpawnRecipe;
            const auto p=Current(i);row.x=p[0];row.y=p[1];row.z=p[2];
        }
        return page;
    }
};

#include "spawn_claims_wave.hpp"

inline void Endpoint(bool guest,unsigned port,bool checkClaims=false){
    WSADATA ws{};Check(!WSAStartup(MAKEWORD(2,2),&ws),"binding WinSock");
    ej::Udp udp(ej::MakeAddress(L"127.0.0.1",port+(guest?2:1)));
    const auto peer=ej::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    std::unique_ptr<ej::Udp> combatSocket;
    if(checkClaims)combatSocket=std::make_unique<ej::Udp>(ej::MakeAddress(L"127.0.0.1",port+(guest?4:3)));
    en::Clear();en::Configure(!guest);ej::Digest secret{};secret[0]=57;en::Pair(secret);
    ej::Signer roster(secret);en::book.Link(Room.run,true);en::book.EnterStandaloneEncounter();en::waveOrders.Link(Room,!guest);
    en::base=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
    standalone::enemy_animation::readNativeRoot=enemy_fixture::InfectedActor::Read;
    const auto start=GetTickCount64();nr_enemy::Link link{Room.host,Room.guest,Room.run,Room.encounter,start,true,!guest,true};
    en::channel.LinkState(link);
    for(unsigned i=0;i<6;++i){
        const auto slot=static_cast<std::uint16_t>(i+1);
        w::Birth b{Stalker,150+i,1900+i,slot,static_cast<std::uint16_t>(i)};
        if(guest)Check(en::waveOrders.Receive({Room,b,slot,false,true},start)&&
            en::waveOrders.Finish(Room,b,{709+i,240+i,1,18+i},w::Ledger::Use::Natural,Stalker),"previous wave complete on guest");
        else Check(en::waveOrders.Publish(Room,b),"previous wave complete on host");
    }
    Fixture f(guest);unsigned reserved{},phase{},serial{};w::Id lastPage{},finished{};bool ack{};
    if(!guest)for(unsigned i=0;i<6;++i)f.Publish(i);
    while(GetTickCount64()-start<8500){
        const auto now=GetTickCount64();link.at=now;en::channel.LinkState(link);
        if(!guest)en::waveOrders.Gameplay(Room,now);
        en::Send(now,[&](std::span<const std::uint8_t> bytes){
            if(!guest&&phase<2&&w::Marker(bytes)){
                w::Message m;Check(w::Decode(bytes.first(w::PayloadSize),m),"host emitted a valid wave birth");
                if(m.birth.slot>8)return true;
            }
            return udp.Send(peer,bytes)&&udp.Send(peer,bytes);
        });
        std::array<std::uint8_t,1408> buffer{};sockaddr_in from{};
        for(int n=udp.Receive(from,buffer);n>=0;n=udp.Receive(from,buffer)){
            Check(peer.Same(from),"fixture peer");
            const auto bytes=std::span<const std::uint8_t>(buffer).first(static_cast<unsigned>(n));
            if(n==1&&!guest){phase=(std::max)(phase,static_cast<unsigned>(bytes[0]));continue;}
            if(n==static_cast<int>(ej::EnemyWireBytes)){
                ej::EnemyPage page;
                Check(roster.Authentic(bytes)&&ej::DecodeEnemies(bytes.first(ej::EnemyPayloadBytes),page)&&
                      page.receiver==(guest?Room.guest:Room.host)&&page.sender==(guest?Room.host:Room.guest),"authenticated combat roster");
                en::book.Receive(page,now);
                if(!guest){
                    for(unsigned i=0;i<6;++i){
                        const auto view=en::book.Local(Hosts[i]);
                        const w::Id expected=Selected[i]==4?54788:8000+Selected[i];
                        Check(view.paired&&view.peerId==expected,"host combat lookup names the guest body that actually won");
                    }
                    ack=true;
                }
            }else Check(en::Receive(bytes,from,peer,now),"normal signed birth reception");
        }
        if(guest){
            const auto work=en::waveOrders.Maintain(Room,now);
            if(work.job==w::Job::Resolve){
                const auto outcome=en::ResolveEarly(f.game,Room,work.choice,now);
                if(outcome==en::Resolution::Waiting&&work.choice.birth.slot<=8)reserved|=1u<<(work.choice.birth.slot-7);
                Check(outcome!=en::Resolution::Missing,"an eligible reference identity should have been found");
            }
            if(work.job==w::Job::Backfill){
                Check(work.choice.birth.hostId==Hosts.back(),"the protected original runner cannot be stolen for the last slot");
                const auto birth=work.choice.birth;const std::array<w::Id,5> args{Runner,birth.location,0,0,1};w::Id out[2]{};
                en::Game native{&f};en::GuestWave(native,Fixture::SpawnMissing,out,5,args,link,work.choice,true);
                Check(out[0]==f.bodies[6].actor,"the backfill is a separate physical actor");
            }
            const auto counts=en::waveOrders.Status();
            if(reserved==3)phase=(std::max)(phase,1u);
            if(counts.pairedEarly>=2)phase=2;
            if(phase){std::array<std::uint8_t,1> step{static_cast<std::uint8_t>(phase)};udp.Send(peer,step);}
            if(counts.backfills){
                Check(!en::book.Local(f.bodies[1].id).key&&counts.pairedEarly==5,"the superseded original remains outside combat");
                const auto selected=en::book.Local(f.bodies[4].id);
                Check(selected.paired&&selected.peerId==58866&&selected.key.id==54788,"P2 resolves its recorded attacker to P1's runner");
                const auto wrong=en::WaveKey(Room,Birth(3));
                Check(!en::book.RecordSpawn(wrong,Birth(3).location,f.bodies[4].id,ej::WaveSpawnRecipe,false,now,true),
                      "another living combat record cannot reuse this body");
                ack=true;
            }
        }
        if((guest?ack:phase>=1)&&now-lastPage>=60){lastPage=now;const auto page=roster.SignEnemies(f.Page(guest,++serial));udp.Send(peer,page);udp.Send(peer,page);}
        if(ack){if(!finished)finished=now;if(now-finished>500){
            const auto report=checkClaims?ClaimExchange(guest,f,*combatSocket,ej::MakeAddress(L"127.0.0.1",port+(guest?3:4)),link,secret):en::waveOrders.ReportJson();
            std::cout<<report<<'\n';return;
        }}
        Sleep(4);
    }
    throw std::runtime_error("Wave combat bindings did not converge "+en::waveOrders.ReportJson());
}
}
