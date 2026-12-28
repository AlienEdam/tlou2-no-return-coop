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
inline bool SelectPair(mem::Handle target,Id name,bool terminal=true,unsigned seat=0){
    std::array<Id,40> def{};std::array<Id,10> args{};
    std::array<Id,6> first{},second{};
    def[0]=name;def[2]=nr_runner::Sid("melee-player-finisher-with-intro");
    def[0x68/8]=Address(first);
    if(terminal){
        def[0x70/8]=Address(second);
        first[4]=standalone::terminal_tracks::pairs[0][0];second[4]=standalone::terminal_tracks::pairs[0][1];
    }
    args[0]=Address(def);Put(Address(args)+8,mem::Seat(seat));Put(Address(args)+24,target);
    return gate::Selection(Address(args));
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
    unsigned ordinary{},protectedWrites{},admissions{};
    bool refuse{},intervene{},wrongLoss{},foreignWrite{},busyWriter{},badRead{},missAfterDebit{};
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
        ++protectedWrites;
        const bool returned=gc::NativeHost{}.MeleeDebit(pool,wrongLoss?2.f:amount);
        if(missAfterDebit)Put(pool+0x3c,1.f);
        return returned;
    }
    std::function<bool(Id)> protect{};
    bool ProtectMelee(const h::Event& e){return !protect||protect(e.serial);}
    std::function<void(float,float)> wound{};
    void ReadAppliedDebit(const h::Event&,Id storage,float before){
        Require(storage==pool&&before>FullHealth(storage),"only a measured loss refreshes damage evidence");
        if(wound)wound(before,FullHealth(storage));
    }
    bool Issue(const h::Event& e,const h::Observation&,unsigned amount){
        ++ordinary;
        if(h::IsContact(e.cause))Debit(reinterpret_cast<void*>(pool),float(amount),0,0,1,0);
        else if(h::HealthWrite(e.cause))Debit(reinterpret_cast<void*>(pool),e.amount,0,0,1,0);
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
            !world.admissions&&!world.ordinary,"health-only floor ignores presentation readiness");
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
        Require(r==(i<2?h::Result::Applied:h::Result::Refused)&&!world.ordinary,"only exact debits settle");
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
    {
        // M047. A helper deals 40 without taking the role or flinching the patient.
        h::Progress p{};Put(pool+0x40,46);e.serial=2;e.cause=h::Cause::MeasuredMelee;
        e.melee={};e.amount=40;e.health={46,6};
        const auto writes=world.protectedWrites;
        Require(gc::ResolveGuestMelee(e,p,world)==h::Result::Applied&&Health(pool)==6&&
            p.pairedDebit&&!p.melee.responseEntered&&world.protectedWrites==writes+1,"M047 nonlethal helper");
    }
    // Saved host clamps M008, M198, M045, M046 and protected no-debit.
    struct ContactCase {int hp;Id serial;};
    for(const auto sample:{ContactCase{60,11},ContactCase{5,17},ContactCase{25,6},ContactCase{6,5},ContactCase{1,18}})
    for(bool seeded:{false,true})for(bool first:{false,true})for(bool lost:{false,true}){
        using namespace r194_tests;
        r194_tests::Fixture f;
        f.book->HostAuthority(true,ej::GuestDeathAuthority::PlayerLethal);
        const auto row=f.book->TrialAt(0);
        const Id at=KnifeAt;
        if(seeded)Require(f.book->NoteGuestDamage(row,Host,Guest,row.peerId,Gen(0),80,60,at-200),"prior wound");
        const auto protect=[&](Id serial,unsigned gen,Id boot){
            return f.book->ProtectGuestMelee(row,Host,boot,row.peerId,gen,serial,at);
        };
        Require(!protect(sample.serial,Gen(0)+1,Guest)&&!protect(sample.serial,Gen(0),Guest+1),"stale body or attacker");
        world.protect=[&](Id serial){return protect(serial,Gen(0),Guest);};
        const auto notice=[&]{f.PeerDead(0,at);f.book->Receive(f.Proof(0),at);};
        if(first)notice();
        Put(pool+0x40,sample.hp);h::Progress p{};
        e.scope={Host,Guest,1,1};e.serial=sample.serial;
        e.cause=h::Cause::MeasuredMelee;e.melee={};e.amount=float(sample.hp);e.health={e.amount,0};
        world.missAfterDebit=lost;
        const auto writes=world.protectedWrites;
        const auto expected=lost&&sample.hp>1?h::Result::Refused:h::Result::Applied;
        Require(gc::ResolveGuestMelee(e,p,world)==expected&&Health(pool)==1&&p.pairedDebit&&
            p.melee.protectedGeneration==world.victim.handle.generation,"protected host result");
        Put(pool+0x3c,0.f);world.missAfterDebit=false;
        Require(gc::ResolveGuestMelee(e,p,world)==expected&&world.protectedWrites==writes+unsigned(sample.hp>1)&&
            !protect(e.serial,Gen(0),Guest),"settled serial never enters a second debit");
        if(!first)notice();
        f.scene.reading.health=1;
        for(unsigned step=0;step<=22;++step){
            f.scene.partner=step<5?Owner::Host:Owner::Free;
            f.book->Receive(f.Proof(0),at+step*200);
            f.Frame(at+step*200);f.Counts(9,0,0);
        }
        Require(!f.scene.calls[0]&&!f.book->TrialAt(0).killed,"no recovery through release");
        Require(!f.book->NotePlayerLethal(row,Host,Guest,row.peerId,{e.serial,at+4400,Gen(0)},at+4400),
            "protected serial cannot supply lethal proof");
        Require(f.book->NotePlayerLethal(row,Host,Guest,row.peerId,{e.serial+1,at+4401,Gen(0)},at+4401),
            "independent newer lethal proof survives");
        world.protect={};
    }
    std::puts("PASS r796 protected melee excludes early and late notices, older wounds, lost returns and repeated serials");
}
struct Roster : host_hit_fixture::Roster {
    Owner partner{};
    Id body{};
    Owner RegisteredPartner(Id,Id& actor)const{actor=body;return partner;}
    ej::MeleeBody MeleeBinding(Id id,Id)const{
        const auto a=gc::Identify(body);
        if(a.id!=id)return {};
        return {a.handle.slot,a.handle.generation};
    }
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
            if(outside)Require(!world.ordinary&&!world.admissions&&world.protectedWrites==unsigned(initial>1),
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
                !paired.admissions&&FullHealth(pool)==1,"host partner blocks death on the same request");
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
    unsigned restores{};
    std::function<void()> boundary;
    void BeforeMeleeWrite(){if(boundary)boundary();}
    const ej::EnemyPage* duringRead{};
    Id followedAt{};
    ej::EnemyReading ReadEnemy(Id id){
        if(duringRead){
            now+=16;
            standalone::enemies::book.Receive(*duringRead,now);
            duringRead=nullptr;
        }
        return Roster::ReadEnemy(id);
    }
    enum class Setter {Normal,Refuse,Unreadable,RefuseUnreadable,Changed};
    Setter setter{};
    Owner RegisteredPartner(Id,Id& actor)const{
        actor=body;return ph::Registered(body,true);
    }
    bool FollowMelee(unsigned slot,Id id,ej::EnemyReading& sample,Id tick){
        followedAt=tick;
        return ph::Follow(*this,slot,id,sample,tick);
    }
    void SetHealth(Id id,float value){
        Require(id==gc::Identify(body).id&&deathPool&&value>=1,"restore only this living copy");
        ++restores;
        if(setter==Setter::RefuseUnreadable){Put(deathPool+0x3c,1.f);return;}
        if(setter==Setter::Refuse)return;
        StartHealth(deathPool,setter==Setter::Changed?0.f:value);
        if(setter==Setter::Unreadable)Put(deathPool+0x3c,1.f);
    }
};
inline std::uint8_t __fastcall NativeStrike(void* event,void* target){
    Id pool{};float amount{};
    Require(mem::Read(Id(target)+0x610,pool)&&mem::Read(Id(event)+0x40,amount),"native strike fields");
    gc::HealthHook(reinterpret_cast<void*>(pool),amount,0,0,0,0);
    return 73;
}
// Each independent room starts its own simulated timeline. Prime the empty
// roster before spawning so the last poll of the previous room cannot skip it.
inline void StartGuestClock(ej::EnemyBook& book){
    Roster empty;
    empty.now=GetTickCount64()-4000;
    book.AfterFrame(empty,ej::VmCallSite,1);
}
// Only the clock is simulated. Use the real socket, idle queue, peer gate,
// authentication and roster publication for both sides of the deadline.
template<class BeforePump> inline void SocketPage(ej::EnemyBook& guest,const ej::Signer& signer,
        const ej::EnemyPage& page,Id release,bool idle,BeforePump beforePump,bool invalidOnly=false,bool ordinary=false){
    WSADATA data{};
    Require(!WSAStartup(MAKEWORD(2,2),&data),"roster loopback startup");
    struct Cleanup {~Cleanup(){WSACleanup();}} cleanup;
    static thread_local Id readAt;
    static thread_local unsigned reads;
    reads=0;readAt=ordinary?(idle?release-16:release+32):release+(idle?1495:1510);
    ej::Address local{};
    local.value.sin_family=AF_INET;local.value.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    ej::Udp sender(local),receiver(local,+[]()->Id{return ++reads==1?readAt-30:readAt;});
    ej::PairedRunAddress peer{};
    peer.value=local.value;peer.value.sin_port=htons(sender.Port());
    receiver.Ingress(&peer);
    ej::Session session(ej::Role::Join,202);
    ej::Message hello{};hello.type=ej::Type::Hello;hello.role=ej::Role::Host;hello.sender=101;hello.receiver=202;
    session.Receive(hello,release,nullptr,[]{return ej::BoardState{};},[](auto){});
    Require(session.PeerBoot()==101,"roster loopback peer");
    const auto target=ej::MakeAddress(L"127.0.0.1",receiver.Port());
    auto bad=page;bad.serial+=1;bad.entries[0].health=7;
    auto invalid=signer.SignEnemies(bad);invalid.back()^=1;
    Require(sender.Send(target,invalid)&&(invalidOnly||sender.Send(target,signer.SignEnemies(page))),"send roster datagrams");
    const unsigned expected=invalidOnly?1:2;
    ej::NetCounters counts;
    const auto pass=ordinary?release:release+(idle?1505:1490);
    const auto until=GetTickCount64()+2000;
    if(idle){
        do{
            receiver.DrainPaired(peer,[](auto,const sockaddr_in&){return false;},nullptr,&guest);
            if(receiver.KeptCount()<expected)Sleep(1);
        }while(receiver.KeptCount()<expected&&GetTickCount64()<until);
        Require(receiver.KeptCount()==expected&&reads==expected,"idle wait queued reads");
        beforePump();
        readAt=pass;
    }
    do{
        ej::Pump(receiver,signer,peer,session,nullptr,counts,pass,false,{},[]{return ej::BoardState{};},
            [](auto){return true;},{},nullptr,ej::IgnoreRules{},&guest);
        if(counts.received+counts.badMac<expected)Sleep(1);
    }while(counts.received+counts.badMac<expected&&GetTickCount64()<until);
    Require(!guest.pendingReceive.load(),"authentication pass completed");
    if(invalidOnly){
        Require(counts.badMac==1&&!counts.received&&!receiver.KeptCount(),"invalid signature discarded");
        return;
    }
    Require(reads==2&&counts.badMac==1&&counts.received==1&&!receiver.KeptCount(),"only the signed page was routed");
    if(ordinary)return;
    const auto life=guest.BoundGuest(page.entries[0].id);
    Require(life.peer&&guest.CurrentPage(life,page.serial)&&
        guest.PartnerExpiry(life)==release+(idle?1495:1510)+ej::EnemyFreshMs+1,"each page retains its own read time");
}
inline void ReleaseCases(){
    namespace en=standalone::enemies;
    const auto previous=en::CurrentLink();
    const bool allowed=native_join::shared.actorAllowed.exchange(true);
    unsigned run=200;
    enum class Case {Living,Late,Death,LateDeath,Between,Delayed,TooLate,NewDeath,Direct,Idle,Invalid,PendingMiss,PublishedMiss,Permanent,Stalled,NewLiving,Refresh,Duplicate,
                     Second,Gun,Recycled,Refusal,Unreadable,MissedRefusal,Changed,NoRetry,RetryHit,FirstHit,FirstUnseen,GapHit,GapSame,GapRaw,NextFight,SameFight,EarlyNext,EarlyRepeat,OffDirect,OffIdle};
    for(auto test:{Case::Living,Case::Late,Case::Death,Case::LateDeath,Case::Between,Case::Delayed,Case::TooLate,
                   Case::NewDeath,Case::Direct,Case::Idle,Case::Invalid,Case::PendingMiss,Case::PublishedMiss,Case::Permanent,Case::Stalled,Case::NewLiving,Case::Refresh,Case::Duplicate,Case::Second,Case::Gun,Case::Recycled,Case::Refusal,
                   Case::Unreadable,Case::MissedRefusal,Case::Changed,Case::NoRetry,Case::RetryHit,Case::FirstHit,Case::FirstUnseen,Case::GapHit,Case::GapSame,Case::GapRaw,Case::NextFight,Case::SameFight,Case::EarlyNext,Case::EarlyRepeat,Case::OffDirect,Case::OffIdle}){
        const bool terminal=test==Case::Death||test==Case::LateDeath;
        const bool timeout=test==Case::Late||test==Case::LateDeath;
        impact_release_tests::Contact c(false,1);
        const auto body=c.pair.defenderBody,id=c.pair.defender.id;
        const auto spawn=c.row.key.spawner;
        const h::Scope scope{101,202,++run,1};
        const auto secret=r41_wound_tests::PairKey();
        const ej::Signer signer(secret);
        auto host=std::make_unique<ej::EnemyBook>();
        auto& guest=en::book;
        ReleaseRoster server,client;
        server.body=client.body=body;
        alignas(16) std::array<std::byte,0x58> local{},remote{};
        const auto gp=Address(local),hp=Address(remote);
        for(auto pool:{hp,gp}){Put(pool,mem::game+gc::HealthVtable);Put(pool+0x4c,100);StartHealth(pool,10);}
        const auto seat=[&](bool hosting){
            gc::activeHost=hosting;gc::activeGuest=!hosting;Put(body+0x610,hosting?hp:gp);
            c.s.Performer(hosting?0:1);c.Play(0,hosting?0:1);
        };
        const bool early=test==Case::EarlyNext||test==Case::EarlyRepeat;
        const auto now=GetTickCount64()-(test==Case::NextFight||test==Case::SameFight?250:0);
        server.now=now-500;client.now=now-500;client.deathPool=gp;
        for(auto* b:{host.get(),&guest}){
            b->Configure(b==&guest?ej::Role::Join:ej::Role::Host,true,ej::EnemyFollow::Off);
            b->HostAuthority(true);b->Link(scope.run,true);b->EnterStandaloneEncounter();
            if(b==&guest)StartGuestClock(guest);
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
        if(test==Case::OffDirect||test==Case::OffIdle){
            namespace fp=standalone::finisher_presentation;
            const bool oldGate=gate::enabled.exchange(false),oldStage=fp::stageFirst.exchange(false);
            const bool oldDeath=fp::ownsDeath.exchange(false),idle=test==Case::OffIdle;
            seat(true);c.s.NpcAction({});StartHealth(hp,6);poll(*host,server,hp,false);
            ej::EnemyPage page{};
            Require(host->Build(server.now,true,101,202,page)&&page.count==1&&page.entries[0].health==6,"ordinary host wound");
            page.entries[0].sampleAgeMs=1400;
            seat(false);c.s.NpcAction({});
            SocketPage(guest,signer,page,now,idle,[]{},false,true);
            const auto at=now+(idle?96:112);
            client.now=at-ej::EnemyPollMs-1;poll(guest,client,gp,false);
            Require(guest.TrialAt(0).sampled==at&&client.restores==unsigned(idle)&&FullHealth(gp)==(idle?6.f:10.f),
                "disabled poll uses pass time for direct and idle reads exactly as r599");
            gate::enabled=oldGate;fp::stageFirst=oldStage;fp::ownsDeath=oldDeath;
            guest.Link(0,false);continue;
        }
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
        if(test!=Case::Second&&test!=Case::Refresh)stream->Flush(now+200,[&](h::Bytes){Require(false,"no retry after acknowledgement");});
        const auto living=send(*host,guest,true,now+100);
        Require(living.partner==Owner::Host&&living.health==1,"signed one-HP host page while fighting");
        seat(false);Require(held(now+100),"one HP while still paired is not release");
        const auto followResult=[&](Id at){
            ej::EnemyReading sample{};sample.alive=true;sample.health=FullHealth(gp);
            const bool kept=client.FollowMelee(0,id,sample,at);
            return kept?sample.health:-1.f;
        };
        Require(followResult(now+100)==1&&FullHealth(gp)==remainder&&!client.restores,"one living HP without altering guest measurement");
        if(test==Case::Refresh||test==Case::Duplicate){
            seat(true);poll(*host,server,hp,false);
            ej::EnemyPage page{},decoded{};
            Require(host->Build(server.now,true,101,202,page,nullptr,true),"build same-owner refresh");
            const auto wire=signer.SignEnemies(page);
            Require(signer.Authentic(wire)&&ej::DecodeEnemies(std::span(wire).first(ej::EnemyPayloadBytes),decoded)&&
                decoded.entries[0].partner==Owner::Host&&!decoded.entries[0].sampleAgeMs,"fresh signed host pair");
            seat(false);
            const auto start=now+200;
            if(test==Case::Duplicate){
                const auto pair=ph::Participants(body);
                const auto player=pair.rows[0].address,npc=pair.rows[1].address,action=pair.action.live;
                const auto first=mem::Seat(0),second=mem::Seat(1),enemyHandle=c.pair.defender.handle;
                const Id seats=mem::game+0x41227b0,other=seats+sizeof(mem::Handle);
                Require(action&&player&&npc&&!pair.rows[2].address&&pair.rows[0].process.live==mem::Player(1),
                    "initial two participants");
                const auto unknown=[&](const char* why){
                    Require(ph::Registered(body,false)==Owner::Unknown&&held(start)&&
                        !ph::deaths[0].value.released&&!client.restores&&FullHealth(gp)==.5f,why);
                };
                const auto transient=[&](Id where,auto value,const char* why){
                    decltype(value) old{};
                    Require(mem::Read(where,old),"save identity");
                    Put(where,value);unknown(why);Put(where,old);
                    Require(ph::Registered(body,false)==Owner::Host,"pair recovers after one check");
                };
                transient(seats,second,"duplicate seats");
                transient(other,mem::Handle{},"missing partner seat");
                transient(seats,mem::Handle{},"missing other seat");
                Put(seats,second);Put(other,first);unknown("swapped seats");Put(seats,first);Put(other,second);
                transient(mem::Resolve(first)+0x5528,1u,"duplicate player index");
                transient(mem::Resolve(second)+0x5528,2u,"invalid player index");
                transient(first.slot+8,mem::Resolve(second),"duplicate seat bodies");
                transient(second.slot+8,Id{},"missing seat body");
                transient(player+0xd0,mem::Handle{},"missing participant handle");
                transient(player+0xd0,enemyHandle,"duplicate participant handle");
                transient(player+0xd0,first,"wrong participant handle");
                transient(player+0xd8,0u,"missing generation");
                transient(player+0xd8,first.generation,"swapped generation");
                transient(npc+0x1c8,second.generation,"copied player generation");
                transient(player+0x40,pair.rows[1].id,"duplicate entity");
                transient(player+0x40,Id{},"missing entity");
                transient(action+0x10f8,player,"duplicate third row");
                transient(action+0x10f0,player,"duplicate second row");
                transient(action+0x10e8,Id{},"missing row");
                Put(action+0x10f8,npc);Put(action+0x10f0,Id{});unknown("row in wrong slot");
                Put(action+0x10f8,Id{});Put(action+0x10f0,npc);
                transient(player+0x10,Id{},"missing action link");
                transient(npc+0x10,Address(c.s.f.childAction),"different action link");
                transient(action+0x80,second.slot,"wrong action handle");
                transient(pair.action.slot+8,Id{},"empty action body behind a live handle");
                transient(action+0x94,0u,"missing action generation");
                transient(Address(c.s.npcController)+0x18,mem::Handle{0,pair.action.generation},"partial action");
                c.s.NpcAction({});Put(seats,second);unknown("even free needs distinct seats");Put(seats,first);
                c.s.NpcAction(c.s.PlayerAction());
            }
            client.now=start-ej::EnemyPollMs-1;client.duringRead=&decoded;
            const auto life=guest.BoundGuest(id);
            poll(guest,client,gp,false);
            Require(!client.duringRead&&client.followedAt==start+16&&guest.BoundGuest(id)==life&&
                guest.HostPartner(id,start)==Owner::Unknown&&guest.HostPartner(id,client.followedAt)==Owner::Host,
                "poll used the enemy read time for the same pair");
            Require(held(start)&&followResult(start)==1&&held(start+16)&&!client.restores&&FullHealth(gp)==.5f,
                "an older callback cannot invent a local release");
            attack.Put(0x40,.75f);
            const auto secondAt=GetTickCount64();
            Require(gc::RunContact(*copies,*stream,scope,mem::Seat(0),mem::game,Address(attack.data),body,secondAt,
                &NativeStrike,false,{},nullptr,true)==73,"follow-up during the same pair");
            const auto second=Request(*stream,secondAt,receiver.get());
            Require(second.health==h::HealthChange{.5f,0.f}&&second.amount==.5f&&!FullHealth(gp)&&
                held(start+17)&&!client.restores,"three quarters measured half to zero with the hold intact");
            seat(true);c.s.NpcAction({});poll(*host,server,hp,false);send(*host,guest,true,start+50);
            seat(false);
            Require(followResult(start+51)==1&&!client.restores&&!FullHealth(gp),"host release alone cannot raise HP");
            c.s.NpcAction({});
            Require(!gc::FinishedTarget(id),"a deferred guest zero cannot mark a kill");
            Require(followResult(start+52)==1&&client.restores==1&&FullHealth(gp)==1,"local release permits the raise");
            Require(!gc::FinishedTarget(id)&&!SelectPair(c.pair.defender.handle,nr_runner::Sid("meatshield-abby-pistol-whip-finisher"),true,1),
                "corrected guest copy permits the host's first finisher");
            if(test==Case::Refresh)std::puts("PASS r686 corrected guest zero permits the first host finish on the same life");
            guest.Link(0,false);continue;
        }
        if(test>=Case::Between){
            const auto releaseAt=(std::max)(now+101,client.now+201);
            seat(true);poll(*host,server,hp,false);
            send(*host,guest,true,releaseAt-1);
            seat(false);Require(held(releaseAt-1),"same host fight before local release");
            c.s.NpcAction({});
            Require(held(releaseAt),"death check starts the release window");
            Require(held(releaseAt-1),"a queued older check cannot erase the newer release");
            const auto guestPoll=[&](Id elapsed){
                client.now=releaseAt+elapsed-ej::EnemyPollMs-1;
                poll(guest,client,gp,false);
                Require(guest.TrialAt(0).sampled==releaseAt+elapsed,"guest roster ran at the scheduled time");
            };
            if(early){
                const bool next=test==Case::EarlyNext;
                const auto resume=[&](bool hosting){
                    seat(hosting);
                    if(!next)return;
                    auto action=c.s.PlayerAction();++action.generation;
                    Put(Address(c.s.f.action)+0x94,action.generation);c.s.NpcAction(action);
                };
                resume(true);poll(*host,server,hp,false);
                Require(send(*host,guest,true,releaseAt+1450).partner==Owner::Host,"signed pair before first correction");
                resume(false);
                // The actual strike hook samples the system clock for signed page freshness.
                const auto hitAt=releaseAt+1460;
                // One Sleep can end just before the coarse clock reaches the time.
                while(GetTickCount64()<hitAt)Sleep(1);
                attack.Put(0x40,.5f);
                gc::PhysicalBlow melee{};melee.incomingEvent=Address(attack.data);melee.incomingTarget=body;
                auto* prior=gc::physicalBlow.Set(&melee);
                NativeStrike(attack.data.data(),reinterpret_cast<void*>(body));
                gc::physicalBlow.Set(prior);
                Require(!FullHealth(gp)&&held(hitAt)&&held(releaseAt+1499),"second hit measured half to zero");
                Require(held(releaseAt+1500)==next&&!client.restores,"only a different fight outlives the old cutoff");
                if(next){
                    c.s.NpcAction({});
                    Require(held(releaseAt+1510),"second fight has its own release");
                    seat(true);c.s.NpcAction({});poll(*host,server,hp,false);send(*host,guest,true,releaseAt+1600);
                    seat(false);c.s.NpcAction({});
                    Require(followResult(releaseAt+1610)==1&&client.restores==1&&FullHealth(gp)==1&&
                        followResult(releaseAt+1620)<0,"only the new fight receives a correction");
                }
                guest.Link(0,false);continue;
            }
            if(test==Case::Second||test==Case::Gun){
                attack.Put(0x40,.5f);
                if(test==Case::Gun){
                    attack.Put(0x18,0u);
                    gc::PhysicalBlow gun{};gun.incomingEvent=Address(attack.data);gun.incomingTarget=body;
                    auto* prior=gc::physicalBlow.Set(&gun);
                    NativeStrike(attack.data.data(),reinterpret_cast<void*>(body));
                    gc::physicalBlow.Set(prior);
                }else{
                    const auto secondAt=GetTickCount64();
                    Require(gc::RunContact(*copies,*stream,scope,mem::Seat(0),mem::game,Address(attack.data),body,secondAt,
                        &NativeStrike,false,{},nullptr,true)==73,"second outer hook returned");
                    Require(stream->queued==2,"second outer strike queued a measured hit");
                    const auto second=Request(*stream,secondAt,receiver.get());
                    Require(second.health==h::HealthChange{.5f,0.f}&&second.amount==.5f&&second.serial!=request.serial,
                        "second signed hit preserves half to zero");
                    seat(true);
                    receiver->Drain(secondAt,[&](const h::Event& event,h::Progress& progress){
                        const auto result=gc::ResolveGuestMelee(event,progress,world);
                        Require(event==second&&progress.pairedDebit&&!progress.issued&&FullHealth(hp)==1,
                            "host accepts the follow-up without another debit");
                        return result;
                    });
                    Require(receiver->applied==2,"both signed strikes applied");
                    seat(false);c.s.NpcAction({});
                }
                Require(FullHealth(gp)==0&&held(releaseAt+50),"later hit preserves the original hold");
                if(test==Case::Gun){
                    Require(held(releaseAt+1499)&&!held(releaseAt+1500),"gun does not restart the wait");
                    guest.Link(0,false);continue;
                }
            }
            const bool between=test<=Case::NewLiving;
            if(between){
                guestPoll(1400);
                Require(guest.TrialAt(0).health==1&&FullHealth(gp)==.5f&&!client.restores,"first poll keeps raw half");
            }
            seat(true);c.s.NpcAction({});poll(*host,server,hp,false);
            if(test==Case::Direct||test==Case::Idle||test==Case::Invalid||test==Case::PendingMiss||test==Case::Stalled){
                ej::EnemyPage page{};
                Require(host->Build(server.now,true,101,202,page,nullptr,true)&&page.entries[0].partner==Owner::Free&&
                    page.entries[0].health==1&&!page.entries[0].sampleAgeMs,"socket survivor page");
                const bool idle=test==Case::Idle||test==Case::PendingMiss;
                seat(false);c.s.NpcAction({});
                SocketPage(guest,signer,page,releaseAt,test!=Case::Direct,[&]{
                    Require(held(releaseAt+1500),"both stock checks precede authentication");
                    if(test==Case::PendingMiss)Put(gp+0x3c,1.f);
                    Require(followResult(releaseAt+1500)==1&&FullHealth(gp)==.5f&&!client.restores,
                        "pending reads cannot authorize a correction");
                    Put(gp+0x3c,0.f);
                    if(test==Case::Stalled)Require(held(releaseAt+1749)&&!held(releaseAt+1750)&&
                        followResult(releaseAt+1750)<0&&!client.restores,"stalled queue expires without granting HP");
                },test==Case::Invalid);
                if(test==Case::Stalled){Require(!held(releaseAt+1751)&&!client.restores,"no resurrection");guest.Link(0,false);continue;}
                Require(held(releaseAt+1520)==idle,"only the timely queued page survives the stock deadline");
                guestPoll(1600);
                Require(client.restores==unsigned(idle)&&FullHealth(gp)==(idle?1.f:.5f),"socket receipt controls the raise");
                guest.Link(0,false);continue;
            }
            const auto arrival=releaseAt+(test==Case::TooLate?1501:between?1450:100);
            const auto page=send(*host,guest,true,arrival);
            Require(page.partner==Owner::Free&&page.health==1,"signed free survivor");
            if(test==Case::NewDeath||test==Case::NewLiving){
                const bool dead=test==Case::NewDeath;
                StartHealth(hp,dead?0.f:4.25f);poll(*host,server,hp,dead);
                const auto newer=send(*host,guest,true,releaseAt+1490);
                Require(dead?newer.flags==ej::EnemyDead:newer.health==4.25f,"newer host verdict");
            }
            seat(false);c.s.NpcAction({});
            if(between){
                if(test==Case::PublishedMiss||test==Case::Permanent){
                    Put(gp+0x3c,1.f);
                    guestPoll(1600);
                    Require(held(releaseAt+1601)&&!client.restores&&FullHealth(gp)==.5f,"unknown HP keeps the timely page");
                    if(test==Case::Permanent){
                        guestPoll(1801);
                        Require(held(releaseAt+1999)&&!held(releaseAt+2000)&&followResult(releaseAt+2001)<0&&
                            !client.restores&&FullHealth(gp)==.5f,"failed reads cannot renew the 400 ms limit");
                        Put(gp+0x3c,0.f);
                        Require(followResult(releaseAt+2202)<0&&!client.restores,"recovery too late");
                    }else{
                        Put(gp+0x3c,0.f);guestPoll(1801);
                        Require(client.restores==1&&FullHealth(gp)==1&&!held(releaseAt+1802),"next owner poll restores once");
                    }
                }else if(test==Case::TooLate||test==Case::NewDeath){
                    Require(!held(releaseAt+1510)&&followResult(releaseAt+1600)<0&&FullHealth(gp)==.5f&&!client.restores,
                        "late receipt or superseding death leaves stock in charge");
                }else{
                    if(test!=Case::Delayed)Require(held(releaseAt+1500),"timely answer survives stock deadline check");
                    guestPoll(test==Case::Delayed?3400:1600);
                    Require(client.restores==1&&FullHealth(gp)==FullHealth(hp)&&guest.TrialAt(0).health==FullHealth(hp),
                        "latest timely page wins even when processed after expiry");
                }
            }else if(test==Case::GapHit||test==Case::GapSame||test==Case::GapRaw){
                attack.Put(0x40,.5f);attack.Put(0x18,0u);
                client.boundary=[&]{
                    if(test==Case::GapRaw){StartHealth(gp,0);return;}
                    std::thread damage([&]{
                        gc::PhysicalBlow gun{};gun.incomingEvent=Address(attack.data);gun.incomingTarget=body;
                        auto* prior=gc::physicalBlow.Set(&gun);
                        NativeStrike(attack.data.data(),reinterpret_cast<void*>(body));
                        gc::physicalBlow.Set(prior);
                    });
                    damage.join();
                    Require(!FullHealth(gp)&&ph::deaths[0].value.changes,"worker recorded the gun hit");
                    if(test==Case::GapSame)StartHealth(gp,.5f);
                };
                Require(followResult(arrival)==1&&!client.restores&&FullHealth(gp)==(test==Case::GapSame?.5f:0.f)&&
                    !held(releaseAt+1500),"changed HP or change serial cancels the prepared setter");
            }else if(test==Case::SameFight||test==Case::NextFight){
                Require(followResult(arrival)==1&&client.restores==1&&FullHealth(gp)==1,"first fight corrected");
                const auto stamp=GetTickCount64();
                Require(stamp>arrival,"next hit follows the first result");
                seat(true);poll(*host,server,hp,false);
                Require(send(*host,guest,true,stamp).partner==Owner::Host,"later signed pair on the same life");
                seat(false);
                const bool next=test==Case::NextFight;
                if(next){
                    auto action=c.s.PlayerAction();++action.generation;
                    Put(Address(c.s.f.action)+0x94,action.generation);c.s.NpcAction(action);
                }
                attack.Put(0x40,.5f);
                gc::PhysicalBlow melee{};melee.incomingEvent=Address(attack.data);melee.incomingTarget=body;
                auto* prior=gc::physicalBlow.Set(&melee);
                NativeStrike(attack.data.data(),reinterpret_cast<void*>(body));
                gc::physicalBlow.Set(prior);
                Require(FullHealth(gp)==.5f&&held(stamp)==next,"only a distinct verified fight can defer again");
                c.s.NpcAction({});
                Require(held(stamp+1)==next,"second release");
                seat(true);c.s.NpcAction({});poll(*host,server,hp,false);send(*host,guest,true,stamp+2);
                seat(false);c.s.NpcAction({});
                Require(followResult(stamp+3)==(next?1.f:-1.f)&&client.restores==(next?2u:1u)&&
                    FullHealth(gp)==(next?1.f:.5f)&&followResult(stamp+4)<0,"at most one correction per fight");
            }else if(test==Case::FirstHit||test==Case::FirstUnseen){
                if(test==Case::FirstHit){
                    attack.Put(0x40,.5f);attack.Put(0x18,0u);
                    gc::PhysicalBlow gun{};gun.incomingEvent=Address(attack.data);gun.incomingTarget=body;
                    auto* prior=gc::physicalBlow.Set(&gun);
                    NativeStrike(attack.data.data(),reinterpret_cast<void*>(body));
                    gc::physicalBlow.Set(prior);
                }else StartHealth(gp,0);
                Require(!FullHealth(gp)&&followResult(releaseAt+200)==1&&!FullHealth(gp)&&!client.restores&&
                    held(releaseAt+1499)&&!held(releaseAt+1500),"a pre-hit page cannot authorize a first correction or renew expiry");
            }else if(test==Case::Recycled){
                const auto gen=c.pair.defender.handle.generation;
                Put(body+0x94,gen+1);
                Require(!held(arrival)&&followResult(arrival)<0&&!client.restores,"new generation has no old hold");
                Put(body+0x94,gen);
            }else if(test==Case::Second){
                Require(held(arrival)&&followResult(arrival)==1&&FullHealth(gp)==1&&client.restores==1,
                    "one living correction after both outer strikes");
                StartHealth(gp,0);
                Require(!held(arrival+1)&&followResult(arrival+1)<0&&client.restores==1,"no second correction");
            }else{
                using Setter=ReleaseRoster::Setter;
                if(test==Case::MissedRefusal){
                    client.setter=Setter::RefuseUnreadable;
                    Require(followResult(arrival)==1&&client.restores==1,"refused setter with missed confirmation");
                    client.setter=Setter::Normal;
                    Require(followResult(arrival+200)==1&&held(arrival+399),"first missed confirmation owns the retry clock");
                    Put(gp+0x3c,0.f);
                    Require(followResult(arrival+450)<0&&!held(arrival+451)&&client.restores==1&&FullHealth(gp)==.5f,
                        "late recovery cannot retry 450 ms after missed confirmation");
                    guest.Link(0,false);continue;
                }
                client.setter=test==Case::Unreadable?Setter::Unreadable:test==Case::Changed?Setter::Changed:Setter::Refuse;
                Require(followResult(arrival)==1&&client.restores==1,"first correction attempted");
                client.setter=Setter::Normal;
                Put(gp+0x3c,0.f);
                if(test==Case::RetryHit){
                    seat(true);c.s.NpcAction({});poll(*host,server,hp,false);
                    send(*host,guest,true,arrival+100);
                    seat(false);c.s.NpcAction({});
                    attack.Put(0x40,.5f);attack.Put(0x18,0u);
                    gc::PhysicalBlow gun{};gun.incomingEvent=Address(attack.data);gun.incomingTarget=body;
                    auto* prior=gc::physicalBlow.Set(&gun);
                    NativeStrike(attack.data.data(),reinterpret_cast<void*>(body));
                    gc::physicalBlow.Set(prior);
                    Require(!FullHealth(gp)&&followResult(arrival+200)==1&&!FullHealth(gp)&&client.restores==1&&
                        held(releaseAt+1499)&&!held(releaseAt+1500),"higher serial before gun hit cannot retry or extend wait");
                }else if(test==Case::Unreadable){
                    Require(followResult(arrival+200)==1&&FullHealth(gp)==1&&client.restores==1,
                        "later read confirms the setter without a second write");
                }else if(test==Case::NoRetry){
                    Require(!held(releaseAt+1500)&&followResult(releaseAt+1600)<0&&client.restores==1,
                        "a no-op cannot extend the retry window");
                }else if(test==Case::Changed){
                    Require(held(arrival+1)&&followResult(arrival+200)==1&&FullHealth(gp)==0&&client.restores==1,
                        "different write is not overwritten by a blind retry");
                }else{
                    Require(FullHealth(gp)==.5f&&held(arrival+1)&&followResult(arrival+200)==1&&FullHealth(gp)==1&&
                        client.restores==2&&followResult(arrival+400)<0,"no-op retries and confirms once");
                }
            }
            guest.Link(0,false);continue;
        }
        if(!timeout)c.s.NpcAction({});
        const auto lost=now+(timeout?1601:101);
        Require(held(lost)&&held(lost+1499),"local release or expired evidence waits for host");
        seat(true);c.s.NpcAction({});
        poll(*host,server,hp,false);
        Require(FullHealth(hp)==1&&host->TrialAt(0).health==1,"release never debits the survivor");
        if(terminal){
            // Only the original partner finishes. The outside hit was already acknowledged.
            seat(true);gc::HealthHookImplementation(reinterpret_cast<void*>(hp),1,0,0,1,0,nullptr);
            c.s.NpcAction({});poll(*host,server,hp,Health(hp)==0);
            Require(!FullHealth(hp)&&host->TrialAt(0).killed,"owner's finishing blow kills");
        }
        seat(false);c.s.NpcAction({});
        if(timeout)Require(!held(lost+1500),"missing verdict permits stock at 1500 ms");
        const auto at=lost+(timeout?1510:1499);
        const auto verdict=send(*host,guest,true,at);
        if(terminal||timeout){
            Require(!held(at)&&followResult(at)<0&&!client.restores,"death or late result cannot raise HP");
            poll(guest,client,gp,Health(gp)==0);
            Require(guest.TrialAt(0).killed&&guest.TrialAt(0).peerKilled==terminal,"stock handles death or timeout");
        }else{
            Require(verdict.flags==ej::EnemyAlive&&verdict.partner==Owner::Free&&held(at),"living result waits for script");
            Require(followResult(at)==1&&FullHealth(gp)==FullHealth(hp)&&!held(at)&&client.restores==1,"one living correction");
            poll(guest,client,gp,false);
            Require(guest.TrialAt(0).alive&&guest.TrialAt(0).health==1&&host->TrialAt(0).alive,"both rosters alive at host HP");
            StartHealth(gp,0);
            Require(!held(at)&&followResult(at)<0&&!FullHealth(gp)&&client.restores==1,"no second raise");
        }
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
            };
            const auto lostAt=now+ej::PeerLostMs;
            follow(lostAt);
            Require(!link.connected&&session.PeerBoot()==202,"Hello expired with the same peer");
            c.s.NpcAction({});
            if(separate){
                poll(*host,server,hp,false);
                Require(FullHealth(hp)==1,"disconnect cannot spend the floor");
            }
            const auto back=lostAt+(separate?250:0);
            receive(back);follow(back);
            Require(link.connected&&version+2==en::scopeVersion&&host->TrialAt(0).alive,"same life after two link changes");
            server.now=back;poll(*host,server,hp,false);
            Require(FullHealth(hp)==1&&host->TrialAt(0).health==1,"no release debit on reconnect");
            poll(*host,server,hp,false);
            Require(host->TrialAt(0).alive&&FullHealth(hp)==1,"survivor stays at one after the gap");
        }
    }
    en::channel.LinkState(previous);native_join::shared.actorAllowed=allowed;
}
inline void InfectedGrab(impact_release_tests::Contact& c,unsigned seat){
    auto& f=c.s.f;
    f.SetAction(standalone::r97_melee::StandingStruggle,{27,0,117});
    f.definition[2]=standalone::r28_grab::GrabType;
    Put(Address(f.action)+0x1108,c.pair.defender.handle);
    Put(Address(f.action)+0x1118,mem::Seat(seat));
}
inline Id GuestCases(impact_release_tests::Contact& c,Id pool,gc::PhysicalBlow& hit){
    auto& guest=standalone::enemies::book;
    auto host=std::make_unique<ej::EnemyBook>();
    Roster poller;poller.now=GetTickCount64()-600;poller.reading.health=10;
    const auto id=c.pair.defender.id;
    const auto spawn=c.row.key.spawner;
    auto& registry=standalone::infected_archetype::registry;
    registry.Begin(c.scope);registry.Observe(c.scope,spawn,nr_runner::Sid("infected-stalker"));
    const auto refused=[&]{return SelectPair(c.pair.defender.handle,standalone::r97_melee::FreeSwingNeckSlice);};
    const h::Scope scope{101,202,116,1};
    const ej::Signer signer(r41_wound_tests::PairKey());
    for(auto* b:{&guest,host.get()}){
        b->Configure(b==&guest?ej::Role::Join:ej::Role::Host,true,ej::EnemyFollow::Off);
        b->HostAuthority(true);b->Link(scope.run,true);b->EnterStandaloneEncounter();
        if(b==&guest)StartGuestClock(guest);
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
    poller.now=GetTickCount64();
    guest.AfterStandaloneFrame(poller,ej::VmCallSite,1);
    auto row=guest.TrialAt(0);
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
    const auto check=[&](bool expected,int line){
        for(const auto& pin:standalone::retail::paired_death::Checks)
            if(gc::paired_hit::DeferDeath(body,pin.rva+12)!=expected)
                throw std::runtime_error("unexpected guest death decision at line "+std::to_string(line));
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
            "registered physical owner distinguishes a guest reaction at six HP");
        gc::physicalBlow.Set(prior);Put(hit.incomingEvent+8,mem::Seat(0));
    };
    // A fresh local physical pair still protects its reaction when the peer disagrees.
    // Waiting for a living correction separately requires a matching host page.
    strike();check(false,__LINE__);reaction(0,false);reaction(1,true);
    // Exercise the same script callback as a roster poll. A page may arrive
    // before the next death check, including across a short disconnect.
    const auto newCopy=[&]{
        guest.Link(0,false);guest.Link(scope.run,true);guest.EnterStandaloneEncounter();
        StartGuestClock(guest);
        Roster fresh;fresh.now=GetTickCount64();fresh.reading.health=poller.reading.health=10;
        guest.Spawned(spawn,88,id,fresh.now);
        publish(Owner::Guest,true);fresh.now=received;
        guest.AfterStandaloneFrame(fresh,ej::VmCallSite,1);
        row=guest.TrialAt(0);
        Require(row.alive&&guest.BoundGuest(id).peer,"fresh guest binding");
    };
    newCopy();c.Play(0,0);InfectedGrab(c,0);
    strike();check(true,__LINE__);reaction(1,true);
    newCopy();c.Play(0,0);strike();check(true,__LINE__);
    InfectedGrab(c,0);check(true,__LINE__);
    for(unsigned mode=0;mode<5;++mode){
        newCopy();c.Play(0,0);strike();
        if(mode!=0)check(true,__LINE__);
        Require(refused(),"zero refuses a new physical selection even during deferral");
        if(mode==4){guest.Link(scope.run,false);check(true,__LINE__);guest.Link(scope.run,true);}
        poller.reading.health=6.25f;
        publish(Owner::Free,true);
        c.s.NpcAction({});
        ReleaseRoster game;game.body=body;game.deathPool=pool;
        ej::EnemyReading sample{};sample.alive=true;
        const auto heldGeneration=c.pair.defender.handle.generation;
        if(mode==1)Put(body+0x94,heldGeneration+1);
        if(mode==2)Put(body+0x610,Id{});
        const auto kept=game.FollowMelee(row.slot,id,sample,received);
        if(mode==1)Put(body+0x94,heldGeneration);
        if(mode==2)Put(body+0x610,pool);
        const bool recover=mode>=3;
        Require(kept==recover&&game.restores==unsigned(recover)&&FullHealth(pool)==(recover?6.25f:0.f),
            "only a deferred death on the original actor and component may follow signed HP");
        Require(refused()!=recover,"selection reads corrected HP immediately without a latch");
        StartHealth(pool,0);
        Require(!game.FollowMelee(row.slot,id,sample,received+1)&&!FullHealth(pool),"one correction per fight");
    }
    newCopy();c.Play(0,0);
    for(auto page:{Owner::Guest,Owner::Unknown,Owner::Free}){
        publish(page,true);reaction(0,false);reaction(1,true);
    }
    publish(Owner::Guest,true);strike();check(true,__LINE__);
    publish(Owner::Unknown,true);check(true,__LINE__);
    publish(Owner::Free,true);check(true,__LINE__);
    strike();check(true,__LINE__);
    newCopy();
    publish(Owner::Guest,true);strike();check(true,__LINE__);
    publish(Owner::Unknown,true);publish(Owner::Guest,true);
    Require(wait(received)&&!wait(received+1500),"returning owner cannot restart the lost pair");
    strike();check(true,__LINE__);guest.Link(scope.run,false);check(true,__LINE__);
    guest.Link(scope.run,true);publish(Owner::Guest,true,0,400);check(true,__LINE__);
    Require(!wait(received+1500),"reconnect never restarts grace");
    publish(Owner::Guest,true,0,400);strike();
    Require(wait(received+1100)&&wait(received+1101)&&!wait(received+2601),"host sample age counts toward freshness");
    publish(Owner::Guest,true);
    strike();check(true,__LINE__);c.s.NpcAction({});check(true,__LINE__);c.Play(0,0);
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
    publish(Owner::Guest,true);strike();check(true,__LINE__);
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
    check(false,__LINE__);reaction(1,false);strike();check(false,__LINE__);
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
    check(true,__LINE__);standalone::finisher_presentation::ownsDeath=enabled;
    gc::activeGuest=false;check(false,__LINE__);gc::activeGuest=true;
    const auto event=hit.incomingEvent;
    newCopy();Put(event+0x18,0u);strike();check(false,__LINE__);
    Put(event+0x18,1u);Put(event+0x20,standalone::player_shots::PipeBombItem);strike();check(false,__LINE__);
    Put(event+0x20,h::SwitchbladeWeapon);strike();check(true,__LINE__);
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
    // This fixture restored ten directly before starting another attack.
    // Let the roster observe the recovery before reusing the same component.
    ReleaseRoster recovered;recovered.body=body;recovered.deathPool=pool;
    ej::EnemyReading healthy{};healthy.alive=true;healthy.health=10;
    Require(!recovered.FollowMelee(row.slot,id,healthy,received)&&!recovered.restores,"a recovered copy needs no raise");
    StartHealth(pool,0);check(false,__LINE__);strike();check(false,__LINE__);
    c.Play(0,0);strike();check(false,__LINE__);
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
    StartHealth(pool,10);recovered.FollowMelee(row.slot,id,healthy,received);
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
        check(page==Owner::Guest,__LINE__);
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
            else Require(result.pairedDebit&&hostWorld.protectedWrites==1&&!hostWorld.ordinary&&
                !hostWorld.admissions&&FullHealth(pool)==1,"host partner prevents outside finish");
        }
        gc::activeGuest=true;gc::activeHost=false;c.s.Performer(0);c.Play(0,0);StartHealth(pool,1);
    }
    strike();check(true,__LINE__);
    poller.body=hit.incomingTarget;poller.deathPool=pool;
    poller.reading.alive=false;poller.reading.killed=true;
    const auto death=publish(Owner::Unknown,true);
    Require(death.entries[0].flags==ej::EnemyDead&&guest.TrialAt(0).peerKilled,"signed death reached guest roster");
    StartHealth(pool,6.25f);Require(refused(),"bound host death outranks local positive health");StartHealth(pool,0);
    std::puts("PASS r638 deferred guest zero, 6.25 correction and signed host death before local debit");
    check(false,__LINE__);
    poller.reading.alive=true;poller.reading.killed=false;
    guest.AfterStandaloneFrame(poller,ej::VmCallSite,1);
    Require(poller.deaths==1&&Health(pool)==0,"only verified host death finishes the same guest copy");
    guest.Link(0,false);
    return poller.now;
}
inline void MotionPairs(){
    namespace m=standalone::enemy_motion;
    using Proof=m::MotionPair;
    for(bool host:{false,true})for(unsigned seat:{0u,1u}){
        impact_release_tests::Contact c(host,seat);
        const auto action=c.Play(0,seat);
        const auto& p=c.pair;const auto h=p.defender.handle;
        m::Actor a{{1,2,3,4},p.enemy.spawner,p.defender.id,p.defender.id,0,h.generation,m::Human,host,
                   p.defenderBody,h.slot,0,0,1};
        const auto read=[&]{return gc::paired_hit::MotionParticipants(a);};
        const auto result=read();
        Require(result.seat==(host==(seat==0)?Proof::Host:Proof::Guest)&&result.instance==action.instance&&
                result.move==action.name&&result.player==p.attacker.id&&!result.enemyFirst,"actual registered player and confirmed allocation");
        Put(action.instance+0x1108,h);Put(action.instance+0x1118,p.attacker.handle);
        Require(read().enemyFirst,"registered enemy attack retains role order");
        ++a.generation;Require(read().seat==Proof::Unknown,"no inherited pair on recycled handle");--a.generation;
        c.s.NpcAction({});Require(read().seat==Proof::Free,"verified release on null action");
    }
    std::puts("PASS r798 registered pair roles, host and guest owner, generation turnover and release");
}
inline void Run(){
    MotionPairs();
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
        {
            namespace gr=standalone::grab_replay;
            const auto savedScope=gr::peerScope.load(),savedPeer=gr::standingPeer.load();
            const bool enabled=gr::enabled,playback=gr::standingPlayback;
            gr::enabled=gr::standingPlayback=true;
            gr::peerScope=gr::standingPeer=standalone::enemies::scopeVersion.load();
            InfectedGrab(c,partner);
            attack.Put(8,mem::Seat(1-partner));StartHealth(pool,10);
            Require(reaction(),"outside melee interrupted a negotiated standing grab");
            strike(20);Require(FullHealth(pool)==1,"outside melee spent the last grabber HP");
            gr::peerScope=savedScope;gr::standingPeer=savedPeer;gr::enabled=enabled;gr::standingPlayback=playback;
            c.Play(0,partner);attack.Put(8,mem::Seat(0));
        }
        if(host){
            InfectedGrab(c,partner);
            attack.Put(8,mem::Seat(1-partner));StartHealth(pool,10);
            Require(!ph::Paired(ph::Registered(body,true))&&reaction(),"the patient protects the hold without owning the attack");
            strike(20);Require(FullHealth(pool)==1,"outside attack on a registered infected hold stays nonlethal");
            c.Play(0,partner);attack.Put(8,mem::Seat(0));
            std::array<Id,40> definition{};std::array<Id,10> descriptor{};
            definition[0]=standalone::r97_melee::BackHeadStabFinisher;
            definition[2]=nr_runner::Sid("melee-player-finisher-with-intro");
            descriptor[0]=Address(definition);Put(Address(descriptor)+24,c.pair.defender.handle);
            for(unsigned source:{0u,1u}){
                Put(Address(descriptor)+8,mem::Seat(source));
                Require(gate::Selection(Address(descriptor))==(source!=partner),"only the original partner can start a finisher");
            }
        }
        Put(pool+0x40,10);strike(4);
        Require(Health(pool)==6&&reaction()==(partner!=0),"only the outside strike skips its reaction");
        strike(20);Require(Health(pool)==(protectedLocal?1:0),"outside hit stops at one, owner finisher kills");
        if(host&&partner){
            // M188 had eight host no-debits. M192 had a 15 to 1 debit followed by eight more.
            for(float initial:{1.f,15.f}){
                StartHealth(pool,initial);
                if(initial>1)strike(15);
                const auto writes=sets;
                for(unsigned n=0;n<8;++n)strike(20);
                Require(Health(pool)==1&&writes==sets,"M188 and M192 repeated local hits cannot spend the last HP");
            }
            c.s.NpcAction({});
            Require(FullHealth(pool)==1,"release drops all excess damage");
            const auto pair=[&](unsigned who){
                c.s.Performer(who);c.Play(0,who);attack.Put(8,mem::Seat(1-who));
            };
            for(auto path:{Stock::SetAfter,Stock::NestedSet,Stock::Capped,Stock::RefuseSet}){
                pair(1);StartHealth(pool,10);stock=path;
                gc::originalHealth=&MeasuredWriter;measuredCalls=0;
                attack.Put(0x40,path==Stock::Capped?20.f:9.5f);
                if(path==Stock::NestedSet){
                    strike(9.5f);
                    Require(Nested(nullptr,reinterpret_cast<void*>(body))==74,"nested setter returned");
                }else Require(Strike(reinterpret_cast<void*>(event),reinterpret_cast<void*>(body))==73,"physical hit returned");
                gc::originalHealth=&Debit;c.s.NpcAction({});
                Require(measuredCalls==1&&FullHealth(pool)==1,"setter or cap keeps its stock result");
            }
            stock=Stock::Debit;attack.Put(0x40,h::SwitchbladeFinishAmount);
            for(unsigned first:{0u,1u}){
                StartHealth(pool,10);
                for(unsigned who:{first,1-first,first}){
                    pair(who);strike(20);
                    Require(FullHealth(pool)==1&&reaction(),"partner switch never releases prior damage");
                }
                c.s.NpcAction({});gc::SetHookImplementation(reinterpret_cast<void*>(pool),6);
                Require(FullHealth(pool)==6,"subsequent heal stands");
            }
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
            Require(!Health(pool),"stock setter keeps its exact zero");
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
        direct(nullptr,10);direct(&surviving,6);direct(&zero,0);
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
                world.protectedWrites==1-partner&&world.ordinary==partner,
                "host applies one signed hit and preserves the guest owner's lethal hit");
            if(!partner){
                p={};++e.serial;
                Require(gc::ResolveGuestMelee(e,p,world)==h::Result::Applied&&Health(pool)==1&&world.protectedWrites==1,
                    "a second guest strike at one is settled without a write");
                HostCases(world,e);
                for(bool miss:{false,true}){
                    StartHealth(pool,10);gc::hostResolver={};
                    unsigned credits{};
                    world.wound=[&](float,float){++credits;};
                    e.cause=h::Cause::StockMelee;e.amount=.625f;e.health={};
                    for(unsigned i=0;i<3;++i){
                        if(i==1)c.Play(0,0);else c.s.NpcAction({});
                        ++e.serial;p={};
                        world.missAfterDebit=miss&&i==1;
                        const auto result=gc::ResolveGuestMelee(e,p,world);
                        Put(pool+0x3c,0.f);
                        if(world.missAfterDebit)Require(p.issued&&p.melee.debitReturned&&!p.melee.readHealth&&!credits,
                            "a missed post-write read grants no damage credit");
                        Require(gc::hostResolver.Fraction(e,world.lastObservation)==(i==0?.625f:i==1?.25f:.875f),
                            "fraction commits independently of readback");
                        Require(result==(world.missAfterDebit?h::Result::Refused:h::Result::Applied)&&FullHealth(pool)==(i?9.f:10.f),
                            "stock contacts use one whole-point tally across a fight");
                    }
                    Require(gc::hostResolver.Fraction(e,world.lastObservation)==.875f,"three contacts leave seven eighths");
                    Require(!credits,"a protected debit never seeds ordinary death recovery");
                    world.wound={};
                    strike(8);Require(FullHealth(pool)==1,"ordinary eight leaves the stock survivor");
                }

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
    std::puts("PASS r796 a verified infected hold keeps its patient and protects the last point on either seat");
    std::puts("PASS r623 S23 a verified new fight before correction gets its own wait and a repeat hit keeps the old cutoff");
    std::puts("PASS r623 S22 missed setter readback starts the 400 ms limit and successful writes confirm once");
    std::puts("PASS r609 B34 failed HP before or after authentication retries once readable and expires at 400 ms");
    std::puts("PASS r609 stalled receive stops delaying stock at 1750 ms without moving the receipt cutoff");
    std::puts("PASS r609 B35 ambiguous seats, handles, bodies, generations, actions and rows never release the pair");
    std::puts("PASS r609 S20 final HP and serial checks reject worker damage, matching HP after damage and missed damage");
    std::puts("PASS r609 S21 only a distinct verified fight gets a second correction on the same life");
    std::puts("PASS r609 B31 disabled roster poll keeps ten at 1512 ms and lowers to six at 1496 ms");
    std::puts("PASS r609 B32 queued read survives both stock checks before authentication and bad signature grants no HP");
    std::puts("PASS r609 B33 duplicate row cannot release the original pair or raise half before the follow-up");
    std::puts("PASS r609 S19 gun and unobserved HP change invalidate the first correction without extending expiry");
    std::puts("PASS r609 B29 direct read at 1510 expires and idle read at 1495 survives authentication at 1505");
    std::puts("PASS r609 B30 same-owner refresh during poll keeps the hold and measures half to zero");
    std::puts("PASS r609 S18 higher serial before a gun hit cannot overwrite the hit on retry");
    std::puts("PASS r609 B26 timely receipt survives later polls, newest page wins and late HP is ignored");
    std::puts("PASS r609 B27 two outer strikes share one hold, gun keeps deadline and recycled life stays stock");
    std::puts("PASS r609 B28 missed post-debit read retains one quarter without credit and the ordinary eight leaves one");
    std::puts("PASS r609 S17 no-op retries within the window, missed read confirms once and later writes survive");
    std::puts("PASS r609 B19 same-life reconnect follows signed 6.25 once, no unheld or recycled copy");
    std::puts("PASS r609 B21 accepted and nested setters, caps and healing stay stock");
    std::puts("PASS r609 B22 both partner orders discard excess without a release kill");
    std::puts("PASS r609 B23 refused six leaves the floor and no release debit");
    std::puts("PASS r609 B18 signed release restores one deferred survivor once and owner kill retires both");
    std::puts("PASS r609 B18 stale and local release time out at 1500 ms and refuse late HP");
    std::puts("PASS r609 B25 free paired free contacts retain seven eighths and survive the ordinary eight");
    std::puts("PASS r609 B15 fresh through 5500 ms, stale plus 1500 ms and bounded reconnect");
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
    std::puts("PASS r609 both host partner orders block a second finisher and both seats skip outside reactions");
    std::puts("PASS r609 owner finisher, gun, explosive, stale record and first free hit retain ordinary damage");
    std::puts("PASS r609 health-only ready and changing, late knife before admission, competing HP and writer checks");
    std::puts("PASS r609 B20 B24 first and refreshed wounds keep two-second recovery in both notice orders");
    std::puts("PASS r609 unowned write cannot cross release, verified finish survives stale partner page");
    std::puts("PASS r609 signed guest debit settles once at the host, including a repeat at one HP");
    std::puts("PASS r609 direct NPC response keeps dry and four-point knife contacts and stock zero setter");
}
}
