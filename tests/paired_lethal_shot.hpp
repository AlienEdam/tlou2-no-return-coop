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
    unsigned startingHp{100},hp{100},debits{},releases{};
    unsigned victimSlot{targetSlot},hostGen{hostGeneration},guestGen{guestGeneration},actorCount{static_cast<unsigned>(births.size())};
    Id noticeAt{first};
    std::function<bool(bool)> returnedContact;
    std::array<bool,births.size()> corpse{};
    ej::NativeDeathDelays delays;
    unsigned Generation()const{return guest?guestGen:hostGen;}
    ej::EnemyReading ReadEnemy(Id id)const{
        const auto found=std::find(births.begin(),births.end(),id);
        Check(found!=births.end(),"the native observer sees a registered birth");
        return corpse[found-births.begin()]?ej::EnemyReading{false,true}:ej::EnemyReading{true,false,true,1,2,3,float(id==births[victimSlot]?hp:100)};
    }
    ej::EnemyReading ReadEnemyLife(Id id)const{return ReadEnemy(id);}
    std::optional<ej::EnemyReading> ReadHeldEnemyLife(Id id,unsigned generation)const{
        return generation==Generation()?std::optional{ReadEnemy(id)}:std::nullopt;
    }
    template<class Current>
    ej::DeathAttempt MirrorPeerDeath(Id id,Id peer,const ej::DeathAction& prior,Current current){
        Check(id==births[victimSlot]&&peer==id,"the offered death names the paired victim");
        const auto gen=Generation();
        const ej::NativeDeathDelays::Subject who{id,peer,gen,victimSlot};
        const auto observe=[&]()->ej::DeathReading{
            if(returnedContact&&!returnedContact(false))return {};
            ej::NativeDeathObservation sample{};
            if(holding){sample.victim={0x51000,10331054382303572373ULL,7};sample.sharedSeats=1;}
            ej::MarkHeldVictim(sample,[&](unsigned seat){return seat==0&&defender;});
            return ej::ClassifyNativeDeath(0x30000,gen,sample,
                [&](const auto& state){return std::optional{delays.Observe(who,state,now,noticeAt)};},[]{return false;});
        };
        return ej::SettlePeerDeath(prior,observe,[&](const auto& action){
            Check(holding&&defender&&action.generation==gen,"only the infected holding the physical defender releases");
            holding=false;++releases;return true;
        },[&]{
            if(returnedContact&&!returnedContact(true))return false;
            Check(hp==startingHp,"stock receives the recorded surviving host health");hp=0;corpse[victimSlot]=true;++debits;return true;},
        [&](bool reserve){return current(reserve,gen);});
    }
};
struct Fixture {
    std::unique_ptr<ej::EnemyBook> book=std::make_unique<ej::EnemyBook>();
    Scene scene;
    ej::EnemyPage remote{};
    void Frame(Id tick){scene.now=tick;book->AfterStandaloneFrame(scene,ej::VmCallSite,1);}
    explicit Fixture(bool guest=false,bool shotEight=false){
        scene.guest=guest;
        if(shotEight){
            scene.victimSlot=2;scene.actorCount=3;scene.hostGen=28309;scene.guestGen=20666;
            scene.startingHp=scene.hp=16;scene.noticeAt=129999218;scene.holding=false;
        }
        const Id host=shotEight?12665290295273053097ULL:hostBoot;
        const Id join=shotEight?18355705319264367037ULL:guestBoot;

        book->Configure(guest?ej::Role::Join:ej::Role::Host,true,ej::EnemyFollow::Off);
        book->HostAuthority(true,ej::GuestDeathAuthority::PlayerLethal);book->Link(1,true);book->EnterStandaloneEncounter();
        for(unsigned i=0;i<scene.actorCount;++i){
            const auto spawn=i==4||i==targetSlot?stalker:runner;
            if(guest)book->Spawned(spawn,77,births[i],scene.noticeAt-2200);
            else{
                const auto key=book->NaturalSpawn(spawn).key;
                Check(book->RecordSpawn(key,77,births[i],ej::WaveSpawnRecipe,false,scene.noticeAt-2200,false,0,true,scene.Generation()),
                      "host registers each archived occurrence");
            }
        }
        Frame(scene.noticeAt-2000);
        for(unsigned i=0;i<2;++i){
            const Id tick=scene.noticeAt-1700+i*300;
            Check(book->Build(tick,true,guest?join:host,guest?host:join,remote),"publish local roster");
            std::swap(remote.sender,remote.receiver);remote.role=guest?ej::Role::Host:ej::Role::Join;
            book->Receive(remote,tick);Frame(tick+180);
        }
        for(unsigned i=0;i<scene.actorCount;++i){
            const auto row=book->Local(births[i]);Check(row.paired&&row.peerId==births[i],"bind the two observed entities");
            if(!guest)book->ObserveHostGeneration(row,scene.Generation(),scene.noticeAt-900);
            if(i!=scene.victimSlot)scene.corpse[i]=true;
        }
        Frame(scene.noticeAt-650);Frame(scene.noticeAt-350);
        Check(!book->Local(births[scene.victimSlot]).killed,"surviving stalker precedes the signed death");
        remote.count=1;remote.entries={};auto& n=remote.entries[0];
        n.spawner=shotEight?runner:stalker;n.occurrence=shotEight?2:1;n.id=births[scene.victimSlot];n.flags=ej::EnemyDead;
        if(!guest){remote.guestDeaths=true;n.deathTarget=n.id;n.bulletSerial=shotEight?8:13;}
    }
    void Notice(Id tick){
        ++remote.serial;ej::EnemyPage decoded{};
        Check(ej::DecodeEnemies(ej::EncodeEnemies(remote),decoded),"numbered notice or host page uses the existing codec");
        book->Receive(decoded,tick);
    }
    void Counts(unsigned calls)const{
        const auto& s=scene;
        Check(s.debits==calls&&s.hp==(calls?0u:s.startingHp)&&s.corpse[s.victimSlot]==bool(calls),
              "native debit, HP and corpse agree independently of the roster");
        for(unsigned i=0;i<s.actorCount;++i)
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
// Session 20261210T223138961933Z. The recorder retained the handle but
// neither health-component address. Use an opaque local identity for equality.
inline void RecordedShotEight(){
    namespace lc=standalone::lethal_contacts;
    Fixture f(false,true),guest(true,true);
    auto& scene=f.scene;auto& book=*f.book;
    const auto tick=scene.noticeAt;
    h::Event shot{{12665290295273053097ULL,18355705319264367037ULL,1,1},8,
        {runner,2,births[2],births[2]},900.f,h::Cause::Bullet};
    shot.health={16.f,0.f};shot.bullet.weapon=2480600429267913356ULL;
    shot.bullet.direction={-.055932f,-.045758f,.997386f};
    shot.bullet.world=h::BulletWorld{{1104.871338f,-8.421166f,182.072021f,-8.440942f},-.002328f,1,0};
    shot.blow.weapon=shot.bullet.weapon;shot.blow.joint=16544083329787210959ULL;
    shot.blow.cause=h::BlowCause::Headshot;shot.blow.detail=h::BlowDetail::Complete;
    shot.blow.point=shot.bullet.world->point;
    shot.blow.ray={-.055932f,-.045758f,.997386f,-.002328f};
    const auto row=book.Local(shot.target.hostId);
    h::Progress progress{};progress.victim={row.key.book,28309,74335797472ULL,1};
    progress.before=progress.bullet.after=16;progress.issued=progress.bullet.readHealth=true;
    progress.bullet.terminalDispatched=progress.bullet.terminalReturned=true;progress.service.received=129999109;
    const lc::Key key{shot.scope,shot.target,progress.victim};
    lc::Slot saved;
    {std::lock_guard guard(lc::lock);saved=lc::slots[row.slot];lc::slots[row.slot]={key};}
    Check(lc::ClaimShot(row.slot,key,shot.serial,[]{return h::ShotPrecondition::None;},[&]{
        return book.ReserveHostHitDeath(row,shot.target.guestId,progress.service.received,shot.serial);
    })==h::ShotPrecondition::None,"the original terminal dispatch owns the runner");
    guest.scene.hp=0;guest.scene.corpse[2]=true;
    guest.Frame(tick-20);
    Check(!h::LinkReturnedLethal(book,shot,progress,row,progress.victim,16,0,0,tick-1),
          "a positive returned HP without the numbered notice cannot spend the original binding");
    f.Notice(tick);
    const auto notice=book.Local(shot.target.hostId);
    Check(notice.reportedShot==8&&lc::RetainReturnedContact(row.slot,key,progress.victim,8,16,0,0)&&
          h::LinkReturnedLethal(book,shot,progress,notice,progress.victim,16,0,0,tick),
          "recorded shot and its first numbered notice join before the later mismatch");
    scene.returnedContact=[&](bool enter){return lc::MatchReturnedContact(row.slot,key,8,static_cast<float>(scene.hp),0,0,enter);};
    f.Frame(tick+20);f.Frame(tick+520);f.Frame(tick+3500);
    for(unsigned i=1;i<595;++i)f.Notice(tick+(130065203-tick)*i/594);
    f.Frame(130065400);f.Frame(130065700);f.Counts(1);
    ej::EnemyPage authoritative{};
    Check(book.Build(130065720,true,shot.scope.hostBoot,shot.scope.guestBoot,authoritative),"host advertises recorded runner death");
    guest.book->Receive(authoritative,130065740);guest.Frame(130065900);
    Check(guest.book->Local(shot.target.guestId).killed&&guest.scene.debits==0&&scene.releases==0,
          "guest remains dead without a second debit and the previously ended hold is not released twice");
    {std::lock_guard guard(lc::lock);lc::slots[row.slot]=saved;}
    std::puts("PASS r375 recorded runner shot 8 and its first same-life notice settle one host death and preserve the guest death");
}
// r826 play2: P1's bullet killed the stalker P2 was shoving away. It stood 1.27 s longer.
inline void ShotDuringShove(){
    const auto run=[](bool shot,bool finisher,unsigned seats,bool terminal){
        ej::NativeDeathDelays delays;const ej::NativeDeathDelays::Subject who{7,9,627994,2};
        ej::NativeDeathObservation o{};o.victim={0x51000,0x1234,7};o.sharedSeats=seats;o.terminalVictim=terminal;
        unsigned waited{};
        for(Id at=1000;at<2300;at+=16){
            auto sample=o;sample.rescueStruggle=ej::PartnerShotEnds(sample,shot&&at>=1032,finisher);
            const auto r=ej::ClassifyNativeDeath(0x30000,627994,sample,
                [&](const auto& s){return std::optional{delays.Observe(who,s,at,1000)};},[]{return false;});
            if(r.state==ej::MeleeAtDeath::NativeAction)break;
            ++waited;
        }
        return waited;
    };
    Check(run(true,false,1,false)==2,"the shove ends on the first frame that knows the shot");
    Check(run(false,false,1,false)>70,"a melee kill still waits for the move");
    Check(run(true,true,1,false)>70,"a finisher still plays to its end");
    Check(run(true,false,1,true)>70,"a terminal victim track still plays to its end");
    Check(run(true,false,2,false)>70,"the partner's own move is left alone");
    std::puts("PASS r828 the partner's killing shot ends a shove or parry, never a finisher");
}
inline void Run(){
    RecordedShotEight();ReturnedLethal();ShotDuringShove();
    GuestKill(false);GuestKill(true);GuestKill(true,true);GuestKill(false,false,0);GuestKill(false,false,12);
    Fixture reverse(true);reverse.Notice(first);reverse.Frame(first+250);reverse.Frame(first+510);reverse.Frame(first+760);
    reverse.Counts(1);Check(reverse.scene.releases==1,"the host kill uses the same held-defender release on the guest");
    std::puts("PASS r331 paired guest shot 13 joins its numbered notice once and releases the held defender in both arrival orders");
}
}
