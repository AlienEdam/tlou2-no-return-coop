#pragma once
#include "../src/enemies.hpp"

namespace r26_runner_root_fixture {
namespace en=standalone::enemies;
namespace an=standalone::enemy_animation;
namespace roots=standalone::enemy_roots;
namespace rt=standalone::r97_roots;
namespace melee=standalone::r97_melee;
namespace paired=standalone::paired_melee;
namespace mem=native_join::native;
using Pose=roots::Pose;
inline Pose At(float x,float y,float z){return {{x,y,z,1},{0,0,0,1}};}
inline void RecordedHandoffs(){
    roots::Follow follow;bool warp{};Pose held{};
    const auto first=At(8.20176f,2.03025f,-248.45221f),second=At(8.47515f,2.03883f,-248.70036f);
    const auto native=At(2.52551f,2.02742f,-241.70168f);
    follow.Next(first,first,{},1000,warp,true);
    Check(follow.Missing(native,1035,held)&&roots::Distance(held,first)<.001f,
          "a missing host draw keeps the last displayed approach position while the native body is 8.82 m behind");
    auto shown=follow.Next(native,second,{},1074,warp,true);
    Check(!warp&&roots::Distance(first,shown)<.38f&&roots::Distance(shown,second)<.001f,
          "the recorded 74 ms draw-to-motion transition follows the 0.369 m host advance");
    const auto approach=At(18.46165f,2.18437f,-267.37149f),local=At(16.53687f,2.09024f,-265.70984f);
    follow.Local(approach,2000);
    const auto swing=follow.Next(local,approach,{},2015,warp,true);
    Check(roots::Distance(swing,approach)<.001f&&roots::Distance(swing,local)>2.53f,
          "upward windup starts from the last drawn host approach despite the displaced local defensive animation");
    const auto backNative=At(16.66150f,2.07493f,-267.25241f),backHost=At(20.86167f,2.27767f,-269.32706f);
    for(unsigned i=1;i<=60;++i)shown=follow.Next(local,backHost,{},2015+16*i,warp,true);
    const auto released=follow.Next(backNative,backHost,{},2991,warp,true);
    Check(roots::Distance(released,shown)<.001f&&roots::Distance(released,backHost)<.001f&&roots::Distance(released,backNative)>4.68f,
          "releasing local defense does not pull the visible runner back to the recorded 4.689 m displaced locator");
    Check(!follow.Missing(backNative,3400,held),"expired authority cannot hold the displayed location indefinitely");
}
template<std::size_t Size> struct alignas(16) Storage {
    std::array<unsigned char,Size> bytes{};
    std::uintptr_t Addr()const{return reinterpret_cast<std::uintptr_t>(bytes.data());}
    template<class T>void Set(std::size_t at,const T& value){std::memcpy(bytes.data()+at,&value,sizeof(value));}
    template<class T>T Get(std::size_t at)const{T out{};std::memcpy(&out,bytes.data()+at,sizeof(out));return out;}
};
using Block=Storage<0x260>;
inline void __fastcall WriteLocator(void* actor,const Pose* value){
    std::memcpy(static_cast<unsigned char*>(actor)+0x100,value,sizeof(*value));
}
inline Pose* __fastcall ReadLocator(void* locator,Pose* out){std::memcpy(out,locator,sizeof(*out));return out;}
inline void* __fastcall SolveWorld(void* matrix,unsigned joint){
    std::uintptr_t mask{},worlds{},locals{};
    const auto at=reinterpret_cast<std::uintptr_t>(matrix);
    if(joint>1||!nr_enemy::Read(at+0x60,mask)||!nr_enemy::Read(at+0xa8,worlds)||!nr_enemy::Read(at+0xa0,locals))return nullptr;
    standalone::player_math::Pose base{};std::array<float,3> scale{};
    if(!standalone::player_math::Decompose(*static_cast<standalone::player_math::Matrix*>(matrix),base,scale))return nullptr;
    rt::Pose bone{},world{};
    if(!nr_enemy::Read(locals+joint*sizeof(bone),bone)||
       !standalone::pair_alignment::Compose({base.position,base.rotation},bone,world))return nullptr;
    *reinterpret_cast<std::uint64_t*>(mask)|=1ull<<joint;
    const auto slot=worlds+joint*sizeof(world);std::memcpy(reinterpret_cast<void*>(slot),&world,sizeof(world));
    return reinterpret_cast<void*>(slot);
}
struct Rig {
    Storage<0x4600> enemy{};Block player,enemyHandle,playerHandle,job,instance,rig,hier,names,locals,models,worlds,modelMask,worldMask;
    Block behaviors,behaviorArray,behavior,perception,movement;
    void StockRoot(){
        const auto body=enemy.Get<Pose>(0x100);
        instance.Set(0x40,standalone::player_math::MatrixFrom({body.position,body.rotation}));
        SolveWorld(instance.bytes.data()+0x40,0);
    }
};
template<class Exercise> inline void GuestDraw(Exercise exercise){
    Rig r{};auto& enemy=r.enemy;auto& player=r.player;auto& enemyHandle=r.enemyHandle;auto& playerHandle=r.playerHandle;
    auto& job=r.job;auto& instance=r.instance;auto& rig=r.rig;auto& hier=r.hier;auto& names=r.names;
    auto& locals=r.locals;auto& models=r.models;auto& worlds=r.worlds;auto& modelMask=r.modelMask;auto& worldMask=r.worldMask;
    constexpr std::uint64_t scope=1,spawn=0x74b9395b6091f8aaULL,guestId=1091,hostId=1103,playerId=2049,look=18;
    constexpr std::uint64_t episode=21,move=0x1744;
    constexpr std::uint32_t generation=27464,playerGeneration=8;
    const auto now=GetTickCount64();
    const auto native=At(16.54f,2.09f,-265.71f),last=At(18.46f,2.18f,-267.37f);
    const auto defender=At(17.0f,2.f,-266.f);
    const auto original=standalone::player_math::MatrixFrom({native.position,native.rotation});
    r.behaviors.Set(8,r.behaviorArray.Addr());r.behaviorArray.Set(0,r.behavior.Addr());r.behavior.Set(0x84,std::uint8_t{5});
    r.perception.Set(0x38,std::uint8_t{1});enemy.Set(0x4560,std::uint8_t{4});enemy.Set(0x3008,r.behaviors.Addr());
    enemy.Set(0x3038,r.perception.Addr());enemy.Set(0x31a0,r.movement.Addr());locals.Set(0,rt::Pose{});locals.Set(sizeof(rt::Pose),rt::Pose{});
    enemy.Set(0,an::game+0x2b9e658);enemy.Set(0x80,enemyHandle.Addr());enemy.Set(0x94,generation);enemy.Set(0xc0,guestId);
    enemy.Set(0x100,native);enemy.Set(0x180,look);enemy.Set(0x1c0,instance.Addr());enemyHandle.Set(8,enemy.Addr());
    player.Set(0x94,playerGeneration);player.Set(0xc0,playerId);player.Set(0x100,defender);playerHandle.Set(8,player.Addr());
    std::array<mem::Handle,2> seats{{{playerHandle.Addr(),playerGeneration,0},{}}};
    const auto oldGame=mem::game;mem::game=reinterpret_cast<std::uintptr_t>(seats.data())-0x41227b0;
    instance.Set(0x28,rig.Addr());instance.Set(0xd8,hier.Addr());instance.Set(0x138,names.Addr());instance.Set(0x40,original);
    instance.Set(0xe0,locals.Addr());instance.Set(0xe8,worlds.Addr());instance.Set(0xf0,models.Addr());
    instance.Set(0x80,modelMask.Addr());instance.Set(0xa0,worldMask.Addr());
    rig.Set(0x34,42u);rig.Set(0x48,2u);rig.Set(0x50,hier.Addr());rig.Set(0x68,names.Addr());
    hier.Set(0x2c,0x70u);hier.Set(0x80,std::uint16_t{2});hier.Set(0x82,std::uint16_t{2});
    hier.Set(0x3c,0xa0u);hier.Set(0xb4,0x40u);hier.Set(0xe4,-1);hier.Set(0xf4,0);
    names.Set(0,std::uint64_t{0x51});names.Set(16,std::uint64_t{0x62});worldMask.Set(0,std::uint64_t{3});
    job.Set(0x1b8,enemyHandle.Addr());job.Set(0x1c0,generation);
    const an::Map map{enemy.Addr(),guestId,look,spawn,scope,generation,0,hostId,enemyHandle.Addr()};
    std::array<an::Map,an::Slots> maps{};maps[0]=map;
    an::MapActors(maps,1,false);an::activeScope=scope;an::active=true;an::nativeCommands=true;
    const auto oldWriter=en::writeNativeRoot;en::writeNativeRoot=&WriteLocator;
    const auto allowed=native_join::shared.actorAllowed.exchange(true);
    an::readNativeRoot=&ReadLocator;an::worldJoint=&SolveWorld;an::presentRoot=&en::PresentRoot;
    an::presentDefenseRoot=&en::PresentDefenseRoot;an::localRootShown=&en::ObserveLocalRoot;
    an::localMeleeOwnsRoot=[](const an::Map& m,an::Clock t){return melee::Owns(m.scope,m.id,t);};
    const nr_enemy::Link link{61,72,1,3,now,true,false,true};en::channel.LinkState(link);
    const auto oldScope=en::scopeVersion.load();en::scopeVersion=scope;en::worldActive=true;
    en::Track t{};Check(nr_enemy::RawBinding(map.actor,t.binding),"fixture has the live controlled NPC components");t.key={1,3,1,spawn,guestId,0};
    t.observed=now;t.version=scope;t.peerId=hostId;t.ownership=39;t.boundAt=now-60;t.firstMotionSequence=1;t.firstMotionUs=90000;
    auto& sample=t.current;sample.hostBoot=link.hostBoot;sample.joinBoot=link.joinBoot;sample.run=link.run;sample.encounter=link.encounter;
    sample.received=now;sample.sequence=4;sample.spawner=spawn;sample.capturedUs=150000;sample.look=look;sample.poseReady=true;
    sample.pose.position={last.position[0],last.position[1],last.position[2]};
    en::tracks[0]=t;en::trackCount=1;en::publishedRoots=1;
    auto& h=en::rootHistory[0];h.Select(t,map,now-20);h.follow.Local(last,now-20);
    melee::VisualPhase phase{scope,episode,move,spawn,hostId,guestId,playerId,map.actor,player.Addr(),generation,playerGeneration,0,false};
    Check(melee::defense.Observe(phase,now),"signed local defense phase is live for both native participants");
    paired::Local local{};local.scope=paired::From(link);local.version=scope;local.actor=map.actor;local.generation=generation;
    local.pair={spawn,guestId,hostId,move,0,true};local.at=now;local.observed=true;local.episode=episode;
    paired::channel.Observe(local);
    const auto receipts=en::defenseRoots.load();
    an::Render(job.bytes.data(),8,true);
    const auto physical=enemy.Get<Pose>(0x100);
    Check(en::RootMatches(physical,last)&&player.Get<Pose>(0x100).position==defender.position,
          "P2's native root job starts at the signed attack position and leaves the defender intact");
    r.StockRoot();an::Render(job.bytes.data(),0x10,false);
    const auto shown=instance.Get<standalone::victim_root::Matrix>(0x40);
    Check(en::defenseRoots==receipts+1&&std::fabs(shown[12]-last.position[0])<.001f&&
          std::fabs(shown[14]-last.position[2])<.001f&&worldMask.Get<std::uint64_t>(0)==3&&
          en::RootMatches(enemy.Get<Pose>(0x100),last)&&player.Get<Pose>(0x100).position==defender.position,
          "the normal guest draw and physical attacker follow P1 with zero native command lists");
    const auto& before=map;
    auto other=before;++other.peerId;
    Check(!an::DefenseMatches(phase,other,{playerId,player.Addr(),playerGeneration})&&
          !an::DefenseMatches(phase,before,{playerId,player.Addr(),playerGeneration+1}),
          "the guest renderer rejects another host enemy and a recycled physical defender");
    auto bad=t;++bad.current.joinBoot;
    Check(!en::DefenseSample(bad,map,link,now)&&!en::DefenseSample(t,map,link,now+151),
          "wrong peer and stale authenticated movement cannot place a local defensive actor");
    ++bad.current.spawner;bad.current.joinBoot=sample.joinBoot;
    Check(!en::DefenseSample(bad,map,link,now),"a movement source from another spawn cannot supply the attack root");
    en::tracks[0].current.received=t.boundAt-1;
    an::Render(job.bytes.data(),0x10,false);
    Check(en::defenseRoots==receipts+1&&instance.Get<standalone::victim_root::Matrix>(0x40)==shown,
          "a packet from the previous ownership lease cannot alter the rendered world cache");
    en::tracks[0]=t;
    exercise(r,map,phase,link,t,now);
    an::slots[0].defense={};an::slots[0].layout={};an::slots[0].actor={};
    en::writeNativeRoot=oldWriter;native_join::shared.actorAllowed=allowed;
    melee::defense.Reset();paired::channel.Reset();en::publishedRoots=0;en::trackCount=0;en::tracks[0]={};
    en::worldActive=false;en::scopeVersion=oldScope;en::channel.LinkState({});
    an::active=false;an::nativeCommands=false;an::MapActors({},0,false);an::activeScope=0;
    an::readNativeRoot=nullptr;an::worldJoint=nullptr;an::presentRoot=nullptr;an::presentDefenseRoot=nullptr;
    an::localMeleeOwnsRoot=nullptr;an::localRootShown=nullptr;mem::game=oldGame;
}
}
inline void R26RunnerRootTests(){
    r26_runner_root_fixture::RecordedHandoffs();
    r26_runner_root_fixture::GuestDraw([](auto&&...){ });
}
