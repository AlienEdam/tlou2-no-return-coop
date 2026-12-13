#pragma once
#include "tw_player_locator.hpp"
#include "tw_root_commit.hpp"

namespace replica_root_write_tests {
namespace rw=standalone::root_write;
namespace en=standalone::enemies;
namespace animation=standalone::animation;
namespace locator=tw_player_locator_tests;
using locator::Require;
inline unsigned nativeWrites{};
inline void __fastcall CountWrite(void*,const en::RootPose*){++nativeWrites;}

template<unsigned I> void HostSetter(){
    namespace writers=standalone::motion_writes;
    writers::HostArgument scratch{};
    const float nan=std::numeric_limits<float>::quiet_NaN();
    en::RootPose pose{{1,2,3,1},{0,0,0,1}};
    auto input=pose;
    standalone::tw_player_root_commit::Frame frame{};
    frame.parent.pose.v[7]=1;frame.local.v[3]=1;
    const void* argument{};
    if constexpr(I==0)argument=&frame;
    else if constexpr(I<=2)argument=&input;
    else if constexpr(I<=4)argument=&input.rotation;
    else argument=&input.position;
    auto prepare=[&]{return writers::PrepareHostArgument<I>(scratch,argument,pose,0,[](const auto&){});};
    Require(prepare()!=nullptr,"valid setter argument");
    pose.rotation={};Require(!prepare(),"zero host quaternion");
    pose.rotation[3]=1;pose.position[1]=nan;Require(!prepare(),"invalid host translation");
    pose.position[1]=2;
    if constexpr(I==0||I==1||I==2||I>=5){
        input.position[3]=frame.local.v[3]=nan;
        Require(!prepare(),"invalid retained homogeneous lane");
    }
}
inline void Run(){
    HostSetter<0>();HostSetter<1>();HostSetter<2>();HostSetter<3>();HostSetter<4>();HostSetter<5>();HostSetter<6>();
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const native_join::Body good{{1,2,3,1,0,0,0,1}};
    locator::Fixture f;
    locator::Playable moved{locator::Address(f.vtable),1,f.remote.handle.generation};
    const auto before=f.remote.Pose();
    for(auto writer:{rw::Writer::PartnerLocator,rw::Writer::EnemyLocator}){
        const auto call=[&](const auto& body,auto admit){
            f.Select(body);
            return locator::detail::ApplyTo(f.state.actor,body,locator::mock,f.Receiver(f.remote),admit,nullptr,writer);
        };
        for(unsigned lane=0;lane<8;++lane){
            auto bad=good;bad.v[lane]=nan;
            Require(!call(bad,[]{return true;})&&!f.state.step,"locator rejected invalid lane before native setter");
        }
        auto zero=good;zero.v[7]=0;
        Require(!call(zero,[]{return true;}),"zero locator quaternion");
        Require(!call(good,[&]{
            if(f.state.step==2)f.remote.slot[1]=locator::Address(moved.data);
            return true;
        })&&f.state.step==2&&f.remote.Pose().local.v==before.local.v&&moved.Pose().local.v==before.local.v,
            "relocation between construction and native set leaves both allocations untouched");
        f.remote.slot[1]=f.state.actor;
    }
    namespace commit=standalone::tw_player_root_commit;
    tw_root_commit_tests::Fixture cache;
    Require(cache.Authorize(good),"finite cache seed");
    cache.Commit();
    auto bad=good;bad.v[0]=nan;
    cache.held=true;cache.Compete(bad);
    const auto copies=cache.calls;
    cache.Commit();
    Require(cache.calls==copies&&cache.caches[1].local.v==good.v,"invalid incoming cache source preserves prior cache");
    Require(!animation::PlaceRoot(1,2,bad),"legacy world setter refuses NaN");
    bad=good;bad.v[7]=0;
    Require(!animation::PlaceRoot(1,2,bad),"legacy world setter refuses zero quaternion");
    animation::Frame rig{};animation::Layout layout{};
    rig.skeletonRoot[12]=nan;
    Require(!animation::WriteRig(layout,rig,nullptr),"invalid player rig matrix");
    Require(!standalone::victim_root::Replace({},rig.skeletonRoot,rig.skeletonRoot,nullptr),"invalid enemy rig matrix");
    rig.skeletonRoot={};rig.skeletonRoot[15]=1;
    Require(!standalone::player_math::UsableRigRoot(rig.skeletonRoot),"finite zero basis cannot supply a rig rotation");
    en::Game script{};
    commit::Frame frame{};frame.parent.pose=frame.local=good;
    Require(nr_enemy::ValidLocator(locator::Address(frame),rw::Writer::Teleport),"finite script frame");
    frame.parent.pose.v[7]=0;
    Require(!nr_enemy::ValidLocator(locator::Address(frame),rw::Writer::Teleport),"zero parent quaternion during teleport");
    Require(!script.WalkTo(1,nan,0,0)&&!script.LeashTo(1,nan,0,0)&&!script.faulted,"invalid script input never calls stock");
    standalone::bystander::clips::Script clips{};
    standalone::bystander::Pose reference{};reference.position[0]=nan;
    Require(!clips.Place(1,reference),"invalid script locator");
    en::RootPose target{{1,2,3,1},{0,0,0,1}};
    const auto saved=en::writeNativeRoot;
    nativeWrites=0;en::writeNativeRoot=&CountWrite;
    Require(en::SetRoot(f.state.actor,f.remote.handle,target)&&nativeWrites==1,"current binding reaches enemy native setter");
    for(unsigned i=0;i<8;++i){
        auto invalid=target;(i<4?invalid.position[i]:invalid.rotation[i-4])=nan;
        Require(!en::SetRoot(f.state.actor,f.remote.handle,invalid),"invalid native enemy root lane");
        standalone::enemy_animation::Map map{};map.actor=f.state.actor;map.handle=f.remote.handle.slot;map.generation=f.remote.handle.generation;
        Require(!standalone::infected_root::CanSubmit(map,invalid),"invalid local setter substitution");
    }
    f.remote.slot[1]=locator::Address(moved.data);
    Require(!en::SetRoot(f.state.actor,f.remote.handle,target),"native enemy setter refuses moved body");
    Require(nativeWrites==1,"refused inputs and old allocation never reached the native setter");
    Require(en::SetRoot(locator::Address(moved.data),f.remote.handle,target)&&nativeWrites==2,
            "same retained handle can place the freshly resolved allocation");
    en::writeNativeRoot=saved;
    standalone::tw_movement::Timeline time;standalone::tw_movement::Locator root{{1,2,3},{0,0,0,1}};
    Require(time.State(1,root,nullptr,10),"finite baseline movement sample");
    auto invalid=root;invalid.rotation={};
    Require(!time.State(2,invalid,nullptr,10),"no interpolation through a zero quaternion");
    invalid=root;invalid.position[0]=nan;
    Require(!time.State(2,invalid,nullptr,10),"no extrapolation from NaN");
    nr_enemy::Adapter adapter{0,nullptr};
    Require(!adapter.Walk({}, {nan,0,0})&&!adapter.Teleport({}, {0,nan,0}),"VM-owned NPC locators reject invalid coordinates before lookup");
    Require(time.State(2,root,nullptr,10),"good sample replaces refused sequence at equal receive time");
    standalone::tw_movement::Display shown{};
    Require(time.Draw(10,0,shown,0)&&shown.locatorValid&&shown.locator.position==root.position&&shown.locator.rotation==root.rotation,
            "last finite pose survives missing samples and a zero frame delta");
    const auto journal=rw::Status();
    for(const char* id:{"partner-locator","enemy-locator","partner-cache","partner-world","player-rig","teleport",
                        "script-locator","enemy-rig","enemy-world","enemy-setter","movement","binding changed","invalid transform"})
        Require(journal.find(id)!=std::string::npos,"missing writer or refusal in root journal");
}
}
