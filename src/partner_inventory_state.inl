// Included inside partner_hideout after the existing body/prop codec.
enum class InventoryPhase : std::uint8_t { Unknown, Worn, Opening, Holding, Returning };
inline constexpr std::uint64_t InventoryCapability=Sid("no-return-owner-inventory-v2");
inline constexpr std::uint32_t LegCapability=static_cast<std::uint32_t>(Sid("no-return-inventory-leg-offsets"));
inline constexpr unsigned MaxBagJoints=48;
struct BagMesh {
    std::uint32_t rig{},hierarchy{};
    std::uint64_t names{};
    std::uint8_t count{};
    std::array<BagJoint,MaxBagJoints> joints{};
};
inline bool MeshValid(const BagMesh& m){
    if(!m.rig||!m.hierarchy||!m.names||!m.count||m.count>MaxBagJoints)return false;
    for(unsigned i=0;i<m.count;++i){
        if(!JointValid(m.joints[i]))return false;
    }
    return true;
}
struct Inventory {
    InventoryPhase phase{};
    Pose body{};
    Bag bag{};
    BagMesh mesh{};
    backpack_track::Sample track{};
};
inline bool Acting(InventoryPhase p){
    return p==InventoryPhase::Opening||p==InventoryPhase::Holding||p==InventoryPhase::Returning;
}
inline bool Coherent(InventoryPhase phase,const Bag& bag){
    if(!Art(bag.art))return true;
    if(phase==InventoryPhase::Worn||phase==InventoryPhase::Opening)return !bag.off;
    return phase!=InventoryPhase::Holding||bag.off;
}
inline bool InventoryAllowed(const std::array<std::uint8_t,13>& f){
    return !f[0]&&!f[3]&&!f[4]&&!f[5]&&!f[6]&&!f[7]&&!f[8];
}
class InventoryClock {
    std::uint64_t binding_{},returnAt_{};
    InventoryPhase phase_{};
public:
    InventoryPhase Sample(std::uint64_t binding,std::uint64_t now,bool allowed,bool inInventory,bool off){
        if(binding_!=binding){phase_=InventoryPhase::Unknown;returnAt_=0;binding_=binding;}
        if(!binding||!allowed){phase_=InventoryPhase::Unknown;returnAt_=0;return phase_;}
        if(inInventory){phase_=off?InventoryPhase::Holding:InventoryPhase::Opening;returnAt_=0;return phase_;}
        if(phase_==InventoryPhase::Opening||phase_==InventoryPhase::Holding){phase_=InventoryPhase::Returning;returnAt_=now;}
        // The owner continues sampling the actual performed pose. The longest
        // archived authored outro is prone (2.533 s), including its bag-on tail.
        if(phase_==InventoryPhase::Returning&&now>=returnAt_&&now-returnAt_<=2550)return phase_;
        return phase_=off?InventoryPhase::Returning:InventoryPhase::Worn;
    }
};
inline Inventory At(const Inventory& a,const Inventory& b,float fraction){
    if(fraction<=0.f)return a;
    if(fraction>=1.f)return b;
    if(a.phase!=b.phase)return a;
    Inventory out=a;
    out.body=At(a.body,b.body,fraction);
    out.bag=At(a.bag,b.bag,fraction);
    out.track=backpack_track::At(a.track,b.track,fraction);
    if(a.bag.art==b.bag.art&&a.mesh.count&&a.mesh.count==b.mesh.count&&a.mesh.names==b.mesh.names&&
       a.mesh.rig==b.mesh.rig&&a.mesh.hierarchy==b.mesh.hierarchy){
        for(unsigned i=0;i<out.mesh.count;++i){
            out.mesh.joints[i].rotation=tw_movement::detail::Slerp(a.mesh.joints[i].rotation,b.mesh.joints[i].rotation,fraction);
            for(unsigned j=0;j<3;++j)out.mesh.joints[i].position[j]=std::lerp(a.mesh.joints[i].position[j],b.mesh.joints[i].position[j],fraction);
        }
    }else out.mesh={};
    return out;
}
inline std::size_t InventoryBytes(const Inventory& v){
    if(v.phase<InventoryPhase::Worn||v.phase>InventoryPhase::Returning||!Coherent(v.phase,v.bag))return 0;
    return 3+(backpack_track::Valid(v.track)?backpack_track::WireBytes:0)+(Valid(v.body)&&Acting(v.phase)?8+BodyBytes+(ValidLegs(v.body.legs)?LegBytes:0)+(GripValid(v.body.grip)?GripBytes(v.body.grip.mask):0):0)+
        (Art(v.bag.art)?BagBytes+(Track(v.bag)?TrackBytes:0):0)+
        (Acting(v.phase)&&Art(v.bag.art)&&v.bag.off&&MeshValid(v.mesh)?16+10*v.mesh.count:0);
}
inline std::size_t InventoryShape(unsigned meta,unsigned count,unsigned grip){
    const auto phase=static_cast<InventoryPhase>(meta&7);
    if(phase<InventoryPhase::Worn||phase>InventoryPhase::Returning||((meta&64)&&!(meta&8)))return 0;
    if((meta&8)&&!Acting(phase))return 0;
    if((meta&32)&&!(meta&16))return 0;
    if(count>MaxBagJoints||(count&&(!(meta&16)||!Acting(phase)))||(grip&&!(meta&8)))return 0;
    return 3+((meta&128)?backpack_track::WireBytes:0)+((meta&8)?8+BodyBytes+GripBytes(grip):0)+((meta&64)?LegBytes:0)+((meta&16)?BagBytes:0)+((meta&32)?TrackBytes:0)+(count?16+10*count:0);
}
