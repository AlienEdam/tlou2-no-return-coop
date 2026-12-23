#pragma once
#include "infected_native_draw.hpp"
#include "enemies.hpp"

namespace physical_infected_melee_tests {
using namespace contextual_dodge_motion_tests;
namespace en=standalone::enemies;
namespace ea=standalone::enemy_animation;
namespace draw=standalone::infected_melee_draw;
using Actor=enemy_fixture::InfectedActor;
inline constexpr Id impact=0x5c4e6ad72d7a3da7ULL,finish=0xe77813259e779df5ULL;
inline constexpr Id flinch=0x65e6e06bc76cd00dULL;
inline en::RootPose At(float x){en::RootPose p;p.position[0]=x;return p;}

// The two controllers and both physical seat slots use the retail layouts.
// Only the final stock position read and write leaves are substituted.
struct Scene {
    enemy_fixture::InfectedRenderClock render;
    Fixture f;
    NativeLease session{f,false};
    Actor npc{true};
    alignas(16) std::array<std::byte,0x40> agent{},data{},npcController{};
    std::array<std::uintptr_t,2> otherSlot{};
    en::Track track{};
    ea::Map map{};
    static constexpr Id scope=Id{11820};
    const Id now=GetTickCount64();
    const std::uintptr_t body=Address(npc.body),physical=Address(f.physical.object);
    decltype(ea::game) oldGame=ea::game;
    decltype(ea::readNativeRoot) oldRead=ea::readNativeRoot;
    decltype(en::writeNativeRoot) oldWrite=en::writeNativeRoot;
    inline static Id issue{};
    Scene(){
        ea::game=f.image.base;
        const auto vt=ea::game+standalone::r20_off_guard::InfectedTable;
        const auto ct=ea::game+draw::ControllerTable;
        for(const auto address:{vt+0xe90,ct+0xe8}){
            Require(VirtualAlloc(reinterpret_cast<void*>(address&~std::uintptr_t{4095}),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,
                    "infected melee getter page");
        }
        Put(vt+0xe90,ea::game+draw::InfectedGetter);Put(ct+0xe8,ea::game+draw::ActionGetter);
        Put(body,vt);Put(body+0x1bc8,Address(agent));Put(Address(agent)+8,Address(data));
        Put(Address(data)+0x28,Address(npcController));Put(Address(npcController),ct);
        f.enemySlot[1]=body;f.enemyHandle.generation=npc.generation;
        Put(body+0x80,f.enemyHandle.slot);Put(body+0xc0,Id{27976});
        Put(Address(f.enemyRow)+0x40,Id{27976});Put(Address(f.enemyRow)+0x1c0,f.enemyHandle);
        Put(physical+0xc0,Id{701});Performer(0);
        f.Rows(true);f.SetAction(impact,rootLineage);
        Require(nr_enemy::RawBinding(body,track.binding),"real guest root binding in stock fixture");
        track.key={1,1,1,71,track.binding.id,0};track.peerId=31386;track.version=scope;
        track.observed=now;track.ordinaryInfected=true;track.ownership=++issue;
        map=ea::Mapping(track.binding,track.key,scope,track.peerId);
        std::array<ea::Map,ea::Slots> maps{};maps[0]=map;
        ea::active=true;ea::activeScope=scope;en::scopeVersion=scope;en::worldActive=true;
        ea::MapActors(maps,1,false);en::trackCount=1;en::publishedRoots=1;
        ea::readNativeRoot=Actor::Read;en::writeNativeRoot=Actor::Write;
    }
    ~Scene(){
        en::tracks[0]={};en::trackCount=0;en::publishedRoots=0;
        ea::active=false;ea::MapActors({},0,false);
        ea::readNativeRoot=oldRead;en::writeNativeRoot=oldWrite;ea::game=oldGame;
    }
    void Performer(unsigned seat){
        const auto actor=seat?f.actor:physical;
        const auto other=seat?physical:f.actor;
        Put(other+0x3108,std::uintptr_t{});Put(actor+0x3108,Address(f.controller));
        Put(Address(f.controller)+0x118,actor);
        Put(Address(f.playerRow)+0x40,Id{seat?93u:701u});
        Put(Address(f.playerRow)+0xd0,seat?f.replica.handle:f.physical.handle);
    }
    void NpcAction(mem::Handle action){Put(Address(npcController)+0x18,action);}
    mem::Handle PlayerAction(){return {Address(f.actionSlot),actionGeneration};}
    void DifferentInstance(){
        f.childAction=f.action;otherSlot[1]=Address(f.childAction);
        NpcAction({Address(otherSlot),actionGeneration});
    }
    struct Frame {float at{};bool wrote{};bool hostSample{};};
    Frame Draw(Id dt,float native,float host){
        const auto tick=now+dt;
        render.frame=1000+dt/16;
        track.observed=tick;en::tracks[0]=track;
        auto local=At(native),target=At(host);Actor::Write(npc.body.data(),&local);
        npc.Evaluated(local);
        auto count=en::rootWrites.load();
        const bool presented=en::PresentRoot(map,&target,tick);
        return {npc.Position().position[0],en::rootWrites.load()!=count,presented};
    }
};

struct Replay {unsigned sharedWrites{},independentWrites{},releasedWrites{};float returnStep{};};
inline Replay Jackson(){
    Scene s;Replay out{};
    s.Draw(0,2.8f,2.8f);
    s.f.SetAction(flinch,rootLineage);s.DifferentInstance();
    out.independentWrites+=s.Draw(16,1.3f,2.8f).wrote;
    s.f.SetAction(impact,rootLineage);s.NpcAction(s.PlayerAction());
    // The measured values are spacings. Place the player at the origin for this
    // one-dimensional replay. The distinct host target is an explicit test input.
    for(const auto& [dt,spacing]:std::array<std::pair<Id,float>,3>{{{32,1.25f},{48,1.17f},{64,1.56f}}})
        out.sharedWrites+=s.Draw(dt,spacing,2.8f).wrote;
    s.NpcAction({});
    const auto release=s.Draw(80,.97f,2.8f);
    out.returnStep=std::fabs(release.at-.97f);
    out.releasedWrites=release.wrote+s.Draw(96,1.23f,2.8f).wrote;
    s.f.SetAction(finish,rootLineage);s.NpcAction(s.PlayerAction());
    out.sharedWrites+=s.Draw(112,1.53f,2.8f).wrote;
    return out;
}

inline void Run(){
    const auto previous=en::readPhysicalAction.exchange(draw::PhysicalAction);
    const auto sample=Jackson();
    Require(sample.sharedWrites==0&&sample.independentWrites==1&&sample.releasedWrites==2&&
            sample.returnStep>0.f&&sample.returnStep<.201f,"physical Jackson club stages and bounded handback");
    Scene s;
    s.NpcAction(s.PlayerAction());
    const auto match=[&]{return draw::PhysicalAction(s.map).attached;};
    const auto pair=draw::PhysicalAction(s.map);
    Require(pair.attached&&pair.name==impact&&pair.slot==s.PlayerAction().slot&&
            pair.generation==s.PlayerAction().generation,"exact current physical move and action handle");
    s.Performer(1);Require(!match(),"partner-only animation stays on ordinary placement");s.Performer(0);
    s.f.Rows(true,false);Require(match(),"enrolled player and NPC controller agree without an NPC participant row");
    Put(Address(s.f.playerRow)+0xd0,s.f.replica.handle);
    Require(!match(),"a selected target does not claim a nonperforming physical player");
    s.Performer(0);s.f.Rows(true);
    auto stale=s.map;++stale.generation;
    Require(!draw::PhysicalAction(stale).attached,"retired NPC handle cannot take placement");
    Put(Address(s.f.action)+0xc,std::uint8_t{1});Require(!match(),"retired action cannot own the root");
    Put(Address(s.f.action)+0xc,std::uint8_t{0});
    s.NpcAction({});s.Draw(0,2.8f,2.8f);s.NpcAction(s.PlayerAction());
    Require(!s.Draw(16,1,2.8f).wrote,"start of a shared action");
    s.f.SetAction(finish,rootLineage);Require(!s.Draw(10015,1.3f,2.8f).wrote,"continuous ownership across a move change");
    Require(s.Draw(10016,1.3f,2.8f).wrote&&s.Draw(10032,1.3f,2.8f).wrote,"ten-second guard returns ordinary placement");
    s.NpcAction({});Require(s.Draw(10048,1.3f,2.8f).hostSample,"separate action resets the continuous interval");
    s.NpcAction(s.PlayerAction());Require(!s.Draw(10064,1.3f,2.8f).wrote,"a later physical move can own its infected");
    // Interrupt selection after the first physical check, before the real writer.
    s.NpcAction({});s.Draw(10080,2.8f,2.8f);
    static Scene* live{};static unsigned reads{};live=&s;reads=0;
    en::readPhysicalAction=+[](const ea::Map& m){
        if(++reads==2)live->NpcAction(live->PlayerAction());
        return draw::PhysicalAction(m);
    };
    Require(!s.Draw(10096,1.2f,2.8f).wrote&&reads==2,"physical attachment started during selection before setter");
    en::readPhysicalAction=previous;
    std::puts("PASS r118 physical infected melee positions and stock handback");
}
}
