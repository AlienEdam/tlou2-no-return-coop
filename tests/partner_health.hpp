// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../src/partner_health.hpp"
#include "../src/partner_ownership.hpp"
#include "../src/coop_death_scene.hpp"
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
        return life::Removed(copy,[&](std::uintptr_t address,auto& value){
            if(missing)return false;
            if(address==24)value=static_cast<std::remove_reference_t<decltype(value)>>(++reads==2&&moving?80:64);
            else if(address==64+0x94)value=static_cast<std::remove_reference_t<decltype(value)>>(generation);
            else if(address==64+0x0c)value=static_cast<std::remove_reference_t<decltype(value)>>(flags);
            else return false;
            return true;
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
    unsigned calls{},thresholds{};
    bool signedDeath{},wrongName{},loseSeat{},loseRead{},refuseThreshold{},afterWrite{};
    auto service=[&](Action action,const anim::OwnershipPtr& identity){
        afterWrite=false;
        return native::UpdateMode(action,[&](Ptr){return wrongName?local.Address():slots[1][1];},
            [&](const auto& pin,Ptr n,const Ptr* args){
                Require(args[0]==nr_runner::Sid("player-2"),"unexpected character");
                auto& actor=slots[1][1]==a.Address()?a:b;
                auto& pool=actor.At(0x610)==primary.Address()?primary:spare;
                Require(pool.Address()==actor.At(0x610)&&identity->floor.Find(pool.Address()),"missing intent before command");
                if(pin.rva==native::floorPins::Threshold.rva){
                    Require(n==2&&args[1]==7,"wrong threshold restore");
                    ++thresholds;if(refuseThreshold)return false;
                    pool.At(0x70)=(args[1]<<32)|unsigned(pool.At(0x70));
                }else{
                    Require(n==3&&pin.rva==native::floorPins::Mode.rva&&args[1]<=4,"wrong floor command");
                    pool.At(0x70)=(Ptr{1}<<32)|args[1];pool.At(0x78)=!args[2];++calls;
                }
                afterWrite=true;if(loseSeat)slots[1][1]=0;
                return true;
            },[&](const auto&){return signedDeath;},identity,[&](Ptr pool){
                return afterWrite&&loseRead?health::Mode{}:native::BaseMode(pool);
            });
    };
    const auto update=[&](Action action=Action::Refresh){return service(action,anim::retained.load());};
    for(Body* pool:{&primary,&spare})pool->At(0x70)=Ptr{1}<<32;
    wrongName=true;update();wrongName=false;
    ++seats[1].generation;update();--seats[1].generation;
    a.At(0x5528)=0;update();a.At(0x5528)=1;
    a.At(0)=0;update();a.At(0)=mem::game+native::PlayerTable;
    other.At(0x40)=0;local.At(0x2010)=primary.Address();primary.At(0x40)=5;update();
    Require(!calls&&primary.At(0x40)==5,"stale identity, enemy or physical secondary touched");
    local.At(0x2010)=0;primary.At(0x40)=100;
    update();update();update(Action::Terminal);
    Require(calls==1&&native::BaseMode(primary.Address())==health::CannotDie,"missing initial floor or false death");
    slots[1][1]=0;update();
    slots[1][1]=b.Address();a.At(0x610)=a.At(0x2010)=0;update();
    Require(calls==2,"same-pool relocation missed");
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
    Require(std::string_view(health::RouteName(Operation::Set,0,-1,false))=="zero setter, origin unconfirmed",
            "unproven kill caller");
    health::journal.Update([](health::Evidence& e){e={};});
    spare.At(0x40)=1;
    update();update(Action::Terminal);update();
    Require(calls==3,"down or revive cleared floor");
    signedDeath=true;update(Action::Terminal);
    Require(calls==4&&native::BaseMode(spare.Address())==health::Mode{0,1,0},"playback began before clear");
    signedDeath=false;update();Require(calls==4,"old life rearmed");
    ++seats[1].generation;b.At(0x90)=Ptr(seats[1].generation)<<32;
    anim::retained.store(std::make_shared<const anim::Ownership>(seats[0],seats[1],place,7,42));
    update();Require(calls==5,"new life did not arm");
    update(Action::Detach);Require(calls==6,"live detach leaked floor");
    spare.At(0x70)=(Ptr{1}<<32)|4;spare.At(0x78)=1;update();update(Action::Detach);
    Require(calls==6&&!other.At(0x70)&&!secondary.At(0x70),"stronger mode or unrelated pool changed");
    auto fresh=[&](health::Mode initial){
        ++seats[1].generation;b.At(0x90)=Ptr(seats[1].generation)<<32;
        b.At(0x610)=primary.Address();primary.At(0x40)=100;
        primary.At(0x70)=(Ptr(initial.minimum)<<32)|unsigned(initial.code);primary.At(0x78)=initial.applies;
        anim::retained.store(std::make_shared<const anim::Ownership>(seats[0],seats[1],place,7,seats[1].generation));
        signedDeath=false;
    };
    const health::Mode original{0,7,0};
    for(bool seatMiss:{false,true}){
        fresh(original);loseSeat=seatMiss;loseRead=!seatMiss;
        Require(!update()&&anim::retained.load()->floor.Outstanding()==1,"post-command miss lost ownership");
        slots[1][1]=b.Address();loseSeat=loseRead=false;
        Require(update()&&native::BaseMode(primary.Address())==health::CannotDie,"readback recovery");
        const auto before=calls,priorThresholds=thresholds;
        signedDeath=true;refuseThreshold=true;
        Require(!update(Action::Terminal)&&native::BaseMode(primary.Address())==health::Mode{0,1,0},"threshold refusal ignored");
        refuseThreshold=false;
        Require(update(Action::Terminal)&&calls==before+1&&thresholds==priorThresholds+2&&
            native::BaseMode(primary.Address())==original,"threshold retry repeated mode or lost minimum");
    }
    namespace death=standalone::coop_death;
    fresh(original);update();signedDeath=true;wrongName=true;
    death::Channel waiting;
    const death::Key key{1,2,3,4,{5,6},{7,8},revive::Cause::GuestOut};
    waiting.Begin(key,true,100,true);
    death::Message event{key,death::Kind::Sample,1,20,{}};
    event.frame.body=true;event.frame.victim.pose.rotation={0,0,0,1};
    const auto packet=death::Encode(event);
    Require(waiting.Receive(packet,120,[](auto,auto){return true;}),"missing signed playback fixture");
    const auto ready=[&](Ptr now){
        const auto p=waiting.State();
        return p.frame.body&&waiting.Ready(p,now,[&]{return update(Action::Terminal);},
            [&](bool expired){native::NoteRelease(p,now,expired);});
    };
    const auto holds=native::releaseHolds.load();
    Require(!ready(120)&&native::releaseHolds==holds+1,"failed name lookup allowed playback");
    wrongName=false;loseRead=true;
    Require(!ready(136),"unverified restore allowed playback");
    loseRead=false;
    Require(ready(152)&&native::BaseMode(primary.Address())==original,"playback before complete readback");
    fresh(original);update();signedDeath=true;wrongName=true;
    death::Channel stalled;stalled.Begin(key,true,100,true);
    Require(stalled.Receive(packet,120,[](auto,auto){return true;}),"missing timed playback fixture");
    const auto expired=native::releaseTimeouts.load();
    const auto timed=[&](Ptr tick){
        const auto p=stalled.State();
        return stalled.Ready(p,tick,[&]{return update(Action::Terminal);},
            [&](bool timeout){native::NoteRelease(p,tick,timeout);});
    };
    Require(!timed(120)&&timed(300)&&native::releaseTimeouts==expired+1&&native::releaseTimeoutAt==300&&
        native::releaseTimeoutRun==key.run&&native::releaseTimeoutEncounter==key.encounter,"timeout evidence missing");
    wrongName=false;
    Require(update()&&native::BaseMode(primary.Address())==original,"late cleanup rearmed terminal partner");
    fresh(original);update();primary.At(0x70)=(Ptr{9}<<32)|4;
    const auto untouched=calls;
    update();update(Action::Detach);
    Require(calls==untouched&&native::BaseMode(primary.Address())==health::Mode{4,9,1},"independent stock change overwritten");
    std::cout<<"PASS r530 intent survives a missed seat or readback and retries only the missing threshold\n";

    fresh({2,5,0});update();
    for(bool flag:{false,true}){
        native::DamageProtection selective{2,5,false,false,false,flag};
        Require(selective.HoldsFloor()==flag&&health::SelectiveGap(2,5,0,flag)==!flag&&
            native::BaseMode(primary.Address())==health::Mode{2,5,0},"selective protection misreported");
    }
    fresh({4,1,0});update();
    Require(native::BaseMode(primary.Address())==health::CannotDie,"inactive mode four treated as protection");
    Require(update(Action::Detach)&&native::BaseMode(primary.Address())==health::Mode{4,1,0},"inactive mode not restored");
    const auto vmMiss=native::modeNoVm.load(),nameMiss=native::modeNoIdentity.load(),attempts=native::modeAttempts.load();
    Require(!native::PartnerMode(nullptr,Action::Refresh,anim::retained.load()),"missing VM accepted");
    wrongName=true;update();wrongName=false;
    Require(native::modeNoVm==vmMiss+1&&native::modeNoIdentity==nameMiss+1&&native::modeAttempts==attempts,
        "identity or VM miss counted as command");
    std::cout<<"PASS r530 selective floor flags, inactive immunity and separate VM and identity misses\n";

    const auto oldCallback=manager::partnerMode;
    const auto oldOwned=manager::owned,oldLocal=manager::ownerLife;
    const auto oldTicket=manager::ownedTicket,oldSince=manager::detachSince;
    const auto oldPlace=manager::ownedPlace;
    const auto oldSuspended=manager::suspended;
    const auto oldStart=manager::encounterStart.exchange(3);
    manager::partnerMode=[](void* vm,Action action,const anim::OwnershipPtr& id){
        return (*static_cast<decltype(service)*>(vm))(action,id);
    };
    fresh(original);manager::owned=seats[1];manager::ownerLife=seats[0];manager::ownedPlace=place;manager::ownedTicket=7;
    const auto frame=[&]{manager::ReconcileOwnership(&service,native_join::Scene::Encounter,place,seats[0],7,true);};
    frame();slots[1][1]=0;frame();frame();
    Require(manager::owned==seats[1]&&anim::retained.load(),"empty slot retired current generation");
    a.At(0x90)=b.At(0x90);a.At(0x610)=primary.Address();slots[1][1]=a.Address();frame();
    Require(native::BaseMode(primary.Address())==health::CannotDie,"manager missed relocation");
    ++seats[0].generation;local.At(0x90)=Ptr(seats[0].generation)<<32;frame();
    Require(!anim::retained.load()&&manager::suspended,"physical replacement did not suspend");
    Require(standalone::IsRetainedPartner(seats[0],seats[1],mem::Seat(0),mem::Seat(1),1,12,12),"physical rebind refused");
    manager::ownerLife=seats[0];manager::RetainPair(&service,seats[0],seats[1],place,7);
    spare.At(0x70)=Ptr{1}<<32;spare.At(0x78)=0;
    a.At(0x610)=spare.Address();frame();
    Require(native::BaseMode(spare.Address())==health::CannotDie&&anim::retained.load()->floor.original==original,
        "replacement lost life original");
    a.At(0x610)=primary.Address();frame();
    wrongName=true;
    Require(!manager::ReleasePair(&service,100)&&manager::suspended,"refused live detach was discarded");
    frame();
    Require(manager::suspended&&manager::detachSince==100&&!anim::retained.load(),"manager reset pending live detach");
    wrongName=false;
    Require(manager::ReleasePair(&service,116)&&native::BaseMode(primary.Address())==original,"A B A restoration failed");
    const auto orphan=manager::unresolvedModes.load();
    manager::EndModeLife();
    Require(manager::unresolvedModes==orphan+1&&native::BaseMode(spare.Address())==health::CannotDie,
        "unresolved detached pool not recorded");
    slots[1][1]=b.Address();fresh(original);update();
    const auto safe=calls;
    local.At(0x2010)=primary.Address();
    Require(!manager::ReleasePair(&service,200),"physical secondary reuse accepted");
    local.At(0x2010)=0;b.At(0)=0;
    Require(!manager::ReleasePair(&service,210)&&manager::ReleasePair(&service,400)&&calls==safe,
        "enemy reuse touched or retirement did not expire");
    manager::EndModeLife();
    b.At(0)=mem::game+native::PlayerTable;
    manager::partnerMode=oldCallback;manager::owned=oldOwned;manager::ownerLife=oldLocal;
    manager::ownedPlace=oldPlace;manager::ownedTicket=oldTicket;manager::encounterStart=oldStart;
    manager::suspended=oldSuspended;manager::detachSince=oldSince;
    std::cout<<"PASS r530 manager keeps a moving generation and restores across physical rebind, A B A and detach refusal\n";
    anim::retained.store(savedProof);native::partnerHitId=savedHit;
    mem::game=savedBase;native_join::shared.actorAttempt=savedAttempt;native_join::shared.actorAllowed=savedAllowed;
    std::cout<<"PASS r530 hit 92 from 100 distinguishes forced debit and explicit kill across relocation\n";
}
inline void Run(){
    MissingTask();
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
    std::cout<<"PASS r530 verified partner only, signed death clears first, down and revive retain the floor\n";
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
