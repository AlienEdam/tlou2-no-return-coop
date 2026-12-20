#pragma once
#include "../src/human_death.hpp"
#include "../src/assault_director.hpp"
#include "peer_death_damage.hpp"

namespace human_death_tests {
namespace hd=standalone::human_death;
namespace ad=standalone::assault_director;
namespace lc=standalone::lethal_contacts;
namespace gc=standalone::guest_combat;
namespace h=standalone::hits;
using Id=std::uint64_t;
using Actor=r60_death_tests::Enemy;
constexpr Id Host=10736348485194874124ULL,Guest=5613716262093702066ULL,Spawner=668165364063491068ULL;
constexpr Id Enemy=14800086425384690761ULL,Weapon=14618850115858556624ULL;
constexpr Id Notice=67965562,Hit=67965593,Next=67965609,WaveEnd=68022109;
constexpr unsigned Gen=294420;
constexpr Id Image=0x180000000ULL;
constexpr ad::Scope Room{Host,Guest,1,1};

inline void Init(Actor& a){
    a.Init(Image,Enemy,1,100,1);
    Actor::Put(a.body,0x94,Gen);
    Actor::Put(a.health,0,Image+gc::HealthVtable);
}

// The archived handle stayed fixed through both moves. Use fixture addresses
// and separate health storage. Player clearance and the Die return are inputs.
struct Scene;
struct Native:host_hit_fixture::Roster {
    Scene* context;
    bool faulted{};
    explicit Native(Scene* s):context(s){}
    bool Faulted()const{return faulted;}
    bool Die(Id id);
};
struct Scene:Native {
    ej::EnemyBook& book;
    std::unique_ptr<ad::Director> director=std::make_unique<ad::Director>();
    Actor first{},hit{},later{};
    unsigned damage{},deaths{},checks{};
    Id died{};
    bool fixed{},busy{},fault{};
    explicit Scene(ej::EnemyBook& b,bool apply):Native(this),book(b),fixed(apply){
        director->Link(Room,false);
        Init(first);Init(hit);Init(later);
        Actor::Put(hit.body,0x80,Actor::Address(first.entry));
        Actor::Put(later.body,0x80,Actor::Address(first.entry));
        reading.health=1;
    }
    void Frame(Id tick){now=tick;book.AfterStandaloneFrame(*this,ej::VmCallSite,1);}
    ej::EnemyReading ReadEnemyLife(Id id)const{
        if(id==Enemy+1&&deaths)return {false,true};
        return ReadEnemy(id);
    }
    lc::Key Key(Actor& a){
        return {{Host,Guest,1,1},{Spawner,0,Enemy,Enemy},
                {book.Local(Enemy).key.book,Gen,Actor::Address(first.entry),Actor::Address(a.health)}};
    }
    template<class Current>
    ej::DeathAttempt MirrorPeerDeath(Id id,Id peer,const ej::DeathAction& prior,Current current){
        if(id==Enemy+1)return {};
        const auto row=book.Local(id);
        Check(id==Enemy&&peer==Enemy&&row.peerKilled&&!row.peerAlive&&row.alive&&row.paired,"host confirmed this exact human");
        const auto key=Key(now==Hit?hit:later);
        const auto body=gc::VerifiedDeathBody(Image,id,key.victim);
        Check(body&&current(false,Gen),"verified guest registry handle and generation");
        if(fixed){
            if(auto verdict=hd::Check(row.slot,key,body,true,now,current,[&]{return !busy;},[&]{
                float hp{};Id component{};
                return gc::ReadHealth(Image,{{key.victim.entry,Gen},id},body,key.victim.component,component,hp)?hp:-1.f;
            },[&]{
                if(director->ReserveHumanDeath(Room,{id,body,Gen,key.victim.entry},now,now))return hd::Request{};
                return hd::Submit(static_cast<Native&>(*this),id,now);
            })){
                ++checks;
                Check(!verdict->damage.amount,"the death request carries no damage");
                return *verdict;
            }
        }
        h::Blow blow{};
        const auto read=[&]()->ej::DeathReading{
            lc::CheckDeathBinding(row.slot,key,body);
            if(!lc::Ready(row.slot,key,0,now,blow))return {};
            return {ej::MeleeAtDeath::Free,{body,0,0,0,Gen}};
        };
        auto out=ej::SettlePeerDeath(prior,read,[](const auto&){return false;},[&]{
            Check(now==Hit&&blow.cause==h::BlowCause::Melee&&blow.weapon==Weapon&&lc::Claim(row.slot,key),
                  "original melee hit entered once");
            ++damage;return true;
        },current);
        if(out.issued){
            out.damage={standalone::lethal_blow::Lethal,1,1};
            if(fixed)out.recheckBeforeDamage=hd::Returned(row.slot,key,body,true,out.damage);
        }else out.recheckBeforeDamage=true;
        return out;
    }
};
inline bool Native::Die(Id id){
    auto& s=*context;
    Check(id==Enemy,"only the original human receives the death call");
    if(++s.deaths==1&&s.fault){faulted=true;return false;}
    s.died=s.now;s.later.HP(0);s.reading={false,true};return true;
}
inline unsigned credits{};
inline void Replay(bool fixed,bool busy=false,bool fault=false){
    auto book=std::make_unique<ej::EnemyBook>();
    Scene game(*book,fixed);game.busy=busy;game.fault=fault;
    const auto previous=ej::EnemyBook::scoreDeath;
    credits=0;
    ej::EnemyBook::scoreDeath=[](Id,Id,const nr_enemy::Key&,bool){++credits;};
    book->Configure(ej::Role::Join,true,ej::EnemyFollow::Off);book->HostAuthority(true);
    book->Link(1,true);book->EnterStandaloneEncounter();book->Spawned(Spawner,17,Enemy,Notice-2000);
    if(fault)book->Spawned(Spawner+1,17,Enemy+1,Notice-1900);
    game.Frame(Notice-1800);
    ej::EnemyPage page{};
    Check(book->Build(Notice-1500,true,Guest,Host,page)&&page.count==1+unsigned(fault),"guest lives published");
    page.role=ej::Role::Host;std::swap(page.sender,page.receiver);
    page.serial=465;book->Receive(page,Notice-1400);game.Frame(Notice-1100);
    const auto row=book->Local(Enemy);
    Check(row.paired&&row.alive&&row.peerAlive,"guest bound before notice");
    const auto before=game.Key(game.first);
    const auto saved=lc::slots[row.slot];lc::slots[row.slot]={};
    h::Event wound{before.scope,6,before.target,1,h::Cause::MeasuredMelee};
    wound.health={1,0};wound.hostContact={Weapon,50000};
    lc::Remember(wound,before.victim,row,false,Actor::Address(game.first.body));
    page.serial=466;page.entries[0].flags=ej::EnemyDead;
    if(fault)page.entries[1].flags=ej::EnemyDead;
    ej::Digest secret{};secret[0]=42;ej::Signer signer(secret);
    const auto wire=signer.SignEnemies(page);ej::EnemyPage checked{};
    Check(signer.Authentic(wire)&&ej::DecodeEnemies(std::span<const std::uint8_t>(wire).first(ej::EnemyPayloadBytes),checked),
          "death page passes the existing roster codec");
    book->Receive(checked,Notice);book->Receive(checked,Notice);
    game.first.entry[1]=Actor::Address(game.hit.body);
    game.Frame(Hit);game.Frame(Hit);
    Check(game.damage==1&&!game.deaths&&lc::slots[row.slot].issued,"one surviving hit, no same-check death");
    game.first.entry[1]=Actor::Address(game.later.body);
    game.Frame(Next);
    if(busy){
        Check(!game.deaths,"active pair keeps its actor");game.busy=false;game.Frame(Next+16);
    }
    if(fault){
        Check(!game.Faulted()&&game.deaths==1&&!game.died&&book->Local(Enemy+1).killed&&book->Local(Enemy).alive,
              "the second enemy updated after the failed call in the same pass");
        game.Frame(Next+999);
        Check(game.deaths==1&&!game.director->GuestEnabled(Room),"no early retry and no Assault cleanup");
        game.Frame(Next+1000);
        Check(game.deaths==2&&game.died==Next+1000,"fresh living roster read retries once at one second");
        game.Frame(Next+1016);
        Check(book->Local(Enemy).killed,"retry confirmed by a later reading");
    }else if(fixed){
        Check(game.checks==(busy?2u:1u)&&game.died==Next+(busy?16:0)&&game.deaths==1,"one death on first clear check");
        game.Frame(Next+32);
        Check(book->Local(Enemy).killed,"roster waits for a separate native dead reading");
    }else{
        for(Id t:{67966031ULL,67966468ULL,67966906ULL,67967343ULL,68022000ULL})game.Frame(t);
        Check(!game.deaths&&book->Local(Enemy).alive,"old issued guard leaves guest alive until wave end");
        game.reading={false,true};game.Frame(WaveEnd);
        Check(book->Local(Enemy).killed&&WaveEnd-Notice==56547,"recorded wave-end death");
    }
    for(unsigned i=0;i<10;++i){++checked.serial;book->Receive(checked,WaveEnd+i*500);game.Frame(WaveEnd+i*500);}
    std::vector<ej::EnemyEvent> events;book->Drain(events);
    unsigned landed{},dead{};
    for(const auto& e:events){landed+=e.kind==ej::EnemyEventKind::Landed;dead+=e.kind==ej::EnemyEventKind::Dead;}
    Check(landed==unsigned(fixed)&&dead==1+unsigned(fault)&&!credits&&game.damage==1&&game.deaths==unsigned(fixed)+unsigned(fault)&&
          !lc::Claim(row.slot,game.Key(game.hit))&&lc::slots[row.slot].issued,"one original hit, at most one confirmation and no guest credit");
    ej::EnemyBook::scoreDeath=previous;lc::slots[row.slot]=saved;
    if(fault){
        std::cout<<"PASS r711 roster fault secondUpdated=1 cleanup=0 retryMs="<<game.died-Next
                 <<" calls="<<game.deaths<<" damage="<<game.damage<<" guestCredits="<<credits<<'\n';
        return;
    }
    std::cout<<"PASS 294420 fixed="<<fixed<<" busy="<<busy<<" notice="<<Notice<<" hit="<<Hit
        <<" death="<<(fixed?game.died:WaveEnd)<<" checks="<<game.checks<<" damage="<<game.damage
        <<" die="<<game.deaths<<" landed="<<landed<<" guestCredits="<<credits<<'\n';
}
inline void Overlap(){
    constexpr unsigned i=114;
    const auto saved=lc::slots[i];
    const lc::Key key{{Host,Guest,1,1},{Spawner,0,Enemy,Enemy},{7,Gen,0x10000,0x20000}};
    const ad::Body original{Enemy,0x30000,Gen,key.victim.entry},moved{Enemy,0x40000,Gen,key.victim.entry};
    const ad::Settlement item{original,1,1,1,Room};
    auto yes=[]{return true;};
    for(bool waveFirst:{false,true})for(bool immediate:{false,true})for(bool fault:{false,true}){
        auto director=std::make_unique<ad::Director>();director->Link(Room,false);
        lc::slots[i]={key};lc::slots[i].issued=true;
        Check(hd::Returned(i,key,original.actor,true,{100,1,1}),"one surviving human hit");
        unsigned calls{};bool dead{};
        auto die=[&]{++calls;dead=immediate;return !fault;};
        auto wave=[&](Id read,Id now,bool known=true){
            return ad::OrderOrphan(item,read,known&&!dead,dead,yes,[]{return false;},yes,die,
                [&]{return director->ReserveHumanDeath(Room,original,read,now);});
        };
        auto live=key;live.victim.component+=0x1000;
        auto roster=[&]{
            hd::Check(i,live,moved.actor,true,Next,[](bool,unsigned){return true;},yes,[&]{return dead?0.f:1.f;},[&]{
                if(director->ReserveHumanDeath(Room,moved,Next,Next))return hd::Request{};
                return hd::Request{die(),fault?Next:0};
            });
        };
        if(waveFirst)wave(Next,Next);
        roster();
        if(!waveFirst)wave(Next,Next);
        Check(calls==1&&lc::slots[i].issued,"one request in either order, even after a fault");
        std::cout<<"PASS wave overlap first="<<(waveFirst?"wave":"roster")<<" immediate="<<immediate
                 <<" fault="<<fault<<" requests="<<calls<<'\n';
        if(!immediate){
            wave(Next+250,Next+250);wave(Next+999,Next+1000);wave(Next+1000,Next+1000,false);
            Check(calls==1,"no early, stale or unknown retry");
            if(fault){
                wave(Next+1000,Next+1000);wave(Next+1000,Next+1000);
                Check(calls==2,"one fresh live retry at the deadline after a fault");
            }
            dead=true;
        }
        const auto before=calls;
        Check(wave(Next+1001,Next+1001).done&&calls==before,"confirmed dead ends cleanup without another call");
    }
    lc::slots[i]=saved;
    auto d=std::make_unique<ad::Director>();d->Link(Room,false);
    for(unsigned n=0;n<=ej::MaxDieAttempts;++n){
        const auto t=Next+n*ej::EnemyDieRetryMs;
        Check(bool(d->ReserveHumanDeath(Room,moved,t,t))==(n==ej::MaxDieAttempts),"shared retry limit");
    }
    auto replacement=moved;++replacement.generation;
    Check(!d->ReserveHumanDeath(Room,replacement,Next,Next),"a new generation has its own request");
    std::cout<<"PASS r711 shared guest death wait, fresh read and retry limit\n";
}
inline void Guards(){
    constexpr unsigned i=114;
    const auto saved=lc::slots[i];
    const lc::Key key{{Host,Guest,1,1},{Spawner,0,Enemy,Enemy},{7,Gen,0x10000,0x20000}};
    constexpr Id body=0x30000;
    auto& slot=lc::slots[i];
    slot={key};slot.issued=true;
    Check(!hd::Returned(i,key,body,false,{100,1,1})&&!hd::Returned(i,key,body,true,{100,1,{}})&&
          !hd::Returned(i,key,body,true,{100,1,0})&&!hd::Returned(i,key,0,true,{100,1,1}),"no uncertain or dead dispatch");
    Check(hd::Returned(i,key,body,true,{100,1,1}),"positive returned hit");
    const auto pending=slot;
    unsigned calls{},refusals{};
    for(unsigned n=0;n<25;++n){
        slot=pending;
        auto live=key;Id at=body;bool confirmed=true;
        switch(n){
            case 0:++live.scope.hostBoot;break;case 1:++live.scope.guestBoot;break;case 2:++live.scope.run;break;
            case 3:++live.scope.encounter;break;case 4:++live.target.hostId;break;case 5:++live.target.guestId;break;
            case 6:++live.target.spawner;break;case 7:++live.target.occurrence;break;case 8:++live.victim.book;break;
            case 9:++live.victim.generation;break;case 10:++live.victim.entry;break;case 11:++live.victim.component;break;
            case 12:at=0;break;case 13:++at;break;case 14:confirmed=false;break;case 15:slot.ambiguous=true;break;
            case 16:slot.pendingShot=1;break;case 17:slot.issued=false;break;
        }
        unsigned reads{},actions{},gates{};
        const auto out=hd::Check(i,live,at,confirmed,Next,[&](bool,unsigned){return ++gates!=3||n!=18;},
            [&]{++actions;if(n==19&&actions==2)++slot.key.victim.generation;return n!=20||actions!=2;},[&]{
                if(++reads==1)return n==21?0.f:1.f;
                return n==22?-1.f:n==23?std::numeric_limits<float>::quiet_NaN():n==24?2.f:1.f;
            },[&]{++calls;return hd::Request{true};});
        Check(!calls&&(!out||!out->issued)&&!slot.returnedDeathEntered,"replacement, unavailable or changed final proof");
        ++refusals;
    }
    for(bool success:{false,true}){
        slot=pending;
        const auto invoke=[&](Id tick,float hp=1.f){return hd::Check(i,key,body,true,tick,[](bool,unsigned){return true;},[]{return true;},
            [=]{return hp;},[&]{++calls;return hd::Request{success,success?0:tick};});};
        const auto first=invoke(Next);
        Check(first&&first->issued==success,"the native return is preserved");
        const auto count=calls;
        invoke(Next+999);invoke(Next+1000,-1);invoke(Next+1001,0);
        Check(calls==count,"early, unknown and zero HP never retry");
        invoke(Next+1002);
        for(unsigned repeat=0;repeat<897;++repeat)invoke(Next+3000+repeat);
        Check(calls==count+unsigned(!success),"success stays final and a second fault cannot retry");
    }
    for(Id player:{1ULL,2ULL})for(bool reverse:{false,true}){
        const standalone::melee_query::Reading pair{42,reverse?Enemy:player,reverse?player:Enemy,true};
        Check(!hd::Clear(pair,player,Enemy,1,2)&&!hd::Clear(pair,Enemy,Enemy,1,2),"either seat in either role blocks");
    }
    Check(!hd::Clear({},1,Enemy,1,2)&&!hd::Clear({1,1,0,true},1,Enemy,1,2)&&
          hd::Clear({1,1,7,true},1,Enemy,1,2),"unknown or incomplete action waits, unrelated fight is clear");
    using Handle=native_join::native::Handle;
    const Handle player{32,4},enemy{40,Gen};
    std::array<Handle,4> roles{{{32,4,99},{48,3,77}}};
    Check(hd::Unrelated(roles,player,enemy),"handle padding is not identity");
    roles[2]={enemy.slot,Gen,99};
    Check(!hd::Unrelated(roles,player,enemy),"third role still owns the actor");
    roles[2]={56,0};
    Check(!hd::Unrelated(roles,player,enemy),"partial action handles cannot clear a seat");
    slot=saved;
    std::cout<<"PASS "<<refusals<<" identity, health and action changes, both players and 1794 duplicates\n";
}
inline void Diagnostics(){
    Actor a{};Init(a);
    const auto body=Actor::Address(a.body),hp=Actor::Address(a.health);
    lc::DispatchEvidence sample{};sample.key.victim={1,Gen,Actor::Address(a.entry),hp};
    sample.guestHuman=true;sample.returned=true;sample.hpAfter=1;sample.stockResult=1;
    for(bool record:{false,true}){
        auto* prev=lc::dispatch.Set(record?&sample:nullptr);
        gc::HumanBlock(hp+8,"unrelated component");
        Check(!sample.firstBlock,"ignore other components");
        h::MeleeApplication receipt{};
        gc::ReactionDebit frame{gc::Identify(body),body,hp,&receipt,true};
        const auto prior=gc::ReactionDebit::active;gc::ReactionDebit::active=&frame;
        const gc::ScopedDebit scope(hp);
        gc::SetHookImplementation(a.health.data(),0);
        gc::HealthHookImplementation(a.health.data(),100,0,0,1,0,nullptr);
        gc::ReactionDebit::active=prior;lc::dispatch.Set(prev);
        Check(receipt.reactionDebitsBlocked==2&&bool(sample.firstBlock)==record,"both checks block with recording on or off");
    }
    Check(std::string_view(sample.Outcome())=="reaction set","first actual blocked write kept");
    lc::Record(sample);
    Check(lc::DispatchJson().find("\"firstBlockedCheck\":\"reaction set\"")!=std::string::npos,"named check in the existing journal");
    std::cout<<"PASS guest human hit records the first blocked write only for the dispatch component\n";
}
inline void Run(){
    Replay(false);Replay(true);Replay(true,true);Replay(true,false,true);Overlap();Guards();Diagnostics();
    std::cout<<"PASS r711 guest human death on the next clear check without a second hit or credit\n";
}
}
