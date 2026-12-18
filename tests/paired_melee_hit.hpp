#pragma once
namespace paired_melee_hit_tests {
using namespace contextual_dodge_motion_tests;
namespace gc=standalone::guest_combat;
namespace h=standalone::hits;
namespace gate=standalone::engaged;
inline int Health(Id pool){int hp{};Require(mem::Read(pool+0x40,hp),"read fixture HP");return hp;}
inline float FullHealth(Id pool){
    float fraction{};Require(mem::Read(pool+0x44,fraction),"read fixture fraction");
    return Health(pool)+fraction;
}
inline void StartHealth(Id pool,float hp){
    Put(pool+0x40,int(hp));Put(pool+0x44,hp-float(int(hp)));
}
inline unsigned sets{};
inline float lastDebit{};
inline Id replayId{};
inline void __fastcall Set(void* component,int value){
    ++sets;Put(reinterpret_cast<Id>(component)+0x40,value);Put(reinterpret_cast<Id>(component)+0x44,0.f);
}
inline void __fastcall Debit(void* component,float amount,std::uint8_t,std::uint8_t,std::uint8_t,std::uint8_t){
    lastDebit=amount;replayId=standalone::enemies::applyingHostHealth;
    const auto componentId=reinterpret_cast<Id>(component);
    float fraction{};Require(mem::Read(componentId+0x44,fraction),"read fraction");
    const float result=(std::max)(0.f,Health(componentId)+fraction-amount);
    Set(component,int(result));Put(componentId+0x44,result-float(int(result)));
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
    bool refuse{},intervene{},wrongLoss{},foreignWrite{},busyWriter{},badRead{};
    std::optional<h::Result> AdmitFinisher(const h::Event&,h::Progress&){++admissions;return {};}
    bool Stable(const h::Event&,const h::Observation&,unsigned entered)const{return entered?!foreignWrite:!busyWriter;}
    bool Current(const h::Event&)const{return true;}
    bool BindMelee(const h::Event& e,gc::Actor& actor,Id& body){
        body=address;actor=victim;return e.target.hostId==actor.id;
    }
    h::Observation Inspect(const h::Event& hit,h::Progress&){
        if(refuse)return {h::Health::Refused};
        const bool killed=hit.cause==h::Cause::Finisher&&ordinary&&FullHealth(pool)==0;
        lastObservation={killed?h::Health::Killed:h::Health::Alive,{1,victim.handle.generation,victim.handle.slot,pool},0,FullHealth(pool)};
        if(intervene)Put(pool+0x40,6);
        if(badRead)Put(pool+0x44,1.f);
        return lastObservation;
    }
    bool MeleeDebit(Id storage,float amount){
        Require(storage==pool&&gc::issuingComponent==pool,"guest debit keeps the original component");
        ++protectedWrites;return gc::NativeHost{}.MeleeDebit(pool,wrongLoss?2.f:amount);
    }
    void ReadAppliedDebit(const h::Event&,Id,float){++credits;}
    bool Issue(const h::Event& e,const h::Observation&,unsigned){
        ++ordinary;
        if(h::HealthWrite(e.cause))Debit(reinterpret_cast<void*>(pool),e.amount,0,0,1,0);
        else Set(reinterpret_cast<void*>(pool),int(e.health.after));
        return true;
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
    {
        const bool enabled=gate::enabled.exchange(false);
        const bool owns=standalone::finisher_presentation::ownsDeath.exchange(false);
        const bool stage=standalone::finisher_presentation::stageFirst.exchange(false);
        World disabled=world;h::Progress readback{};readback.knifeReadbackOnly=true;
        Require(gc::ResolveGuestMelee(e,readback,disabled)==h::Result::Retry&&disabled.admissions==1&&
            !disabled.ordinary&&Health(pool)==34,"disabled late knife follows ordinary admission and readback");
        gate::enabled=enabled;standalone::finisher_presentation::ownsDeath=owns;
        standalone::finisher_presentation::stageFirst=stage;
    }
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
    for(bool unreadable:{false,true}){
        world.busyWriter=!unreadable;world.badRead=unreadable;
        Put(pool+0x40,10);e.serial=9120+unsigned(unreadable);h::Progress p{};
        Require(gc::ResolveGuestMelee(e,p,world)==h::Result::Refused&&!p.issued&&Health(pool)==10,"refused before writing");
        Outcome(e.serial,"precondition changed","\"beforeHp\":10");
        const auto json=gate::gateJournal.Json();
        Require(json.substr(json.rfind('{')).find("afterHp")==std::string::npos,"unobserved HP is absent");
        Put(pool+0x44,0.f);
    }
    world.busyWriter=world.badRead=false;
    for(bool first:{false,true}){
        r194_tests::Fixture f;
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
        for(unsigned step=0;step<=15;++step){
            f.Frame(at+step*200);
            if(step<10)f.Counts(9,0,0);
            if(step==10)f.Counts(8,1,0);
        }
        Require(f.scene.calls[0]==1&&f.book->TrialAt(0).killed,"exact nine keeps the earlier recovery proof");
    }
}
struct Roster : host_hit_fixture::Roster {
    Owner partner{};
    Id body{};
    Owner RegisteredPartner(Id,Id& actor)const{actor=body;return partner;}
    Id deathPool{};
    unsigned deaths{};
    bool Die(Id id){
        Require(deathPool&&id==gc::Identify(body).id,"confirmed death matches the guest body");
        const standalone::enemies::HealthScope confirmed(id);
        gc::SetHookImplementation(reinterpret_cast<void*>(deathPool),0);
        ++deaths;reading.alive=false;reading.killed=true;return true;
    }
};
struct WoundWorld {
    nr_enemy::View row;
    Id body;
    bool Current(const h::Event&)const{return true;}
    nr_enemy::View Row(const h::Target&)const{return row;}
    nr_enemy::Binding Find(Id id)const{return {body,1,2,3,4,id,5,gc::Identify(body).handle.generation};}
};
// Each measured finish has its own pair of rosters. A living zero alone
// must not publish a death, even after the hit receipt has arrived.
inline void ConfirmDeath(const h::Event& hit,Id body,Id pool,float survivor){
    auto host=std::make_unique<ej::EnemyBook>(),guest=std::make_unique<ej::EnemyBook>();
    Roster game;game.body=body;game.deathPool=pool;game.reading.health=hit.health.before;
    for(auto* book:{host.get(),guest.get()}){
        const bool sender=book==host.get();
        book->Configure(sender?ej::Role::Host:ej::Role::Join,true,ej::EnemyFollow::Off);
        book->HostAuthority(true);book->Link(hit.scope.run,true);book->EnterStandaloneEncounter();
        book->Spawned(hit.target.spawner,88,sender?hit.target.hostId:hit.target.guestId,game.now);
    }
    const ej::Signer signer(r41_wound_tests::PairKey());
    const auto transfer=[&](bool killed){
        game.now+=ej::EnemyPollMs+1;
        game.reading.alive=!killed;game.reading.killed=killed;
        host->AfterStandaloneFrame(game,ej::VmCallSite,1);
        ej::EnemyPage page{},decoded{};
        Require(host->Build(game.now,true,hit.scope.hostBoot,hit.scope.guestBoot,page),"build host result");
        const auto wire=signer.SignEnemies(page);
        Require(signer.Authentic(wire)&&ej::DecodeEnemies(std::span(wire).first(ej::EnemyPayloadBytes),decoded)&&
            decoded==page&&decoded.entries[0].id==hit.target.hostId,"authenticate host result for this enemy");
        guest->Receive(decoded,game.now);
        game.reading.alive=true;game.reading.killed=false;game.reading.health=survivor;
        guest->AfterStandaloneFrame(game,ej::VmCallSite,1);
    };
    const auto written=FullHealth(pool);
    Require(written==0,"measured host write reached zero");
    StartHealth(pool,survivor);transfer(false);
    Require(guest->TrialAt(0).paired,"guest bound before death");
    game.reading.health=written;transfer(false);
    Require(!game.deaths&&FullHealth(pool)==survivor,"no guest kill on a living zero");
    game.reading.health=written;transfer(true);
    Require(guest->TrialAt(0).peerKilled&&game.deaths==1&&FullHealth(pool)==0,"signed death finishes the guest once");
}
enum class Stock {Debit,Setter,Armor,Dry,Refused,RefusedThenSet,SetAfter,NestedSet,RefuseSet,Capped,Child};
inline Stock stock{};
inline float StockAmount(float amount){
    return stock==Stock::Capped?(std::min)(9.f,amount):amount;
}
inline std::uint8_t __fastcall Predict(void* component,float amount,std::uint8_t,std::uint8_t,std::uint8_t){
    return FullHealth(Id(component))-StockAmount(amount)<1.f;
}
inline void __fastcall RefuseSetter(void*,int amount){Require(amount==6,"stock refused the requested six");}
inline std::uint8_t __fastcall Nested(void*,void* target){
    Id pool{};Require(mem::Read(reinterpret_cast<Id>(target)+0x610,pool),"child component");
    if(stock==Stock::Child)gc::HealthHookImplementation(reinterpret_cast<void*>(pool),2,0,0,0,0,nullptr);
    else gc::SetHookImplementation(reinterpret_cast<void*>(pool),1);
    return 74;
}

inline unsigned measuredCalls{};
inline void __fastcall MeasuredWriter(void* component,float amount,std::uint8_t,std::uint8_t,std::uint8_t,std::uint8_t){
    const auto* probe=gc::effectiveContact.Get();
    Require((gc::activeHost&&amount==9)||(probe&&!probe->channel->queued&&(amount==20||amount==9.5f||amount==1||amount==2)),"original amount reaches the writer before the packet");
    ++measuredCalls;
    if(stock==Stock::Armor)Set(component,6);
    else if(stock==Stock::Capped)Debit(component,StockAmount(amount),0,0,0,0);
    else if(stock!=Stock::Refused&&stock!=Stock::RefusedThenSet)Debit(component,amount,0,0,0,0);
}
inline std::uint8_t __fastcall Strike(void* event,void* target){
    Id pool{};Require(mem::Read(reinterpret_cast<Id>(target)+0x610,pool),"stock melee component");
    auto* hp=reinterpret_cast<void*>(pool);
    if(stock==Stock::Setter)gc::SetHookImplementation(hp,0);
    float amount{};Require(mem::Read(reinterpret_cast<Id>(event)+0x40,amount),"stock request amount");
    if(stock!=Stock::Setter&&stock!=Stock::Dry)
        gc::HealthHookImplementation(hp,amount,0,0,0,0,nullptr);
    if(stock==Stock::RefusedThenSet||stock==Stock::SetAfter)gc::SetHookImplementation(hp,1);
    if(stock==Stock::RefuseSet){
        const auto previous=std::exchange(gc::originalSet,&RefuseSetter);
        gc::SetHookImplementation(hp,6);gc::originalSet=previous;
    }
    if(stock==Stock::NestedSet||stock==Stock::Child){
        auto& parent=*gc::effectiveContact.Get();
        gc::WeaponAttack child{};
        child.Put(0,mem::game+gc::HitEvent2);child.Put(8,mem::Seat(0));child.Put(0x18,1u);child.Put(0x40,2.f);
        Require(Address(child.data)!=parent.nativeEvent&&gc::RunContact(*parent.copies,*parent.channel,parent.scope,mem::Seat(0),
            mem::game,Address(child.data),parent.victim,parent.at,&Nested,false,{},nullptr,true)==74,"separate nested melee contact");
    }
    if(amount==20&&!gc::activeHost)Require(!gc::effectiveContact.Get()->channel->queued,"dispatch must return before measurement");
    return 73;
}
inline void __fastcall Armor(void* component,float,std::uint8_t,std::uint8_t,std::uint8_t,std::uint8_t){
    Set(component,6);
}
inline h::Event Request(h::Channel& stream,Id now,h::Channel* host=nullptr){
    const auto key=ej::Hmac(r41_wound_tests::PairKey(),join_flow::Text("Standalone-r23-guest-enemy-hit"));
    h::Event received{};unsigned packets{};
    stream.Flush(now,[&](h::Bytes wire){
        h::Kind kind{};unsigned age{};
        Require(h::Decode(key,wire,kind,received,age)&&kind==h::Kind::Request,"decode signed guest strike");
        if(host)Require(host->Receive(wire,now),"host accepts signed hit");
        ++packets;
    });
    Require(packets==1,"one new request for this strike");
    return received;
}
inline void TwoStrikes(impact_release_tests::Contact& c,const nr_enemy::View& row,Id pool,h::Scope scope,bool freeSample){
    const auto body=c.pair.defenderBody;
    gc::WeaponAttack attack{};
    attack.Put(0,mem::game+gc::HitEvent2);attack.Put(8,mem::Seat(0));attack.Put(0x18,1u);
    for(float initial:{1.f,10.f})for(float second:{.5f,.75f}){
        if(freeSample)c.s.NpcAction({});
        else c.Play(0,0);
        const auto now=GetTickCount64();
        auto owners=std::make_unique<gc::ProtectedCopies>();owners->Select(scope);owners->Remember(scope,row,c.pair.defender);
        auto stream=std::make_unique<h::Channel>();stream->Pair(r41_wound_tests::PairKey());stream->Link(scope,false,now);
        StartHealth(pool,initial);stock=Stock::Debit;
        std::array<h::Event,2> hits{};
        for(unsigned i=0;i<2;++i){
            const float before=FullHealth(pool),amount=i?second:initial-.5f;
            attack.Put(0x40,amount);
            Require(gc::RunContact(*owners,*stream,scope,mem::Seat(0),mem::game,Address(attack.data),body,now,&Strike,
                false,{},nullptr,true)==73&&FullHealth(pool)==(i?0.f:.5f),"the guest reads half and then zero");
            hits[i]=Request(*stream,now);
            Require(hits[i].cause==h::Cause::MeasuredMelee&&hits[i].target==owners->FindCopy(scope,c.pair.defender).Target()&&
                hits[i].health==h::HealthChange{before,i?0.f:.5f}&&hits[i].amount==(i?.5f:amount),
                "each strike reports its unfloored loss and a fractional survivor");
        }
        Require(hits[0].serial!=hits[1].serial&&stream->queued==2,"two distinct requests");
        Require(!standalone::terminal_finisher::PossiblePairHit(hits[0])&&standalone::terminal_finisher::PossiblePairHit(hits[1]),
            "only the second packet enters the terminal decision");
        gc::activeGuest=false;gc::activeHost=true;
        for(bool outside:{true,false}){
            if(outside)c.Play(0,0);
            else if(freeSample)c.s.NpcAction({});
            else{c.s.Performer(1);c.Play(0,1);}
            Require(gc::paired_hit::Registered(body,true)==(outside?Owner::Host:freeSample?Owner::Free:Owner::Guest),
                "current host participants decide both strikes");
            // Independent replays of the same requests on the same storage.
            // A raw reset to 1 would leave the earlier fight's record live.
            gc::SetHookImplementation(reinterpret_cast<void*>(pool),int(initial));gc::hostResolver={};
            World world{body,pool,c.pair.defender};
            for(unsigned i=0;i<2;++i){
                h::Progress p{};
                const float before=FullHealth(pool),after=outside?1.f:i?0.f:.5f;
                Require(gc::ResolveGuestMelee(hits[i],p,world)==h::Result::Applied&&p.pairedDebit==outside&&
                    p.wound.observed&&p.wound.before==before&&p.wound.after==after&&FullHealth(pool)==after,
                    "host reads back each fractional debit or the outside limit");
                if(!outside)Require(p.issued&&lastDebit==hits[i].amount&&world.ordinary==i+1,"one host write per request");
            }
            Require(world.admissions==unsigned(!outside),"eligible terminal hit alone reaches admission before any death page");
            if(outside)Require(!world.ordinary&&!world.admissions&&!world.credits&&world.protectedWrites==unsigned(initial>1),
                "outside strikes cannot claim death");
        }
        c.s.Performer(0);c.Play(0,0);gc::activeHost=false;gc::activeGuest=true;
        ConfirmDeath(hits[1],body,pool,0);
    }
}
inline void HealthReports(impact_release_tests::Contact& c,const nr_enemy::View& row,Id pool,h::Scope scope,bool freeSample=false,bool switched=false){
    namespace en=standalone::enemies;
    const auto originalLink=en::CurrentLink();
    const bool allowed=native_join::shared.actorAllowed.exchange(true);
    const auto secret=r41_wound_tests::PairKey();
    const auto body=c.pair.defenderBody;
    gc::WeaponAttack attack{};
    attack.Put(0,mem::game+gc::HitEvent2);attack.Put(8,mem::Seat(0));attack.Put(0x18,1u);attack.Put(0x40,50000.f);
    const auto start=GetTickCount64();
    en::channel.LinkState({scope.hostBoot,scope.guestBoot,scope.run,scope.encounter,start,true,false,true});
    nr_enemy::Packet offer{nr_enemy::Kind::Offer,true,scope.hostBoot,scope.guestBoot,1,scope.run,scope.encounter};
    offer.capabilities=nr_enemy::CapAuthority;
    Require(en::channel.Receive(offer,start),"fresh signed host link");
    for(auto path:{Stock::Debit,Stock::Setter,Stock::Armor,Stock::Dry})for(int initial:{10,1}){
        if(freeSample&&(path!=Stock::Setter||initial!=10))continue;
        if(switched)Require(gc::paired_hit::Registered(body,false)==Owner::Guest,"guest joined before host poll");
        if(initial==1&&(path==Stock::Armor||path==Stock::Dry))continue;
        const auto now=GetTickCount64();
        auto owners=std::make_unique<gc::ProtectedCopies>();owners->Select(scope);owners->Remember(scope,row,c.pair.defender);
        auto stream=std::make_unique<h::Channel>();stream->Pair(secret);stream->Link(scope,false,now);
        stock=path;StartHealth(pool,float(initial));
        gc::originalHealth=path==Stock::Armor?&Armor:&Debit;
        Require(gc::RunContact(*owners,*stream,scope,mem::Seat(0),mem::game,Address(attack.data),body,now,&Strike,
            false,{},nullptr,true)==73,"health-only callback returns stock result");
        gc::originalHealth=&Debit;
        const bool armor=path==Stock::Armor;
        Require(Health(pool)==(armor?6:path==Stock::Dry?10:0),"guest readback precedes host delivery");
        if(path==Stock::Dry){Require(!stream->queued,"dry contact sends nothing");continue;}
        const auto received=Request(*stream,now);
        Require(received.target.guestId==row.key.id&&received.target.hostId==row.peerId&&
            received.amount==(armor?4.f:50000.f)&&received.cause==(armor?h::Cause::StockMelee:h::Cause::HealthOnly),
            "guest sends its terminal request once or just the stock loss");
        if(armor)continue;
        gc::activeGuest=false;gc::activeHost=true;
        if(freeSample||switched){
            c.Play(0,0);Put(pool+0x40,initial);
            World paired{body,pool,c.pair.defender};h::Progress pairedProgress{};
            Require(gc::ResolveGuestMelee(received,pairedProgress,paired)==h::Result::Applied&&
                pairedProgress.pairedDebit&&paired.protectedWrites==unsigned(initial>1)&&!paired.ordinary&&
                !paired.credits&&!paired.admissions&&FullHealth(pool)==1,"host partner blocks death on the same request");
        }
        if(freeSample)c.s.NpcAction({});
        else{c.s.Performer(1);c.Play(0,1);}
        World world{body,pool,c.pair.defender};h::Progress progress{};
        gc::SetHookImplementation(reinterpret_cast<void*>(pool),initial);
        Require(gc::paired_hit::Registered(body,true)==(freeSample?Owner::Free:Owner::Guest)&&
            gc::ResolveGuestMelee(received,progress,world)==h::Result::Applied&&world.ordinary==1&&
            !world.protectedWrites&&!Health(pool)&&lastDebit==50000,"the actual owner or free report kills on the host");
        c.s.Performer(0);c.Play(0,0);gc::activeHost=false;gc::activeGuest=true;
    }
    struct Case {Stock path;float initial,request,expected;};
    for(const auto [path,initial,request,expected]:{
        Case{Stock::Setter,.5f,20,0},Case{Stock::Setter,10.5f,20,0},Case{Stock::Armor,10,20,6},
        Case{Stock::Refused,10,20,10},Case{Stock::RefusedThenSet,10,20,1},Case{Stock::Debit,10,20,0},
        Case{Stock::SetAfter,10,9.5f,1},Case{Stock::NestedSet,10,9.5f,1},Case{Stock::RefuseSet,10,9.5f,.5f},
        Case{Stock::Refused,1,1,1},Case{Stock::Capped,10,20,1},Case{Stock::Child,10,2,6}}){
        attack.Put(0x40,request);
        if(freeSample)c.s.NpcAction({});
        const auto now=GetTickCount64();
        auto owners=std::make_unique<gc::ProtectedCopies>();owners->Select(scope);owners->Remember(scope,row,c.pair.defender);
        auto stream=std::make_unique<h::Channel>();stream->Pair(secret);stream->Link(scope,false,now);
        stock=path;StartHealth(pool,initial);measuredCalls=0;
        gc::originalHealth=&MeasuredWriter;
        Require(gc::RunContact(*owners,*stream,scope,mem::Seat(0),mem::game,Address(attack.data),body,now,&Strike,
            false,{},nullptr,true)==73,"measured unarmed request returns normally");
        gc::originalHealth=&Debit;
        const auto local=FullHealth(pool);
        const bool refused=path==Stock::Refused;
        Require(measuredCalls==unsigned(path!=Stock::Setter)+unsigned(path==Stock::Child)&&local==expected,
            "read back the actual local debit or setter");
        Require(gc::nativeHitRing[(gc::nativeHitCount-1)%gc::nativeHitRing.size()].after==local,"journal retains guest HP");
        if(refused){Require(!stream->queued,"refused measured debit sends nothing");continue;}
        if(path==Stock::Child){
            const auto key=ej::Hmac(secret,join_flow::Text("Standalone-r23-guest-enemy-hit"));
            unsigned n{};
            stream->Flush(now,[&](h::Bytes wire){
                h::Event event{};unsigned age{};h::Kind kind{};
                Require(h::Decode(key,wire,kind,event,age)&&kind==h::Kind::Request&&event.amount==2&&
                    event.health==h::HealthChange{8,6},"child damage excluded from the parent loss");
                ++n;
            });
            Require(n==2,"two independent debits counted once each");continue;
        }
        const auto received=Request(*stream,now);
        Require(received.cause==h::Cause::MeasuredMelee&&received.target.hostId==row.peerId&&
            received.target.guestId==row.key.id&&received.amount==initial-expected&&
            received.health==h::HealthChange{initial,expected},"one exact measured request, including fractional HP");
        gc::activeGuest=false;gc::activeHost=true;
        if(!freeSample){c.s.Performer(1);c.Play(0,1);}
        StartHealth(pool,initial);gc::hostResolver={};
        World world{body,pool,c.pair.defender};h::Progress progress{};
        Require(gc::paired_hit::Registered(body,true)==(freeSample?Owner::Free:Owner::Guest)&&
            gc::ResolveGuestMelee(received,progress,world)==h::Result::Applied&&progress.issued&&
            world.ordinary==1&&!world.protectedWrites&&lastDebit==received.amount&&FullHealth(pool)==received.health.after,
            "empty carry, one floating-point host write and matching readback");
        c.s.Performer(0);c.Play(0,0);gc::activeHost=false;gc::activeGuest=true;
        if(!expected)ConfirmDeath(received,body,pool,local);
    }
    if(!switched)TwoStrikes(c,row,pool,scope,freeSample);
    native_join::shared.actorAllowed=allowed;en::channel.LinkState(originalLink);
}
namespace ph=gc::paired_hit;
// Simulate the stock update separately from the script poll. Both copies
// use their own health storage and the same two whole-HP predicates.
struct ReleaseRoster : Roster {
    unsigned debits{},lethals{};
    Owner credit{};
    Id serial{};
    Owner RegisteredPartner(Id,Id& actor)const{
        actor=body;return ph::Registered(body,true);
    }
    void SettleMelee(unsigned,Id id,ej::EnemyReading& sample,Id actor,Owner){
        ph::Settle(id,actor,sample.alive,sample.health,[&](const ph::Withheld& hit,bool lethal){
            ++debits;lethals+=unsigned(lethal);credit=hit.hit.cause;serial=hit.serial;
        });
    }
};
inline std::uint8_t __fastcall NativeStrike(void* event,void* target){
    Id pool{};float amount{};
    Require(mem::Read(Id(target)+0x610,pool)&&mem::Read(Id(event)+0x40,amount),"native strike fields");
    gc::HealthHook(reinterpret_cast<void*>(pool),amount,0,0,0,0);
    return 73;
}
inline void ReleaseCases(){
    namespace en=standalone::enemies;
    const auto previous=en::CurrentLink();
    const bool allowed=native_join::shared.actorAllowed.exchange(true);
    // The shared book keeps its last poll across rooms. Give all
    // guest polls increasing ticks within the signed freshness window.
    unsigned run=200;
    Id clientTick=GetTickCount64()-500;
    for(bool terminal:{false,true})for(bool timeout:{false,true}){
        impact_release_tests::Contact c(false,1);
        const auto body=c.pair.defenderBody,id=c.pair.defender.id;
        const auto spawn=c.row.key.spawner;
        const h::Scope scope{101,202,++run,1};
        const auto secret=r41_wound_tests::PairKey();
        const ej::Signer signer(secret);
        auto host=std::make_unique<ej::EnemyBook>();
        auto& guest=en::book;
        ReleaseRoster server;Roster client;
        server.body=client.body=body;
        alignas(16) std::array<std::byte,0x58> local{},remote{};
        const auto gp=Address(local),hp=Address(remote);
        for(auto pool:{hp,gp}){Put(pool,mem::game+gc::HealthVtable);Put(pool+0x4c,100);StartHealth(pool,10);}
        const auto seat=[&](bool hosting){
            gc::activeHost=hosting;gc::activeGuest=!hosting;Put(body+0x610,hosting?hp:gp);
            c.s.Performer(hosting?0:1);c.Play(0,hosting?0:1);
        };
        const auto now=GetTickCount64();
        server.now=now-500;client.now=clientTick;client.deathPool=gp;
        for(auto* b:{host.get(),&guest}){
            b->Configure(b==&guest?ej::Role::Join:ej::Role::Host,true,ej::EnemyFollow::Off);
            b->HostAuthority(true);b->Link(scope.run,true);b->EnterStandaloneEncounter();
            b->Spawned(spawn,88,id,server.now);
        }
        const auto poll=[&](ej::EnemyBook& book,auto& game,Id pool,bool killed){
            game.now+=ej::EnemyPollMs+1;
            game.reading.health=FullHealth(pool);game.reading.alive=!killed;game.reading.killed=killed;
            book.AfterStandaloneFrame(game,ej::VmCallSite,1);
        };
        const auto send=[&](ej::EnemyBook& from,ej::EnemyBook& to,bool hosting,Id at){
            ej::EnemyPage page{},decoded{};
            Require(from.Build(hosting?server.now:client.now,true,hosting?101:202,hosting?202:101,page,nullptr,true),"build release page");
            const auto bytes=signer.SignEnemies(page);
            Require(signer.Authentic(bytes)&&ej::DecodeEnemies(std::span(bytes).first(ej::EnemyPayloadBytes),decoded)&&
                page==decoded&&decoded.count==1&&decoded.entries[0].id==id,"authenticate same life");
            to.Receive(decoded,at);return decoded.entries[0];
        };
        seat(true);poll(*host,server,hp,false);
        Require(send(*host,guest,true,now-500).partner==Owner::Host,"initial host pair");
        seat(false);poll(guest,client,gp,false);
        send(guest,*host,false,server.now);
        const auto row=guest.TrialAt(0);
        Require(row.alive&&row.paired&&guest.HostPartner(id,now)==Owner::Host,"bound guest sees host pair");
        en::channel.LinkState({101,202,scope.run,1,now,true,false,true});
        nr_enemy::Packet offer{nr_enemy::Kind::Offer,true,101,202,1,scope.run,1};
        offer.capabilities=nr_enemy::CapAuthority;
        Require(en::channel.Receive(offer,now),"guest link for single strike");
        auto copies=std::make_unique<gc::ProtectedCopies>();copies->Select(scope);copies->Remember(scope,row,c.pair.defender);
        auto stream=std::make_unique<h::Channel>();stream->Pair(secret);stream->Link(scope,false,now);
        gc::WeaponAttack attack{};
        attack.Put(0,mem::game+gc::HitEvent2);attack.Put(8,mem::Seat(0));attack.Put(0x18,1u);attack.Put(0x40,terminal?50000.f:9.5f);
        Require(gc::RunContact(*copies,*stream,scope,mem::Seat(0),mem::game,Address(attack.data),body,now,&NativeStrike,
            false,{},nullptr,true)==73,"guest strike returned");
        auto receiver=std::make_unique<h::Channel>();receiver->Pair(secret);receiver->Link(scope,true,now);
        const auto request=Request(*stream,now,receiver.get());
        const float remainder=terminal?0.f:.5f;
        Require(request.cause==(terminal?h::Cause::HealthOnly:h::Cause::MeasuredMelee)&&
            FullHealth(gp)==remainder&&stream->queued==1,"one exact signed request");
        const auto held=[&](Id at){
            const auto& pins=standalone::retail::paired_death::Checks;
            const bool wait=ph::DeferDeath(body,pins[0].rva+12,at);
            Require(wait==ph::DeferDeath(body,pins[1].rva+12,at),"both stock checks agree");
            return wait;
        };
        Require(held(now),"guest holds the initial whole-health death");
        seat(true);poll(*host,server,hp,false);
        ph::Room(scope);
        Require(host->TrialAt(0).paired,"host has the same guest");
        World world{body,hp,c.pair.defender};
        receiver->Drain(now,[&](const h::Event& event,h::Progress& progress){
            const auto result=gc::ResolveGuestMelee(event,progress,world);
            Require(event==request&&result==h::Result::Applied&&progress.pairedDebit&&FullHealth(hp)==1,
                "host acknowledges only nine points now");
            return result;
        });
        poll(*host,server,hp,false);
        receiver->Flush(now+1,[&](h::Bytes receipt){Require(stream->Receive(receipt,now+1),"guest accepts host receipt");});
        Require(receiver->applied==1&&stream->acknowledged==1,"signed acknowledgement arrives before timeout");
        stream->Flush(now+200,[&](h::Bytes){Require(false,"no retry after acknowledgement");});
        const auto living=send(*host,guest,true,now+100);
        Require(living.partner==Owner::Host&&living.health==1&&!server.debits,"signed one-HP host page while fighting");
        seat(false);Require(held(now+100),"one HP while still paired is not release");
        if(!timeout)c.s.NpcAction({});
        const auto lost=now+(timeout?1601:101);
        Require(held(lost)&&held(lost+1499),"local release or expired evidence waits for host");
        seat(true);
        c.s.NpcAction({});
        poll(*host,server,hp,false);
        Require(server.debits==1&&server.lethals==1&&server.credit==Owner::Guest&&server.serial==request.serial&&
            FullHealth(hp)==remainder&&host->TrialAt(0).health==remainder,"release spends the withheld balance once with guest credit");
        const auto dead=Health(hp)==0;
        poll(*host,server,hp,dead);
        Require(dead&&host->TrialAt(0).killed&&server.debits==1,"host stock update killed the original life");
        seat(false);c.s.NpcAction({});
        if(timeout){
            Require(!held(lost+1500),"missing verdict permits stock at 1500 ms");
            poll(guest,client,gp,Health(gp)==0);
        }
        const auto verdict=send(*host,guest,true,lost+(timeout?1510:1499));
        Require(verdict.flags==ej::EnemyDead&&!held(lost+1510),"signed death withdraws hold");
        if(!timeout)poll(guest,client,gp,Health(gp)==0);
        Require(guest.TrialAt(0).killed&&guest.TrialAt(0).peerKilled&&!guest.HasLivingEnemies()&&!host->HasLivingEnemies(),
            "neither roster retains a playable enemy after one strike");
        clientTick=client.now;
        guest.Link(0,false);
        // Replay this same hit on a fresh host roster. Keep the guest clock
        // independent of the simulated five-second network interruption.
        {
            const bool separate=timeout;
            seat(true);StartHealth(hp,10);
            host=std::make_unique<ej::EnemyBook>();server={};server.body=body;server.now=now;
            host->Configure(ej::Role::Host,true,ej::EnemyFollow::Off);host->HostAuthority(true);
            host->Link(scope.run,true);host->EnterStandaloneEncounter();host->Spawned(spawn,88,id,now);
            poll(*host,server,hp,false);
            stream=std::make_unique<h::Channel>();stream->Pair(secret);stream->Link(scope,false,now);
            receiver=std::make_unique<h::Channel>();receiver->Pair(secret);receiver->Link(scope,true,now);
            if(terminal)Require(stream->QueueHealthOnly(scope,request.target,request.amount,now,now),"queue health-only replay");
            else Require(stream->QueueMeasured(scope,request.target,request.cause,request.health,now)!=0,"queue fractional replay");
            const auto replay=Request(*stream,now,receiver.get());
            receiver->Drain(now,[&](const h::Event& event,h::Progress& progress){
                Require(event==replay&&replay.amount==request.amount,"same outside hit on the host");
                return gc::ResolveGuestMelee(event,progress,world);
            });
            receiver->Flush(now+1,[&](h::Bytes receipt){stream->Receive(receipt,now+1);});
            Require(receiver->applied==1&&stream->acknowledged==1&&FullHealth(hp)==1,"applied before the Hello gap");
            stream->Flush(now+200,[&](h::Bytes){Require(false,"replay must not retry");});
            ej::Session session(ej::Role::Host,101);
            ej::Message hello{};hello.type=ej::Type::Hello;hello.role=ej::Role::Join;hello.sender=202;hello.receiver=101;
            const auto receive=[&](Id at){
                session.Receive(hello,at,nullptr,[]{return ej::BoardState{};},[](auto){});
            };
            receive(now);
            nr_enemy::Link link{101,202,scope.run,1,now,true,true,true};
            const auto version=en::scopeVersion.load();
            const auto follow=[&](Id at){
                auto next=link;next.connected=session.PeerPresent(at);next.at=at;
                if(en::ScopeChanged(link,next))++en::scopeVersion;
                link=next;host->Link(scope.run,link.connected);en::channel.LinkState(link);
                if(link.connected)ph::Room(gc::Scope(link));
            };
            const auto lostAt=now+ej::PeerLostMs;
            follow(lostAt);
            Require(!link.connected&&session.PeerBoot()==202,"Hello expired with the same peer");
            c.s.NpcAction({});
            if(separate){
                poll(*host,server,hp,false);
                Require(!server.debits&&FullHealth(hp)==1,"disconnected frame keeps the pending debit");
            }
            const auto back=lostAt+(separate?250:0);
            receive(back);follow(back);
            Require(link.connected&&version+2==en::scopeVersion&&host->TrialAt(0).alive,"same life after two link changes");
            server.now=back;poll(*host,server,hp,false);
            Require(server.debits==1&&server.lethals==1&&server.serial==replay.serial&&server.credit==Owner::Guest&&
                    FullHealth(hp)==remainder,"one guest release after reconnect");
            poll(*host,server,hp,Health(hp)==0);
            Require(host->TrialAt(0).killed&&server.debits==1,"host retires the acknowledged life after the gap");
        }
    }
    en::channel.LinkState(previous);native_join::shared.actorAllowed=allowed;
}
inline Id GuestCases(impact_release_tests::Contact& c,Id pool,gc::PhysicalBlow& hit){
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
    Id received{};
    const auto publish=[&](Owner owner,bool capable,Id at=0,unsigned age=0){
        received=at?at:GetTickCount64();
        poller.partner=owner;poller.now+=ej::EnemyPollMs+1;
        host->AfterStandaloneFrame(poller,ej::VmCallSite,1);
        ej::EnemyPage page{},decoded{};
        Require(host->Build(poller.now,true,101,202,page,nullptr,capable),"build host page");
        page.entries[0].sampleAgeMs=age;
        auto bytes=signer.SignEnemies(page);
        Require(signer.Authentic(bytes)&&ej::DecodeEnemies(std::span(bytes).first(ej::EnemyPayloadBytes),decoded)&&
            decoded==page&&decoded.entries[0].partner==(capable?owner:Owner::Unknown),"signed host partner round trip");
        bytes[66]^=16;Require(!signer.Authentic(bytes),"partner tampering fails authentication");
        guest.Receive(decoded,received);
        return decoded;
    };
    publish(Owner::Host,false);
    const auto first=publish(Owner::Host,true);
    poller.now=GetTickCount64()+1350;
    guest.AfterStandaloneFrame(poller,ej::VmCallSite,1);
    const auto row=guest.TrialAt(0);
    Require(row.alive&&row.paired&&row.peerAlive&&guest.HostPartner(id,GetTickCount64())==Owner::Host,"host row bound");
    const auto setter=[&](int expected){
        auto* prior=gc::physicalBlow.Set(&hit);
        Put(pool+0x40,10);gc::SetHookImplementation(reinterpret_cast<void*>(pool),0);gc::physicalBlow.Set(prior);
        Require(Health(pool)==expected,"guest setter always uses its original target");
    };
    Require(gc::paired_hit::Registered(hit.incomingTarget,false)==Owner::Guest,"guest physical pair conflicts with host");
    setter(0);
    const auto body=hit.incomingTarget;
    const auto strike=[&]{
        StartHealth(pool,10);
        auto* prior=gc::physicalBlow.Set(&hit);
        gc::SetHook(reinterpret_cast<void*>(pool),0);
        gc::physicalBlow.Set(prior);
        Require(!FullHealth(pool),"the stock setter wrote zero before death was checked");
    };
    const auto check=[&](bool expected){
        for(const auto& pin:standalone::retail::paired_death::Checks)
            Require(gc::paired_hit::DeferDeath(body,pin.rva+12)==expected,"only paired melee delays the stock death branch");
        Require(!gc::paired_hit::DeferDeath(body,0)&&!FullHealth(pool),"other death reads and HP stay untouched");
    };
    const auto call=standalone::retail::paired_death::Checks[0].rva+12;
    const auto wait=[&](Id at){return gc::paired_hit::DeferDeath(body,call,at);};
    const auto reaction=[&](unsigned attacker,bool blocked){
        const std::array<Id,2> controller{0,body};
        Put(hit.incomingEvent+8,mem::Seat(attacker));
        auto* prior=gc::physicalBlow.Set(&hit);
        StartHealth(pool,10);
        gc::HealthHook(reinterpret_cast<void*>(pool),4,0,0,0,0);
        Require(FullHealth(pool)==6&&gate::Reaction(Address(controller),hit.incomingEvent)==blocked,
            "fresh signed and local owners distinguish a guest reaction at six HP");
        gc::physicalBlow.Set(prior);Put(hit.incomingEvent+8,mem::Seat(0));
    };
    strike();check(false);reaction(0,false);reaction(1,false);
    for(auto page:{Owner::Guest,Owner::Unknown,Owner::Free}){
        publish(page,true);reaction(0,false);reaction(1,page==Owner::Guest);
    }
    publish(Owner::Guest,true);strike();check(true);
    publish(Owner::Unknown,true);check(true);
    publish(Owner::Free,true);check(false);
    strike();check(false);
    publish(Owner::Guest,true);strike();check(true);
    publish(Owner::Unknown,true);publish(Owner::Guest,true);
    Require(wait(received)&&!wait(received+1500),"returning owner cannot restart the lost pair");
    strike();check(true);guest.Link(scope.run,false);guest.Link(scope.run,true);publish(Owner::Guest,true);check(false);
    publish(Owner::Guest,true,0,400);strike();
    Require(wait(received+1100)&&wait(received+1101)&&!wait(received+2601),"host sample age counts toward freshness");
    publish(Owner::Guest,true);
    strike();check(true);c.s.NpcAction({});check(true);c.Play(0,0);
    Require(!wait(GetTickCount64()+1500),"local release starts one irreversible grace period");
    // Keep following the same run without refreshing this enemy.
    publish(Owner::Guest,true);strike();
    const auto start=received;
    Require(wait(start)&&wait(start+1500),"local pair bridges only the normal signed sample window");
    guest.Link(scope.run,true);
    Require(wait(start+1501)&&wait(start+3000)&&!wait(start+3001)&&guest.HostPartner(id,start+1501)==Owner::Unknown,"Hellos do not extend an old sample");
    publish(Owner::Guest,true);strike();
    const auto firstWait=received;
    Require(wait(firstWait),"first local deferral");
    for(Id elapsed:{1000u,2000u,2999u,3000u,4200u,5500u}){
        publish(Owner::Guest,true,firstWait+elapsed);
        Require(wait(firstWait+elapsed),"fresh samples hold without a three second cap");
    }
    Require(!wait(firstWait+8501),"even a late first stale check respects expiry");
    publish(Owner::Guest,true);strike();check(true);
    const auto held=received;
    std::atomic<unsigned> ready{},passes{};
    std::array<std::thread,4> readers;
    for(auto& thread:readers)thread=std::thread([&]{
        ++ready;while(ready<readers.size())std::this_thread::yield();
        for(unsigned i=0;i<64;++i)if(wait(held+1))++passes;
    });
    for(auto& thread:readers)thread.join();
    Require(passes==256,"overlapping callbacks retain the same live hold");
    const bool oldGate=gate::enabled.exchange(false);
    const bool oldStage=standalone::finisher_presentation::stageFirst.exchange(false);
    const bool oldDeath=standalone::finisher_presentation::ownsDeath.exchange(false);
    check(false);reaction(1,false);strike();check(false);
    Require(gc::paired_hit::DeathResult(true,body,call)&&!gc::paired_hit::DeathResult(false,body,call),
        "disabled checks preserve both stock answers");
    gate::enabled=oldGate;standalone::finisher_presentation::stageFirst=oldStage;
    standalone::finisher_presentation::ownsDeath=oldDeath;
    publish(Owner::Guest,true);
    StartHealth(pool,10);
    auto* previousBlow=gc::physicalBlow.Set(&hit);
    gc::HealthHook(reinterpret_cast<void*>(pool),9.5f,0,0,0,0);
    gc::physicalBlow.Set(previousBlow);
    Require(FullHealth(pool)==.5f&&gc::paired_hit::DeferDeath(body,standalone::retail::paired_death::Checks[1].rva+12),
        "a stock whole-HP death test can fire while half a point remains");
    strike();
    const auto enabled=standalone::finisher_presentation::ownsDeath.exchange(false);
    check(true);standalone::finisher_presentation::ownsDeath=enabled;
    gc::activeGuest=false;check(false);gc::activeGuest=true;
    const auto event=hit.incomingEvent;
    Put(event+0x18,0u);strike();check(false);
    Put(event+0x18,1u);Put(event+0x20,standalone::player_shots::PipeBombItem);strike();check(false);
    Put(event+0x20,h::SwitchbladeWeapon);strike();check(true);
    const auto local=gc::Identify(mem::Player(0));const auto move=gc::Sid("fist-kick-face-kill-sync");
    auto owners=std::make_unique<gc::ProtectedCopies>();owners->Select(scope);owners->Remember(scope,row,c.pair.defender);
    auto stream=std::make_unique<h::Channel>();stream->Pair(r41_wound_tests::PairKey());stream->Link(scope,false,3000);
    const auto detached=[&](Id now){
        Id victim{};Require(gc::CaptureFinisher(*owners,*stream,scope,local.handle,mem::game,pool,15000,gc::FinisherReturn,
            gc::FinisherMode,now,0,true,&victim),"finishing write handled");return victim;
    };
    Put(pool+0x40,10);
    // The earlier action is too old to identify this callback. Sample its
    // release through the same action reader used between script ticks.
    Require(gc::ObserveAction(*owners,scope,local.handle,row,move,local.id,id,2700),"prior action sampled");
    const auto pending=gc::lateFinishHeld.load();
    Require(!detached(3000)&&!stream->queued&&gc::lateFinishHeld==pending+1,"unidentified write held");
    c.s.NpcAction({});setter(0);
    Require(!gc::ObserveAction(*owners,scope,local.handle,{},0,0,0,3040),"sampled release clears the pending write");
    const auto freePage=publish(Owner::Free,true);guest.Receive(first,GetTickCount64());
    Put(pool+0x40,10);
    Require(gc::ObserveAction(*owners,scope,local.handle,row,move,local.id,id,3080),"attacker becomes known after release");
    bool debit{};
    Require(!owners->ResolveFinish(scope,owners->CurrentFight(scope,local.handle,3080),mem::game,3080,*stream,&debit)&&
        !debit&&!stream->queued,"the 3000 write cannot cross the 3040 release to 3080");
    Require(guest.HostPartner(id,GetTickCount64())==Owner::Free,"newest free page permits ordinary requests");
    StartHealth(pool,0);check(false);strike();check(false);
    c.Play(0,0);strike();check(false);
    publish(Owner::Guest,true);guest.Receive(freePage,GetTickCount64());setter(0);
    std::atomic<bool> locked{},release{};
    std::thread worker([&]{guest.VisitAnimationRoster([&](const auto&,bool){
        locked=true;while(!release)std::this_thread::yield();
    });});
    while(!locked)std::this_thread::yield();
    const auto remembered=guest.HostPartner(id,GetTickCount64());
    strike();
    const bool busyHold=gc::paired_hit::DeferDeath(body,standalone::retail::paired_death::Checks[0].rva+12);
    release=true;worker.join();
    Require(remembered==Owner::Guest&&Health(pool)==0&&busyHold,"busy roster preserves the bound death decision at zero");
    publish(Owner::Unknown,true);setter(0);
    c.Play(0,0);Put(pool+0x40,10);
    Require(detached(3090)==id&&stream->queued==1,"verified finisher survives an older host partner page");
    owners->ForgetFight();
    Require(gc::ObserveAction(*owners,scope,local.handle,row,move,local.id,id,3095),"new verified attack");
    publish(Owner::Free,true);
    h::Event wound{scope,9304,{spawn,row.key.occurrence,id,row.peerId},9.5f,h::Cause::MeasuredMelee};
    wound.health={10,.5f};wound.hostContact={r41_wound_tests::hammer,10};
    WoundWorld world{row,hit.incomingTarget};gc::GuestWoundTarget target{world,mem::game,&Debit};
    publish(Owner::Guest,true);
    h::Progress progress{};
    Require(standalone::host_wounds::Settle(wound,progress,target)==h::Result::Applied&&
        progress.issued&&progress.wound.after==.5f&&lastDebit==9.5f&&replayId==id&&FullHealth(pool)==.5f,
        "guest follows the exact host correction");
    StartHealth(pool,10);
    Require(detached(3100)==id&&stream->queued==2,"guest partner can send its own finisher");
    setter(0);
    HealthReports(c,row,pool,scope);
    publish(Owner::Free,true);c.s.NpcAction({});
    HealthReports(c,row,pool,scope,true);
    for(auto previousOwner:{Owner::Free,Owner::Host}){
        c.s.NpcAction({});publish(previousOwner,true);
        Require(guest.HostPartner(id,GetTickCount64())==previousOwner,"prior signed partner page");
        c.Play(0,0);HealthReports(c,row,pool,scope,false,true);
    }
    publish(Owner::Host,true);
    Require(guest.HostPartner(id,GetTickCount64()+5000)==Owner::Unknown,"old partner expires");
    const bool previous=standalone::enemies::worldActive.exchange(false);
    guest.Link(scope.run,false);setter(0);c.s.NpcAction({});setter(0);
    standalone::enemies::worldActive=previous;guest.Link(scope.run,true);
    for(auto page:{Owner::Free,Owner::Host,Owner::Guest})for(bool stomp:{false,true}){
        c.s.NpcAction({});publish(page,true);c.Play(0,0);
        Require(guest.HostPartner(id,GetTickCount64())==page&&gc::paired_hit::Registered(hit.incomingTarget,false)==Owner::Guest,
            "signed page precedes the uninterrupted guest attack");
        owners->ForgetFight();StartHealth(pool,10);
        stream=std::make_unique<h::Channel>();stream->Pair(r41_wound_tests::PairKey());stream->Link(scope,false,4000);
        gc::EffectiveContact direct;
        if(stomp)direct.Begin(*owners,*stream,scope,local,local.handle,owners->FindCopy(scope,c.pair.defender),
            mem::game,hit.incomingTarget,4000,false);
        auto* priorContact=gc::effectiveContact.Set(stomp?&direct:nullptr);
        const auto immediate=detached(4000);
        gc::effectiveContact.Set(priorContact);
        Require(!immediate&&!stream->queued&&direct.attempted==stomp,"guest callback waits for identification");
        const auto action=stomp?gc::Sid("fist-inf-right-hammer-fist-stomp-sync"):move;
        const Id identified=stomp?4038:4080;
        Require(gc::ObserveAction(*owners,scope,local.handle,row,action,local.id,id,identified),"same guest attack identified");
        const auto fight=owners->CurrentFight(scope,local.handle,identified);
        bool nativeDebit{};
        Require(owners->ResolveFinish(scope,fight,mem::game,identified,*stream,&nativeDebit)&&nativeDebit,
            "r599 requests one delayed native debit");
        {
            const gc::paired_hit::GuestStrike observe(reinterpret_cast<void*>(pool),fight.victim);
            const standalone::enemies::HealthScope replay(fight.victim.id);
            gc::originalHealth(reinterpret_cast<void*>(pool),FullHealth(pool),0,0,1,0);
        }
        Require(!FullHealth(pool)&&lastDebit==10&&replayId==id&&stream->queued==1,"original delayed debit spends ten");
        check(page==Owner::Guest);
        Require(!owners->ResolveFinish(scope,fight,mem::game,4090,*stream,&nativeDebit)&&!nativeDebit&&
            !FullHealth(pool)&&stream->queued==1,"no second delayed debit");
        const auto request=Request(*stream,4090);
        Require(request.cause==h::Cause::Finisher&&request.move==action&&request.target==owners->FindCopy(scope,c.pair.defender).Target(),
            "forward one verified terminal request regardless of the earlier page");
        gc::activeGuest=false;gc::activeHost=true;
        for(unsigned seat:{0u,1u}){
            c.s.Performer(seat);c.Play(0,seat);StartHealth(pool,10);
            World hostWorld{hit.incomingTarget,pool,c.pair.defender};h::Progress result{};
            Require(gc::ResolveGuestMelee(request,result,hostWorld)==h::Result::Applied,"resolve delayed finisher");
            if(seat)Require(hostWorld.ordinary==1&&!result.pairedDebit&&FullHealth(pool)==0,"guest partner can finish");
            else Require(result.pairedDebit&&hostWorld.protectedWrites==1&&!hostWorld.ordinary&&!hostWorld.credits&&
                !hostWorld.admissions&&FullHealth(pool)==1,"host partner prevents outside finish");
        }
        gc::activeGuest=true;gc::activeHost=false;c.s.Performer(0);c.Play(0,0);StartHealth(pool,1);
    }
    strike();check(true);
    poller.body=hit.incomingTarget;poller.deathPool=pool;
    poller.reading.alive=false;poller.reading.killed=true;
    const auto death=publish(Owner::Unknown,true);
    Require(death.entries[0].flags==ej::EnemyDead&&guest.TrialAt(0).peerKilled,"signed death reached guest roster");
    check(false);
    poller.reading.alive=true;poller.reading.killed=false;
    guest.AfterStandaloneFrame(poller,ej::VmCallSite,1);
    Require(poller.deaths==1&&Health(pool)==0,"only verified host death finishes the same guest copy");
    guest.Link(0,false);
    return poller.now;
}
inline unsigned replacements{};
inline void __fastcall ReplaceDuringRelease(void* component,float,std::uint8_t,std::uint8_t,std::uint8_t,std::uint8_t){
    ++replacements;
    gc::SetHookImplementation(component,1);
    Debit(component,.5f,0,0,1,0);
}
inline void __fastcall RefuseRelease(void*,float,std::uint8_t,std::uint8_t,std::uint8_t,std::uint8_t){
    ++replacements;
}
template<class StrikeHit,class Pair,class Settle>
inline Id Interruptions(impact_release_tests::Contact& c,Id pool,Id lastPoll,StrikeHit strike,Pair pair,Settle settle){
    namespace en=standalone::enemies;
    namespace points=standalone::scoreboard;
    const auto body=c.pair.defenderBody,id=c.pair.defender.id;
    const auto previous=en::CurrentLink();
    const auto generation=c.pair.defender.handle.generation;
    for(bool changeLife:{false,true}){
        pair(1);StartHealth(pool,10);strike(20);
        ++en::scopeVersion;c.s.NpcAction({});++en::scopeVersion;
        if(changeLife)Put(body+0x94,generation+1);else Put(body+0x610,pool+8);
        Require(!settle()&&FullHealth(pool)==1,"changed life or health storage cannot inherit the debit");
        Put(body+0x94,generation);Put(body+0x610,pool);
        Require(!settle(),"discarded record cannot return");
    }
    for(unsigned change:{0u,1u,2u,3u}){
        pair(1);StartHealth(pool,10);strike(20);c.s.NpcAction({});
        const auto writes=sets;
        float sample=1;
        const auto unexpected=[](const auto&,bool){Require(false,"stale release awarded credit");};
        Require(!ph::Settle(id,body,true,sample,unexpected,[&]{
            if(change==0)pair(1);
            if(change==1)StartHealth(pool,3);
            if(change==2)Put(body+0x610,pool+8);
            return change!=3;
        })&&sets==writes,"pair, HP, component and death rechecked after the poll");
        Put(body+0x610,pool);c.s.NpcAction({});
        Require(!settle(),"a superseded claim never retries");
    }
    for(auto writer:{&ReplaceDuringRelease,&RefuseRelease}){
        pair(1);StartHealth(pool,10);strike(9.5f);c.s.NpcAction({});
        replacements=0;gc::originalHealth=writer;
        Require(!settle()&&!settle()&&replacements==1,"replacement or refused stock call earns no credit and no blind retry");
        gc::originalHealth=&Debit;
    }
    const auto spawn=c.row.key.spawner;
    Roster game;game.body=body;game.now=lastPoll;
    auto& book=en::book;
    for(unsigned first:{0u,1u}){
        const nr_enemy::Link link{101,202,500+first,1,GetTickCount64(),true,true,true};
        en::channel.LinkState(link);
        const auto room=points::From(link);
        points::ledger.Begin(room,points::Seat::Host,0,0);
        book.Configure(ej::Role::Host,true,ej::EnemyFollow::Off);book.HostAuthority(true);
        book.Link(link.run,true);book.EnterStandaloneEncounter();book.Spawned(spawn,88,id,game.now);
        game.now+=ej::EnemyPollMs+1;book.AfterStandaloneFrame(game,ej::VmCallSite,1);
        const auto row=book.TrialAt(0);
        Require(row.key&&row.alive&&!row.friendly,"live hostile for credit");
        const auto guest=[&]{
            h::Event e{{101,202,link.run,1},9500+first,{spawn,0,id,id},10,h::Cause::MeasuredMelee};
            e.health={10,0};World world{body,pool,c.pair.defender};h::Progress progress{};
            return gc::ResolveGuestMelee(e,progress,world);
        };
        pair(1-first);StartHealth(pool,10);
        if(first)Require(guest()==h::Result::Applied,"guest hit first");else strike(20);
        Require(FullHealth(pool)==1,"first fight protected");
        const auto writes=sets;
        pair(first);
        if(first)strike(20);else Require(guest()==h::Result::Refused,"new guest hit cannot steal a host kill");
        pair(1-first);
        Require(sets==writes+1&&!FullHealth(pool)&&!settle(),"one lethal stock debit before the return swap");
        const points::Life life{spawn,id,row.key.occurrence};
        points::ledger.Enemy(room,life,{},true);points::ledger.Enemy(room,life,{},true);
        const auto board=points::ledger.View().board;
        Require(board.kills[first]==1&&!board.kills[1-first],"first attacker receives one point across both switches");
        book.Link(0,false);
    }
    en::channel.LinkState(previous);points::ledger.Forget();
    return game.now;
}
inline void Run(){
    const bool priorHost=gc::activeHost,priorGuest=gc::activeGuest,practice=native_join::practiceProfile.exchange(false);
    const auto debit=std::exchange(gc::originalHealth,&Debit);
    const auto setter=std::exchange(gc::originalSet,&Set);
    const auto predict=std::exchange(gc::originalPredict,&Predict);
    stock=Stock::Debit;ReleaseCases();
    Id guestPollAt{};
    for(bool host:{false,true})for(unsigned partner:{0u,1u}){
        impact_release_tests::Contact c(host,partner);c.Play(0,partner);
        gc::activeHost=host;gc::activeGuest=!host;
        const auto body=c.pair.defenderBody;
        stock=Stock::Debit;
        const bool protectedLocal=host&&partner!=0;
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
        if(host&&partner){
            strike(20);Require(Health(pool)==1,"repeated hit cannot spend the last HP");
            float sample=1;unsigned settled{};
            const auto credit=[&](const ph::Withheld& saved,bool lethal){
                ++settled;Require(saved.hit.cause==Owner::Host&&lethal,"local lethal keeps host credit");
            };
            const auto settle=[&](bool alive=true){
                return ph::Settle(c.pair.defender.id,body,alive,sample,credit);
            };
            const auto pair=[&](unsigned who){
                c.s.Performer(who);c.Play(0,who);attack.Put(8,mem::Seat(1-who));
            };
            Require(!settle(),"a stale release sample cannot settle a live pair");
            c.s.NpcAction({});
            Require(settle()&&lastDebit==35&&settled==1&&!FullHealth(pool)&&!settle(),"both local hits settle once on release");
            pair(1);StartHealth(pool,10);strike(9.5f);StartHealth(pool,4);
            Require(!settle()&&FullHealth(pool)==4,"a heal invalidates the balance even before release");
            StartHealth(pool,1);c.s.NpcAction({});
            Require(!settle(),"returning to the old value cannot recover discarded damage");
            for(auto path:{Stock::SetAfter,Stock::NestedSet,Stock::Capped}){
                pair(1);StartHealth(pool,10);stock=path;
                gc::originalHealth=&MeasuredWriter;measuredCalls=0;
                attack.Put(0x40,path==Stock::Capped?20.f:9.5f);
                if(path==Stock::NestedSet){
                    strike(9.5f);
                    Require(Nested(nullptr,reinterpret_cast<void*>(body))==74,"nested replacement returned");
                }else Require(Strike(reinterpret_cast<void*>(event),reinterpret_cast<void*>(body))==73,"physical hit returned");
                gc::originalHealth=&Debit;c.s.NpcAction({});
                Require(measuredCalls==1&&FullHealth(pool)==1&&!settle()&&FullHealth(pool)==1,"replacement and capped writers win");
            }
            stock=Stock::Debit;attack.Put(0x40,h::SwitchbladeFinishAmount);
            pair(1);StartHealth(pool,10);strike(20);
            Require(!settle(false)&&!settle()&&FullHealth(pool)==1,"dead actor drops credit");
            StartHealth(pool,10);strike(4);Require(!settle()&&FullHealth(pool)==6,"no floor loss leaves no debt");
            guestPollAt=Interruptions(c,pool,guestPollAt,strike,pair,settle);
            pair(1);
            const bool gateBefore=gate::enabled.exchange(false);
            const bool stageBefore=standalone::finisher_presentation::stageFirst.exchange(false);
            const bool ownsBefore=standalone::finisher_presentation::ownsDeath.exchange(false);
            StartHealth(pool,10);strike(4);
            Require(!reaction()&&FullHealth(pool)==6,"disabled host lets stock react and debit four");
            strike(20);Require(!FullHealth(pool),"disabled host allows lethal damage");
            gate::enabled=gateBefore;standalone::finisher_presentation::stageFirst=stageBefore;
            standalone::finisher_presentation::ownsDeath=ownsBefore;
            Put(pool+0x40,10);gc::SetHookImplementation(reinterpret_cast<void*>(pool),0);
            Require(Health(pool)==1,"absolute finishing setter stops at one");
            const auto writes=sets;
            Put(pool+0x40,0);Put(pool+0x44,.5f);gc::SetHookImplementation(reinterpret_cast<void*>(pool),0);
            Id storageId{};float remaining{};
            Require(sets==writes&&gc::ReadHealth(mem::game,c.pair.defender,body,pool,storageId,remaining)&&
                remaining==.5f,"sub-one survivor neither healed nor killed");
            Put(pool+0x40,10);Put(pool+0x44,1.f);gc::SetHookImplementation(reinterpret_cast<void*>(pool),0);
            Require(sets==writes&&Health(pool)==10,"failed full health read cannot pass a zero");
            Put(pool+0x44,0.f);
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
            namespace audio=standalone::r15_host_audio;
            const auto saved=audio::Published();
            for(bool stale:{false,true}){
                audio::Action action{};
                if(stale){action.move=gc::Sid("fist-kick-face-kill-sync");action.at=GetTickCount64()-201;}
                audio::Observe(action);Put(pool+0x40,10);
                Require(!audio::contactWatch.Get()&&!gc::physicalBlow.Get(),"no contact watch or enclosing hit");
                gc::HealthHookImplementation(reinterpret_cast<void*>(pool),15000,0,0,1,0,
                    reinterpret_cast<void*>(mem::game+gc::FinisherReturn));
                Require(Health(pool)==(partner?1:0),"detached host finisher checks the live pair without audio");
            }
            if(partner){
                // The NPC still names the guest after the player's controller has moved on.
                auto& book=standalone::enemies::book;Roster poller;
                // The shared roster retains its last poll time across room changes.
                poller.body=body;poller.now=guestPollAt+ej::EnemyPollMs+1;
                book.Configure(ej::Role::Host,true,ej::EnemyFollow::Off);book.Link(119,true);book.EnterStandaloneEncounter();
                book.Spawned(c.row.key.spawner,88,c.pair.defender.id,poller.now);
                book.AfterStandaloneFrame(poller,ej::VmCallSite,1);
                Require(book.TrialAt(0).alive&&book.HostBody([&](Id candidate){return candidate==body;})==body,
                    "host poll registered the live enemy before the player controller was detached");
                const auto player=mem::Player(1);
                Put(player+0x3108,Id{});Put(pool+0x40,10);
                gc::HealthHookImplementation(reinterpret_cast<void*>(pool),15000,0,0,1,0,
                    reinterpret_cast<void*>(mem::game+gc::FinisherReturn));
                Require(Health(pool)==1,"enemy's registered rows protect a detached write after player action loss");
                Put(player+0x3108,Address(c.s.f.controller));book.Link(0,false);
            }
            audio::Observe(saved);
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
        if(!host&&!partner)guestPollAt=GuestCases(c,pool,hit);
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
    gc::originalHealth=debit;gc::originalSet=setter;gc::originalPredict=predict;
    const auto journal=gate::gateJournal.Json();
    for(auto path:{"paired melee clamp","paired melee reaction","paired melee relay clamp"})
        Require(journal.find(path)!=std::string::npos,"paired hit decisions traced");
    std::puts("PASS r609 B19 both acknowledged strikes survive a Hello gap in one pass and on separate ticks");
    std::puts("PASS r609 B21 physical SetAfter, nested setter, capped debit and later heal invalidate carry");
    std::puts("PASS r609 B22 host and guest each keep one lethal point across a partner switch and back");
    std::puts("PASS r609 S14 recheck live pair, generation, component, same-value replacement and refused release");
    std::puts("PASS r609 B18 HealthOnly and measured half settle across both rosters with signed death");
    std::puts("PASS r609 B18 both stale guest timeouts pass stock at 1500 ms and accept late death");
    std::puts("PASS r609 release accumulates one fight and discards healed or dead balances");
    std::puts("PASS r609 B15 fresh through 5500 ms, stale plus 1500 ms and disconnect release");
    std::puts("PASS r609 B16 owner, unknown, free, mismatched and disabled guest controls");
    std::puts("PASS r609 S10 all 256 overlapping death checks retain one bounded hold");
    std::puts("PASS r609 B11 B13 half and three-quarter follow-ups report half to zero, host partner stays at one");
    std::puts("PASS r609 B14 direct and nested replacements send nine, independent child counted once");
    std::puts("PASS r609 S7 S8 refused setter leaves 9.5, refused one sends nothing, capped twenty sends nine");
    std::puts("PASS r609 paired melee death checks pass after grace or signed result without writing HP");
    std::puts("PASS r609 refused debit then setter sends only nine and leaves one on the host");
    std::puts("PASS r609 Free, Host and Guest pages preserve delayed finish until the host checks both partners");
    std::puts("PASS r609 Free and Host to Guest preserve full requests at ten and one, host partner prevents death");
    std::puts("PASS r609 measured half and ten-and-a-half finishes require one host write and signed death");
    std::puts("PASS r609 measured armor sends four after return, refused writer sends nothing");
    std::puts("PASS r609 delayed owner spends ten and guest follows fractional host wound");
    std::puts("PASS r609 free and busy guest writes keep their original targets");
    std::puts("PASS r609 detached host finisher checks the component with empty and stale audio observations");
    std::puts("PASS r609 health-only owner packets kill at ten and one, stock reductions and missing HP stay distinct");
    std::puts("PASS r609 only the host floors outside hits and both seats skip outside reactions");
    std::puts("PASS r609 owner finisher, gun, explosive, stale record and first free hit retain ordinary damage");
    std::puts("PASS r609 health-only ready and changing, late knife before admission, competing HP and writer checks");
    std::puts("PASS r609 B20 exact nine keeps two-second recovery in both notice orders");
    std::puts("PASS r609 unowned write cannot cross release, verified finish survives stale partner page");
    std::puts("PASS r609 signed guest debit settles once at the host, including a repeat at one HP");
    std::puts("PASS r609 direct NPC response keeps dry and four-point knife contacts and clamps only an outside lethal setter");
}
}
