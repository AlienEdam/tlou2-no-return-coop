#pragma once

namespace player_throw_damage_tests {
namespace gc=standalone::guest_combat;
namespace en=standalone::enemies;
namespace ti=standalone::player_throw_impact;
namespace shots=standalone::player_shots;
using Id=std::uint64_t;
using Ptr=std::uintptr_t;

struct Physical {
    NavigationActor local{0,301},remote{1,302},target{2,303},projectile{3,304},outside{4,305};
    alignas(16) std::array<std::uint8_t,0x80> health{};
    gc::WeaponAttack event{};
    std::array<native::Handle,2> seats{local.handle,remote.handle};
    unsigned responses{},changes{},predictions{},damageCalls{};
    static inline Physical* active{};
    Ptr Hp()const{return reinterpret_cast<Ptr>(health.data());}
    static void __fastcall Damage(void*,float,std::uint8_t,std::uint8_t,std::uint8_t,std::uint8_t){++active->damageCalls;}
    static std::uint8_t __fastcall Predict(void*,float,std::uint8_t,std::uint8_t,std::uint8_t){++active->predictions;return 1;}
    static void __fastcall Set(void* p,int value){native::Write(reinterpret_cast<Ptr>(p)+0x40,value);++active->changes;}
    static std::uint8_t __fastcall React(void*,void* v){
        auto& f=*active;Check(reinterpret_cast<Ptr>(v)==f.target.Address(),"stock native reacts on the exact mapped target");
        ++f.responses;
        auto* hp=reinterpret_cast<void*>(f.Hp());int before{};
        native::Read(f.Hp()+0x40,before);
        gc::PredictHook(hp,9.f,0,0,0);gc::HealthHook(hp,9.f,0,0,0,0);gc::SetHook(hp,before-9);
        return 93;
    }
};

inline void Exercise(bool host,bool localThrow){
    constexpr Id hostBoot=70078,guestBoot=70079,spawner=70080,victim=70081,peerVictim=70082;
    const unsigned run=host?41u:42u;
    auto data=std::make_unique<Physical>();auto& f=*data;Physical::active=&f;
    auto* const oldDispatch=gc::original;auto* const oldSet=gc::originalSet;
    auto* const oldPredict=gc::originalPredict;auto* const oldDamage=gc::originalHealth;
    const auto oldGame=native::game;
    const bool oldHost=gc::activeHost.load(),oldGuest=gc::activeGuest.load();
    const bool oldWorld=en::worldActive.load(),oldAllowed=native_join::shared.actorAllowed.load();
    gc::activeHost=false;gc::activeGuest=false;gc::original=&Physical::React;
    gc::originalPredict=&Physical::Predict;gc::originalSet=&Physical::Set;gc::originalHealth=&Physical::Damage;
    native::game=reinterpret_cast<Ptr>(f.seats.data())-0x41227b0;
    native::Write(f.local.Address()+0xc0,Id{4101});native::Write(f.remote.Address()+0xc0,Id{4102});
    native::Write(f.target.Address()+0xc0,victim);native::Write(f.projectile.Address()+0xc0,Id{4104});native::Write(f.outside.Address()+0xc0,Id{4105});
    native::Write(f.target.Address()+0x610,f.Hp());native::Write(f.Hp()+0x40,100);
    const auto now=GetTickCount64();
    host_hit_fixture::Roster scene;scene.now=now-ej::EnemyPollMs-2;
    auto peer=std::make_unique<ej::EnemyBook>();
    const auto initialize=[&](ej::EnemyBook& book,ej::Role role,Id targetId){
        book.Link(0,false);book.Configure(role,true,ej::EnemyFollow::Off);book.HostAuthority(true);book.Link(run,true);book.EnterStandaloneEncounter();
        book.Spawned(spawner,29,targetId,scene.now-10);book.AfterStandaloneFrame(scene,ej::VmCallSite,1);
    };
    initialize(en::book,host?ej::Role::Host:ej::Role::Join,victim);
    initialize(*peer,host?ej::Role::Join:ej::Role::Host,peerVictim);
    ej::EnemyPage page;const auto mine=host?hostBoot:guestBoot,theirs=host?guestBoot:hostBoot;
    Check(en::book.Build(scene.now,true,mine,theirs,page)&&peer->Build(scene.now,true,theirs,mine,page),"independent living enemy rosters");
    en::book.Receive(page,scene.now);scene.now=now;en::book.AfterStandaloneFrame(scene,ej::VmCallSite,1);
    const auto row=en::book.TrialView(spawner,0);
    Check(row.paired&&row.alive&&row.peerAlive&&row.peerId==peerVictim&&row.key.id==victim&&!row.friendly,
          "the two living, hostile enemy process IDs bind to the same spawner occurrence");
    en::Sources sources{};sources[0]={row.key,f.target.Address(),f.target.handle.generation};
    en::PublishSources(sources,1,host,en::scopeVersion.load(),now);
    nr_enemy::Link link{hostBoot,guestBoot,run,row.key.encounter,now,true,host,true};
    en::channel.Reset();en::channel.LinkState(link);
    nr_enemy::Packet offer{nr_enemy::Kind::Offer,!host,hostBoot,guestBoot,1,run,row.key.encounter};
    offer.capabilities=nr_enemy::CapAuthority;
    Check(en::channel.Receive(offer,now),"live peer enemy authority for the matching link");
    shots::Context ctx;ctx.link=link;ctx.peerIncarnation=1;ctx.place={701,702,run};ctx.scene=native_join::Scene::Encounter;
    ctx.rules=92;ctx.localLook=41;ctx.remoteLook=42;ctx.board[2]=19;
    shots::channel.SetContext(ctx,now);shots::channel.SetBodies({ti::id::BodyOf(f.local.Address()),ti::id::BodyOf(f.remote.Address())},now);
    ctx=shots::channel.Current(now);en::worldActive=true;native_join::shared.actorAllowed=true;
    Check(ti::Remember(ctx,81,f.projectile.Address(),localThrow?f.local.Address():f.remote.Address(),localThrow,now),
          "the actual registered projectile belongs to its authenticated owner");
    f.event.Put(0,native::game+gc::HitEvent);f.event.Put(8,f.projectile.handle);f.event.Put(0x20,shots::MolotovItem);f.event.Put(0x40,9.f);
    const auto beforeRequests=gc::channel.queued.load();
    std::uint8_t result{};auto* event=f.event.data.data();auto* target=reinterpret_cast<void*>(f.target.Address());
    Check(gc::PlayerThrowDamage(event,target,host,now,0,result)&&result==93&&f.responses==1,
          "the real mapped native contact returns stock feedback exactly once");
    int hp{};native::Read(f.Hp()+0x40,hp);
    Check(hp==(host?91:100)&&f.changes==unsigned(host)&&f.predictions==unsigned(host)&&f.damageCalls==unsigned(host)&&
          gc::channel.queued.load()==beforeRequests,
          "only host changes mapped HP; guest keeps native feedback without another request");
    {
        en::HealthScope signedHealth(victim);
        Check(!gc::PlayerThrowDamage(event,target,host,now,0,result),"the current host health reconciliation is never intercepted");
    }
    Check(!gc::PlayerThrowDamage(event,reinterpret_cast<void*>(f.local.Address()),host,now,0,result)&&
          !gc::PlayerThrowDamage(event,reinterpret_cast<void*>(f.remote.Address()),host,now,0,result),
          "stock contact against either actual player retains player authority");
    // A stock NPC response can arrive after the detonation frame has unwound.
    const auto bottle=ti::objects.ByNumber(ctx,81,localThrow,now);
    const auto owner=localThrow?f.local.handle:f.remote.handle;
    const auto other=localThrow?f.remote.handle:f.local.handle;
    Check(!ti::Attributed(ctx,owner,shots::MolotovItem,now),"release alone cannot attribute delayed damage");
    Check(ti::objects.Consume(bottle,now)&&ti::objects.Child(bottle,ti::id::BodyOf(f.outside.Address())),
          "stock detonation produced its identified explosion");
    Check(!ti::Attributed(ctx,other,shots::MolotovItem,now)&&!ti::Attributed(ctx,owner,ti::Pipe,now)&&
          !ti::Attributed(ctx,{},shots::MolotovItem,now)&&!ti::Attributed(ctx,owner,shots::MolotovItem,now+ti::OwnershipLife+1),
          "other player, other item, anonymous and expired burns stay outside the throw");
    f.event.Put(8,owner);
    gc::activeHost=host;gc::activeGuest=!host;
    gc::WeaponResponseBody([](void* body,void* hit,void*,Ptr,Ptr){Physical::React(hit,body);},target,event,nullptr,0,0);
    gc::activeHost=false;gc::activeGuest=false;
    native::Read(f.Hp()+0x40,hp);
    Check(f.responses==2&&hp==(host?82:100)&&f.changes==2*unsigned(host)&&gc::channel.queued.load()==beforeRequests,
          "delayed owner-tagged NPC response runs stock once with host-only damage");
    f.event.Put(8,other);
    Check(!gc::PlayerThrowDamage(event,target,host,now,0,result)&&f.responses==2,"a foreign source with the same item is outside this native route");
    f.event.Put(0,native::game+standalone::coop_revive_health::FireAttackTable);
    f.event.Put(8,native::Handle{});f.event.Put(0x18,4u);f.event.Put(0x20,shots::MolotovItem);
    const auto submit=[](Ptr,Ptr body)->Ptr{
        Check(body==Physical::active->target.Address(),"stock flame receives the mapped NPC");
        ++Physical::active->responses;return 113;
    };
    gc::activeHost=host;gc::activeGuest=!host;
    const auto submitAt=[&](Ptr caller){
        return gc::SubmitFlame(submit,reinterpret_cast<Ptr>(event),f.target.Address(),caller);
    };
    const auto priorFire=standalone::continuous_fire::damage.total.load();
    for(auto caller:{standalone::retail::flameSubmitReturn,standalone::retail::nearFlameSubmitReturn,
                     standalone::retail::groundFlameSubmitReturn})
        Check(submitAt(caller)==(host?113u:0u),"stock tagged fire tick enters on the host and is held on its mapped guest copy");
    Check(f.responses==2+3*unsigned(host)&&submitAt(0)==113,"other stock Attack senders retain normal submission");
    Check(standalone::continuous_fire::damage.total==priorFire+3,"three typed fire observations");
    standalone::continuous_fire::enabled=false;
    Check(submitAt(standalone::retail::flameSubmitReturn)==(host?113u:0u)&&standalone::continuous_fire::damage.total==priorFire+3,
          "disabled observation preserves authority");
    standalone::continuous_fire::enabled=true;
    auto& journal=standalone::continuous_fire::damage;
    f.event.Put(0x40,0.f);
    for(bool measured:{false,true}){
        f.event.Put(0x20,measured?shots::MolotovItem:shots::PipeBombItem);
        Check(submitAt(standalone::retail::flameSubmitReturn)==113,"unrecognized tag or zero damage forwarded");
        const auto n=journal.total.load();
        standalone::continuous_fire::Row sample{};
        Check(journal.slots[n%journal.slots.size()].Get(n,sample)&&sample.count==11&&
              sample.values[9]==0&&sample.values[10]==unsigned(measured),"skipped amount differs from measured zero");
    }
    f.event.Put(0x18,3u);
    Check(submitAt(standalone::retail::flameSubmitReturn)==113,"a different concrete damage kind passes through");
    gc::activeHost=false;gc::activeGuest=false;
    f.event.Put(0,native::game+gc::HitEvent);
    f.event.Put(8,f.local.handle);f.event.Put(0x20,gc::Sid("brick"));
    Check(!gc::PlayerThrowDamage(event,target,host,now,0,result),"ordinary brick retains its own dispatch path");
    en::PublishSources({},0,false,en::scopeVersion.load(),now);en::book.Link(0,false);en::channel.Reset();shots::channel.SetContext({},now);
    en::worldActive=oldWorld;native_join::shared.actorAllowed=oldAllowed;gc::activeHost=oldHost;gc::activeGuest=oldGuest;
    gc::original=oldDispatch;gc::originalSet=oldSet;gc::originalPredict=oldPredict;gc::originalHealth=oldDamage;
    native::game=oldGame;Physical::active=nullptr;
}
inline void Run(std::string_view seat,std::string_view thrower){
    Check((seat=="host"||seat=="guest")&&(thrower=="local"||thrower=="partner"),"expected a seat and a throw owner");
    Exercise(seat=="host",thrower=="local");
    std::cout<<"PASS "<<seat<<" observed "<<thrower<<" Molotov, stock reaction and shared enemy HP\n";
}
}
