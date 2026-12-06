// Props and chest rows whose final local transforms determine an authored
// inventory grip. Look-specific missing joints stay under native control.
struct BagJoint {Q rotation{};tw_movement::V3 position{};};
inline constexpr std::array GripBones {Sid("spinea"),Sid("spineb"),Sid("spinec"),Sid("spined"),
    Sid("l_hand_prop"),Sid("r_hand_prop"),Sid("l_hand_prop_attachment"),Sid("r_hand_prop_attachment")};
struct Grip {std::uint8_t mask{};std::array<BagJoint,GripBones.size()> joints{};};
inline bool JointValid(const BagJoint& j){
    if(!partner_head::Unit(j.rotation))return false;
    return std::all_of(j.position.begin(),j.position.end(),[](float p){return std::isfinite(p)&&std::abs(p)<=12.f;});
}
inline bool GripValid(const Grip& g){
    if(!g.mask)return false;
    for(unsigned i=0;i<GripBones.size();++i)if((g.mask&(1u<<i))&&!JointValid(g.joints[i]))return false;
    return true;
}
inline unsigned GripBytes(unsigned mask){return std::popcount(mask)*10;}
