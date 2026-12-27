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
    // The guest recorded this descriptor and generation in Theater.
    constexpr OpeningBody cases[]{
        {id,Stalker,1288891,964795},{Sid("npc-infected-clicker-2"),Clicker,1288887,964791},
        {Sid("npc-infected-shambler-2"),Sid("infected-shambler"),1288889,964793},
        {special,bi::SpecialType,657604,938081},
        {Sid("fixture-runner"),Runner,51,52},{Sid("fixture-bloater"),Sid("infected-bloater"),61,62}};
    Check(bi::SuperStalker(special)&&bi::SuperStalker(Sid("npc-infected-super-stalker-12"))&&
          !bi::SuperStalker(id)&&!bi::NamedKey(Guest.sub,special,0)&&!bi::NamedKey(Guest.sub,special,Clicker)&&
          !bi::NamedKey(Guest.sub,special,1)&&bi::NamedKey(Guest.sub,special,bi::SpecialType)==0xbcf0dbebf1c1a82bULL,"special requires matching typed identity");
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

constexpr bi::Room RattlerRoom(bool host=false){
    return {Guest.scope,Guest.host,Guest.guest,bi::Rattler,Guest.run,Guest.encounter,host,bi::Assault,41};
}
struct OpeningLife {Id id,key;unsigned host,guest;};
constexpr OpeningLife extras[]{
    {7832596307242700966ULL,bi::NamedKey(bi::Rattler,7832596307242700966ULL,Clicker),209614,290060},
    {7832598506265957388ULL,bi::NamedKey(bi::Rattler,7832598506265957388ULL,Clicker),209619,290065},
    {7832599605777585599ULL,bi::NamedKey(bi::Rattler,7832599605777585599ULL,Clicker),209623,290069}
};
inline void Enroll(bi::Book& book,bi::Room room,bi::Row& row,Id tick){
    if(room.sub==bi::Rattler){
        bi::Admit(book,room,row,tick-100);
        Check(!row.registered,"a single draw cannot claim a name");
    }
    row.gate=bi::Admit(book,room,row,tick);
}
inline void Boundaries(){
    namespace en=standalone::enemies;
    namespace wave=standalone::wave_spawns;
    namespace motion=standalone::enemy_motion;
    const auto a=extras[0];
    const auto room=RattlerRoom();
    const auto body=bi::Candidate{a.id,320,a.guest};
    auto row=Draw(a.id,a.guest,Clicker,false);
    auto roster=std::make_unique<bi::Book>();Start(*roster);
    for(unsigned i=0;i<ej::MaxEnemies;++i){
        auto key=roster->OrderedKey(Guest.run,1,7000+i,0);
        Check(roster->RecordSpawn(key,1,8000+i,ej::WaveSpawnRecipe,false,100),"fill roster");
    }
    Enroll(*roster,room,row,200);
    Check(!row.registered&&!roster->Local(a.id).key,"no overflow or eviction");
    auto ledger=std::make_unique<wave::Ledger>();
    const wave::Scope key{room.host,room.guest,room.run,room.encounter};
    ledger->Link(key,false);
    Check(ledger->RememberEarly(key,0x74b9395b6091f8aaULL,{a.id,10,a.guest,body.handle},100),"pending wave awaits assignment");
    bool called{};
    ledger->WithoutWave(key,a.id,[&]{called=true;return "unexpected";});
    Check(!called,"pending wave cannot be named");
    bi::Census local;local.Activate(room);local.Draw(room.scope,body,101,1);
    bi::Row work{};Check(local.Take(room,102,work),"candidate acquired");
    auto newer=body;++newer.generation;local.Draw(room.scope,newer,104,1);
    Check(!local.Unique(room,work),"conflicting draw during inspection");
    auto next=room;++next.attempt;
    local.Activate(next);local.Store(room,work);
    Check(!local.Copy().count&&!local.Take(room,300,work)&&local.Status().find("previousAssault")!=std::string::npos,
          "reconnect cannot commit old work and retains evidence");
    using R=motion::RootAuthority;
    static R action{};
    const auto reader=en::readRootController.exchange(+[](std::uintptr_t,Id,unsigned){return motion::RootAction{action};});
    alignas(16) std::array<std::byte,0x200> actor{};
    const wave::LocalBody sample{a.id,reinterpret_cast<Id>(actor.data()),body.generation,body.handle};
    action=R::AI;
    Check(!en::FreeOpening(sample,row,200),"unknown parent keeps stock placement");
    standalone::tw_player_root_commit::Parent parent{};parent.pose.v[7]=1;parent.handle=12;
    std::memcpy(actor.data()+0x100,&parent,sizeof parent);
    Check(!en::FreeOpening(sample,row,300),"attached parent keeps stock placement");
    parent.handle=0;std::memcpy(actor.data()+0x100,&parent,sizeof parent);
    for(const auto state:{R::Participant,R::Signed,R::Combat,R::Attached,R::Unreadable,R::Solo}){
        action=state;Check(!en::FreeOpening(sample,row,400),"held, solo or unknown action");
    }
    action=R::AI;
    Check(en::FreeOpening(sample,row,500)&&row.held==200&&row.released==500,"unparented AI after stock release");
    en::readRootController=reader;
    const auto chained=bi::NamedKey(bi::Rattler,a.id,Clicker);
    Check(!bi::MayMove(chained,room.scope,body)&&bi::MayMove(chained+1,room.scope,body),"a chained body stays put, others are not affected");
    bi::Free(room.scope,body,500);
    Check(bi::MayMove(chained,room.scope,body)&&!bi::MayMove(chained,room.scope+1,body)&&!bi::MayMove(chained,room.scope,newer),
          "free for this life in this encounter only");
    bi::freed[bi::NameIndex(a.id)]=bi::Release{};
    Check(bi::PublishRoot(room.scope,body,500,true)&&bi::Released(room.scope,body,650)&&
          !bi::Released(room.scope,newer,501)&&!bi::Released(room.scope,body,651)&&
          !bi::PublishRoot(room.scope,body,660,false)&&!bi::Released(room.scope,body,660),"no stale publisher or second life");
    std::cout<<"PASS Rattler full roster, pending wave, changed attempt, restraint, release and stale host\n";
}

