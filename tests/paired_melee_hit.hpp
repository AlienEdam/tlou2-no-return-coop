#pragma once
namespace paired_melee_hit_tests {
using namespace contextual_dodge_motion_tests;
namespace gc=standalone::guest_combat;
namespace h=standalone::hits;
namespace gate=standalone::engaged;
inline int Health(Id pool){int hp{};Require(mem::Read(pool+0x40,hp),"read fixture HP");return hp;}
inline void __fastcall Set(void* component,int value){Put(reinterpret_cast<Id>(component)+0x40,value);}
inline void __fastcall Debit(void* component,float amount,std::uint8_t,std::uint8_t,std::uint8_t,std::uint8_t){
    Set(component,(std::max)(0,Health(reinterpret_cast<Id>(component))-int(amount)));
}
inline void __fastcall Response(void* victim,void*,void* scratch,Id,Id){
    Id pool{};
    Require(mem::Read(reinterpret_cast<Id>(victim)+0x610,pool),"response victim");
    if(scratch)gc::SetHookImplementation(reinterpret_cast<void*>(pool),*static_cast<int*>(scratch));
}
struct World {
    Id address{},pool{};
    gc::Actor victim{};
    h::Observation lastObservation{};
    unsigned ordinary{},protectedWrites{},credits{},admissions{};
    bool refuse{},intervene{},wrongLoss{},foreignWrite{};
    r194_tests::Fixture* roster{};
    std::optional<h::Result> AdmitFinisher(const h::Event&,h::Progress&){++admissions;return {};}
    void Protected(const h::Observation&){
        if(intervene)Put(pool+0x40,6);
        if(roster)roster->book->ProtectedDebit(roster->book->TrialAt(0));
    }
    bool Stable(const h::Event&,const h::Observation&,unsigned entered)const{return !entered||!foreignWrite;}
    bool Current(const h::Event&)const{return true;}
    bool BindMelee(const h::Event& e,gc::Actor& actor,Id& body){
        body=address;actor=victim;return e.target.hostId==actor.id;
    }
    h::Observation Inspect(const h::Event&,h::Progress&){
        if(refuse)return {h::Health::Refused};
        return lastObservation={h::Health::Alive,{1,victim.handle.generation,victim.handle.slot,pool},0,float(Health(pool))};
    }
    bool MeleeDebit(Id storage,float amount){
        Require(storage==pool&&gc::issuingComponent==pool,"guest debit keeps the original component");
        ++protectedWrites;return gc::NativeHost{}.MeleeDebit(pool,wrongLoss?2.f:amount);
    }
    void ReadAppliedDebit(const h::Event&,Id,float){++credits;}
    bool Issue(const h::Event& e,const h::Observation&,unsigned){
        ++ordinary;Set(reinterpret_cast<void*>(pool),int(e.health.after));return true;
    }
    bool Confirm(const h::Event&,const h::Observation&)const{return true;}
};
using Owner=ej::PairOwner;
inline void Outcome(Id serial,const char* reason,const char* health){
    const auto json=gate::gateJournal.Json();
    const auto at=json.rfind("\"wire\":"+std::to_string(serial)+",");
    Require(at!=std::string::npos,"exact signed serial is present");
    const auto row=json.substr(at,json.find('}',at)-at);
    Require(row.find(reason)!=std::string::npos&&row.find(health)!=std::string::npos&&
        row.find("\"onHost\":1")!=std::string::npos&&row.find("\"attackerHost\":0")!=std::string::npos,
        "one host journal row names the decision, attacker, measured health and result");
}
inline void HostCases(World& world,h::Event e){
    const auto pool=world.pool;
    e.health={};e.cause=h::Cause::HealthOnly;e.amount=50000;
    const auto remote=mem::Player(1);
    Id look{},priorTable{},pending{};std::uint8_t changing{};
    Require(mem::Read(remote,priorTable)&&mem::Read(remote+0x180,look)&&mem::Read(remote+0x5230,pending)&&
        mem::Read(remote+0x5239,changing),"read replica fixture");
    Put(remote,mem::game+0x2cfc988);Put(remote+0x5239,std::uint8_t{});
    for(unsigned busy:{0u,1u}){
        Put(remote+0x5230,Id(busy));Put(pool+0x40,10);
        Require(standalone::animation::ReplicaReady(remote,look)==!busy,"only pending appearance changes");
        h::Progress p{};e.serial=9101+busy;
        h::Event received{};h::Kind kind{};unsigned age{};
        const auto key=r41_wound_tests::PairKey();
        Require(h::Decode(key,h::Encode(key,h::Kind::Request,e,0),kind,received,age)&&received==e&&
            kind==h::Kind::Request&&!age,"signed health-only report");
        Require(gc::ResolveGuestMelee(received,p,world)==h::Result::Applied&&Health(pool)==1&&p.pairedDebit&&
            !world.admissions&&!world.credits&&!world.ordinary,"health-only floor ignores presentation readiness");
        Outcome(e.serial,"debit applied","\"beforeHp\":10,\"afterHp\":1");
    }
    Put(remote,priorTable);Put(remote+0x5230,pending);Put(remote+0x5239,changing);
    e.serial=9103;e.cause=h::Cause::SwitchbladeFinishHealth;e.amount=h::SwitchbladeFinishAmount;e.health={34,0};
    Put(pool+0x40,34);h::Progress late{};late.knifeReadbackOnly=true;
    Require(gc::ResolveGuestMelee(e,late,world)==h::Result::Retry&&Health(pool)==34&&!world.admissions&&!world.ordinary,
        "late knife cannot reach finisher admission");
    e.cause=h::Cause::WeaponMelee;e.health={};e.melee={h::SwitchbladeWeapon,{1,2,3,1},{1,0,0,0}};e.amount=10;
    for(unsigned i=0;i<6;i++){
        e.serial=9110+i;h::Progress p{};Put(pool+0x40,i==1?1:10);
        world.refuse=i==2;world.intervene=i==3;world.wrongLoss=i==4;world.foreignWrite=i==5;
        if(i>=4)e.amount=4;
        const auto r=gc::ResolveGuestMelee(e,p,world);
        Require(r==(i<2?h::Result::Applied:h::Result::Refused)&&!world.credits&&!world.ordinary,"only exact debits settle");
        if(i<2)Require(p.melee.debitEntered==(i==0)&&p.melee.debitReturned==(i==0)&&p.melee.readHealth&&
            p.melee.before==(i?1:10)&&p.melee.after==1&&!p.melee.responseEntered,"weapon receipt shows the actual write");
        if(i==0)Outcome(e.serial,"debit applied","\"beforeHp\":10,\"afterHp\":1");
        if(i==1)Outcome(e.serial,"no debit","\"beforeHp\":1,\"afterHp\":1");
        if(i==2)Outcome(e.serial,"lookup refused","\"blocked\":1");
        if(i==3)Require(!p.issued&&Health(pool)==6,"intervening 10 to 6 prevents stale nine point request");
        if(i==4)Require(p.issued&&Health(pool)==8,"unrelated two-point loss cannot prove four");
    }
    world.refuse=world.intervene=world.wrongLoss=world.foreignWrite=false;
    for(bool first:{false,true}){
        r194_tests::Fixture f;world.roster=&f;
        f.book->HostAuthority(true,ej::GuestDeathAuthority::PlayerLethal);
        const auto row=f.book->TrialAt(0);
        const auto at=r194_tests::KnifeAt;
        Require(f.book->NoteGuestDamage(row,r194_tests::Host,r194_tests::Guest,row.peerId,r194_tests::Gen(0),20,10,at-1),
            "earlier unrelated damage exists");
        const auto notice=[&]{f.PeerDead(0,at);f.book->Receive(f.Proof(0),at);};
        if(first)notice();
        Put(pool+0x40,10);h::Progress p{};
        e.scope={r194_tests::Host,r194_tests::Guest,1,1};e.serial=9200+unsigned(first);
        e.cause=h::Cause::MeasuredMelee;e.melee={};e.amount=9;e.health={10,1};
        Require(gc::ResolveGuestMelee(e,p,world)==h::Result::Applied&&Health(pool)==1&&!world.credits,"host stays alive");
        if(!first)notice();
        f.scene.reading.health=1;
        for(unsigned step=0;step<=15;++step){f.Frame(at+step*200);f.Counts(9,0,0);}
        Require(!f.scene.calls[0],"no native kill through three seconds at one HP");
        world.roster=nullptr;
    }
}
struct Roster : host_hit_fixture::Roster {
    Owner partner{};
    Owner RegisteredPartner(Id)const{return partner;}
};
inline void GuestCases(impact_release_tests::Contact& c,Id pool,gc::PhysicalBlow& hit){
    auto& guest=standalone::enemies::book;
    auto host=std::make_unique<ej::EnemyBook>();
    Roster poller;poller.now=GetTickCount64()-600;poller.reading.health=10;
    const auto id=c.pair.defender.id;
    const auto spawn=c.row.key.spawner;
    const h::Scope scope{101,202,116,1};
    const ej::Signer signer(r41_wound_tests::PairKey());
    for(auto* b:{&guest,host.get()}){
        b->Configure(b==&guest?ej::Role::Join:ej::Role::Host,true,ej::EnemyFollow::Off);
        b->HostAuthority(true);b->Link(scope.run,true);b->EnterStandaloneEncounter();
        b->Spawned(spawn,88,id,poller.now);
    }
    const auto publish=[&](Owner owner,bool capable){
        poller.partner=owner;poller.now+=ej::EnemyPollMs+1;
        host->AfterStandaloneFrame(poller,ej::VmCallSite,1);
        ej::EnemyPage page{},decoded{};
        Require(host->Build(poller.now,true,101,202,page,nullptr,capable),"build host page");
        auto bytes=signer.SignEnemies(page);
        Require(signer.Authentic(bytes)&&ej::DecodeEnemies(std::span(bytes).first(ej::EnemyPayloadBytes),decoded)&&
            decoded==page&&decoded.entries[0].partner==(capable?owner:Owner::Unknown),"signed host partner round trip");
        bytes[66]^=16;Require(!signer.Authentic(bytes),"partner tampering fails authentication");
        guest.Receive(decoded,GetTickCount64());
        return decoded;
    };
    publish(Owner::Host,false);
    const auto first=publish(Owner::Host,true);
    poller.now=GetTickCount64();
    guest.AfterStandaloneFrame(poller,ej::VmCallSite,1);
    const auto row=guest.TrialAt(0);
    Require(row.alive&&row.paired&&row.peerAlive&&guest.HostPartner(id,GetTickCount64(),true)==Owner::Host,"host row bound");
    const auto setter=[&](int expected){
        auto* prior=gc::physicalBlow.Set(&hit);
        Put(pool+0x40,10);gc::SetHookImplementation(reinterpret_cast<void*>(pool),0);gc::physicalBlow.Set(prior);
        Require(Health(pool)==expected,"guest setter follows the signed host and waits for confirmed death");
    };
    Require(gc::paired_hit::Registered(hit.incomingTarget,false)==Owner::Guest,"guest physical pair conflicts with host");
    setter(1);
    const auto trace=gate::gateJournal.Json();
    Require(trace.find("\"path\":\"paired melee setter clamp\",\"reason\":\"debit applied\",\"ownerHost\":1,\"attackerHost\":0,\"blocked\":0,\"onHost\":0,\"beforeHp\":10,\"afterHp\":1")!=std::string::npos,
        "guest setter row names the host partner, guest attacker and readback");
    auto* previousBlow=gc::physicalBlow.Set(&hit);
    gc::SetHookImplementation(reinterpret_cast<void*>(pool),0);gc::physicalBlow.Set(previousBlow);
    const auto repeated=gate::gateJournal.Json();
    Require(Health(pool)==1&&repeated.substr(repeated.rfind("{")).find(
        "\"reason\":\"no debit\",\"ownerHost\":1,\"attackerHost\":0,\"blocked\":1,\"onHost\":0,\"beforeHp\":1,\"afterHp\":1")!=std::string::npos,
        "guest repeat records a no-op at one on its own row");
    const auto local=gc::Identify(mem::Player(0));const auto move=gc::Sid("fist-kick-face-kill-sync");
    auto owners=std::make_unique<gc::ProtectedCopies>();owners->Select(scope);owners->Remember(scope,row,c.pair.defender);
    auto stream=std::make_unique<h::Channel>();stream->Pair(r41_wound_tests::PairKey());stream->Link(scope,false,3000);
    const auto detached=[&](Id now){
        Id victim{};Require(gc::CaptureFinisher(*owners,*stream,scope,local.handle,mem::game,pool,15000,gc::FinisherReturn,
            gc::FinisherMode,now,0,true,&victim),"finishing write handled");return victim;
    };
    Put(pool+0x40,10);
    Require(!detached(3000)&&!stream->queued,"outside finishing write cannot enter the terminal queue");
    c.s.NpcAction({});setter(1);
    publish(Owner::Free,true);guest.Receive(first,GetTickCount64());
    Put(pool+0x40,10);
    Require(gc::ObserveAction(*owners,scope,local.handle,row,move,local.id,id,3080),"attacker becomes known after release");
    bool debit{};
    Require(!owners->ResolveFinish(scope,owners->CurrentFight(scope,local.handle,3080),mem::game,3080,*stream,&debit)&&
        !debit&&!stream->queued,"the 3000 write cannot cross the 3040 release to 3080");
    setter(0);
    c.Play(0,0);publish(Owner::Host,true);Put(pool+0x40,10);
    Require(!detached(3090)&&!stream->queued,"known outside attack cannot reserve death");
    publish(Owner::Guest,true);
    Require(detached(3100)==id&&stream->queued==1,"guest partner can send its own finisher");
    setter(1);
    publish(Owner::Host,true);
    Require(guest.HostPartner(id,GetTickCount64()+5000,true)==Owner::Host&&
        guest.HostPartner(id,GetTickCount64()+5000,false)==Owner::Unknown,"stale partner persists only with local rows");
    const bool previous=standalone::enemies::worldActive.exchange(false);
    guest.Link(scope.run,false);setter(1);c.s.NpcAction({});setter(0);
    standalone::enemies::worldActive=previous;guest.Link(0,false);
}
inline void Run(){
    const bool priorHost=gc::activeHost,priorGuest=gc::activeGuest,practice=native_join::practiceProfile.exchange(false);
    const auto debit=std::exchange(gc::originalHealth,&Debit);
    const auto setter=std::exchange(gc::originalSet,&Set);
    for(bool host:{false,true})for(unsigned partner:{0u,1u}){
        impact_release_tests::Contact c(host,partner);c.Play(0,partner);
        gc::activeHost=host;gc::activeGuest=!host;
        const auto body=c.pair.defenderBody;
        const bool protectedLocal=!host||partner!=0;
        alignas(16) std::array<std::byte,0x58> storage{};
        const auto pool=Address(storage);
        Put(body+0x610,pool);Put(pool,mem::game+gc::HealthVtable);Put(pool+0x4c,100);
        gc::WeaponAttack attack{};
        attack.Put(0,mem::game+gc::HitEvent2);attack.Put(8,mem::Seat(0));attack.Put(0x18,1u);
        attack.Put(0x20,h::SwitchbladeWeapon);attack.Put(0x40,h::SwitchbladeFinishAmount);
        const auto event=Address(attack.data);
        gc::PhysicalBlow hit{};hit.incomingTarget=body;hit.incomingEvent=event;
        auto* prior=gc::physicalBlow.Set(&hit);
        const std::array<Id,2> controller{0,body};
        const auto reaction=[&]{return gate::Reaction(Address(controller),event);};
        const auto strike=[&](float amount){gc::HealthHookImplementation(reinterpret_cast<void*>(pool),amount,0,0,0,0,nullptr);};
        Put(pool+0x40,10);strike(4);
        Require(Health(pool)==6&&reaction()==protectedLocal,"only the outside strike skips its reaction");
        strike(20);Require(Health(pool)==(protectedLocal?1:0),"outside hit stops at one, owner finisher kills");
        if(partner){
            strike(20);Require(Health(pool)==1,"repeated hit cannot spend the last HP");
            Put(pool+0x40,10);gc::SetHookImplementation(reinterpret_cast<void*>(pool),0);
            Require(Health(pool)==1,"absolute finishing setter stops at one");
            Put(pool+0x40,10);attack.Put(0x18,0u);attack.Put(0x20,nr_runner::Sid("pistol-beretta"));
            Require(!reaction(),"gun reaction passes");strike(20);Require(!Health(pool),"gun still kills");
            Put(pool+0x40,10);attack.Put(0x18,1u);attack.Put(0x20,standalone::player_shots::PipeBombItem);
            Require(!reaction(),"explosive reaction passes");strike(20);Require(!Health(pool),"explosive still kills");
            attack.Put(0x20,h::SwitchbladeWeapon);
            Put(pool+0x40,10);auto bad=mem::Seat(1);++bad.generation;
            Put(Address(c.s.f.playerRow)+0xd0,bad);
            Require(!reaction(),"stale pair passes");strike(20);Require(!Health(pool),"unreadable pair keeps stock HP");
            Put(Address(c.s.f.playerRow)+0xd0,mem::Seat(1));
        }
        gc::physicalBlow.Set(prior);
        const auto direct=[&](int* value,int expected){
            Put(pool+0x40,10);
            gc::WeaponResponse(&Response,reinterpret_cast<void*>(body),reinterpret_cast<void*>(event),value,0,0);
            Require(Health(pool)==expected&&!gc::physicalBlow.Get(),"only the actual response write can lower HP");
        };
        int surviving=6,zero=0;
        direct(nullptr,10);direct(&surviving,6);direct(&zero,protectedLocal?1:0);
        if(host){
            World world{body,pool,c.pair.defender};
            h::Event e{{101,202,1,1},91,{c.row.key.spawner,0,c.row.peerId,c.row.key.id},10,h::Cause::MeasuredMelee};
            e.health={10,0};
            h::Progress p{};Put(pool+0x40,10);
            Require(gc::ResolveGuestMelee(e,p,world)==h::Result::Applied&&Health(pool)==(partner?0:1)&&
                world.protectedWrites==1-partner&&world.ordinary==partner&&world.credits==0,
                "host applies one signed hit and preserves the guest owner's lethal hit");
            if(!partner){
                p={};++e.serial;
                Require(gc::ResolveGuestMelee(e,p,world)==h::Result::Applied&&Health(pool)==1&&world.protectedWrites==1,
                    "a second guest strike at one is settled without a write");
                HostCases(world,e);
            }
        }
        if(!host&&!partner)GuestCases(c,pool,hit);
        c.s.NpcAction({});
        if(host){
            World freeWorld{body,pool,c.pair.defender};h::Progress freeHit{};
            h::Event health{{101,202,1,1},9301,{c.row.key.spawner,0,c.row.peerId,c.row.key.id},50000,h::Cause::HealthOnly};
            Put(pool+0x40,10);
            Require(gc::ResolveGuestMelee(health,freeHit,freeWorld)==h::Result::Applied&&!Health(pool)&&freeWorld.ordinary==1,
                "removing the registered pair restores the ordinary health-only path");
        }
        direct(nullptr,10);direct(&surviving,6);direct(&zero,0);
        prior=gc::physicalBlow.Set(&hit);
        Put(pool+0x40,10);Require(!reaction(),"release restores ordinary reactions");strike(20);
        Require(!Health(pool),"free enemy dies on the first ordinary hit after release");
        gc::physicalBlow.Set(prior);
    }
    gc::activeHost=priorHost;gc::activeGuest=priorGuest;native_join::practiceProfile=practice;
    gc::originalHealth=debit;gc::originalSet=setter;
    const auto journal=gate::gateJournal.Json();
    for(auto path:{"paired melee clamp","paired melee reaction","paired melee relay clamp"})
        Require(journal.find(path)!=std::string::npos,"paired hit decisions traced");
    std::puts("PASS r609 host outside hits and guest unknown pairs keep one HP and skip the reaction");
    std::puts("PASS r609 owner finisher, gun, explosive, stale record and first free hit retain ordinary damage");
    std::puts("PASS r609 health-only ready and changing, late knife before admission, competing HP and writer checks");
    std::puts("PASS r609 signed host partner wins conflicting rows, both notice orders avoid recovery and timeout retains protection");
    std::puts("PASS r609 detached and sampled outside finishing writes do not cross release, guest owner request survives");
    std::puts("PASS r609 signed guest debit settles once at the host, including a repeat at one HP");
    std::puts("PASS r609 direct NPC response keeps dry and four-point knife contacts and clamps only an outside lethal setter");
}
}
