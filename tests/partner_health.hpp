// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/partner_health.hpp"
#include "../src/partner_ownership.hpp"
#include "../src/coop_death_scene.hpp"
#include "revive_transport.hpp"
#include <stdexcept>
#include <iostream>

namespace partner_health_tests {
namespace health=standalone::partner_health;
namespace revive=standalone::coop_revive;
using health::Operation;
inline void Require(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}
inline void MissingTask(){
    namespace life=standalone::partner_ownership;
    using life::Action;
    struct Handle {std::uintptr_t slot{};unsigned generation{};bool operator==(const Handle&)const=default;};
    struct Place {unsigned node{},sub{},start{};bool operator==(const Place&)const=default;};
    const Handle owner{8,11},copy{16,27};
    const Place encounter{11,12,13};
    const auto step=[&](Place place,Handle local,bool leaving=false,bool hub=false,unsigned ticket=77){
        return life::Decide(true,leaving,hub,ticket,77,13,0,local,owner,true,place,encounter);
    };
    Require(step(encounter,owner)==Action::Publish&&step({},owner)==Action::Keep&&
            step({},{})==Action::Keep&&step(encounter,owner)==Action::Publish,"missing task retired live body");
    Require(step({},owner,true)==Action::Clear&&step({},owner,false,true)==Action::Clear&&
            step({},owner,false,false,78)==Action::Clear&&step({},{8,12})==Action::Clear,"transition kept old authority");
    const auto gone=[&](unsigned generation,unsigned flags,bool missing,bool moving){
        unsigned reads{};
        return life::Removed(copy,128,[&](std::uintptr_t address,auto& value){
            if constexpr(std::is_same_v<std::remove_reference_t<decltype(value)>,Handle>)return false;
            else {
            if(missing)return false;
            if(address==24)value=static_cast<std::remove_reference_t<decltype(value)>>(++reads==2&&moving?80:64);
            else if(address==64+0x94)value=static_cast<std::remove_reference_t<decltype(value)>>(generation);
            else if(address==64+0x0c)value=static_cast<std::remove_reference_t<decltype(value)>>(flags);
            else return false;
            return true;
            }
        });
    };
    Require(!gone(27,0,false,false)&&!gone(27,1,true,false)&&!gone(28,0,false,true)&&
            gone(28,0,false,false)&&gone(27,1,false,false),"read miss, relocation or verified removal confused");
    std::cout<<"PASS r527 task miss and recovery retain ownership until verified retirement, replacement or travel\n";
}
inline void RetainedWrite(){
    namespace mem=native_join::native;
    namespace anim=standalone::animation;
    namespace native=standalone::coop_revive_health;
    namespace feedback=standalone::player_feedback;
    using Ptr=std::uintptr_t;
    // Use the real handle resolver, seat reader, retained record and write
    // check on local storage. No stock methods are invoked.
    struct Body {
        std::array<Ptr,0x5530/sizeof(Ptr)> words{};
        Ptr Address(){return reinterpret_cast<Ptr>(words.data());}
        Ptr& At(unsigned offset){return words[offset/sizeof(Ptr)];}
    } local,a,b,primary,secondary,other,spare;
    mem::Handle seats[2]{};
    Ptr slots[2][2]{{0,local.Address()},{0,a.Address()}};
    const auto savedBase=mem::game;
    const auto savedProof=anim::retained.load();
    const auto savedHit=native::partnerHitId;
    const auto savedAttempt=native_join::shared.actorAttempt.exchange(7);
    const auto savedAllowed=native_join::shared.actorAllowed.exchange(true);
    mem::game=reinterpret_cast<Ptr>(seats)-0x41227b0;
    for(unsigned i=0;i<2;++i)seats[i]={reinterpret_cast<Ptr>(slots[i]),11u+i,0};
    for(Body* body:{&local,&a,&b}){
        const unsigned seat=body==&local?0u:1u;
        body->At(0)=mem::game+native::PlayerTable;
        body->At(0x80)=seats[seat].slot;
        body->At(0x90)=Ptr(seats[seat].generation)<<32;
        body->At(0xc0)=seat?nr_runner::Sid("player-2"):nr_runner::Sid("player");
        body->At(0x5528)=seat;
    }
    for(Body* pool:{&primary,&secondary,&other,&spare}){
        pool->At(0)=mem::game+standalone::guest_combat::HealthVtable;
        pool->At(0x40)=100;
    }
    local.At(0x610)=other.Address();
    for(Body* body:{&a,&b}){
        body->At(0x610)=primary.Address();
        body->At(0x2010)=secondary.Address();
    }
    using Action=standalone::actors::PartnerMode;
    anim::Place place{};place.node=1;place.sub=2;place.start=3;
    auto proof=std::make_shared<const anim::Ownership>(seats[0],seats[1],place,7,41);
    anim::retained.store(proof);
    namespace manager=standalone::actors;
    unsigned calls{};
    bool signedDeath{},wrongName{},loseSeat{},loseRead{},refuse{},afterWrite{};
    const auto set=[](Body& pool,health::Mode mode){
        pool.At(0x70)=(Ptr(mode.minimum)<<32)|unsigned(mode.code);pool.At(0x78)=mode.applies;
    };
    namespace shots=standalone::player_shots;
    namespace death=standalone::coop_death;
    shots::Channel bindings;
    death::Channel signedScene;
    nr_enemy::Link link{1,2,3,4,100,true,true,true};
    bool useBindings=false;
    auto service=[&](Action action,const anim::OwnershipPtr& identity){
        if(action==Action::Removal)Require(!identity&&!anim::retained.load(),"removal republished hit authority");
        afterWrite=false;
        return native::UpdateMode(action,[&](Ptr){return wrongName?local.Address():slots[1][1];},
            [&](Ptr address,health::Mode desired){
                auto& actor=slots[1][1]==a.Address()?a:b;
                Require(address!=other.Address()&&(address==actor.At(0x610)||address==actor.At(0x2010)),
                    "command escaped current partner pools");
                ++calls;if(refuse)return false;
                set(address==secondary.Address()?secondary:address==primary.Address()?primary:spare,desired);
                afterWrite=true;if(loseSeat)slots[1][1]=0;
                return true;
            },[&](const auto& pair){return useBindings?pair.Released(signedScene,bindings,link):signedDeath;},identity,[&](Ptr pool){
                return afterWrite&&loseRead?health::Mode{}:native::BaseMode(pool);
            });
    };
    const auto update=[&](Action action=Action::Refresh){return service(action,anim::retained.load());};
    set(primary,{0,7,0});set(secondary,{4,2,0});set(spare,{0,1,0});
    wrongName=true;update();wrongName=false;
    ++seats[1].generation;update();--seats[1].generation;
    a.At(0x5528)=0;update();a.At(0x5528)=1;
    a.At(0)=0;update();a.At(0)=mem::game+native::PlayerTable;
    local.At(0x2010)=primary.Address();update();local.At(0x2010)=secondary.Address();update();
    local.At(0x2010)=0;a.At(0x2010)=other.Address();update();a.At(0x2010)=secondary.Address();
    Require(!calls&&!other.At(0x70),"stale identity, enemy or physical pool touched");
    update();update();
    Require(calls==2&&native::BaseMode(primary.Address())==health::CannotDie&&
        native::BaseMode(secondary.Address())==health::CannotDie,"both current components or idempotence");
    slots[1][1]=0;update();
    slots[1][1]=b.Address();a.At(0x610)=a.At(0x2010)=0;update();
    Require(calls==2,"unchanged pool written on relocation");
    b.At(0x610)=spare.Address();update();
    Require(calls==3&&native::BaseMode(spare.Address())==health::CannotDie,"replacement pool missed");
    const auto mode=native::BaseMode(spare.Address());
    const auto debit=[&](int amount,bool force){
        native::DamageProtection rules{mode.code,mode.minimum,mode.applies!=0,false,force};
        return (std::max)(rules.HoldsFloor()?rules.floor:0,100-amount);
    };
    Require(debit(1,false)==99&&debit(2000,false)==1&&debit(2000,true)==0,"stock hit 92 replay");
    feedback::HitFrame hit{};hit.body=a.Address();hit.id=92;hit.partnerLife=41;hit.owner=feedback::Owner::Partner;
    Require(feedback::activeHit.Prepare(),"hit fiber");
    native::partnerHitId=&feedback::PartnerHit;
    struct Probe {Body* pool{};Ptr caller{};} probe{&spare};
    const auto& callers=native::floorPins::KillReturns;
    Require(std::find(callers.begin(),callers.end(),0xb7d56f)!=callers.end(),"no-animation kill missing");
    for(std::size_t i=0;i<=callers.size();++i){
        const bool kill=i!=0;
        probe.caller=kill?callers[i-1]:0;spare.At(0x40)=100;
        health::journal.Update([](health::Evidence& e){
            e={};e.current={45958,41,12,31751,false,true,GetTickCount64(),31751};
        });
        feedback::activeHit.Within(&hit,[](void* arg){
            auto& test=*static_cast<Probe*>(arg);
            const auto pool=test.pool->Address();
            native::PartnerWrite response(pool,2000,Operation::Reaction,0,0,0,-1,nullptr);
            native::PartnerWrite write(pool,test.caller?0.f:2000.f,test.caller?Operation::Set:Operation::Debit,
                0,0,mem::game+test.caller,test.caller?-1:1,nullptr);
            Require(write.record.hit==92&&!feedback::PartnerHit(42).number,"hit crossed lives");
            test.pool->At(0x40)=0;
        },&probe);
        const auto json=health::journal.Status();
        Require(json.find("\"hit\":92,")!=json.npos&&json.find("\"primary\":[100,0]")!=json.npos&&
            json.find("\"callerRva\":"+std::to_string(probe.caller)+",")!=json.npos&&
            json.find(kill?"explicit stock kill":"forced debit")!=json.npos,"zero trace lost writer or hit");
    }
    for(int second:{0,1}){
        health::journal.Update([](health::Evidence& e){
            e={};e.current={45958,41,12,31751,false,true,GetTickCount64(),31751};
        });
        spare.At(0x40)=100;
        {
            native::PartnerWrite debitTrace(spare.Address(),100,Operation::Debit,0,92,0,0,
                [](Ptr,health::Route& r){r.effective=1;r.effectiveApplies=0;},1,second);
            spare.At(0x40)=0;
        }
        const auto json=health::journal.Status();
        const auto flags=std::string("\"effectiveApplies\":0,\"secondFlag\":")+std::to_string(second)+
            ",\"modeApplies\":"+std::to_string(!second);
        Require(json.find(flags)!=json.npos,"missing debit applicability");
    }
    std::puts("PASS r536 debit flag distinguishes selected mode bit from per-hit applicability");
    Require(std::string_view(health::RouteName(Operation::Set,0,-1,false))=="zero setter, origin unconfirmed",
            "unproven kill caller");
    health::journal.Update([](health::Evidence& e){e={};});
    // No inner debit or setter. The outer response sampled only the primary.
    const auto previousCache=native::partnerComponent.exchange(spare.Address());
    spare.At(0x40)=0;secondary.At(0x40)=5;
    health::journal.Update([](health::Evidence& e){e.current={50,41,12,100,false,true,GetTickCount64(),100};});
    {
        native::PartnerWrite outer(spare.Address(),std::numeric_limits<float>::quiet_NaN(),Operation::Reaction,
            b.Address(),93,0,-1,[](Ptr,health::Route& route){
                route.base={4,7,1};route.effective=4;route.effectiveApplies=1;route.expires=500;
            });
        Require(outer.record.route.base.code==4,"outer reaction did not sample primary");
        secondary.At(0x40)=0;
    }
    const auto reaction=health::journal.Status();
    for(const auto token:{"\"firstZero\":null,\"firstLastLivePoolLost\":{","\"hit\":93,","\"cachedMatch\":false",
            "\"baseMode\":-1,\"minimum\":-1,\"baseApplies\":-1","\"effectiveMode\":-1,\"effectiveApplies\":-1",
            "\"temporaryUntil\":-1","\"primary\":[0,0],\"secondary\":[5,0]"})
        Require(reaction.find(token)!=reaction.npos,token);
    Require(reaction.find("\"component\":"+std::to_string(secondary.Address())+",")!=reaction.npos,"wrong outer component");
    std::cout<<"PASS r530 outer reaction retains hit 93 and attributes secondary loss without borrowing primary mode\n";
    native::partnerComponent=previousCache;secondary.At(0x40)=100;
    health::journal.Update([](health::Evidence& e){e={};});
    spare.At(0x40)=1;
    update();update();Require(calls==3,"down or revive cleared floor");
    const auto is=[](Body& pool,health::Mode mode){return native::BaseMode(pool.Address())==mode;};
    const auto fresh=[&]{
        anim::retained.store(std::make_shared<const anim::Ownership>(seats[0],seats[1],place,7,42));
        signedDeath=false;
    };
    for(bool terminal:{true,false}){
        fresh();b.At(0x610)=primary.Address();set(primary,{0,7,0});update();
        b.At(0x610)=spare.Address();set(spare,{0,1,0});update();
        signedDeath=terminal;
        Require(update(terminal?Action::Refresh:Action::Detach)&&is(spare,health::PlayerDefault)&&
            is(secondary,health::PlayerDefault)&&is(primary,health::CannotDie),"B imported A settings or touched detached A");
        if(terminal){
            signedDeath=false;update();Require(is(spare,health::PlayerDefault),"finished life rearmed");
        }
    }
    fresh();b.At(0x610)=primary.Address();set(primary,{4,5,0});update();
    b.At(0x610)=spare.Address();set(spare,{2,6,1});update();
    death::Channel observer;
    const death::Key key{1,2,3,4,{5,6},{7,8},revive::Cause::GuestOut};
    observer.Begin(key,true,100);
    signedDeath=true;Require(update()&&is(spare,health::PlayerDefault),"B at verdict");
    b.At(0x610)=primary.Address();refuse=true;
    death::Message sample{key,death::Kind::Sample,1,20,{}};
    sample.frame.body=sample.frame.camera=true;sample.frame.victim.pose.rotation={0,0,0,1};
    sample.frame.shot={{{2,3,4},{0,0,0,1}},68};
    const auto packet=death::Encode(sample);
    Require(observer.Receive(packet,120,[](auto,auto){return true;})&&observer.State().frame.body&&
        observer.Render({},120,true)&&!update()&&is(primary,health::CannotDie)&&
        death::NextResult(observer.State(),120)==death::ResultStep::Notify,"A refusal delayed signed motion or result");
    refuse=false;Require(update()&&is(primary,health::PlayerDefault),"next frame cleanup missed A");
    std::cout<<"PASS r530 release on B uses player defaults and returning A never gates signed body, camera or results\n";

    fresh();b.At(0x2010)=0;loseSeat=true;
    Require(!update(),"lost seat after write verified");
    loseSeat=false;slots[1][1]=b.Address();Require(update()&&is(primary,health::CannotDie),"lost seat recovery");
    loseRead=true;Require(!update(Action::Detach),"missing readback verified");
    loseRead=false;Require(update(Action::Detach)&&is(primary,health::PlayerDefault),"readback recovery");
    for(bool flag:{false,true})for(bool applies:{false,true})for(bool second:{false,true}){
        native::DamageProtection selective{2,5,applies||!second,false,false,flag};
        native::DamageProtection immunity{4,1,applies||!second,false,false,flag};
        native::DamageProtection higher{1,7,applies||!second,false,false,flag};
        Require(selective.HoldsFloor()==flag&&health::SelectiveGap(2,5,0,flag)==!flag&&
            immunity.IgnoresDamage()==(applies||!second)&&higher.HoldsFloor()==(applies||!second),
            "stock applicability or selective protection misreported");
    }
    for(health::Mode modeBefore:{health::Mode{4,1,0},health::Mode{1,7,0},health::Mode{2,5,1},health::Mode{4,1,1}}){
        set(primary,modeBefore);update();Require(is(primary,health::CannotDie),"remote copy did not converge");
        set(primary,health::PlayerDefault);update();Require(is(primary,health::CannotDie),"stock clear blocked refresh");
    }
    set(primary,{4,1,1});update();set(primary,{0,1,0});slots[1][1]=a.Address();a.At(0x610)=primary.Address();
    update();Require(is(primary,health::CannotDie),"stock clear and relocation blocked refresh");
    slots[1][1]=b.Address();b.At(0x2010)=secondary.Address();
    const auto vmMiss=native::modeNoVm.load(),nameMiss=native::modeNoIdentity.load(),attempts=native::modeAttempts.load();
    Require(!native::PartnerMode(nullptr,Action::Refresh,anim::retained.load()),"missing VM accepted");
    wrongName=true;update();wrongName=false;
    Require(native::modeNoVm==vmMiss+1&&native::modeNoIdentity==nameMiss+1&&native::modeAttempts==attempts,
        "identity or VM miss counted as command");
    std::cout<<"PASS r530 both applicability inputs, selective flag, stock clear and relocation refresh with distinct misses\n";

    const auto oldCallback=manager::partnerMode;
    const auto oldOwned=manager::owned,oldLocal=manager::ownerLife,oldCleanup=manager::cleanupOnly;
    const auto oldTicket=manager::ownedTicket,oldLook=manager::ownedLook;
    const auto oldPlace=manager::ownedPlace;
    const auto oldRetiring=manager::retiring,oldAttempted=manager::attempted;
    const auto oldDeparting=manager::departing.exchange(false);
    const auto oldPresent=native_join::shared.actorPresent.load();
    manager::partnerMode=[](void* vm,Action action,const anim::OwnershipPtr& id){
        return (*static_cast<decltype(service)*>(vm))(action,id);
    };
    const auto own=[&]{
        manager::owned=seats[1];manager::ownerLife=seats[0];manager::ownedTicket=7;manager::ownedPlace=place;
        manager::retiring=false;manager::departing=false;native_join::shared.actorAllowed=true;
        manager::attempted=true;manager::cleanupOnly={};anim::Retain();
        manager::RetainPair(&service,seats[0],seats[1],place,7);
        set(primary,health::CannotDie);set(secondary,health::CannotDie);
    };
    own();useBindings=true;
    shots::Context context{};context.link=link;context.place=place;context.scene=native_join::Scene::Encounter;
    context.rules=1;context.localLook=2;context.remoteLook=3;context.peerIncarnation=49;
    const shots::BodyPair bodies{{seats[0].slot,local.At(0xc0),seats[0].generation},
                                {seats[1].slot,b.At(0xc0),seats[1].generation}};
    bindings.SetContext(context,100);bindings.SetBodies(bodies,100);
    const auto before=bindings.BoundBodies();
    Require(before.bodies==bodies&&before.incarnation,"missing initial shot binding");
    auto verdict=key;verdict.bodies={before.incarnation,49};
    // Exercise a hold before the verdict, independently of the scene-first case.
    {
        shots::Channel held;
        held.SetContext(context,100);held.SetBodies(bodies,100);
        auto pending=key;pending.bodies={held.BoundBodies().incarnation,49};
        held.SetBodies({},101);
        death::Channel later;later.Begin(pending,true,102);
        native::CurrentCopy pair{anim::retained.load(),native::ReadSeat(0),native::ReadSeat(1)};
        Require(pair.Released(later,held,link),"hold before verdict lost the signed pair");
        auto changed=context;++changed.place.sub;held.SetContext(changed,103);
        Require(!pair.Released(later,held,link),"room change retained cleanup proof");
    }
    signedScene.Begin(verdict,true,101);
    const auto signedLife=anim::retained.load();
    slots[1][1]=0;manager::RefreshPair(&service);
    Require(signedLife->terminal&&is(primary,health::CannotDie),"gap lost signed life or wrote to missing body");
    bindings.SetBodies({},102);
    Require(!bindings.BoundBodies().bodies,"render gap did not unbind");
    slots[1][1]=b.Address();bindings.SetBodies(bodies,103);
    Require(bindings.BoundBodies().incarnation!=before.incarnation,"same-seat rebind reused body number");
    manager::RefreshPair(&service);manager::RefreshPair(&service);
    Require(is(primary,health::PlayerDefault)&&is(secondary,health::PlayerDefault),"signed generation rearmed after rebind");
    // The stock manager can also forget the actor during the gap. Only
    // cleanup survives that path, with no new render or hit publication.
    for(bool changed:{false,true}){
        own();slots[1][1]=0;manager::ForgetOwned();bindings.SetBodies({},104);
        const auto pending=manager::cleanupOnly;
        Require(!anim::retained.load()&&pending==seats[1]&&manager::attempted,"lost cleanup or spawn latch");
        slots[1][1]=b.Address();
        if(changed){++seats[1].generation;b.At(0x90)=Ptr(seats[1].generation)<<32;}
        auto rebound=bodies;rebound.remote.generation=seats[1].generation;
        bindings.SetBodies(rebound,105);manager::RefreshPair(&service);
        Require(!manager::cleanupOnly.slot&&!anim::retained.load()&&!manager::owned.slot&&manager::attempted&&
            is(primary,changed?health::CannotDie:health::PlayerDefault)&&is(secondary,changed?health::CannotDie:health::PlayerDefault),
            "forgotten actor cleanup crossed generations or rearmed");
    }
    std::cout<<"PASS r530 signed cleanup survives a real binding gap and new body number without crossing generations\n";
    useBindings=false;signedDeath=false;
    for(bool travel:{false,true}){
        own();slots[1][1]=0;manager::departing=travel;native_join::shared.actorAllowed=travel;
        manager::ForgetOwned();manager::RefreshPair(&service);
        Require(manager::cleanupOnly==seats[1]&&!anim::retained.load(),"short gap republished or lost reset");
        slots[1][1]=b.Address();manager::RefreshPair(&service);
        Require(!manager::cleanupOnly.slot&&!manager::owned.slot&&!anim::retained.load()&&
            is(primary,health::PlayerDefault)&&is(secondary,health::PlayerDefault),"missed cleanup on return");
    }
    own();set(secondary,{4,5,1});manager::ResetBeforeRemoval(&service);
    Require(!anim::retained.load()&&is(primary,health::PlayerDefault)&&is(secondary,{4,5,1}),"independent mode reset");
    own();primary.At(0)=0;manager::ResetBeforeRemoval(&service);
    Require(!manager::cleanupOnly.slot&&!anim::retained.load()&&!other.At(0x70),"unreadable health delayed removal");
    primary.At(0)=mem::game+standalone::guest_combat::HealthVtable;
    std::cout<<"PASS r530 unpair and travel preserve only the returning generation reset without hit publication\n";
    manager::retiring=oldRetiring;manager::departing=oldDeparting;manager::attempted=oldAttempted;
    manager::partnerMode=oldCallback;manager::owned=oldOwned;manager::ownerLife=oldLocal;
    manager::ownedPlace=oldPlace;manager::ownedTicket=oldTicket;manager::ownedLook=oldLook;manager::cleanupOnly=oldCleanup;
    native_join::shared.actorPresent=oldPresent;
    anim::retained.store(savedProof);native::partnerHitId=savedHit;
    mem::game=savedBase;native_join::shared.actorAttempt=savedAttempt;native_join::shared.actorAllowed=savedAllowed;
    std::cout<<"PASS r530 hit 92 from 100 distinguishes forced debit and explicit kill across relocation\n";
}
inline void CommittedWipe(){
    namespace death=standalone::coop_death;
    namespace manager=standalone::actors;
    const auto sign=[](revive::Bytes bytes){
        std::array<std::uint8_t,32> mac{};
        for(std::size_t i=0;i<bytes.size();++i)mac[i%32]=std::uint8_t(mac[i%32]*17+bytes[i]);
        return mac;
    };
    const auto savedAttempt=manager::attempted;
    const auto savedOwned=manager::owned;
    const auto savedOwner=manager::ownerLife;
    const auto savedPlace=manager::ownedPlace;
    const auto savedTicket=manager::ownedTicket,savedLook=manager::ownedLook;
    const auto savedPresent=native_join::shared.actorPresent.load();
    const auto savedRetiring=manager::retiring;
    for(bool lateReceipt:{false,true}){
        r249_revive_transport_tests::Pair<decltype(sign)> p(sign);
        p.Ready();p.Knock(p.guest);p.dropReceipt=1000;p.Run(revive::InitialBleedMs+600);
        const auto waiting=p.host.See(p.at);
        const auto committed=death::From(waiting);
        Require(committed.Valid()&&!waiting.terminal&&!waiting.localDown&&committed.cause==revive::Cause::GuestOut,
            "standing host did not wait for the exhausted guest receipt");
        death::Channel observer;
        manager::attempted=true;manager::retiring=false;
        manager::owned={0x10000,17,0};
        manager::ForgetOwned();
        Require(!manager::owned.slot&&manager::attempted&&observer.Active()==death::Mode::Idle,
            "withdrawal admitted a replacement before scene start");
        // Neither order may change the physical owner or introduce a new body number.
        const auto original=p.host.physical;
        if(lateReceipt){
            p.Run(1500);p.host.matched=false;p.at+=25;p.host.Frame(p.at);
            Require(!p.host.See(p.at).terminal&&death::From(p.host.See(p.at))==committed,"empty room lost commitment");
            p.host.matched=true;p.host.Frame(p.at);
            Require(p.Read(p.host,p.guest.last),"delayed receipt rejected");
        }else{
            p.host.matched=false;p.at+=3600;p.host.Frame(p.at);
        }
        auto terminal=p.host.See(p.at);
        Require(terminal.terminal&&death::From(terminal)==committed&&p.host.physical==original&&manager::attempted,
            "withdrawal lost signed verdict or replaced body");
        observer.Begin(death::From(terminal),true,p.at);
        death::Message event{committed,death::Kind::Sample,1,20,{}};
        event.frame.camera=event.frame.body=true;event.frame.victim.pose.rotation={0,0,0,1};
        event.frame.shot={{{2,3,4},{0,0,0,1}},68};
        auto packet=death::Encode(event);
        const auto mac=sign(revive::Bytes(packet).first(death::Payload));
        std::copy(mac.begin(),mac.end(),packet.begin()+death::Payload);
        Require(observer.Receive(packet,p.at+20,[&](auto data,auto tag){
            const auto expected=sign(data);return std::equal(expected.begin(),expected.end(),tag.begin());
        })&&observer.Render({},p.at+20,true)&&!manager::owned.slot&&manager::attempted,
            "delayed sample found a replacement or could not advance");
        // Counterfactual transport order. Inject the forbidden new body number
        // through the real room binder, once before and once after scene start.
        r249_revive_transport_tests::Pair<decltype(sign)> control(sign);
        control.Ready();control.Knock(control.guest);control.dropReceipt=1000;
        control.Run(revive::InitialBleedMs+600);
        const auto first=death::From(control.host.See(control.at));
        death::Channel prior;
        if(lateReceipt){
            Require(control.Read(control.host,control.guest.last)&&control.host.See(control.at).terminal,"control receipt");
            prior.Begin(first,true,control.at);
        }
        ++control.host.room.bodies[0];control.host.Frame(control.at);
        const auto changed=control.host.See(control.at);
        Require(first.Valid()&&changed.terminal&&!death::From(changed).Valid()&&
            control.host.physical==original&&(lateReceipt?prior.State().key==first:prior.Active()==death::Mode::Idle),
            "changed body did not reproduce the pre-scene and post-scene hazards");
    }
    manager::attempted=savedAttempt;manager::retiring=savedRetiring;
    manager::owned=savedOwned;manager::ownerLife=savedOwner;manager::ownedPlace=savedPlace;
    manager::ownedTicket=savedTicket;manager::ownedLook=savedLook;native_join::shared.actorPresent=savedPresent;
    std::cout<<"PASS r530 successful attempt stays latched through committed wipe receipt delay, timeout and both rebind orders\n";
}
inline void Run(){
    MissingTask();
    CommittedWipe();
    RetainedWrite();
    for(bool host:{false,true}){
        revive::View view{};
        auto& room=view.deathRoom;
        room.link={51,52,3,1,42,true,host,true};room.generation=9;room.bodies={99,100};
        view.terminal=true;
        const auto authorized=[&]{return health::OwnerTerminal(standalone::coop_death::From(view),room.link,room.bodies);};
        Require(!authorized(),"uncommitted local terminal");
        view.deathVerdict.episodes={91,92};
        view.deathVerdict.cause=host?revive::Cause::HostOut:revive::Cause::GuestOut;
        Require(!authorized(),"physical death authorized a partner death");
        view.deathVerdict.cause=host?revive::Cause::GuestOut:revive::Cause::HostOut;
        Require(authorized(),"signed partner terminal ignored");
        auto foreign=room.link;++foreign.joinBoot;
        Require(!health::OwnerTerminal(standalone::coop_death::From(view),foreign,room.bodies),"foreign signed room");
        for(unsigned i:{0u,1u}){
            auto replaced=room.bodies;++replaced[i];
            Require(!health::OwnerTerminal(standalone::coop_death::From(view),room.link,replaced),"replacement inherited verdict");
        }
        view.deathVerdict.cause=revive::Cause::BothDown;
        Require(authorized(),"signed team terminal ignored");
        view.deathVerdict={};view.terminal=false;view.remoteDown=true;view.remoteEpisode=92;
        Require(!authorized(),"down licensed local death");
        view.remoteDown=false;Require(!authorized(),"revive licensed local death");
    }
    std::cout<<"PASS r530 only matching partner or team death releases the floor, down and revive retain it\n";
    health::Journal journal;
    journal.Update([](health::Evidence& e){
        const health::Pools before{30,31,100,12},after{30,31,0,0};
        const health::Write hit{92,30,20,before,after,2000,"debit","unverified encounter"};
        e.current={45958,11,186711,31751,false,false,42409400,31751};
        e.Lost(11,186711,1,hit);
        e.current.live=true;
        e.Lost(11,186710,2,hit);
        e.Lost(11,186711,42409453,hit);
        e.Lost(11,186711,42409454,hit);
        e.Placement(11,186711,++health::eventOrder,45959,31752,"AliveAtFrame refused");
        e.Placement(11,186711,++health::eventOrder,45960,31753,"placed");
        e.Visibility(false,false,3,100,"none",false);
        e.Visibility(true,true,4,100,"none",false);
        e.Visibility(true,false,42409455,1234,"stock HUD root visibility",false);
        e.Visibility(true,false,42409999,5678,"stock HUD cleanup",true);
    });
    const auto json=journal.Status();
    for(const auto word:{"\"hit\":92,","\"frame\":45958,","\"tick\":42409453,","\"generation\":186711,",
          "\"ownerSequence\":31751,","\"cachedMatch\":false","\"primary\":[100,0]","\"secondary\":[12,0]",
          "\"debit\":2000,","\"decision\":\"unverified encounter\"","\"nextFrame\":45959,","\"nextSequence\":31752,",
          "\"nextPlacement\":\"AliveAtFrame refused\"","\"caller\":1234,","\"seat\":\"guest\"","\"terminal\":false"})
        Require(json.find(word)!=std::string::npos,word);
    health::Evidence two{};
    two.current={1,1,2,1,true,true,100,1};
    health::Write main{92,30,30,{30,31,100,5},{30,31,0,5},2000,"debit","forced debit"};
    main.route.caller=77;two.Lost(1,2,101,main);
    Require(two.zero.write.hit==92&&!two.lastLive.tick,"primary zero declared final");
    health::Write last{93,31,30,{30,31,0,5},{30,31,0,0},0,"set","explicit stock kill"};
    last.route.caller=88;
    auto unknown=last;unknown.after.down=-1;two.Lost(1,2,102,unknown);
    unknown=main;unknown.after.down=0;unknown.before.down=-1;two.Lost(1,2,103,unknown);
    Require(!two.lastLive.tick,"unreadable pool claimed lethal");
    two.Lost(1,2,104,last);
    Require(two.zero.write.route.caller==77&&two.lastLive.write.hit==93&&two.lastLive.write.route.caller==88,
        "later lethal write hidden");
    health::Journal pairJournal;pairJournal.Update([&](health::Evidence& e){e=two;});
    const auto both=pairJournal.Status();
    Require(both.find("\"hit\":92")<both.find("\"firstLastLivePoolLost\":{")&&
        both.find("\"firstLastLivePoolLost\":{")<both.find("\"hit\":93")&&both.find("\"hit\":93")!=both.npos,"missing lethal JSON");
    std::cout<<"PASS r530 primary zero and last live pool keep separate hits and callers with unknown reads excluded\n";
    health::Journal secondaryOnly;
    secondaryOnly.Update([](health::Evidence& e){
        e.Sample({1,12,9,5,true,true,1},1,{50,60,0,5},50);
        e.Sample({2,12,9,6,true,true,2},2,{50,60,0,0},50);
    });
    const auto observed=secondaryOnly.Status();
    for(const auto word:{"\"firstZero\":null,\"firstLastLivePoolLost\":{","\"method\":\"frame readback\"",
            "\"component\":60,\"cachedPrimary\":50,\"currentPrimary\":50,\"cachedMatch\":false",
            "\"primary\":[0,0],\"secondary\":[5,0]","\"hit\":0,"})
        Require(observed.find(word)!=observed.npos,word);
    std::cout<<"PASS r530 secondary-only frame loss names the changing pool and leaves first primary zero unknown\n";
    health::Evidence frame{};
    frame.Sample({1,12,9,5,true,true,1},1,{50,60,100,0},50);
    frame.Sample({2,12,9,6,true,true,2},2,{51,60,0,0},50);
    Require(!frame.zero.tick,"component replacement invented a death");
    frame.Sample({3,12,9,7,true,true,3},3,{51,60,40,0},51);
    frame.Sample({4,12,9,8,true,true,4},4,{51,60,0,0},51);
    frame.Visibility(true,false,5,98,"stock HUD cleanup",true);
    Require(frame.zero.tick==4&&frame.hidden.terminal&&frame.hidden.clock.host,"unseen writer or terminal HUD transition");
    health::Evidence order{};
    const health::Write loss{92,30,20,{30,31,100,12},{30,31,0,0},2000,"debit","unverified"};
    health::Evidence known{};
    known.Sample({45958,11,186711,31751,false,true,42409400},42409401,loss.before,30);
    known.Lost(11,186711,42409453,loss);
    known.Begin(45959,11,186711);
    known.Sample({45960,11,186711,31754,false,true,42409900},42409901,loss.after,30);
    Require(known.zero.write.hit==92&&known.zero.tick==42409453&&!known.rediscoveredAt,"hit 92 counted twice");
    known.Sample({45961,11,186711,31755,false,true,42409910},42409911,loss.before,30);
    known.Begin(45962,11,186711);
    known.Sample({45963,11,186711,31758,false,true,42410400},42410401,loss.after,30);
    Require(known.zero.tick==42409453&&known.rediscoveredAt==42410401&&known.priorFrame==45961,
            "known first zero hid a later unseen loss");
    std::cout<<"PASS r527 hit 92 survives a gap without hiding a later unknown loss after recovery\n";
    order.Sample({10,42,7,81,true,true,100},100,loss.before,30);
    order.Lost(42,7,451,loss);
    Require(!order.zero.tick,"long frame reused expired owner");
    order.Begin(11,42,7);
    order.Lost(42,7,452,loss);
    Require(!order.zero.tick&&!order.current.live&&!order.current.sequence&&order.current.lastSequence==81,"early return reused live sample");
    order.Sample({12,42,7,85,true,true,500},501,loss.after,30);
    Require(!order.zero.tick&&order.rediscoveredAt==501&&order.priorFrame==10&&order.rediscovered.sequence==85,
            "rediscovery attributed zero to resumed owner");
    health::Evidence stalled{};
    stalled.Sample({10,42,7,81,true,true,100},100,loss.before,30);
    stalled.Sample({11,42,7,82,true,true,500},501,loss.after,30);
    Require(!stalled.zero.tick&&stalled.rediscoveredAt==501,"long frame bridged owner expiry");
    order.Sample({13,42,7,86,true,true,502},502,loss.before,30);
    const auto beforeHit=++health::eventOrder;
    order.Lost(42,7,503,loss);
    order.Placement(42,7,beforeHit,12,85,"placed");
    order.Placement(43,7,++health::eventOrder,13,86,"placed");
    order.Placement(42,8,++health::eventOrder,13,86,"placed");
    Require(order.zero.tick==503&&!order.zero.exit,"late hit or foreign placement");
    order.Begin(13,43,8);
    Require(std::string_view(order.zero.exit)=="retired","immediate rebind failed to retire");
    Require(std::string_view(health::Outcome(true,true,true,false))=="final position mismatch"&&
            std::string_view(health::Outcome(false,false,true,true))=="life refused before publication","placement outcome");
    std::cout<<"PASS r527 owner expiry, late hit, foreign placement, retirement and final position mismatch\n";
    std::cout<<"PASS r527 first live-owner zero, both pools, next placement exit and first HUD hide retain their own clock and caller\n";
}
}
