#pragma once
#include "../src/encounter_scaling_channel.hpp"
#include "boss_phase.hpp"
#include "../src/assault_director_script.hpp"
#include "boss_entry.hpp"

namespace encounter_scaling_tests {
namespace es=standalone::encounter_scaling;
namespace ws=standalone::wave_spawns;
namespace ad=standalone::assault_director;
namespace sc=ad::script;
namespace ej=encounter_join;
using Id=std::uint64_t;
inline es::Settings Parse(std::string text){std::istringstream in(text);return es::Parse(in);}
inline void BossSetup(){
    namespace hp=standalone::boss_setup;
    unsigned checks{};
    for(auto sub:{hp::Theater,hp::Resort})for(bool host:{false,true})for(bool early:{false,true})
    for(unsigned count:{1u,2u})for(unsigned health:{1u,2u}){
        const hp::Key k{11,12,6,9,sub};
        hp::Agreement a{k,2000,health,count,true};
        hp::Departure departure;auto start=a;start.key.sub=0;departure.Publish(start);
        Check(!departure.Read(5,9,sub).key&&!departure.Read(6,8,sub).key,"departure belongs to start and attempt");
        a=departure.Read(6,9,sub);
        es::EncounterHistory journal;
        const Id at=sub==hp::Theater?100:1200;
        auto open=[&](Id attempt){journal.Network({11,12,6,attempt,sub},host,true,true,"eligible",{},es::Defaults,2000,at+1);};
        if(!early)open(9);
        hp::Sample s{k,at,sub,4,hp::Target(sub),400,137};s.alive=true;
        const auto factor=journal.Setup(s,a,true);
        Check(factor==health,"independent boss setting on both seats");
        journal.Readback(k,sub,s.target,400*factor,137*factor,float(400*factor),float(137*factor),at+1);
        if(early){
            open(8);std::ostringstream old;journal.Json(old);
            Check(old.str().find("\"bossHealth\":")==std::string::npos,"pending setup cannot attach to a later attempt");
            open(9);
        }
        a.until=0;s.tick=2100;
        Check(!journal.Setup(s,a,true),"disconnect and repeated initialization cannot overwrite wounds");
        std::ostringstream status;journal.Json(status);const auto json=status.str();
        Check(json.find("\"duplicates\":1,\"attached\":1")!=std::string::npos&&
              json.find("\"bossHealth\":{\"reads\":1")!=std::string::npos&&
              json.find(health==2?"\"readback\":[800,274]":"\"readback\":[400,137]")!=std::string::npos,
              "one verified pair of setter arguments and independent post-call reading");
        journal.ResetSetup();
        Check(journal.Setup(s,a,true)==1,"an expired agreement keeps stock");
        for(unsigned issue=0;issue<11;++issue){
            auto b=s;auto agreement=a;agreement.health=2;agreement.until=3000;
            switch(issue){
            case 0:b.mode=255;break;case 1:b.mode=0;break;case 2:b.alive=false;break;case 3:b.maximum=INT_MAX;break;
            case 4:b.hp=401;break;case 5:b.hp=0;break;case 6:b.target++;break;case 7:b.key.guest++;break;
            case 8:b.route++;break;case 9:b.key.attempt++;break;default:break;
            }
            Check(journal.Setup(b,agreement,issue!=10)==1,"invalid, detached or unrelated setup runs stock");
            ++checks;
        }
        const es::Settings selected{3,count,1,health,1.f,1};
        Check(es::RowWidth(selected,3,true)==3&&es::RowWidth(selected,0,true)==(count==2?2u:0u)&&
              !es::RowWidth(selected,4,true),"Capture and Assault widths stay separate from the boss helper");
    }
    std::cout<<"PASS r782 Theater and captain health, early setup, wounded pair, one write, independent controls and "<<checks<<" refusals\n";
}
inline void Units(){
    boss_entry_tests::Run();
    BossSetup();
    const auto chosen=Parse("\xef\xbb\xbf[encounters]\r\ncaptureenemies=8 ; guards\r\nAssaultEnemiesPerWave=3\n"
        "HuntedSpawnRate=1.5 # reinforcements\nBossHealth=1\n[Else]\nHuntedActiveEnemyCap=8\n");
    Check(chosen==es::Settings{8,3,2,1,1.5f,2}&&Parse("")==es::Defaults,"decimal, BOM, section, defaults");
    for(const char* s:{"", "-1","9","1.5","2x","999999999999999999999"})
        Check(Parse(std::string("[Encounters]\nCaptureEnemies=7\nCaptureEnemies=")+s).capture==2,"independent integer fallback");
    for(const char* s:{"0",".249","8.001","nan","inf","-1","1.5x","1e2","1,5"})
        Check(Parse(std::string("[Encounters]\nHuntedSpawnRate=")+s+"\nBossHealth=8")==es::Settings{2,2,2,8,2,2},"invalid decimal fallback");
    Check(Parse("[Encounters]\nHuntedSpawnRate=.25").rate==.25f&&Parse("[Encounters]\nHuntedSpawnRate=8.00").rate==8,"rate endpoints");
    Check(es::Size(3,2,0).total==6&&!es::Size(3,2,0).capped&&es::Size(30,8,5).total==123&&
          es::Size(30,8,5).capped&&es::Size(2,2,128).total==0,"remaining encounter slots");
    Check(es::SameDoor({0,0,0},{4,1.5f,0})&&!es::SameDoor({0,0,0},{4,0,.1f})&&
          !es::SameDoor({0,0,0},{0,1.51f,0})&&!es::SameDoor({NAN,0,0},{}),"authored doorway bounds");
    ws::Transform marker{{12,1,4,1},{0,0,0,1}},copy{};
    ws::Placement displaced{},matching{};
    displaced.impose=displaced.authoredOnly=matching.impose=matching.authoredOnly=true;
    displaced.point={20,1,4};matching.point={12,1,4};
    Check(displaced.Select(&marker,marker,copy)==&marker&&!displaced.applied&&displaced.point==matching.point&&
          matching.Select(&marker,marker,copy)==&copy&&matching.applied,"host placement accepts only the selected map marker");
    const ws::Scope room{11,12,3,1};
    const Id recipe=ws::Templates.front();
    auto claims=std::make_unique<ws::Ledger>(),receiver=std::make_unique<ws::Ledger>();
    claims->Link(room,false);receiver->Link(room,true);
    ws::Point point{2,1,3};
    for(unsigned i=0;i<ws::Capacity;++i)
        Check(claims->RememberEarly(room,recipe,{800+i,900+i,1},99,&point),"reserve a real guest slot");
    Check(claims->SlotsUsed(room)==128&&es::Size(1,2,claims->SlotsUsed(room)).total==0,"early claims consume remaining capacity");
    ws::Message claim{};
    for(unsigned slot=1;slot<=ws::LegacyClaimSlots;++slot)
        Check(claims->NextMessage(room,100,claim)&&claim.birth.slot==slot&&receiver->Receive(claim,100),"legacy claim window");
    Check(!claims->NextMessage(room,100,claim),"legacy peer never sees an extended claim");
    claims->Link(room,false,true);
    for(unsigned slot=ws::LegacyClaimSlots+1;slot<=ws::Capacity;++slot){
        Check(claims->NextMessage(room,101,claim)&&claim.birth.slot==slot,"negotiated claim reaches slot 128");
        if(slot==ws::LegacyClaimSlots+1){
            Check(!receiver->Receive(claim,101),"older negotiation refuses slot 65");
            receiver->Link(room,true,true);
        }
        auto payload=ws::Encode(claim);ws::Message decoded{};
        Check(ws::Decode(payload,decoded)&&receiver->Receive(decoded,101),"extended slot round-trips on the existing claim wire");
    }
    for(unsigned n=1;n<=8;++n){
        const auto s=Parse("[Encounters]\nHoldoutEnemiesPerWave="+std::to_string(n));
        Check(s.holdout==n&&es::Unpack(es::Pack(s))==s,"Holdout INI and signed tuple round trip");
        Check(es::RowWidth(s,2,true)==(n==1?0:n)&&!es::RowWidth(s,2,false),"Holdout row width and solo");
        Check(es::HoldoutAlive(4,es::RowWidth(s,2,true))==(n==1?0u:4u*n)&&!es::HoldoutAlive(4,es::RowWidth(s,2,false))&&
              es::HoldoutAlive(1000,2)==standalone::wave_spawns::Capacity,"Holdout alive limit follows its setting, stock alone");
        Check(es::RowWidth(s,0,true)==2&&es::RowWidth(s,3,true)==2,"independent roster factors");
    }
    for(const char* bad:{"","0","9","1.5","2x","-1"})
        Check(Parse(std::string("[Encounters]\nHoldoutEnemiesPerWave=8\nHoldoutEnemiesPerWave=")+bad).holdout==2,
              "invalid Holdout entry selects the file default");
    es::activeRuleScope=318;es::blockedManagers=es::HuntedRule;es::ObserveMode(318,2);
    Check(es::CanApplyRules(),"Holdout ignores unrelated Hunted refusal");
    for(auto mask:{es::RosterRule,es::ResetRule}){
        es::blockedManagers=mask;Check(!es::CanApplyRules(),"Holdout requires roster and reset");
    }
    es::activeRuleScope=0;es::blockedManagers=0;
    es::Lease rules;
    rules.Set(es::Defaults,200,true);
    Check(rules.HoldoutGoal(12,100)==24&&rules.HoldoutGoal(12,200)==0,"agreed Defense target scales only during its lease");
    auto maximum=es::Defaults;maximum.holdout=8;
    rules.Set(maximum,200,true);
    Check(rules.HoldoutGoal(40,100)==ws::Capacity,"goal remains reachable inside the encounter ledger");
    rules.Set(es::Defaults,200,false);
    Check(!rules.HoldoutGoal(12,100),"older peer keeps the stock Defense target");
    std::puts("PASS r391 negotiated Holdout goal doubles twelve to twenty-four");
    std::puts("PASS r381 Holdout row factors, capacity inputs, defaults and manager guards");
    for(float speed:{.25f,1.5f,8.f}){
        es::HuntedClock clock;unsigned ticks{};
        for(unsigned i=0;i<=64*8;++i)ticks+=clock.Tick(i/64.f,speed,90-int(i/64),true);
        Check(ticks==unsigned(speed*8),"fractional reinforcement ticks on the stock clock");
        Check(!clock.Tick(9,speed,81,false)&&!clock.Tick(29,speed,61,true)&&
            clock.Tick(39,speed,51,true)&&!clock.Tick(39,speed,51,true),"full room and stalled frame do not bank a burst");
        Check(!clock.Tick(40,1,50,true)&&!clock.Tick(41,speed,49,true),"disconnect starts a fresh interval");
    }
    es::Fight boss;
    Check(boss.Factor(false,4)==1&&boss.Factor(true,4)==4&&boss.Factor(true,1)==4,"boss latch through disconnect");
    Check(boss.Secondary(0,100,51)&&!boss.Secondary(0,400,190)&&boss.Secondary(1,80,36)&&
          !boss.Secondary(1,320,0),"split phases scale once and reject dead actors");
    boss={};Check(boss.Factor(true,1)==1&&boss.Factor(true,8)==1,"solo boss stays stock through a later join");
    std::puts("PASS r275 encounter INI, capacity, doorway, fractional Hunted clock and boss phases");

    ej::Digest key{};key[0]=13;ej::Signer signer(key);key[0]=14;ej::Signer wrong(key);
    es::Channel host,guest;es::Pair h{11,12,15,true},g{11,12,15,false};
    auto hostSettings=chosen;hostSettings.boss=8;
    auto firstOffer=hostSettings;firstOffer.holdout=1;
    host.Link(h,hostSettings);guest.Link(g,es::Defaults);
    std::vector<std::uint8_t> wire;
    auto send=[&](auto bytes){wire.assign(bytes.begin(),bytes.end());};
    host.SendDue(signer,100,send);auto offer=wire;offer.back()^=1;
    guest.Receive(signer,offer,101);guest.Receive(wrong,wire,102);
    Check(guest.Current(103)==es::Settings{}&&!guest.Expiry(103),"bad MAC and foreign pair");
    guest.Receive(signer,wire,104);guest.SendDue(signer,105,send);
    auto echo=wire;host.Receive(signer,echo,106);
    Check(host.Current(106)==firstOffer&&guest.Current(106)==es::Settings{},"echo before host commitment");
    host.SendDue(signer,310,send);guest.Receive(signer,wire,311);
    Check(guest.Current(311)==firstOffer&&host.Current(311)==firstOffer,"confirmed host settings replace guest INI");
    Check(host.HoldoutGoalAgreed(311)&&guest.HoldoutGoalAgreed(311),"both seats verified target support");
    boss_phase_tests::Fixture local,remote;
    local.factor=host.Current(311).boss;remote.factor=guest.Current(311).boss;
    remote.bodies={{3,9234},{4,12484},0,1};
    local.Setup();remote.Setup();
    const auto& localPhase=local.gate.Current();const auto& remotePhase=remote.gate.Current();
    Check(localPhase.factor==8&&remotePhase.factor==localPhase.factor&&
          localPhase.main.observedHp==8320&&remotePhase.main.observedHp==localPhase.main.observedHp&&
          localPhase.carried.observedHp==5600&&remotePhase.carried.observedHp==localPhase.carried.observedHp,
          "signed host factor gives identical verified main and carried HP on independent lives");
    guest.Receive(signer,wire,2110);Check(!guest.Expiry(2111),"replay cannot extend the lease");
    g.rules++;guest.Link(g,es::Defaults);guest.Receive(signer,wire,2112);
    Check(!guest.Expiry(2113),"different run refuses a signed stale commit");
    ej::Session session(ej::Role::Host,11);
    ej::Message hello;hello.role=ej::Role::Join;hello.sender=12;
    session.Receive(hello,500,nullptr,[]{return ej::BoardState{};},[](auto){});
    Check(!session.SupportsEncounterScaling(),"legacy hello keeps the extension off");
    host.Link({},chosen);wire.clear();host.SendDue(signer,502,send);
    Check(wire.empty()&&host.Current(502)==es::Settings{},"old peer, solo and disconnected use stock");
    std::puts("PASS r275 signed encounter settings, replay expiry and legacy peer fallback");
}
inline Id ReadWord(const std::vector<std::uint8_t>& data,unsigned pos,unsigned bytes){
    Check(pos<=data.size()&&bytes<=data.size()-pos,"DC fixture read");
    Id value{};std::memcpy(&value,data.data()+pos,bytes);return value;
}
// Change the last retail action before installation and check every slot in the manager.
inline void RefuseUnknownAction(Id schema,Id manager){
    std::vector<sc::Slot> slots;
    const sc::scaling_vm::Route* last{};
    for(const auto& route:sc::scaling_vm::routes)if(route.ownerId==manager){
        Check(sc::scaling_vm::LocateRule(schema,route,slots.emplace_back()),"locate retail action before refusal");
        last=&route;
    }
    Check(last&&slots.size()>1,"manager has several independent slots");
    const auto* fn=reinterpret_cast<const sc::Lambda*>(slots.back().original);
    auto& word=*reinterpret_cast<Id*>(fn->code);
    const Id original=word;
    word^=1;
    const auto refusals=es::overlayRefusals.load();
    for(unsigned i=0;i<3;++i){
        Check(!sc::scaling_vm::EnsureRules(schema,manager),"unknown action refuses the manager");
        if(!i)Sleep(260); // Recheck the same mismatch after the registry cache expires.
    }
    const auto& issue=es::lastFailure;
    Check(es::overlayRefusals==refusals+1&&issue.manager==last->manager&&issue.state==last->state&&
          issue.track==last->track&&issue.action==last->index&&std::string_view(issue.reason)=="action fingerprint"&&
          issue.expected==last->hash&&issue.observed&&issue.observed!=issue.expected,"one diagnostic identifies the changed action");
    for(const auto& s:slots)Check(*reinterpret_cast<Id*>(s.address)==s.original,"all original action slots survive refusal");
    std::cout<<"Offline refused encounter action ";
    es::WriteFailure(std::cout,issue);
    std::cout<<'\n';
    Check(word==(original^1)&&es::blockedManagers.load(),"unrecognized instructions survive refusal");
    word=original;
    Sleep(260);
}

inline void RefuseExtraHuntedTrack(Id schema){
    using Row=std::array<Id,3>;
    const auto* states=*reinterpret_cast<const Row* const*>(schema+40);
    const auto stateCount=*reinterpret_cast<const std::uint16_t*>(schema+48);
    for(const auto& state:std::span(states,stateCount)){
        if(state[0]!=es::Sid("survival-wave-active"))continue;
        for(unsigned i=0;i<state[1];++i){
            const Id block=state[2]+80*i;
            if(*reinterpret_cast<const unsigned*>(block)!=0||*reinterpret_cast<const Id*>(block+8)!=0)continue;
            auto& length=*reinterpret_cast<std::uint16_t*>(block+34);
            auto& table=*reinterpret_cast<Id*>(block+40);
            const Id stock=table;
            const auto* rows=reinterpret_cast<const Row*>(stock);
            std::vector<Row> expanded(rows,rows+length);
            expanded.push_back(expanded.front());
            expanded.back()[0]=es::Sid("fixture-extra-clock");
            table=reinterpret_cast<Id>(expanded.data());
            ++length;
            const auto& clock=sc::scaling_vm::routes[0];
            sc::Slot slot{};
            Check(sc::scaling_vm::LocateRule(schema,clock,slot)&&!sc::scaling_vm::EnsureRules(schema,clock.ownerId)&&
                  *reinterpret_cast<const Id*>(slot.address)==slot.original&&std::string_view(es::lastFailure.reason)=="entry track count"&&
                  es::lastFailure.expected==4&&es::lastFailure.observed==5,"foreign entry track leaves retail clock untouched");
            --length;
            table=stock;
            Sleep(260);
            return;
        }
    }
    Check(false,"retail Hunted wave entry block");
}

inline void CheckHuntedReload(Id schema,Id manager){
    const auto& clock=sc::scaling_vm::routes[0];
    const auto& spawn=sc::scaling_vm::routes[1];
    sc::Slot first{},middle{};
    Check(sc::scaling_vm::LocateRule(schema,clock,first)&&sc::scaling_vm::LocateRule(schema,spawn,middle),"locate installed retail actions");
    auto& live=*reinterpret_cast<Id*>(middle.address);
    const Id known=live;
    live=first.original;
    Check(!sc::scaling_vm::EnsureRules(schema,manager)&&live==first.original,"a foreign replacement in a later slot survives");
    live=known;
    Check(sc::scaling_vm::EnsureRules(schema,manager)&&!es::blockedManagers.load(),"restoring the known slot recovers immediately");
    auto& word=*reinterpret_cast<Id*>(reinterpret_cast<const sc::Lambda*>(known)->code);
    const Id installed=word;
    word^=1;
    Sleep(260);
    const auto before=es::overlayRefusals.load();
    for(unsigned i=0;i<3;++i)Check(!sc::scaling_vm::EnsureRules(schema,manager),"changed owned instructions refuse the manager");
    Check(es::overlayRefusals==before+1&&live==known&&word==(installed^1)&&
          es::lastFailure.observed!=es::lastFailure.expected,"same-pointer edit is preserved and counted once");
    word=installed;
    Sleep(260);
    Check(sc::scaling_vm::EnsureRules(schema,manager)&&!es::blockedManagers.load(),"restoring installed instructions recovers");
}
inline void Scripts(const std::filesystem::path& dir,const std::filesystem::path& output){
    std::filesystem::create_directories(output);
    std::vector<std::vector<std::uint8_t>> mapped;
    std::vector<Id> visited;unsigned checked{};
    for(auto& rule:sc::scaling_vm::routes){
        auto manager=rule.ownerId;
        if(std::find(visited.begin(),visited.end(),manager)!=visited.end())continue;
        visited.push_back(manager);
        std::ifstream file(dir/(std::string(rule.manager)+".bin"),std::ios::binary);
        auto& data=mapped.emplace_back(std::istreambuf_iterator<char>(file),std::istreambuf_iterator<char>{});
        const auto bytes=unsigned(ReadWord(data,8,4)),bitmap=unsigned(ReadWord(data,bytes,4));
        const auto count=unsigned(ReadWord(data,20,4)),root=unsigned(ReadWord(data,24,8));
        unsigned schema{};
        for(unsigned i=0;i<count;++i)if(ReadWord(data,root+24*i,8)==manager&&ReadWord(data,root+24*i+8,8)==es::Sid("state-script"))
            schema=unsigned(ReadWord(data,root+24*i+16,8));
        Check(schema&&schema<bytes,"stock state script header");
        auto base=reinterpret_cast<Id>(data.data());
        for(unsigned off=0;off+8<=bytes;off+=8)if(off/64<bitmap&&(data[bytes+4+off/64]&(1u<<(off/8%8)))){
            auto ptr=ReadWord(data,off,8);Check(ptr<bytes,"stock relocation");ptr+=base;
            std::memcpy(data.data()+off,&ptr,8);
        }
        const auto address=base+schema;
        const bool hunted=manager==es::Sid("ss-survival-manager");
        if(manager==es::Sid("ss-theater-infected-fight")){
            std::vector<Id> producer;
            Check(sc::scaling_vm::Producer(address,producer),"verified Theater repeat helper");
            auto& word=*reinterpret_cast<Id*>(base+0x2f0+63*8);word^=1;
            Check(!sc::scaling_vm::Producer(address,producer),"reject a changed constructor before enabling repeats");
            word^=1;RefuseUnknownAction(address,manager);
        }
        if(hunted)RefuseExtraHuntedTrack(address);
        if(hunted||manager==es::Sid("ss-encounter-manager"))RefuseUnknownAction(address,manager);
        for(unsigned attempt=0;attempt<2;++attempt)if(!sc::scaling_vm::EnsureRules(address,manager)){
            const auto& issue=es::lastFailure;
            std::cerr<<issue.manager<<'/'<<issue.state<<'/'<<issue.track<<'/'<<issue.action<<" "<<issue.reason
                <<" expected "<<std::hex<<issue.expected<<" observed "<<issue.observed<<std::dec<<'\n';
            Check(false,"install pinned manager actions twice");
        }
        if(hunted)CheckHuntedReload(address,manager);
        for(auto& r:sc::scaling_vm::routes)if(r.ownerId==manager){
            sc::Slot slot{};Check(sc::scaling_vm::LocateRule(base+schema,r,slot),"locate installed action");
            auto fn=reinterpret_cast<const sc::Lambda*>(slot.original);
            Check(fn->count&&fn->code&&(fn->code<base||fn->code>=base+bytes),"action uses the compiled overlay");
            auto stem=std::string(r.manager)+"-"+std::to_string(&r-sc::scaling_vm::routes)+".bin";
            std::ofstream f(output/stem,std::ios::binary);
            f.write(reinterpret_cast<const char*>(&fn->count),4);
            f.write(reinterpret_cast<const char*>(fn->code),2*(fn->size-12));
            Check(bool(f),"compiled script output");++checked;
        }
    }
    Check(checked==std::size(sc::scaling_vm::routes),"all Hunted and boss routes tested");
    std::puts("PASS r281 unknown encounter actions stay untouched, report once and recover on retail reload");
    std::puts("PASS r275 retail Hunted, boss and encounter reset actions bind on all pinned schemas");
}
constexpr ws::Scope Room{3101,3102,4,1};
constexpr Id Map=653,Clicker=0x77ffa853a54d9ac7ULL,Runner=r40_wave_tests::Runner;
constexpr std::array Rows{Clicker,Runner,Runner};
inline void Endpoint(bool guest,unsigned port){
    WSADATA data{};Check(!WSAStartup(MAKEWORD(2,2),&data),"scaling loopback socket startup");
    ej::Udp udp(ej::MakeAddress(L"127.0.0.1",port+(guest?2:1)));
    const auto peer=ej::MakeAddress(L"127.0.0.1",port+(guest?1:2));
    ej::Digest key{};key.front()=37;ej::Signer signer(key);
    es::Channel channel;channel.Link({Room.host,Room.guest,19,!guest},guest?es::Settings{}:es::Settings{3,2,3,4,1.5f});
    auto ledger=std::make_unique<ws::Ledger>();auto director=std::make_unique<ad::Director>();
    ej::EnemyBook book;book.Configure(guest?ej::Role::Join:ej::Role::Host,true);book.Link(Room.run,true);book.EnterStandaloneEncounter();
    ledger->Link(Room,!guest);director->Link(Room,!guest);director->Negotiate(Room);
    if(guest)Check(director->Gate(Room,Map,ad::Site::First,1,0,GetTickCount64())==ad::Answer::Wait,"guest registers its local map before the first host birth");
    auto send=[&](auto wire){return udp.Send(peer,wire);};
    auto sign=[&](auto bytes){return signer.ExtensionMac(bytes);};
    auto verified=[&](auto bytes,auto mac){const auto expected=sign(bytes);return std::equal(expected.begin(),expected.end(),mac.begin(),mac.end());};
    const Id start=GetTickCount64();unsigned ack=0,born=0,deaths=0,guestStage=0,accepted=0;
    bool prepared=false,ended=false;Id finished{};
    std::array<Id,6> ids{},recipes{};std::array<unsigned,6> occurrences{};
    while(GetTickCount64()-start<8500){
        const Id now=GetTickCount64();channel.SendDue(signer,now,send);
        std::array<std::uint8_t,2048> buffer{};sockaddr_in from{};
        for(int n;(n=udp.Receive(from,buffer))>=0;){
            if(!peer.Same(from))continue;
            auto wire=std::span<const std::uint8_t>(buffer).first(n);
            if(channel.Receive(signer,wire,now))continue;
            if(ws::Marker(wire)&&wire.size()==ws::WireSize&&verified(wire.first(ws::PayloadSize),wire.last(32))){
                ws::Message msg{};
                Check(ws::Decode(wire.first(ws::PayloadSize),msg)&&ledger->Receive(msg,now),"receive signed birth or guest spawn claim");
            }else if(ad::Marker(wire)&&guest){
                Check(director->ReceivePacket(wire,Room,true,true,verified),"receive signed wave state");
            }else if(!guest&&wire.size()==ej::WireBytes&&signer.Authentic(wire)){
                ej::Message m{};if(ej::Decode(wire.first(ej::PayloadBytes),m)&&m.sender==Room.guest&&m.receiver==Room.host)
                    ack=(std::max)(ack,m.seq);
            }
        }
        const auto settings=channel.Current(now);
        if(settings.assault==2&&!prepared){
            prepared=true;
            const auto n=es::Size(unsigned(Rows.size()),settings.assault,0);
            Check(n.total==ids.size()&&!n.capped,"2x host settings govern both seats");
            if(guest){
                for(unsigned i=0;i<n.total;++i){ws::Point point{float(i%3),0,0};
                    Check(ledger->RememberEarly(Room,Rows[i%3],{900+i,10000+i,1},now,&point,&point),"guest ordinary spawn claim");}
            }else{
                Check(director->Gate(Room,Map,ad::Site::First,1,0,now)==ad::Answer::Allow&&director->BeginScaled(Room)==1,"host scaled wave opens");
                director->Hud(Room,Map,{standalone::assault_waves::Kind::Opening,3,3},now);
            }
        }
        if(prepared){
            ledger->Gameplay(Room,now);
            if(!guest&&born<ids.size()){
                ws::Point point{};auto recipe=Rows[born%3];
                if(ledger->GuestPoint(Room,recipe,now,point)){
                    const auto spawn=book.NaturalSpawn(recipe).key;const auto id=Id{300}+born;
                    const auto marker=Id{700}+born;
                    Check(book.RecordSpawn(spawn,marker,id,ej::WaveSpawnRecipe,false,now),"host normal roster allocation");
                    unsigned slot{};ws::Birth birth{recipe,marker,id,0,spawn.occurrence,point,true};
                    Check(ledger->Publish(Room,birth,&point,true,{},false,&slot)&&slot==born+1,"claim and host birth share a slot");
                    ids[born]=id;recipes[born]=recipe;occurrences[born]=spawn.occurrence;
                    director->Birth(Room,slot,id,now);++born;
                    Check(!director->Current(Room)->sealed,"stock forecast cannot seal a scaled group early");
                    if(born==ids.size())director->EndScaled(Room,1,now);
                }
            }
            ws::Message m{};
            while(ledger->NextMessage(Room,now,m)){
                const auto payload=ws::Encode(m);std::array<std::uint8_t,ws::WireSize> packet{};
                std::copy(payload.begin(),payload.end(),packet.begin());auto mac=sign(payload);
                std::copy(mac.begin(),mac.end(),packet.begin()+payload.size());send(packet);
            }
            if(!guest){
                const auto state=director->Current(Room);
                if(ack>deaths&&deaths<ids.size()&&state&&state->sealed){
                    const auto id=ids[deaths++];
                    director->Hud(Room,Map,{standalone::assault_waves::Kind::Population,int(ids.size()-deaths),-1,id},now);
                    director->Hud(Room,Map,{standalone::assault_waves::Kind::Population,int(ids.size()-deaths),-1,id},now);
                    Check(director->Current(Room)->outstanding.Count()==ids.size()-deaths,"duplicate kill earns one death");
                    if(deaths<ids.size())Check(director->Gate(Room,Map,ad::Site::Poll,1,born,now,0,true)==ad::Answer::Wait,"live member holds wave end");
                }
                if(!ended&&ack==7&&deaths==6){
                    Check(director->Gate(Room,Map,ad::Site::Poll,1,born,now,0,true)==ad::Answer::Allow,"all six deaths release host wave");
                    director->Gate(Room,Map,ad::Site::InRecovery,1,born,now);ended=true;
                }
                director->SendPacket(Room,now,sign,send);
                if(ended&&ack==8)break;
            }else{
                while(auto choice=ledger->Peek(Room)){
                    const auto& b=choice.birth;const unsigned i=b.slot-1;
                    Check(i==born&&i<ids.size()&&b.spawner==Rows[i%3],"guest signed type and ordinal");
                    const auto k=book.NaturalSpawn(b.spawner).key;
                    Check(k.occurrence==b.occurrence&&book.RecordSpawn(k,b.location,900+i,ej::WaveSpawnRecipe,false,now),"guest ordinary roster identity");
                    Check(ledger->Finish(Room,b,{900+i,10000+i,1},ws::Ledger::Use::Early,b.spawner),"adopt same guest claim");
                    ids[i]=b.hostId;recipes[i]=b.spawner;occurrences[i]=b.occurrence;++born;
                }
                if(!accepted&&born==ids.size()&&director->Gate(Room,Map,ad::Site::First,1,born,now)==ad::Answer::Allow)accepted=1;
                if(accepted){
                    auto state=director->Current(Room);Check(state&&state->members.Count()==6,"guest has every signed member");
                    const unsigned next=6-state->outstanding.Count();
                    Check(next==deaths||next==deaths+1,"each death observed before the next one");
                    for(unsigned i=1;i<=6;++i)Check(state->outstanding.Has(i)==(i>next),"same individual death slot");
                    deaths=next;guestStage=1+deaths;
                    if(!ended&&director->Gate(Room,Map,ad::Site::Poll,1,born,now)==ad::Answer::Allow){
                        Check(deaths==6&&director->Gate(Room,Map,ad::Site::Died,1,born,now)==ad::Answer::Consumed,"one guest wave end");
                        ended=true;finished=now;
                    }
                    if(ended)guestStage=8;
                    ej::Message ackMessage;ackMessage.type=ej::Type::Reply;ackMessage.role=ej::Role::Join;
                    ackMessage.sender=Room.guest;ackMessage.receiver=Room.host;ackMessage.seq=guestStage;send(signer.Sign(ackMessage));
                    if(ended&&now-finished>=300)break;
                }
            }
        }
        Sleep(5);
    }
    Check(prepared&&born==6&&deaths==6&&ended&&(guest||ack==8),"both endpoints settled six separate births and deaths");
    std::cout<<"{\"slots\":[";
    for(unsigned i=0;i<born;++i)std::cout<<(i?",":"")<<'['<<ids[i]<<','<<recipes[i]<<','<<occurrences[i]<<']';
    std::cout<<"],\"deaths\":"<<deaths<<",\"waveEnds\":1}\n";
}
}
