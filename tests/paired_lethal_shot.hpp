#pragma once
#include "../src/host_hits.hpp"

namespace paired_lethal_shot_tests {
namespace h=standalone::hits;
using Id=std::uint64_t;
constexpr Id hostBoot=11222755206384475687ULL,guestBoot=2595252885107544869ULL;
constexpr Id first=426142593,last=426242515,stalker=5454861603677196160ULL,runner=8410816843716098218ULL;
constexpr unsigned targetSlot=9,hostGeneration=61801,guestGeneration=62588;
// The two run-4 birth lists agree on all twelve entities. Both rosters use the same IDs.
constexpr std::array<Id,12> births{
    8419393087952807791ULL,8419391988441179580ULL,8419395286976064213ULL,8419394187464436002ULL,
    14514635994184636453ULL,8419388689906294947ULL,8419387590394666736ULL,8419390888929551369ULL,
    8419389789417923158ULL,14514634894673008242ULL,8419401884045833479ULL,8419400784534205268ULL};
inline h::Event Shot(){
    h::Event e{{hostBoot,guestBoot,1,1},13,{stalker,1,births[targetSlot],births[targetSlot]},1020.f,h::Cause::Bullet};
    e.health={100,0};e.bullet.weapon=2480600429267913356ULL;
    e.bullet.direction={.609004f,-.001006f,.793166f};
    e.bullet.world=h::BulletWorld{{-312.966797f,17.75214f,-447.62381f,17.755789f},.000306f,1,0};
    return e;
}
struct Scene : host_hit_fixture::Roster {
    bool guest{},holding{true},defender{true};
    unsigned hp{100},debits{},releases{};
    std::function<bool(bool)> returnedContact;
    std::array<bool,births.size()> corpse{};
    ej::NativeDeathDelays delays;
    unsigned Generation()const{return guest?guestGeneration:hostGeneration;}
    ej::EnemyReading ReadEnemy(Id id)const{
        const auto found=std::find(births.begin(),births.end(),id);
        Check(found!=births.end(),"the native observer sees a registered birth");
        return corpse[found-births.begin()]?ej::EnemyReading{false,true}:ej::EnemyReading{true,false,true,1,2,3,float(id==births[targetSlot]?hp:100)};
    }
    ej::EnemyReading ReadEnemyLife(Id id)const{return ReadEnemy(id);}
    std::optional<ej::EnemyReading> ReadHeldEnemyLife(Id id,unsigned generation)const{
        return generation==Generation()?std::optional{ReadEnemy(id)}:std::nullopt;
    }
    template<class Current>
    ej::DeathAttempt MirrorPeerDeath(Id id,Id peer,const ej::DeathAction& prior,Current current){
        Check(id==births[targetSlot]&&peer==id,"the offered death names the recorded stalker");
        const auto gen=Generation();
        const ej::NativeDeathDelays::Subject who{id,peer,gen,targetSlot};
        const auto observe=[&]()->ej::DeathReading{
            if(returnedContact&&!returnedContact(false))return {};
            ej::NativeDeathObservation sample{};
            if(holding){sample.victim={0x51000,10331054382303572373ULL,7};sample.sharedSeats=1;}
            ej::MarkHeldVictim(sample,[&](unsigned seat){return seat==0&&defender;});
            return ej::ClassifyNativeDeath(0x30000,gen,sample,
                [&](const auto& state){return std::optional{delays.Observe(who,state,now,first)};},[]{return false;});
        };
        return ej::SettlePeerDeath(prior,observe,[&](const auto& action){
            Check(holding&&defender&&action.generation==gen,"only the infected holding the physical defender releases");
            holding=false;++releases;return true;
        },[&]{
            if(returnedContact&&!returnedContact(true))return false;
            Check(hp==100,"stock receives one live, undamaged host or guest copy");hp=0;corpse[targetSlot]=true;++debits;return true;},
        [&](bool reserve){return current(reserve,gen);});
    }
};
struct Fixture {
    std::unique_ptr<ej::EnemyBook> book=std::make_unique<ej::EnemyBook>();
    Scene scene;
    ej::EnemyPage remote{};
    void Frame(Id tick){scene.now=tick;book->AfterStandaloneFrame(scene,ej::VmCallSite,1);}
    explicit Fixture(bool guest=false){
        scene.guest=guest;
        book->Configure(guest?ej::Role::Join:ej::Role::Host,true,ej::EnemyFollow::Off);
        book->HostAuthority(true,ej::GuestDeathAuthority::PlayerLethal);book->Link(1,true);book->EnterStandaloneEncounter();
        for(unsigned i=0;i<births.size();++i){
            const auto spawn=i==4||i==targetSlot?stalker:runner;
            if(guest)book->Spawned(spawn,77,births[i],first-2200);
            else{
                const auto key=book->NaturalSpawn(spawn).key;
                Check(book->RecordSpawn(key,77,births[i],ej::WaveSpawnRecipe,false,first-2200,false,0,true,scene.Generation()),
                      "host registers each archived occurrence");
            }
        }
        Frame(first-2000);
        for(unsigned i=0;i<2;++i){
            const Id tick=first-1700+i*300;
            Check(book->Build(tick,true,guest?guestBoot:hostBoot,guest?hostBoot:guestBoot,remote),"publish local roster");
            std::swap(remote.sender,remote.receiver);remote.role=guest?ej::Role::Host:ej::Role::Join;
            book->Receive(remote,tick);Frame(tick+180);
        }
        for(unsigned i=0;i<births.size();++i){
            const auto row=book->Local(births[i]);Check(row.paired&&row.peerId==births[i],"bind the two observed entities");
            if(!guest)book->ObserveHostGeneration(row,scene.Generation(),first-900);
            if(i!=targetSlot)scene.corpse[i]=true;
        }
        Frame(first-650);Frame(first-350);
        Check(!book->Local(births[targetSlot]).killed,"surviving stalker precedes the signed death");
        remote.count=1;remote.entries={};auto& n=remote.entries[0];
        n.spawner=stalker;n.occurrence=1;n.id=births[targetSlot];n.flags=ej::EnemyDead;
        if(!guest){remote.guestDeaths=true;n.deathTarget=n.id;n.bulletSerial=13;}
    }
    void Notice(Id tick){
        ++remote.serial;ej::EnemyPage decoded{};
        Check(ej::DecodeEnemies(ej::EncodeEnemies(remote),decoded),"numbered notice or host page uses the existing codec");
        book->Receive(decoded,tick);
    }
    void Counts(unsigned calls)const{
        const auto& s=scene;
        Check(s.debits==calls&&s.hp==(calls?0u:100u)&&s.corpse[targetSlot]==bool(calls),
              "native debit, HP and corpse agree independently of the roster");
        for(unsigned i=0;i<births.size();++i)
            Check(book->Local(births[i]).killed==s.corpse[i],"independent native life agrees for all twelve births");
    }
};
inline void GuestKill(bool noticeFirst,bool finisher=false,Id noticeSerial=13){
    Fixture f;auto& b=*f.book;f.scene.defender=!finisher;
    auto e=Shot();auto row=b.Local(e.target.hostId);
    h::Stamp binding{row.key.book,hostGeneration,0x10000,0x12000};
    Check(h::Valid(e)&&!row.reportedShot,"run-4 signed shot precedes its receipt");
    const auto link=[&](const auto& hit,const auto& stamp,float hp,Id tick){
        return h::RecordPairedLethalShot(b,hit,b.Local(e.target.hostId),stamp,hp,first-50,tick);
    };
    auto wrong=e;++wrong.scope.run;auto recycled=binding;++recycled.generation;
    Check(!link(wrong,binding,100,first)&&!link(e,recycled,100,first)&&!link(e,binding,101,first)&&
          !link(e,binding,0,first)&&!link(e,binding,100,first+h::LifeMs),"wrong room, generation, HP or age cannot establish lethal proof");
    wrong=e;wrong.health.after=1;Check(!link(wrong,binding,100,first),"a surviving guest does not supply lethal proof");
    f.remote.entries[0].bulletSerial=noticeSerial;
    if(noticeFirst)f.Notice(first);
    else{Check(link(e,binding,100,first-15),"measured bullet admitted before notice");f.Frame(first-1);}
    f.Counts(0);
    if(!noticeFirst)f.Notice(first);
    else if(noticeSerial==13)Check(link(e,binding,100,first+5),"matching hit admitted after the numbered notice");
    if(noticeSerial==13){
        Check(link(e,binding,100,first+6),"repeat hit retains its original proof");
        Check(!b.ReserveHostHitDeath(b.Local(e.target.hostId),e.target.guestId,first+7,13),
              "a ready hit cannot spend the joined death's native debit again");
    }
    f.Frame(first+20);f.Frame(first+270);
    if(finisher){
        Check(f.scene.holding&&f.scene.debits==0,"the physical player's own finisher still plays");
        f.scene.holding=false;f.Frame(first+500);
    }
    if(noticeSerial==13)Check(f.scene.debits==1&&f.scene.releases==(finisher?0u:1u),
                              "the common native path released the defender before the old three-second shot wait");
    for(unsigned i=1;i<900;++i)f.Notice(first+(last-first)*i/899);
    f.Frame(last+205);f.Frame(last+505);f.Counts(noticeSerial==13);
    const auto status=b.Json();
    Check(status.find("\"pairedLethalShotsLinked\":1")!=std::string::npos&&status.find("\"received\":900")!=std::string::npos,
          "one premise and 900 deliveries remain distinguishable");
}
inline void ReturnedLethal(){
    Fixture f;auto& b=*f.book;
    auto e=Shot();
    auto live=b.Local(e.target.hostId);
    h::Progress p{};
    p.before=100;p.bullet.readHealth=true;p.bullet.after=100;p.issued=true;p.bullet.terminalDispatched=p.bullet.terminalReturned=true;
    p.service.received=first-50;p.victim={live.key.book,hostGeneration,0x10000,0x12000};
    auto fresh=p.victim;fresh.component+=0x100;
    const auto link=[&](const h::Stamp& current){
        return h::LinkReturnedLethal(b,e,p,b.Local(e.target.hostId),current,100,0,0,first);
    };
    Check(!link(p.victim),"unchanged stamp stays on the normal dispatch path");
    auto wrong=fresh;++wrong.generation;Check(!link(wrong),"recycled actor cannot inherit a wound");
    wrong=fresh;++wrong.entry;Check(!link(wrong),"different handle cannot inherit a wound");
    p.bullet.terminalReturned=false;Check(!link(fresh),"faulted dispatch is inconclusive");
    p.bullet.terminalReturned=true;
    namespace lc=standalone::lethal_contacts;
    const lc::Key original{e.scope,e.target,p.victim}, replacement{e.scope,e.target,fresh};
    const auto slot=live.slot;
    lc::Slot previous;
    {std::lock_guard guard(lc::lock);previous=lc::slots[slot];lc::slots[slot]={original};}
    Check(lc::ClaimShot(slot,original,e.serial,[]{return h::ShotPrecondition::None;},[]{return true;})==h::ShotPrecondition::None,
          "original returned shot owns the production contact");
    h::Blow hit{};
    Check(!lc::Ready(slot,replacement,e.serial,first,hit)&&
          lc::RetainReturnedContact(slot,original,fresh,e.serial,100,0,0)&&
          !lc::MatchReturnedContact(slot,replacement,e.serial+1,100,0,0)&&
          !lc::MatchReturnedContact(slot,replacement,e.serial,99,0,0)&&
          !lc::MatchReturnedContact(slot,replacement,e.serial,100,1,0),
          "only the matching notice and unchanged life and debit counters admit a returned contact");
    f.Notice(first);f.Frame(first+1);f.Counts(0);
    f.scene.returnedContact=[&](bool enter){return lc::MatchReturnedContact(slot,replacement,e.serial,static_cast<float>(f.scene.hp),0,0,enter);};
    Check(link(fresh),"numbered measured wound survives a changed component on the original live handle");
    for(unsigned i=1;i<=595;++i)f.Notice(first+2+i);
    f.Frame(first+610);f.Frame(first+910);f.Counts(1);
    Check(!lc::MatchReturnedContact(slot,replacement,e.serial,100,0,0,true),
          "the production gate spends one stock death and never reopens the original projectile claim");
    {std::lock_guard guard(lc::lock);lc::slots[slot]=previous;}
    Check(f.scene.releases==1,"one numbered death frees the held defender once");
    std::puts("PASS r375 returned infected lethal joins its numbered death on the original handle");
}
inline void Run(){
    ReturnedLethal();
    GuestKill(false);GuestKill(true);GuestKill(true,true);GuestKill(false,false,0);GuestKill(false,false,12);
    Fixture reverse(true);reverse.Notice(first);reverse.Frame(first+250);reverse.Frame(first+510);reverse.Frame(first+760);
    reverse.Counts(1);Check(reverse.scene.releases==1,"the host kill uses the same held-defender release on the guest");
    std::puts("PASS r331 paired guest shot 13 joins its numbered notice once and releases the held defender in both arrival orders");
}
}
