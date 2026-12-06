#pragma once
#include "../src/player_throw_impact.hpp"
#include <stdexcept>

namespace player_throw_impact_tests {
namespace ti=standalone::player_throw_impact;
namespace s=standalone::player_shots;
using ti::Id;using ti::Ptr;
inline void Check(bool v,const char* reason){if(!v)throw std::runtime_error(reason);}
template<class T> Ptr Addr(T& a){return reinterpret_cast<Ptr>(&a);}
template<class T> void Put(Ptr p,unsigned off,const T& x){std::memcpy(reinterpret_cast<void*>(p+off),&x,sizeof(x));}
struct Actor {
    alignas(16) std::array<std::uint8_t,0x120> data{};
    std::array<Ptr,2> slot{};
    Actor(Id sid,unsigned gen){
        slot[1]=p();Put(p(),0x80,Addr(slot));Put(p(),0x94,gen);Put(p(),0xc0,sid);
    }
    Ptr p(){return Addr(data);}
    ti::Body body(){return ti::id::BodyOf(p());}
    ti::mem::Handle handle(){const auto b=body();return {b.entry,b.generation};}
};
inline s::Context Context(bool host,Id now){
    s::Context c;c.link={432,433,7,1,now,true,host,true};
    c.place={91,113,7};c.scene=native_join::Scene::Encounter;c.rules=39;c.localLook=11;c.remoteLook=12;
    c.board[0]=42;c.peerIncarnation=1;return c;
}
inline s::Event End(Id number,Id item){
    s::Event e;e.kind=s::Kind::ThrowEnd;e.objectId=number;e.cue=item;
    e.start={-12.5f,3.1f,16.2f};e.rotation={0.f,0.70710677f,0.f,0.70710677f};
    e.origin=3;e.destination={-12.48f,3.08f,16.23f};e.surfaceRotation={0.f,0.f,0.f,1.f};
    e.direction={-3.f,4.f,8.f};e.distance=.37f;return e;
}
inline void Run(){
    constexpr Id now=9000;
    Actor local(905,2),remote(906,3),bottle(907,4),other(908,5),burst(909,6),fire(910,7);
    auto ctx=Context(false,now);ctx.binding=19;
    ti::Registry registry;
    ti::Object reserved{ctx,{},remote.body(),42,now,0,false,ti::Phase::Reserved};
    Check(registry.Add(reserved)&&!registry.Add(reserved),"exactly one allocation reservation for a concurrent duplicate");
    auto wrong=reserved;wrong.local=true;wrong.owner=local.body();wrong.projectile=other.body();wrong.phase=ti::Phase::Flight;
    Check(registry.Add(wrong),"both owners may independently issue object number 42");
    auto row=reserved;row.projectile=bottle.body();row.phase=ti::Phase::Flight;
    Check(registry.Add(row)&&registry.Add(row),"successful allocation commits one generation and permits the same receipt");
    auto wrongItem=row;wrongItem.item=ti::Pipe;
    Check(!registry.Add(wrongItem),"existing flight cannot become another item");
    auto wrongGen=row;wrongGen.projectile.generation++;
    Check(!registry.Add(wrongGen),"ID cannot be rebound to a replacement projectile");
    Check(registry.ByNumber(ctx,42,false,now).projectile==bottle.body()&&registry.ByNumber(ctx,42,true,now).projectile==other.body(),
          "concurrent owners resolve separately and only in their signed scope");
    auto changed=ctx;changed.binding++;
    Check(!registry.ByNumber(changed,42,false,now),"same-place stale binding cannot consume a contact");
    unsigned flights{};registry.ForEachLocalFlight(ctx,local.body(),now,[&](const ti::Object& r){Check(r.projectile==other.body(),"flight belongs to owner");++flights;});
    Check(flights==1,"only the current locally owned physical projectile sends tracks");
    auto end=End(42,s::MolotovItem);
    Check(s::ReadyForWire(end),"both world frames and four contact components have a real wire form");
    auto fuse=end;fuse.origin=4;fuse.destination={};fuse.surfaceRotation={};fuse.direction={};fuse.distance=0;
    Check(s::ReadyForWire(fuse),"a stock null-contact fuse preserves its measured world position and native dispatch form");
    for(Id item:{s::MolotovItem,ti::Pipe,ti::Stun,ti::Smoke}){
        auto e=End(42,item);Check(ti::Throwable(item)&&s::ReadyForWire(e),"supported explosion preserves actual item");
    }
    Check(ti::Cloud(ti::Smoke)&&ti::Cloud(ti::Stun)&&!ti::Cloud(ti::Pipe)&&!ti::Cloud(s::MolotovItem),
          "only smoke/stun must wait for mature native canister");
    Check(registry.Hold(row,end,now+12)&&registry.Hold(row,end,now+41),"duplicate native contact does not extend fallback");
    auto fresh=ctx;fresh.link.at=now+700;
    unsigned calls{};registry.Due(now+711,fresh,[&](const auto&){++calls;});Check(calls==0,"no duplicate local burst ahead of owner");
    registry.Due(now+712,fresh,[&](const ti::Object& job){Check(job.fallback==end,"exact local contact survives network loss");++calls;});
    registry.Due(now+720,fresh,[&](const auto&){++calls;});
    Check(calls==1&&!registry.Consume(row),"stock fallback at 700 ms is terminal even if owner impact arrives late");
    Check(ti::Completion(registry.ByNumber(ctx,42,false,now+713))==s::Presentation::Pending,
          "a concurrent submit waits for a native result");
    registry.Finish(row);
    Check(ti::Completion(registry.ByNumber(ctx,42,false,now+714))==s::Presentation::Dropped,
          "a terminal fallback that spawned no explosion remains terminal and cannot claim playback");
    registry.Child(row,burst.body());
    Check(ti::Completion(registry.ByNumber(ctx,42,false,now+715))==s::Presentation::Played,
          "observer playback requires a measured matching native explosion process");
    Check(registry.Proven(ctx,bottle.handle(),now+1000)&&registry.Proven(ctx,burst.handle(),now+1020),"tracked projectile and its actual explosion own contact");
    Check(!registry.Proven(ctx,other.handle(),now+ti::OwnershipLife+1)&&!registry.Proven(ctx,{},now+1000),"anonymous and expired impact cannot acquire authority by timing");
    auto cloud=row;cloud.item=ti::Smoke;cloud.number++;cloud.projectile=burst.body();
    const s::Vec rest{-11.f,2.5f,3.f},away{30.f,2.5f,3.f};
    Check(registry.Add(cloud)&&!ti::MatureAt(cloud,rest,now),"fresh canister cannot flash without a cloud");
    registry.Settled(cloud,rest,now+10);cloud=registry.ByNumber(ctx,cloud.number,false,now+10);
    Check(!ti::MatureAt(cloud,rest,now+179)&&ti::MatureAt(cloud,rest,now+180)&&
          !ti::MatureAt(cloud,away,now+180)&&!ti::MatureAt(cloud,rest,now+511),"only recent physical rest near the owner's impact enables the 170 ms fuse path");
    {
        ti::Registry traps;auto mine=row;mine.item=ti::Trap;mine.number=80;
        const Id later=now+180000;auto liveCtx=ctx;liveCtx.link.at=later;
        Check(traps.Add(mine)&&traps.ByNumber(liveCtx,80,false,later).projectile==mine.projectile&&traps.Recent(later),
              "a placed mine can remain armed for minutes across a continuous encounter");
        auto localMine=mine;localMine.local=true;localMine.owner=local.body();localMine.projectile=other.body();
        Check(traps.Add(localMine),"both sides can plant distinct mines");
        traps.ForEachLocalFlight(liveCtx,local.body(),later,[&](const auto&){Check(false,"a planted mine cannot emit hand-flight tracks");});
        const auto trigger=End(80,ti::Trap);
        Check(s::ReadyForWire(trigger)&&traps.Hold(mine,trigger,later),"a replica's proximity event waits for the placing player");
        traps.Due(later+2000,liveCtx,[&](const auto&){Check(false,"a network timeout alone cannot trigger a replica mine");});
        Check(traps.RemoveMine(mine,later+2200)&&!traps.RemoveMine(mine,later+2201)&&!traps.Consume(mine,later+2201),
              "actual pickup and late stale detonation are mutually exclusive for the exact mine");
        unsigned cleanup{};traps.RetireMines({},later+2500,[&](const auto&,Id){++cleanup;});
        Check(cleanup==0&&traps.ByBody(other.body(),later+2501).phase==ti::Phase::Released,
              "the real locally placed mine returns to unmodified engine control on leaving a binding");
        mine.number=82;mine.born=later+3000;mine.projectile=burst.body();Check(traps.Add(mine),"fresh remote planted body");
        traps.RetireMines({},later+3300,[&](const ti::Object& old,Id){Check(old.projectile==burst.body(),"exact disconnected mine");++cleanup;});
        traps.RetireMines({},later+3500,[&](const auto&,Id){++cleanup;});
        Check(cleanup==1,"one remote-only physical retirement on leaving a binding");
    }
    {
        auto c=Context(false,now);
        s::channel.SetContext(c,now);s::channel.SetBodies({local.body(),remote.body()},now);c=s::channel.Current(now);
        ti::Object live{c,bottle.body(),local.body(),741,now,0,true};live.item=s::MolotovItem;
        Check(ti::objects.Add(live),"owner identifies the real local projectile");
        Check(!ti::Attributed(c,other.handle(),s::MolotovItem,now+10),"a foreign live Molotov source is rejected even during another throw's lifetime");
        Check(!ti::Attributed(c,{},s::MolotovItem,now+10),"an anonymous hit outside stock detonation is rejected");
        ti::executing=&live;
        Check(ti::Attributed(c,{},s::MolotovItem,now+10)&&ti::Attributed(c,local.handle(),s::MolotovItem,now+10)&&
              !ti::Attributed(c,other.handle(),s::MolotovItem,now+10),"inside the exact burst, only its owner and its anonymous stock contact have provenance");
        alignas(16) std::array<std::uint8_t,0x40> descriptor{};
        alignas(16) std::array<std::uint8_t,0x140> spec{};
        Put(Addr(descriptor),8,ti::ExplosionProcess);Put(Addr(descriptor),0x28,Addr(spec));Put(Addr(spec),0xe8,bottle.handle());Put(Addr(spec),0xf8,other.handle());
        ti::ObserveExplosion(descriptor.data(),burst.data.data(),0x3dff82,now+10);
        Check(!ti::objects.Proven(c,burst.handle(),now+10),"mismatched native explosion descriptor cannot own burns");
        Put(Addr(spec),0xf8,bottle.handle());ti::ObserveExplosion(descriptor.data(),burst.data.data(),0x3dff82,now+10);ti::executing=nullptr;
        Check(ti::objects.Proven(c,burst.handle(),now+10),"verified native ProcessExplosion belongs to the originating object");
        Put(fire.p(),0x28,burst.p());Put(burst.p(),0x30,fire.p());
        Check(ti::Attributed(c,fire.handle(),0,now+1001),"a late fire source traces through verified parent and child links even with no weapon SID");
        Put(burst.p(),0x30,Ptr{});
        Check(!ti::Attributed(c,fire.handle(),s::MolotovItem,now+1002),"stale one-way ancestry cannot capture an unrelated fire");
        spec.fill(std::uint8_t{});Put(Addr(spec),0,ti::ArrowExplosion);Put(Addr(spec),0x108,local.handle());
        constexpr Id bow=0xd1011ULL;
        {
            ti::ScriptExplosionScope scoped(c,remote.body(),ti::ArrowExplosion,741,now+20,bow);
            Check(ti::scriptOrigin&&ti::Attributed(c,remote.handle(),bow,now+20)&&!ti::Attributed(c,local.handle(),bow,now+20),
                  "arrow uses the exact signed actor and optional weapon only inside its own script call");
            ti::ObserveExplosion(descriptor.data(),other.data.data(),0x3dff82,now+21);
            Check(!ti::objects.Proven(c,other.handle(),now+21),"another shooter's identically named explosion cannot inherit the script scope");
            Put(Addr(spec),0x108,remote.handle());Put(Addr(spec),0,ti::Smoke);
            ti::ObserveExplosion(descriptor.data(),other.data.data(),0x3dff82,now+22);
            Check(!ti::objects.Proven(c,other.handle(),now+22),"a different scripted explosion is excluded");
            Put(Addr(spec),0,ti::ArrowExplosion);
            ti::ObserveExplosion(descriptor.data(),other.data.data(),0x3dff82,now+23);
            Check(scoped.Created(),"the scope obtains its resulting genuine native process");
        }
        Check(!ti::scriptOrigin&&!ti::Attributed(c,remote.handle(),bow,now+32)&&ti::objects.Proven(c,other.handle(),now+32),
              "only the verified arrow ProcessExplosion remains attributable after scope returns");
        s::channel.SetContext({},now+1100);
    }
}
}
