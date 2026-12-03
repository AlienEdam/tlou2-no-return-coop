#pragma once
#include "tests_enemies.hpp"
#include <memory>

inline void EnemyRetargetUnits(){
    namespace an=standalone::enemy_animation;namespace rt=standalone::enemy_retarget;
    enemy_fixture::InfectedActor target(true);nr_enemy::Binding nativeBinding;
    Check(nr_enemy::RawBinding(target.Address(target.body),nativeBinding),"retarget fixture owns its native body");
    const nr_enemy::Key key{1,1,5,23,nativeBinding.id,2};const auto map=an::Mapping(nativeBinding,key,8,52);
    an::Layout layout;Check(an::Bind(map,layout,1000)&&layout.rootIndex==0&&(layout.jointNames[0]&rt::RootBit),"unique parentless core identified from the native hierarchy");
    auto donor=std::make_unique<nr_enemy::pose::Frame>();donor->hasNames=true;donor->rig={88,5,3,0x1003};donor->names=layout.jointNames;
    an::JointMap indices{};Check(an::Compatible(layout,*donor,indices)&&an::CompleteCore(layout,donor->rig,indices),"cosmetic tail changes retain a fully matched animated core across rigs");
    donor->names[2]=42;Check(an::Compatible(layout,*donor,indices)&&!an::CompleteCore(layout,donor->rig,indices)&&indices[2]<0,
                            "partial differing rigs keep the unrelated local joint");
    target.locals[0].position={2,3,1,1};target.locals[1].position={0,1.2f,0,1};target.locals[1].scale={.9f,1.2f,.8f,0};
    target.locals[2].rotation={0,.6f,.0f,.8f};target.locals[2].position={.1f,.3f,.2f,1};
    const auto untouched=target.locals[2];const auto scaled=target.locals[1].scale;
    donor->local[0].position={.5f,.3f,0,1};donor->local[1].position={0,.6f,0,1};
    donor->local[1].rotation={.6f,0,0,.8f};donor->local[1].scale={2,2,2,0};
    const auto oldGetter=an::worldJoint;an::worldJoint=enemy_fixture::InfectedActor::Joint;rt::Motion motion;
    Check(an::WriteLocals(layout,*donor,&indices,&motion)&&rt::Close(rt::XYZ(target.locals[0].position),{2,3,1}),"calibration preserves guest origin even with a different donor rig");
    donor->local[0].position={.75f,.8f,-.2f,1};donor->local[1].position={.36f,.48f,0,1};
    Check(an::WriteLocals(layout,*donor,&indices,&motion)&&rt::Close(rt::XYZ(target.locals[0].position),{2.25f,3.5f,.8f})&&
          rt::Close(rt::XYZ(target.locals[1].position),{.72f,.96f,0}),"an animated translation moves the common root and rotates the guest's own bone offset");
    Check(target.locals[1].scale==scaled&&target.locals[1].rotation==donor->local[1].rotation&&target.locals[2].position==untouched.position&&
          target.locals[2].rotation==untouched.rotation,"identical names retain donor action while guest proportions and unrelated cosmetic nodes survive");
    for(unsigned i=0;i<12;++i)Check(an::WriteLocals(layout,*donor,&indices,&motion),"repeated held donor pose stays valid");
    Check(rt::Close(rt::XYZ(target.locals[0].position),{2.25f,3.5f,.8f})&&rt::Close(rt::XYZ(target.locals[1].position),{.72f,.96f,0}),"a held or repeatedly blended displacement cannot accumulate");
    motion.Suspend();donor->local[0].position[0]+=5;
    Check(an::WriteLocals(layout,*donor,&indices,&motion)&&!motion.joints[0].calibrated&&rt::Close(rt::XYZ(target.locals[0].position),{2.25f,3.5f,.8f}),
          "resuming after silence cannot seed from the previous displayed offset");
    target.locals[0].position={4,2,1,1};
    Check(an::WriteLocals(layout,*donor,&indices,&motion)&&motion.joints[0].calibrated&&rt::Close(rt::XYZ(target.locals[0].position),{4,2,1}),"new genuine receiver sample starts a relative origin");
    donor->local[0].position[0]+=3;Check(an::WriteLocals(layout,*donor,&indices,&motion)&&rt::Close(rt::XYZ(target.locals[0].position),{4,2,1}),"discontinuous donor root cannot stretch the model");
    rt::Joint incompatible;rt::Position opposed{0,-1,0,1};Check(!incompatible.Apply({0,1,0,1},opposed,false)&&opposed[1]==-1,"uncalibrated opposite axes cannot deform a bone");
    an::worldJoint=oldGetter;
    an::Layout ambiguous;ambiguous.rig={2,5,5,19};std::array<std::int16_t,nr_enemy::pose::MaxJoints> parents{};
    parents[0]=-1;parents[1]=parents[2]=0;parents[3]=1;parents[4]=2;
    ambiguous.jointNames={101,202,202,303,404};an::ValidatePaths(ambiguous,parents);
    Check(ambiguous.jointNames[0]==101&&!ambiguous.jointNames[1]&&!ambiguous.jointNames[2]&&!ambiguous.jointNames[3]&&!ambiguous.jointNames[4],"duplicate parent paths also disqualify all ambiguous descendants");
    Check(an::JointPath(2,0,334,56)!=an::JointPath(2,0,335,56)&&!an::JointPath(2,2,0,56),"different ancestry and unnamed ancestors cannot map by a shared terminal label");
}
