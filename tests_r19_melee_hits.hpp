#pragma once
#include "tests_r32_bullet_response.hpp"

namespace jackson_fixture {
inline unsigned stockCalls{};
inline float health{};
inline unsigned responseCalls{};
inline void __fastcall Response(void*,void*,void*,std::uintptr_t a,std::uintptr_t b){
    Check(a==1&&b==0,"the stock NPC callback retains the caller's flags");++responseCalls;
}
inline std::uint8_t __fastcall Stock(void*,void*){
    ++stockCalls;
    health-=12.f;
    return 73;
}
}

// The UDP host has a real paired roster row. Exercise its production dispatch
// with locally owned fixture actors before allowing the guest's signed hit through.
inline void JacksonReplicaDispatch(const standalone::hits::Scope& scope,const nr_enemy::View& row,r32_bullet_tests::Replay* gunshot=nullptr){
    namespace gc=standalone::guest_combat;
    namespace en=standalone::enemies;
    NavigationActor primary(0,11),partner(1,15),enemy(2,31);
    std::array<native::Handle,2> seats{primary.handle,partner.handle};
    const auto priorGame=native::game;
    native::game=reinterpret_cast<std::uintptr_t>(seats.data())-0x41227b0;
    const auto priorLease=anim::publishedBinding.load();
    const auto priorHost=gc::activeHost.exchange(true);
    const auto priorWorld=en::worldActive.exchange(true);
    const auto priorAllowed=shared.actorAllowed.exchange(true);
    const auto priorDispatch=gc::original;
    gc::original=jackson_fixture::Stock;
    native::Write(primary.Address()+0xc0,std::uint64_t{81});
    native::Write(partner.Address()+0xc0,std::uint64_t{82});
    native::Write(partner.Address(),native::game+0x2cfc988);
    native::Write(partner.Address()+0x180,std::uint64_t{55});
    native::Write(enemy.Address()+0xc0,row.key.id);
    alignas(16) std::array<std::uint8_t,0x58> hp{};
    const auto component=reinterpret_cast<std::uintptr_t>(hp.data());
    native::Write(enemy.Address()+0x610,component);
    const auto now=GetTickCount64();
    const anim::Binding binding{primary.handle,partner.handle,{4321,7654,scope.run},1,55,now,Sample(0)};
    anim::publishedBinding.store(std::make_shared<const anim::Lease>(binding));
    const auto link=en::channel.Context(now);
    Check(link.host&&link.Fresh(now)&&gc::Scope(link)==scope,"Jackson dispatch uses the live peer's authenticated encounter");
    AcquireSRWLockShared(&en::sourcesLock);
    const auto previousSources=en::sources;
    const auto previousCount=en::sourceCount;
    const auto previousSide=en::sourcesHost;
    const auto previousVersion=en::sourcesVersion,previousAt=en::sourcesAt;
    ReleaseSRWLockShared(&en::sourcesLock);
    en::Sources sources{};
    sources[0]={row.key,enemy.Address(),enemy.handle.generation};
    en::PublishSources(sources,1,true,en::scopeVersion.load(),now);
    alignas(16) std::array<std::uint8_t,0x140> bytes{};
    const auto event=reinterpret_cast<std::uintptr_t>(bytes.data());
    native::Write(event,native::game+gc::HitEvent2);
    native::Write(event+0x18,std::uint32_t{1});
    native::Write(event+0x40,12.f);
    const auto hit=[&](native::Handle owner){
        native::Write(event+8,owner);
        return gc::DispatchHook(bytes.data(),reinterpret_cast<void*>(enemy.Address()));
    };
    const auto melee=[&]{
    const auto before=gc::hostReplicaMeleeBlocked.load();
    jackson_fixture::stockCalls=0;jackson_fixture::health=100.f;
    const auto highBefore=gc::hostReplicaHealthOnlyBlocked.load();
    native::Write(event+0x40,50000.f);
    Check(hit(partner.handle)==0&&gc::hostReplicaHealthOnlyBlocked==highBefore+1&&!jackson_fixture::stockCalls,
          "a replica 50,000-point strike cannot debit a matched enemy on the host");
    Check(hit(primary.handle)==73&&jackson_fixture::stockCalls==1,"the host player's own strike still reaches stock");
    if(row.peerAlive){
        native::Write(event+0x40,12.f);native::Write(event+0x20,std::uint64_t{0xc7774a1b137f27cdULL});
        native::Write(event+0x110,std::array<float,4>{-68.38f,1.16f,136.89f,1.f});
        native::Write(event+0x120,std::array<float,4>{-.42f,-.03f,.91f,0.f});
        const auto beforeResponses=gc::replicaResponsesBlocked.load();
        jackson_fixture::responseCalls=0;
        const auto respond=[&](native::Handle who){
            native::Write(event+8,who);
            gc::WeaponResponse(jackson_fixture::Response,reinterpret_cast<void*>(enemy.Address()),bytes.data(),nullptr,1,0);
        };
        respond(partner.handle);respond(primary.handle);
        {gc::ScopedDebit replay(component);respond(partner.handle);}
        respond(partner.handle);
        native::Write(event+0x20,std::uint64_t{});native::Write(event+0x120,std::array<float,4>{});
        respond(partner.handle);respond(primary.handle);
        Check(jackson_fixture::responseCalls==3&&gc::replicaResponsesBlocked==beforeResponses+3,
              "P1 rejects the physical replica's duplicate contacts on both sides of the signed reaction and keeps its own hit");
        jackson_fixture::stockCalls=0;jackson_fixture::health=100.f;
        native::Write(event+0x40,12.f);
        Check(hit(partner.handle)==0,"the guest replica's contact produces no host debit before the guest report");
        {
            gc::ScopedDebit signedHit(component);
            Check(hit(partner.handle)==73,"the authoritative hit retains the game's original dispatch result");
        }
        Check(hit(partner.handle)==0&&jackson_fixture::stockCalls==1&&jackson_fixture::health==88.f&&
              gc::hostReplicaMeleeBlocked==before+2,"the same replica swinging after confirmation cannot double the Jackson debit");
        Check(hit(primary.handle)==73&&jackson_fixture::health==76.f,"a simultaneous real host strike still lands on the same enemy");
        native::Write(event+0x18,std::uint32_t{0});
        Check(hit(partner.handle)==73,"another contact kind retains its stock handling");
        native::Write(event+0x18,std::uint32_t{1});
        native::Write(event+0x40,20000.f);
        Check(hit(partner.handle)==73,"a native finishing marker uses its existing finisher path");
        native::Write(event+0x40,12.f);
        shared.actorAllowed=false;
        Check(hit(partner.handle)==73,"a detached lobby has no authority over stock damage");
        shared.actorAllowed=true;
        ++sources[0].generation;
        en::PublishSources(sources,1,true,en::scopeVersion.load(),now);
        Check(hit(partner.handle)==73,"a mismatched enemy generation cannot suppress a hit");
    }else Check(row.peerKilled,"the matched guest enemy has been marked dead on the ordinary roster");
    };
    if(gunshot){
        native::Write(event,native::game+gc::HitEvent);native::Write(event+0x40,34.f);
        native::Write(event+0x44,1u);native::Write(event+0x110,nr_impact::Point{0,1,0});native::Write(event+0x120,nr_impact::Point{.35f,-.02f,-.94f});
        const auto shot=[&](native::Handle attacker,std::uintptr_t caller){
            native::Write(event+8,attacker);return gc::DispatchFrom(bytes.data(),reinterpret_cast<void*>(enemy.Address()),caller);
        };
        constexpr auto caller=standalone::retail::singleBulletDispatchCall+5;
        const auto blocked=gc::hostReplicaBulletBlocked.load(),calls=static_cast<std::uint64_t>(jackson_fixture::stockCalls);
        Check(shot(partner.handle,caller)==0&&gc::hostReplicaBulletBlocked==blocked+1&&jackson_fixture::stockCalls==calls,
              "P1 discards the physical replay even when it scores only 34 damage locally");
        Check(shot(primary.handle,caller)==73&&shot(partner.handle,caller+1)==73,"P1's own shot and an unrelated script contact pass normally");
        gc::ScopedDebit signedShot(component);
        Check(shot(partner.handle,caller)==73,"an authoritative replay cannot suppress itself");
        Check(r32_bullet_tests::Dispatch(*gunshot,row,gc::Identify(partner.Address()),gc::Identify(enemy.Address()),component),
              "the verified guest hit reaches the host's game with the matched partner and weapon");
    }else melee();
    en::PublishSources(previousSources,previousCount,previousSide,previousVersion,previousAt);
    anim::publishedBinding.store(priorLease);
    gc::original=priorDispatch;gc::activeHost=priorHost;en::worldActive=priorWorld;
    shared.actorAllowed=priorAllowed;native::game=priorGame;
}
