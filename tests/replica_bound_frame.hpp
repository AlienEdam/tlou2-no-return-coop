#pragma once
#include "../src/replica_bound_frame.hpp"

namespace replica_bound_frame_tests {
namespace bf=standalone::replica_bound_frame;
using tw_player_locator_tests::Require;
namespace rn=standalone::rendered_native;
namespace ea=standalone::enemy_animation;
namespace animation=standalone::animation;
namespace locator=tw_player_locator_tests;
inline std::uintptr_t dispatchActor{};
inline unsigned calls{},stores{};
inline bool stockSawFinite{};
inline HANDLE atRead{},continueRead{};
inline float consumedX{};
inline void* __fastcall GetPose(void* bound,native_join::Body* out){
    *out=static_cast<const bf::Frame*>(bound)->local;return out;
}
inline std::uintptr_t __fastcall SetFrame(std::uintptr_t actor,const void* value){
    locator::Store(actor+0x100,*static_cast<const bf::Frame*>(value));++stores;return actor;
}
inline std::uintptr_t __fastcall SetWorld(std::uintptr_t actor,const void* value){
    locator::Store(actor+0x130,*static_cast<const native_join::Body*>(value));++stores;return actor;
}
inline std::uint64_t __fastcall Stock(unsigned type,void*,bool){
    alignas(16) native_join::Body world{};
    if(atRead){SetEvent(atRead);WaitForSingleObject(continueRead,10000);rn::ServiceJobFrames();}
    if(type==0x10)rn::LegIkPose(reinterpret_cast<void*>(dispatchActor+0x100),&world);
    else locator::mem::Read(dispatchActor+0x130,world);
    consumedX=world.v[0];
    stockSawFinite=bf::FiniteWorld(world);++calls;SetLastError(712);return 43;
}
using Exercise=void(*)(locator::Fixture&,const bf::Frame&);
inline void Dispatch(Exercise exercise=nullptr){
    locator::Fixture f;
    locator::Playable enemy(locator::Address(f.vtable),2,51);
    // Only the seat array and the first parent-table page have backing storage.
    auto* image=static_cast<std::byte*>(VirtualAlloc(nullptr,0x9000000,MEM_RESERVE,PAGE_NOACCESS));
    Require(image!=nullptr,"fixture virtual image reservation");
    struct Release {void* image;~Release(){VirtualFree(image,0,MEM_RELEASE);}} release{image};
    for(auto off:{0x4122000,0x8f0b000})
        Require(VirtualAlloc(image+off,4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,"fixture table page");
    locator::mem::game=reinterpret_cast<std::uintptr_t>(image);
    locator::Store(locator::mem::game+0x41227b0,f.seats);
    const auto id=std::uint64_t{82};
    for(auto* receiver:{&f.local,&f.remote,&enemy})locator::Store(locator::Address(receiver->data)+0xc0,id);
    animation::Binding binding{};binding.local=f.local.handle;binding.partner=f.remote.handle;binding.ticket=1;
    const auto oldLease=animation::publishedBinding.load();
    animation::PublishJobBinding(std::make_shared<const animation::Lease>(binding));
    const auto oldAllowed=native_join::shared.actorAllowed.exchange(true);
    const auto oldPass=standalone::tw_player_root_owner::passActor.exchange(0);
    const auto oldPose=animation::fixtureBoundPose;animation::fixtureBoundPose=&GetPose;
    const auto oldSet=rn::stockTransform;rn::stockTransform[0]=&SetFrame;rn::stockTransform[1]=&SetWorld;
    const auto oldStock=ea::original;ea::original=&Stock;
    const auto oldMaps=ea::mapped;const auto oldCount=ea::count.load();
    const auto oldScope=ea::activeScope.exchange(771);const auto oldActive=ea::active.exchange(true);
    const auto oldHost=ea::host.exchange(false);
    ea::Map m{};m.actor=locator::Address(enemy.data);m.id=id;m.scope=771;m.handle=enemy.handle.slot;
    m.generation=enemy.handle.generation;
    std::array<ea::Map,ea::Slots> maps{};maps[0]=m;ea::MapActors(maps,1,false);
    bf::Frame good{};good.parent.pose.v[7]=1;good.local.v={32,18,-7,1,0,0,0,1};
    auto bad=good;bad.local.v[0]=std::numeric_limits<float>::quiet_NaN();
    std::array<std::byte,0x1d0> data{};
    auto invoke=[&](locator::Playable& target,const bf::Frame& frame){
        dispatchActor=locator::Address(target.data);locator::Store(dispatchActor+0x100,frame);
        locator::Store(locator::Address(data)+0x1b8,target.handle);
        const auto prior=calls;
        Require(rn::AroundJob(0x10,data.data(),false)==43&&GetLastError()==712&&calls==prior+1,
                "dispatch preserves stock return, last error and call count");
    };
    const auto oldReader=rn::stockLegPose;rn::stockLegPose=&GetPose;
    const auto oldThread=rn::frameThread.exchange(0);rn::ServiceJobFrames();
    if(exercise)exercise(f,good);
    else{
        for(auto* target:{&f.remote,&enemy}){
            const auto prior=stores;
            invoke(*target,good);Require(stockSawFinite&&stores==prior,"finite job checkpoint only");
            invoke(*target,bad);
            Require(stockSawFinite&&stores==prior&&std::isnan(target->Pose().local.v[0]),"job restores only the consumer pose");
            rn::ServiceJobFrames();
            Require(stores==prior+1&&target->Pose().local.v==good.local.v,"frame thread completes the shared repair");
            auto& history=rn::jobFrames[target==&enemy?0:ea::Slots];
            {std::lock_guard guard(history.lock);history.retryAfter=UINT64_MAX;}
            for(unsigned n=0;n<60;++n){
                invoke(*target,bad);rn::ServiceJobFrames();
                Require(stockSawFinite&&consumedX==good.local.v[0]&&stores==prior+1,
                        "every repeated NaN gets a finite private pose without more shared stores");
            }
            auto attached=bad;attached.parent.names[0]=73;
            {std::lock_guard guard(history.lock);history.retryAfter=0;}
            invoke(*target,attached);rn::ServiceJobFrames();
            Require(stockSawFinite&&stores==prior+2&&target->Pose().parent.index==73,"world repair preserves changed attachment");
            standalone::tw_player_root_owner::passActor.store(1);
        }
        const auto prior=stores;
        atRead=CreateEventW(nullptr,TRUE,FALSE,nullptr);continueRead=CreateEventW(nullptr,TRUE,FALSE,nullptr);
        Require(atRead&&continueRead,"worker rendezvous allocated");
        {std::lock_guard guard(rn::jobFrames.back().lock);rn::jobFrames.back().retryAfter=0;}
        auto worker=std::async(std::launch::async,[&]{invoke(f.remote,bad);});
        const auto reached=WaitForSingleObject(atRead,10000);
        auto newer=good;newer.local.v[0]=99;
        if(reached==WAIT_OBJECT_0)locator::Store(locator::Address(f.remote.data)+0x100,newer);
        SetEvent(continueRead);worker.get();CloseHandle(atRead);CloseHandle(continueRead);atRead=continueRead=nullptr;
        Require(reached==WAIT_OBJECT_0&&rn::pendingRepairs.load()!=0,"worker cannot drain game-thread requests");
        rn::ServiceJobFrames();
        Require(stores==prior&&consumedX==99&&f.remote.Pose().local.v[0]==99,"intervening game write survives consumer and drain");
        invoke(f.local,bad);Require(!stockSawFinite&&stores==prior,"physical player excluded");
        ea::host.store(true);invoke(enemy,bad);Require(!stockSawFinite&&stores==prior,"authoritative enemy excluded");
        ea::host.store(false);ea::count.store(0);invoke(enemy,bad);Require(!stockSawFinite&&stores==prior,"unmapped actor excluded");
    }
    rn::stockLegPose=oldReader;rn::frameThread.store(oldThread);
    ea::original=oldStock;rn::stockTransform=oldSet;animation::fixtureBoundPose=oldPose;
    ea::MapActors(oldMaps,oldCount,oldHost);ea::activeScope=oldScope;ea::active=oldActive;
    standalone::tw_player_root_owner::passActor=oldPass;
    animation::PublishJobBinding(oldLease);native_join::shared.actorAllowed.store(oldAllowed);
}
inline void Run(){
    Dispatch();
    const float nan=std::numeric_limits<float>::quiet_NaN();
    for(bool player:{true,false}){
        bf::Checkpoint history;
        bf::Life life{19,41,99,7};
        bf::Sample live{},moved{};
        live.frame.parent.pose.v[7]=1;
        live.world.v={32,8,-4,1,0,0,0,1};
        live.frame.local=live.world;
        const auto initial=live;
        bf::Sample* resolved=&live;
        bf::Sample* expected=&live;
        bool owned=true,relocate=false;
        unsigned writes=0;
        auto current=[&]{return owned&&resolved==expected;};
        auto read=[&](bf::Sample& out){out=*resolved;return true;};
        auto restore=[&](const bf::Sample&,const bf::Sample& good){
            if(relocate)resolved=&moved;
            if(!current())return false;
            *resolved=good;++writes;return true;
        };
        auto before=[&]{return bf::Before(history,life,current,read,restore);};
        Require(before()==bf::Outcome::Finite&&writes==0,"finite entry passes unchanged");
        for(unsigned i:{0u,1u,2u,4u,5u,6u,7u}){
            live.world.v[i]=nan;
            if(i%2)live.frame.local.v[i]=nan; // Also exercise a bad composition with finite raw storage.
            const auto result=before();
            Require(result==bf::Outcome::Restored&&live.world.v==initial.world.v,"stock sees prior finite frame");
            bf::Record(history,result,player,life,0x10,41,100);
        }
        live.world.v[3]=nan;
        Require(before()==bf::Outcome::Finite,"retail does not test world translation W");
        live=initial;before();
        live.world.v[1]=nan;moved=live;relocate=true;
        const auto savedWrites=writes;
        Require(before()==bf::Outcome::Failed&&writes==savedWrites&&std::isnan(live.world.v[1]),
                "relocation before store cannot write either allocation");
        expected=resolved;relocate=false;
        Require(before()==bf::Outcome::Restored&&moved.world.v==initial.world.v&&std::isnan(live.world.v[1]),
                "same life can restore at its new address");
        moved.world.v[2]=nan;++life.generation;
        Require(before()==bf::Outcome::NoHistory&&std::isnan(moved.world.v[2]),"generation reuse refuses stale history");
        --life.generation;++life.scope;
        Require(before()==bf::Outcome::NoHistory,"room or lease change refuses history");
        --life.scope;++life.actorId;
        Require(before()==bf::Outcome::NoHistory,"different entity sharing a slot refuses history");
        owned=false;
        Require(before()==bf::Outcome::Unobserved&&writes==savedWrites+1,"unowned receiver untouched");
        owned=true;--life.actorId;
        auto ineffective=[](const auto&,const auto&){return true;};
        Require(bf::Before(history,life,current,read,ineffective)==bf::Outcome::Failed,"failed readback is never reported as repaired");
    }
    bf::Checkpoint repeat;bf::Life repeated{1,2,3,4};unsigned requests{};
    const auto start=bf::events.next.load();
    for(unsigned ms=0;ms<3000;++ms){
        requests+=bf::Request(repeat,repeated,16,ms);
        bf::Record(repeat,bf::Outcome::JobRestored,true,repeated,16,2,ms);
    }
    Require(requests==3&&bf::events.next.load()-start==3,"3000 repeated NaNs cap native requests and journal writes");
    ++repeated.generation;Require(bf::Request(repeat,repeated,16,2999),"new life can request an immediate repair");
    standalone::replica_jobs::EnemyHandles keys;
    for(unsigned i=0;i<32;++i)keys.Set(i,0x1000+(std::uintptr_t{i}<<40));
    for(unsigned i=0;i<32;++i)Require(keys.Find(0x1000+(std::uintptr_t{i}<<40))==i,"colliding handle filter");
    Require(keys.Find(0x1000+(std::uintptr_t{32}<<40))==32,"absent colliding handle excluded");
    keys.Set(0,0);Require(keys.Find(0x1000)==32,"retired key excluded");
    const auto events=bf::Status();
    Require(events.find("remote player")!=std::string::npos&&events.find("enemy copy")!=std::string::npos&&
            events.find("restored")!=std::string::npos,"repair journal includes both copy roles");
    std::puts("PASS replica pre-job bound frame repairs, ownership, relocation, life changes and readback");
}
}
