#pragma once
namespace r23_native_draw_fixture {
namespace an=standalone::animation;
namespace detail=an::native_secondary;
namespace extra=standalone::player_secondary;
namespace math=standalone::player_math;
// The archived playable Jesse skeleton has 109 core joints and 304 total.
inline void PlayerWorkload(){
    constexpr unsigned core=109,total=304,draws=48;
    const an::Rig rig{0x38d0ce9f2b6359ecULL,17,0x2b99c2fa,0xb7cededd,core,total};
    std::array<math::Matrix,total> models{};
    std::array<math::Pose,total> worlds{};
    std::array<std::int16_t,an::MaxBones> parents{};
    an::SecondaryMask modelBits{},worldBits{};modelBits.fill(~0ULL);worldBits.fill(~0ULL);
    an::Layout layout{};layout.rig=rig;layout.coreParents=&parents;
    layout.models=reinterpret_cast<std::uintptr_t>(models.data());layout.worlds=reinterpret_cast<std::uintptr_t>(worlds.data());
    layout.modelMask=reinterpret_cast<std::uintptr_t>(modelBits.data());layout.worldMask=reinterpret_cast<std::uintptr_t>(worldBits.data());
    an::Frame owner{};owner.rig=rig;owner.joints.resize(core);
    const math::Pose turned{{.1f,1.7f,.3f,1.f},{0.f,.70710677f,0.f,.70710677f}};
    models.fill(math::MatrixFrom(turned));worlds.fill(turned);
    for(auto& joint:owner.joints)joint.model=math::IdentityMatrix;
    for(unsigned i=core;i<total;++i){
        parents[i]=static_cast<std::int16_t>(i%core);
        extra::Row row;row.index=static_cast<std::uint16_t>(i);row.flags=extra::Model|extra::World|extra::ParentWorld;
        row.model=math::IdentityMatrix;row.model[12]=.08f;row.relative={{.08f,.02f,0.f,1.f},{0.f,0.f,0.f,1.f}};
        owner.secondary.push_back(row);
    }
    const auto current=[](){return true;};
    const unsigned components=2*(total-core);
    const auto measure=[&](bool dirty){
        const auto start=std::chrono::steady_clock::now();
        for(unsigned frame=0;frame<draws;++frame){
            if(dirty)for(unsigned i=core;i<total;++i){models[i][12]=13.f;worlds[i].position[0]=-140.f;}
            const auto result=detail::Apply(layout,owner,current);
            Check(result.verified==components&&result.repaired==(dirty?components:0u)&&!result.unavailable&&!result.retired,
                "all active components on the playable Jesse-sized skeleton verify on each simulated draw");
        }
        return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-start).count()/draws;
    };
    const auto repairUs=measure(true),intactUs=measure(false);
    std::cout<<"r23_player_secondary_load {\"drawsPerMode\":"<<draws<<",\"core\":"<<core<<",\"total\":"<<total
             <<",\"componentsPerDraw\":"<<components<<",\"repairMeanUs\":"<<repairUs<<",\"intactMeanUs\":"<<intactUs<<"}\n";
}
inline void Run(){
    PlayerWorkload();
    const an::Rig actorRig{0x38d0ce9f2b6359ecULL,17,2,9,2,5};
    std::array<math::Matrix,5> models{};models.fill(math::IdentityMatrix);
    std::array<math::Pose,5> worlds{};
    for(auto& row:worlds){row.position[3]=1;row.rotation[3]=1;}
    std::array<std::int16_t,an::MaxBones> parents{};
    parents[2]=parents[3]=parents[4]=1;
    std::uint64_t modelBits=31,worldBits=31;
    an::Layout layout{};layout.rig=actorRig;layout.coreParents=&parents;
    layout.models=reinterpret_cast<std::uintptr_t>(models.data());layout.worlds=reinterpret_cast<std::uintptr_t>(worlds.data());
    layout.modelMask=reinterpret_cast<std::uintptr_t>(&modelBits);layout.worldMask=reinterpret_cast<std::uintptr_t>(&worldBits);
    an::Frame frame{};frame.rig=actorRig;frame.joints.resize(actorRig.core);
    frame.joints[1].model=math::IdentityMatrix;frame.joints[1].model[13]=1.6f;
    const math::Pose desiredParent{{.1f,1.7f,.3f,1.f},{0.f,.70710677f,0.f,.70710677f}};
    models[1]=math::MatrixFrom(desiredParent);worlds[1]=desiredParent;
    worlds[1].position={110.f,3.f,-25.f,1.f};
    extra::Row face;face.index=2;face.flags=extra::Model|extra::World|extra::ParentWorld;
    face.model=frame.joints[1].model;face.model[12]=.08f;
    face.relative={{.08f,.02f,.01f,1.f},{0,0,0,1}};
    frame.secondary.push_back(face);
    // World-only data in character-root space cannot correct a native head
    // whose independent animation already turned. Its local row stays intact.
    auto rootOnly=face;rootOnly.index=4;rootOnly.flags=extra::World;frame.secondary.push_back(rootOnly);
    math::Matrix wanted{};Check(extra::Reanchor(frame.joints[1].model,models[1],face.model,wanted),"valid facial parent transformation");
    const auto wantedWorld=extra::WorldFrom(worlds[1],face.relative);
    const auto beforeModels=models;const auto beforeWorlds=worlds;
    models[2][12]=13;worlds[2].position={-140,44,700,1};
    const auto testCurrent=[](){return true;};
    auto result=detail::Apply(layout,frame,testCurrent);
    Check(!result.retired&&result.verified==2&&result.repaired==2&&result.unavailable==1&&
        detail::Near(models[2],wanted)&&detail::Near(worlds[2],wantedWorld),
        "a successful native body with loaded clips still repairs an exploded secondary face onto its actual native head");
    for(unsigned k:{0u,1u,3u,4u})Check(models[k]==beforeModels[k]&&worlds[k].position==beforeWorlds[k].position&&
        worlds[k].rotation==beforeWorlds[k].rotation,"native core and unowned or differently anchored secondary rows retain their pose");
    for(auto& v:worlds[2].rotation)v=-v;
    result=detail::Apply(layout,frame,testCurrent);
    Check(result.verified==2&&!result.repaired,"equivalent quaternion signs and an intact model do not trigger another native face write");
    modelBits&=~(1ULL<<2);worldBits&=~(1ULL<<2);
    result=detail::Apply(layout,frame,testCurrent);
    Check(result.repaired==2&&(modelBits&4)&&(worldBits&4),"the owner can initialize a missing native row only with a proved receiving parent");
    auto wrong=frame;wrong.rig.topology++;models[2][12]=12;
    Check(detail::Apply(layout,wrong,testCurrent).retired&&models[2][12]==12,"same-count incompatible skeleton cannot apply facial offsets");
    unsigned attempts{};
    result=detail::Apply(layout,frame,[&]{return ++attempts==1;});
    Check(result.retired&&!result.repaired&&models[2][12]==12,"a retired actor cannot take a pending native face repair");
    frame.secondary.clear();
    Check(!detail::Apply(layout,frame,testCurrent).verified&&models[2][12]==12,"missing owner facial evidence leaves the native draw intact");
}
}
