#pragma once

namespace r23_secondary_tests {
namespace pm=standalone::player_math;
namespace sec=standalone::player_secondary;
using Memory=movement_fixture::RigMemory;
inline pm::Pose Point(float x,float y,float z){return {{x,y,z,1},{0,0,0,1}};}
inline void Store(Memory::World& out,const pm::Pose& p){std::memcpy(out.data(),&p,sizeof(p));}
inline bool Near(float a,float b){return std::abs(a-b)<.001f;}
inline void Run(){
    constexpr std::uint64_t jesse=0x38d0ce9f2b6359ecull;
    constexpr unsigned head=7,jaw=90,faceModel=91,hairWorld=92,worldOnly=93,localCheek=98;
    auto f=MakePose(jesse,{17,22,0},0.f);f.jobUs=15000;f.nativeAction=11;
    f.body=Sample(100);f.skeletonRoot=pm::MatrixFrom(anim::Transform(f.body));
    f.joints[head].model[13]=1.5f;
    std::array<std::int16_t,anim::MaxBones> parents;parents.fill(-1);parents[jaw]=parents[faceModel]=parents[localCheek]=head;
    const auto mark=[](auto& mask,unsigned i){mask[i/64]|=1ULL<<(i%64);};
    {
        Memory owner(f.rig);auto& b=owner.layout;b.coreParents=&parents;
        const auto root=anim::Transform(f.body);const auto headWorld=sec::WorldFrom(root,Point(0,1.5f,0));
        Store(owner.worlds[head],headWorld);mark(owner.worldMask,head);
        auto jawWorld=sec::WorldFrom(headWorld,Point(.07f,.08f,.12f));
        jawWorld.position[3]=0;Store(owner.worlds[jaw],jawWorld);mark(owner.worldMask,jaw);
        owner.models[jaw]=pm::MatrixFrom(Point(.07f,1.58f,.12f));mark(owner.modelMask,jaw);
        owner.models[faceModel]=pm::MatrixFrom(Point(.03f,1.65f,0));mark(owner.modelMask,faceModel);
        Store(owner.worlds[hairWorld],sec::WorldFrom(root,Point(.3f,1.8f,.1f)));mark(owner.worldMask,hairWorld);
        Store(owner.worlds[worldOnly],sec::WorldFrom(root,Point(0,1.2f,0)));mark(owner.worldMask,worldOnly);
        owner.models[worldOnly][0]=std::numeric_limits<float>::quiet_NaN();mark(owner.modelMask,worldOnly);
        anim::CaptureSecondary(b,root,f.secondary);
        Check(f.secondary.size()==4&&f.secondary[0].index==jaw&&f.secondary[0].flags==(sec::Model|sec::World|sec::ParentWorld)&&
            f.secondary[1].flags==sec::Model&&f.secondary[2].flags==sec::World&&f.secondary[3].flags==sec::World&&
            Near(f.secondary[0].relative.position[0],.07f)&&Near(f.secondary[2].relative.position[0],.3f)&&
            !owner.worldCalls,"owner capture retains only active valid component rows relative to their real parent or actor, with no secondary getter");
    }
    const auto wire=anim::Encode(f);anim::Frame received;
    Check(wire.size()<=anim::MaxBytes&&anim::Decode(wire,received)&&received.secondary.size()==4&&
        received.secondary[0].relative.position==f.secondary[0].relative.position&&received.secondary[3].flags==sec::World,
        "Jesse's sparse facial components and their reference spaces survive the bounded body frame");
    const auto base=anim::FrameHeader+anim::JointBytes*f.rig.core+anim::JobTrailer;
    {
        auto busy=f;
        for(unsigned i=101;i<151;++i){
            auto r=f.secondary[0];r.index=static_cast<std::uint16_t>(i);busy.secondary.push_back(r);
        }
        anim::Key key{};key[0]=17;
        const auto packets=[&](const anim::Frame& frame){
            std::vector<anim::Bytes> data;const auto bytes=anim::Encode(frame);
            anim::SendFrame(bytes,42,false,key,[&](const anim::Bytes& packet){data.push_back(packet);return true;});
            return data;
        };
        auto group=packets(busy);
        const auto firstOptional=(base+anim::Chunk-1)/anim::Chunk;
        Check(!group.empty()&&native_join::Get(group.front().data()+20,2)==firstOptional&&
            native_join::Get(group.front().data()+6,2)==base,"optional-only signed chunks are staged before the required core");
        anim::Inbox full,missing,missingCore;anim::Frame fullOut,coreOut,lateOut;
        unsigned complete{},coreKept{},premature{};anim::Bytes firstCore;
        for(const auto& packet:group){
            const auto idx=native_join::Get(packet.data()+20,2);
            complete+=full.Receive(packet,true,key,1000,fullOut)?1u:0u;
            if(idx!=firstOptional)coreKept+=missing.Receive(packet,true,key,1000,coreOut)?1u:0u;
            if(idx==0)firstCore=packet;
            else premature+=missingCore.Receive(packet,true,key,1000,lateOut)?1u:0u;
        }
        Check(complete==1&&fullOut.secondary.size()==busy.secondary.size()&&coreKept==1&&coreOut.secondary.empty()&&
            coreOut.joints[head].model==f.joints[head].model&&coreOut.nativeAction==f.nativeAction&&
            !missing.Receive(group.front(),true,key,1001,coreOut),"a lost optional-only UDP datagram immediately yields the complete core once; a late tail cannot replay it");
        Check(!premature&&missingCore.Receive(firstCore,true,key,1001,lateOut)&&lateOut.secondary.size()==busy.secondary.size(),
            "core fragments remain mandatory; reordering its first authenticated fragment preserves the full result");
        anim::Inbox mixed;auto foreign=busy;++foreign.sourceGeneration;auto other=packets(foreign);
        Check(!mixed.Receive(other.front(),true,key,1000,lateOut),"an unrelated signed tail cannot publish a body");
        unsigned accepted{};
        for(const auto& packet:group)if(native_join::Get(packet.data()+20,2)!=firstOptional)
            accepted+=mixed.Receive(packet,true,key,1001,lateOut)?1u:0u;
        Check(accepted==1&&lateOut.sourceGeneration==busy.sourceGeneration&&lateOut.secondary.empty(),
            "a second actor generation with the same sequence and byte count cannot complete the first actor's optional rows");
    }
    for(unsigned fault=0;fault<4;++fault){
        auto damaged=wire;
        if(fault==0)damaged.pop_back();
        if(fault==1)native_join::Put(damaged.data()+base+8,f.rig.total,2);
        if(fault==2)damaged[base+10]=sec::ParentWorld|sec::Model;
        if(fault==3)native_join::Put(damaged.data()+base+12,0x7fc00000,4);
        anim::Frame fresh;
        Check(anim::Decode(damaged,fresh)&&fresh.secondary.empty()&&fresh.joints[head].model==f.joints[head].model&&
            fresh.nativeAction==f.nativeAction,"truncated, out-of-range, wrongly anchored or nonfinite optional section preserves the complete core and action clock");
    }
    auto invalid=f;invalid.secondary[0].index=2;anim::Frame coreOnly;
    Check(anim::Decode(anim::Encode(invalid),coreOnly)&&coreOnly.secondary.empty()&&coreOnly.joints.size()==f.joints.size(),
        "malformed optional capture cannot suppress an otherwise valid outbound body");
    auto changed=f;changed.secondary[0].flags=sec::World;changed.secondary[0].relative=Point(4,0,0);
    anim::Frame blend;
    Check(anim::BlendFrame(f,changed,.75f,blend)&&blend.secondary[0].relative.position[0]==4&&
        anim::BlendFrame(f,changed,.25f,blend)&&Near(blend.secondary[0].relative.position[0],.07f),
        "interpolation keeps the nearer valid row when ownership changes between actor and core-parent spaces");
    changed=f;++changed.sourceGeneration;
    Check(!anim::BlendFrame(f,changed,.5f,blend),"a recycled player cannot supply half a facial pose");
    changed=f;++changed.place.sub;Check(!anim::BlendFrame(f,changed,.5f,blend),"a new hideout or encounter cannot reuse the old face");
    received.body=Sample(-30);received.skeletonRoot=pm::MatrixFrom(anim::Transform(received.body));
    received.joints[head].local[5]=.70710677f;received.joints[head].local[7]=.70710677f;
    Memory replica(received.rig);auto& b=replica.layout;b.coreParents=&parents;
    const auto oldHead=Point(2,8,3);Store(replica.worlds[head],oldHead);mark(replica.worldMask,head);
    Store(replica.worlds[localCheek],sec::WorldFrom(oldHead,Point(.1f,.02f,.03f)));mark(replica.worldMask,localCheek);
    replica.models[head]=pm::MatrixFrom(Point(.8f,1,0));mark(replica.modelMask,head);
    replica.models[localCheek]=pm::MatrixFrom(Point(.9f,1.02f,.03f));mark(replica.modelMask,localCheek);
    auto draw=std::make_shared<anim::Draw>();anim::SolvedWorlds proof;
    Check(anim::ApplyRig(proof,b,received,draw,false,Memory::WorldJoint)==anim::RigWork::Written&&
        replica.worldCalls==received.rig.core&&anim::OwnerSecondary(b,received,false),"active head/jaw rows apply alongside the original core without additional native getter calls");
    pm::Pose newHead{},drawnJaw{},drawnCheek{};
    Check(anim::ReadSecondaryWorld(b,head,newHead)&&anim::ReadSecondaryWorld(b,jaw,drawnJaw)&&anim::ReadSecondaryWorld(b,localCheek,drawnCheek),
        "retained local and owner world rows have usable native output");
    const auto jawLocal=sec::Relative(newHead,drawnJaw),cheekLocal=sec::Relative(newHead,drawnCheek);
    Check(Near(replica.models[localCheek][12],.1f)&&Near(replica.models[localCheek][13],1.52f)&&
        Near(cheekLocal.position[0],.1f)&&Near(cheekLocal.position[2],.03f)&&Near(jawLocal.position[0],.07f)&&
        Near(replica.worlds[hairWorld][0],-29.7f)&&replica.models[faceModel]==received.secondary[1].model,
        "receiver-only cheek follows its rotated native head while actor-relative rows follow this PC's current body root");
    replica.models[jaw][12]=18;replica.worlds[jaw][0]=134;const auto calls=replica.worldCalls;
    bool verified{};
    Check(anim::ApplyRig(proof,b,received,draw,true,Memory::WorldJoint,&verified)==anim::RigWork::Intact&&verified&&
        replica.worldCalls==calls&&Near(replica.models[jaw][12],.07f)&&anim::OwnerSecondary(b,received,false),
        "a secondary-only overwrite repairs the distorted row without rerunning the body or accepting a stale jaw");
    auto foreign=received;foreign.rig.topology++;replica.models[jaw][12]=12;
    Check(!anim::WriteRig(b,foreign,Memory::WorldJoint)&&replica.models[jaw][12]==12,"a different topology cannot write this player's optional rows");
    foreign=received;++foreign.rig.look;
    Check(!anim::WriteRig(b,foreign,Memory::WorldJoint)&&replica.models[jaw][12]==12,"a different look cannot write this player's optional rows");
    // The full owner sample can be absent. Preserve the replica's coherent
    // local face when the new core translates again.
    received.secondary.clear();received.joints[head].model[13]=2;
    Check(anim::WriteRig(b,received,Memory::WorldJoint)&&Near(replica.models[localCheek][13],2.02f)&&
        anim::SecondaryBit(replica.worldMask,localCheek),"absent owner rows leave the verified native cheek attached to the newly presented core");
}
}