inline void Rattler(){
    namespace en=standalone::enemies;
    using bi::Registration;
    const auto saved=bi::current.load();
    const auto scope=en::scopeVersion.exchange(Guest.scope);
    const auto allowed=native_join::shared.actorAllowed.exchange(true);
    const auto practice=native_join::practiceProfile.exchange(false);
    const auto place=bi::Context(bi::Assault,bi::Rattler,Guest.run,41,true,true);
    bi::current=place;
    for(auto node:{Sid("t2r-bosses"),Sid("t2r-survival"),Id{0}})
        Check(!bi::Context(node,bi::Rattler,Guest.run,41,true,true).start,"wrong encounter node");
    for(auto node:{Sid("t2r-assault"),Sid("t2r-survival"),Sid("t2r-siege"),Sid("t2r-defense")})
        Check(bi::Context(node,Sid("t2r-shipyard-assault"),Guest.run,41,true,true)==place,"every ordinary encounter shares the chained rule");
    Check(!bi::Context(Sid("t2r-bosses"),Sid("t2r-shipyard-assault"),Guest.run,41,true,true).start&&
          !bi::Context(bi::Assault,bi::Theater,Guest.run,41,true,true).start,"a boss fight keeps its own rule");
    // r831 play1: the seven chained bodies of four encounters, same IDs on both PCs, unknown to the mod.
    for(Id id:{17365436526798103061ULL,17365435427286474850ULL,17359657493681361395ULL,17359664090751130661ULL,
               17865662473773340954ULL,17865660274750084532ULL,17865658075726828110ULL})
        Check(bi::Known(id)&&bi::EligibleId(bi::Rattler,id)&&bi::RattlerKey(bi::NamedKey(bi::Rattler,id,Runner),id)&&
              !bi::RattlerKey(bi::NamedKey(bi::Rattler,id,Runner),id+1),"recorded chained infected");
    Check(!bi::Known(Sid("npc-infected-runner-1"))&&!bi::Known(Sid("chained-inf-block-12"))&&!bi::Known(Sid("chained-inf-npc-0"))&&
          bi::Known(Sid("chained-inf-npc-87"))&&bi::Known(Sid("capitol-hill-chained-inf-npc-5")),"names only");
    Check(!bi::Context(bi::Assault,bi::Resort,Guest.run,41,true,true).start&&
          !bi::Context(bi::Assault,bi::Rattler,Guest.run,41,false,true).start&&
          !bi::Context(bi::Assault,bi::Rattler,Guest.run,41,true,false).start,"map, solo or peer room mismatch");
    for(auto a:extras){
        Check(bi::NamedKey(place.sub,a.id,Clicker)==a.key&&bi::NamedKey(place.sub,a.id,Runner)==a.key&&
              !bi::NamedKey(place.sub,a.id,0)&&!bi::NamedKey(place.sub,a.id,bi::DogType)&&
              !bi::NamedKey(place.sub,a.id+1,Clicker),"one name per chained body, whatever its type");
        for(auto reg:{Registration::Pending,Registration::Refused,Registration::Recorded,Registration::Wave}){
            auto roster=std::make_unique<bi::Book>();Start(*roster);
            auto row=Draw(a.id,a.guest,Clicker,false);
            bi::Admit(*roster,RattlerRoom(),row,100);
            bi::Reservations reservations;reservations.Set(Guest.scope,a.id,reg);
            row.registration=reservations.Get(Guest.scope,a.id);
            bi::Admit(*roster,RattlerRoom(),row,200);
            Check(!roster->Local(a.id).key&&reservations.Get(scope+Guest.scope+1,a.id)==Registration::Absent,
                  "failed or late constructor stays reserved for the attempt");
        }
        for(bool witnessed:{false,true}){
            Pair late({a.key,0,a.id,1100,1300,1700,a.guest,Clicker},false);
            late.row.constructor=false;
            if(witnessed)late.roster->Receive(late.Page(1,false),1100);
            late.roster->Receive(late.Page(2,true),1300);
            Enroll(*late.roster,RattlerRoom(),late.row,1700);
            late.scene.holding=true;late.scene.Frame(1701);
            bi::Admit(*late.roster,RattlerRoom(),late.row,1710);
            late.scene.Frame(2000);
            Check(!late.scene.issues&&bool(late.row.recovered)==witnessed,"late bind needs a living peer and respects the physical hold");
            late.scene.holding=false;late.scene.Frame(2300);late.scene.Frame(2600);
            Check(late.scene.issues==unsigned(witnessed)&&late.View().killed==witnessed&&!late.View().guestDeathReported,
                  "one confirmed late death without guest credit");
        }
    }
    unsigned passes{};
    auto& census=en::bossCensus;
    const auto trace=standalone::trace_options::wave;
    for(bool host:{false,true})for(bool tracing:{false,true})for(unsigned mask=0;mask<8;++mask){
        standalone::trace_options::wave=tracing;
        auto room=RattlerRoom(host);room.attempt=100+passes++;
        auto here=place;here.attempt=room.attempt;bi::current=here;
        nr_enemy::Link link{Guest.host,Guest.guest,Guest.run,Guest.encounter,1000,true,host,true};
        auto roster=std::make_unique<bi::Book>();Start(*roster,host);
        auto draw=[&](Id at){
            for(unsigned i=0;i<3;++i)if(mask&(1u<<i)){
                const auto& a=extras[host?i:2-i];
                census.Draw(room.scope,{a.id,(host?100u:200u)+i,host?a.host:a.guest},at,1);
            }
            for(unsigned i=1;i<80;++i)census.Draw(room.scope,{i,1,1},at,1);
        };
        auto step=[&](Id now,bool eligible=true){
            link.at=now;
            en::ServiceBossBodies(link,room.scope,now,eligible,here,[&](auto actual,auto& row){
                Check(room==actual&&census.Unique(actual,row),"same active room at script inspection");
                row.signature={0x2b9e658,row.body.id,Clicker};
                return bi::Admit(*roster,actual,row,now);
            });
        };
        census.Activate({});draw(950);step(1000);draw(1001);draw(1002);
        native_join::practiceProfile=true;step(1003);native_join::practiceProfile=false;
        Check(!census.Enabled(),"practice is local only");
        if(mask==7){
            std::lock_guard guard(en::spawnCalls);
            std::thread blocked([&]{step(1009);});blocked.join();
            Check(!census.Copy().rows[0].checked,"busy constructor never blocks service");
        }
        step(1010);draw(1011);step(1050);
        for(const auto& a:extras)Check(!roster->Local(a.id).key,"no first-pass enrollment");
        step(1110);
        const auto snap=census.Copy();
        Check(snap.count==unsigned(std::popcount(mask))&&snap.full==0,"only supported candidates consume space");
        for(unsigned i=0;i<snap.count;++i){
            const auto& row=snap.rows[i];
            const auto local=roster->Local(row.body.id);
            Check(standalone::infected_archetype::Clicker(row.spawner),"Rattler enrollment must publish the Clicker type for guest movement");
                Check(row.named&&row.registered==1110&&local.key.spawner==row.spawner&&!local.paired&&
                  local.enrolledHandle==row.body.handle&&local.enrolledGeneration==row.body.generation,
                  "real service retains only verified present bodies");
            Check(en::PoseAdapter(0,nullptr).GuestVictim(link,local,1111),"no parked AI for absent peer");
            auto joined=local;joined.paired=joined.peerAlive=true;joined.peerId=joined.key.id;
            Check(en::PoseAdapter(0,nullptr).GuestVictim(link,joined,1111),"a chained body keeps its own AI after pairing");
        }
        step(1200,false);
        Check(!census.Enabled(),"pause or stale authority suspends the census");
    }
    standalone::trace_options::wave=trace;
    bi::current=saved;en::scopeVersion=scope;native_join::shared.actorAllowed=allowed;native_join::practiceProfile=practice;
    std::cout<<"PASS Rattler existing bodies "<<passes<<" service cases, distinct local lives, constructor reservations and late deaths\n";
}

inline void Run(){
    standalone::infected_archetype::registry.Begin(Guest.scope);
    Opening();Replay();Exclusions();Schedules();Rattler();Boundaries();
    standalone::infected_archetype::registry.Begin(0);
}
}
