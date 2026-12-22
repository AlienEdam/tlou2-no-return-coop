#pragma once
#include "../src/boss_infected_roster.hpp"
#include <algorithm>
#include <memory>

namespace boss_infected_tests {
namespace bi=standalone::boss_infected;
using Id=std::uint64_t;
using bi::Sid;
constexpr bi::Room Guest{45,76101,76103,bi::Theater,6,1,false};
constexpr Id Runner=Sid("infected-runner"),Clicker=Sid("infected-clicker"),Stalker=Sid("infected-stalker");
struct Life {
    Id spawner{};std::uint16_t occurrence{};Id id{},sample{},terminal{},birth{};
    std::uint32_t generation{};Id type{};
};
// Recorded PC3 roster keys, first-sample, first-death and constructor times.
// The fixture supplies an ordinary archetype. It does not establish a subtype from HP.
constexpr Life Adds[]{
    {0x72869bcb2f45e204ULL,0,7629593654114220129ULL,595737187,595754750,595820609,1155568,Runner},
    {0xfe1ee49a9990090dULL,0,6908405337639402224ULL,595743906,595754750,595827468,1163056,Clicker},
    {0xd77e65ec54cef8baULL,0,14143771968201150559ULL,595749875,595760015,595833078,1168961,Stalker},
    {0xd77e65ec54cef8baULL,1,14143770868689522348ULL,595794609,595829453,595888828,1222870,Stalker},
    {0xfe1ee49a9990090dULL,1,6908406437151030435ULL,595797296,595836125,595892500,1226422,Clicker},
    {0xfe1ee49a9990090dULL,2,6908407536662658646ULL,595803546,595849062,595897781,1231955,Clicker}
};
inline bi::Row Draw(Id id,std::uint32_t generation,Id type,bool constructor){
    bi::Row row{};row.body={id,0x8000,generation};row.signature={0x2b9e658,id,type};
    row.constructor=constructor;row.draw=true;return row;
}
inline void Start(bi::Book& roster,bool hosting=false){
    roster.Configure(hosting?ej::Role::Host:ej::Role::Join,true,ej::EnemyFollow::On);
    roster.HostAuthority(true,ej::GuestDeathAuthority::PlayerLethal);
    roster.Link(Guest.run,true);roster.EnterStandaloneEncounter();
}
struct Scene : host_hit_fixture::Roster {
    bi::Book* roster{};
    std::uintptr_t handle{0x8000};
    std::uint32_t generation{};
    unsigned issues{};
    bool holding{},friendly{},paused{},dead{};
    bool Paused()const{return paused;}
    Id Faction(Id id)const{return friendly||id==ej::PlayerSymbol?3:5;}
    ej::EnemyReading ReadEnemy(Id)const{return dead?ej::EnemyReading{false,true}:reading;}
    ej::EnemyReading ReadEnemyLife(Id id)const{return ReadEnemy(id);}
    ej::MeleeBody MeleeBinding(Id,std::uintptr_t)const{return {handle,generation};}
    void Frame(Id at){now=at;roster->AfterStandaloneFrame(*this,ej::VmCallSite,1);}
    template<class Gate> ej::DeathAttempt MirrorPeerDeath(Id id,Id peer,const ej::DeathAction&,Gate current){
        ej::DeathAttempt result{};
        if(!current(false,generation))return result;
        const auto v=roster->Local(id);
        if(!roster->ObserveNativeDeath(v,generation,{},now))return result;
        Check(v.peerKilled&&v.peerId==peer,"native death requires the bound host body");
        if(holding){result.held=true;return result;}
        if(current(true,generation)){++issues;result.issued=true;dead=true;}
        return result;
    }
};
struct Pair {
    std::unique_ptr<bi::Book> roster=std::make_unique<bi::Book>();
    Scene scene{};
    Life life{};
    bi::Row row{};
    explicit Pair(Life l=Adds[0],bool named=false):life(l),row(Draw(l.id,l.generation,l.type,!named)){
        scene.roster=roster.get();scene.generation=l.generation;
        if(named)life.spawner=bi::NamedKey(Guest.sub,l.id,l.type);
        Start(*roster);
    }
    ej::EnemyPage Page(unsigned serial,bool terminal)const{
        ej::EnemyPage p{};p.sender=Guest.host;p.receiver=Guest.guest;p.seq=Guest.run;p.epoch=Guest.encounter;
        p.serial=serial;p.total=1;p.count=1;
        auto& e=p.entries[0];e.id=life.id;e.spawner=life.spawner;e.occurrence=life.occurrence;
        e.flags=terminal?ej::EnemyDead:ej::EnemyAlive;e.health=70;e.x=1;e.y=2;e.z=3;return p;
    }
    void Birth(Id tick,Id location=0,std::uint8_t recipe=0,bool repaired=false){
        if(!row.constructor){Inspect(tick);return;}
        const auto k=roster->OrderedKey(Guest.run,Guest.encounter,life.spawner,life.occurrence);
        Check(roster->RecordSpawn(k,location,life.id,recipe,repaired,tick,false,0,true,life.generation),"script constructor recorded");
    }
    void Inspect(Id tick){row.gate=bi::Admit(*roster,Guest,row,tick);}
    nr_enemy::View View()const{return roster->Local(life.id);}
    void History(){
        roster->Receive(Page(1,false),life.sample);
        roster->Receive(Page(2,true),life.terminal);
    }
};
inline void Replay(){
    for(const auto& life:Adds){
        Check(bi::ScriptId(life.spawner,life.occurrence)==life.id,"PC3 script ID is the same spawner and ordinal");
        Pair x(life);x.History();x.Birth(life.birth);
        x.scene.Frame(life.birth+1);
        Check(x.View().alive&&!x.View().peerKilled&&x.View().paired,"key alone is not a bound death");
        x.scene.Frame(life.birth+205);
        Check(!x.scene.issues,"unbound r760 notice cannot pass the native observation");
        x.Inspect(life.birth+206);
        Check(x.row.recovered&&x.View().peerKilled&&x.row.hostLive==life.sample&&x.row.hostDeath==life.terminal,
              "late exact life reaches the bound queue with the original living and terminal receipts");
        x.scene.holding=true;x.scene.Frame(life.birth+250);x.scene.Frame(life.birth+930);
        Check(!x.scene.issues,"physical engagement holds the normal order");
        x.scene.holding=false;x.scene.Frame(life.birth+960);
        x.roster->Receive(x.Page(3,true),life.birth+990);
        x.scene.Frame(life.birth+1200);x.scene.Frame(life.birth+2400);
        Check(x.scene.issues==1&&x.View().killed&&!x.View().guestDeathReported,"one stock request then native confirmation, no guest credit");
    }
    std::cout<<"PASS boss infected six recorded PC3 timelines with guarded stock settlement\n";
}

// Independent reference machine. A host lifetime exists only if either live
// delivery precedes both terminal deliveries. A normal binding needs a living
// overlap at a poll. A missing binding needs a poll then a validated inspection.
// No roster code, packet serial, wall clock, retry state or production predicate.
struct Model {
    bool born{},seen{},witness{},over{},bound{};
    void Step(char event){
        switch(event){
        case 'A':case 'B':witness|=!over;break;
        case 'D':case 'E':over=true;break;
        case 'C':born=true;break;
        case 'P':seen|=born;bound|=seen&&witness&&!over;break;
        case 'I':bound|=seen&&witness&&over;break;
        }
    }
};
inline void Schedules(){
    unsigned schedules{},orders{},prefixes{};
    for(bool named:{false,true}){
        std::string events="ABCDEIP";
        do{
            Model expected;
            Pair x(Adds[0],named);x.scene.holding=true;
            Id at=10000;
            auto step=[&](char event){
                at+=210;expected.Step(event);
                switch(event){
                case 'A':case 'B':case 'D':case 'E':{
                    const auto page=x.Page(static_cast<unsigned>(event-'A'+1),event>='D');
                    x.roster->Receive(page,at);x.roster->Receive(page,at);break;
                }
                case 'C':x.Birth(at);break;
                case 'P':x.scene.Frame(at);break;
                case 'I':if(x.View().key)x.Inspect(at);break;
                }
                const auto actual=x.View();
                Check(actual.alive==expected.seen&&actual.peerKilled==(expected.over&&expected.bound)&&
                      !x.scene.issues,"every schedule prefix agrees with the independent lifecycle model");
                ++prefixes;
            };
            for(char event:events)step(event);
            step('P');step('I');
            x.scene.holding=false;x.scene.Frame(at+250);x.scene.Frame(at+500);x.scene.Frame(at+1800);
            Check(x.scene.issues==unsigned(expected.witness)&&x.View().killed==expected.witness,
                  "exactly one native request for a witnessed life, none on terminal-only history");
            orders+=x.scene.issues;++schedules;
        }while(std::next_permutation(events.begin(),events.end()));
    }
    Check(schedules==10080&&prefixes==90720&&orders==5040,"both attachment paths and every permutation covered");
    std::cout<<"PASS boss infected independent model 10080 schedules 90720 prefixes 5040 single orders 5040 refusals\n";
}
inline void Exclusions(){
    for(unsigned variation=0;variation<18;++variation){
        Pair x;auto a=x.Page(1,false),d=x.Page(3,true);
        const auto tick=x.life.birth;
        if(variation==0)a.entries[0].id++;
        if(variation==1)a.entries[0].flags|=ej::EnemyFriendly;
        if(variation==2)a.entries[0].sampleAgeMs=ej::EnemyFreshMs+1;
        if(variation==3)a.entries[0].recipe=ej::WaveSpawnRecipe;
        if(variation==4)a.receiver++;
        if(variation==5)a.sender++;
        if(variation==6)d.entries[0].id++;
        if(variation==7)d.entries[0].occurrence++;
        if(variation==8)d.epoch++;
        if(variation==9)d.seq++;
        if(variation==10)x.row.body.generation++;
        if(variation==11)x.row.signature.archetype=Sid("unknown-special");
        if(variation==12)x.scene.friendly=true;
        if(variation==13)x.life.spawner++;
        if(variation==17)x.row.signature.npcClass=0;
        x.roster->Receive(a,x.life.sample);x.roster->Receive(d,x.life.terminal);
        x.Birth(tick,variation==14?123:0,variation==15?ej::WaveSpawnRecipe:0,variation==16);
        x.scene.Frame(tick+1);x.Inspect(tick+3);x.scene.Frame(tick+250);
        Check(!x.row.recovered&&!x.scene.issues,"wrong life, authority, recipe, identity, faction or stale evidence fails shut");
    }
    for(unsigned variation=0;variation<4;++variation){
        Pair x;x.History();x.Birth(800000000);x.scene.Frame(800000001);x.Inspect(800000002);
        Check(x.row.recovered!=0,"guard test starts from an eligible pending order");
        if(variation==0)++x.scene.generation;
        if(variation==1)x.roster->Link(7,true);
        if(variation==2)x.scene.paused=true;
        if(variation==3){auto changed=x.Page(3,true);changed.entries[0].id++;x.roster->Receive(changed,800000003);}
        x.scene.Frame(800000050);
        Check(!x.scene.issues,"changed generation, board, pause or redirected host notice blocks dispatch");
    }
    std::cout<<"PASS boss infected 22 rejection and cancellation cases\n";
}
inline void Opening(){
    constexpr Id id=Sid("npc-infected-stalker-2");
    constexpr Id special=Sid("npc-infected-super-stalker-3");
    static_assert(special==11229474498180851716ULL);
    struct OpeningBody {Id name{},type{};std::uint32_t host{},guest{};};
    // The special's unknown descriptor is intentionally synthetic. Both seats
    // must independently resolve the same nonzero descriptor for a matching key.
    constexpr OpeningBody cases[]{
        {id,Stalker,1288891,964795},{Sid("npc-infected-clicker-2"),Clicker,1288887,964791},
        {Sid("npc-infected-shambler-2"),Sid("infected-shambler"),1288889,964793},
        {special,Sid("fixture-unclassified-descriptor"),1288906,964810},
        {Sid("fixture-runner"),Runner,51,52},{Sid("fixture-bloater"),Sid("infected-bloater"),61,62}};
    Check(bi::SuperStalker(special)&&bi::SuperStalker(Sid("npc-infected-super-stalker-12"))&&
          !bi::SuperStalker(id)&&!bi::NamedKey(Guest.sub,special,0)&&!bi::NamedKey(Guest.sub,special,Clicker)&&
          bi::NamedKey(Guest.sub,special,1)!=bi::NamedKey(Guest.sub,special,2),"special requires matching typed identity");
    Check(bi::SupportedRoom(Sid("t2r-bosses"),Guest.sub)&&!bi::SupportedRoom(Sid("t2r-assault"),Guest.sub)&&
          !bi::SupportedRoom(Sid("t2r-bosses"),42)&&!bi::NamedKey(Guest.sub,id,Sid("unknown")),"theater boss and recognized actors only");
    Check(bi::ScriptId(Sid("test"),123)==Sid("test-123"),"multi-digit occurrence is decimal");
    for(const auto& c:cases){
        auto host=std::make_unique<bi::Book>();Start(*host,true);Scene source;source.roster=host.get();
        source.generation=c.host;
        auto room=Guest;room.hosting=true;
        auto h=Draw(c.name,c.host,c.type,false);source.handle=h.body.handle=0x5550;
        Pair x({0,0,c.name,0,0,0,c.guest,c.type},true);
        x.Birth(900);h.gate=bi::Admit(*host,room,h,1000);
        source.Frame(1010);x.scene.Frame(1010);
        Check(h.named&&x.row.named&&h.spawner==x.row.spawner&&h.spawner&&x.View().alive,"independent native handles and generations share a logical name");
        auto send=[](bi::Book& from,bi::Book& to,bool hosting){
            ej::EnemyPage p{};
            Check(from.Build(1020,true,hosting?Guest.host:Guest.guest,hosting?Guest.guest:Guest.host,p)&&p.count==1,"single ordinary roster row");
            ej::EnemyPage packet{};
            Check(ej::DecodeEnemies(ej::EncodeEnemies(p),packet)&&packet==p,"named life uses existing roster codec");
            to.Receive(packet,1030);
        };
        send(*host,*x.roster,true);send(*x.roster,*host,false);
        source.Frame(1260);x.scene.Frame(1260);x.Inspect(1261);
        Check(x.row.paired&&x.View().peerAlive&&host->Local(c.name).peerAlive&&
            host->Local(c.name).observedHostGeneration==h.body.generation,"ordinary two-way live binding and host generation");
        if(c.name==special){
            namespace ia=standalone::infected_archetype;
            Check(ia::registry.Find(h.spawner)==ia::Kind::SuperStalker&&ia::OrdinaryRoot(ia::registry.Find(h.spawner))&&
                  !ia::Stalker(h.spawner)&&!ia::Runner(h.spawner),"special uses only common infected movement");
        }
        auto recycled=Draw(c.name,c.guest+1,c.type,false);bi::Admit(*x.roster,Guest,recycled,1280);
        Check(!recycled.registered&&x.roster->PeekNaturalSpawn(h.spawner).occurrence==0,"no ID reuse, no natural ordinal consumption");
        ++x.scene.generation;x.scene.Frame(1500);x.roster->Receive(x.Page(50,true),1510);x.scene.Frame(1800);
        Check(!x.View().alive&&!x.scene.issues,"recycled named actor is withdrawn before the next health or death write");
    }
    bi::Census census;census.Activate(Guest);
    census.Offer(Guest.scope,{id,12,20},false,1000);
    bi::Row work{};Check(census.Take(Guest,1001,work),"worker delivered an identity");
    census.Offer(Guest.scope,{id,12,20},true,1002);census.Store(Guest,work);
    Check(census.Copy().count==1&&census.Copy().rows[0].constructor,"concurrent evidence preserved");
    census.Activate({});census.Offer(Guest.scope,{id,12,21},false,1100);
    Check(census.Copy().count==1&&!census.Take(Guest,1200,work),"history retained but inactive");
    auto next=Guest;++next.scope;census.Activate(next);census.Store(Guest,work);
    for(unsigned i=0;i<49;++i)census.Offer(next.scope,{id,12,20+i},false,1500);
    Check(census.Copy().count==48&&census.Copy().full==1&&census.Status().find("\"full\":1")!=std::string::npos,
          "fixed capacity, explicit loss, no stale writes across encounters");
    std::cout<<"PASS boss infected four recorded opening names, six types, live roster exchange, reuse and bounded evidence\n";
}
inline void Run(){
    standalone::infected_archetype::registry.Begin(Guest.scope);
    Opening();Replay();Exclusions();Schedules();
    standalone::infected_archetype::registry.Begin(0);
}
}
