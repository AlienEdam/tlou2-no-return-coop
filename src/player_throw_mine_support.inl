inline constexpr Pin FloorQuery{"PlayerPlantMineController::PlantAction::AdjustDropLocation",0xc58530,0x6ea,0xdf86dd9423715fd0ULL};
inline constexpr Pin GrenadeDef{"stock grenade gameplay by weapon item",0x1161af0,0x1c,0x908d9833215ec810ULL};
inline constexpr Pin ResolveRigid{"resolve RigidBody index and generation",0x15f9980,0x1d,0x35459323fdfb4dfbULL};
inline constexpr Pin RememberRigid{"copy RigidBody index and generation into local frame handle",0x15f8e90,0x24,0x08c52daefff60103ULL};
using Support=std::array<std::uint32_t,2>;
inline bool SameFloor(const s::Event& e,const s::Vec& contact,const s::Vec& normal){
    const s::Vec d{contact[0]-e.start[0],contact[1]-e.start[1],contact[2]-e.start[2]};
    const auto n=s::Squared(normal),dot=normal[0]*e.direction[0]+normal[1]*e.direction[1]+normal[2]*e.direction[2];
    return s::Bounded(contact,100000.f)&&s::Bounded(normal,1.01f)&&n>.98f&&n<1.02f&&s::Squared(d)<=.20f*.20f&&dot>=.99f;
}
inline Ptr ResolveSupport(const Support& support){
    using Resolve=Ptr(__fastcall*)(const Support*);
    if(!support[1])return 0;
    __try{return reinterpret_cast<Resolve>(base+ResolveRigid.rva)(&support);}__except(NR_FREEZE_FILTER(143, EXCEPTION_EXECUTE_HANDLER)){return 0;}
}
template<class Probe,class Remember>
bool Ground(const s::Event& e,Ptr owner,Support& support,Probe probe,Remember remember){
    support={};if(!e.origin)return true;
    s::Vec position{},normal{};Ptr parent{};
    return owner&&probe(owner,e.destination,position,normal,parent)&&parent&&SameFloor(e,position,normal)&&remember(parent,support);
}
inline bool ProbeFloor(Ptr actor,const s::Vec& hand,s::Vec& point,s::Vec& normal,Ptr& parent){
    using Find=Ptr(__fastcall*)(Id);
    using Probe=bool(__fastcall*)(Ptr,const float*,Ptr,float*,float*,Ptr*);
    alignas(16) const float from[]{hand[0],hand[1],hand[2],1.f};
    alignas(16) std::array<float,4> hit{},up{};
    __try{
        const auto def=reinterpret_cast<Find>(base+GrenadeDef.rva)(s::TrapMineItem);
        if(!def||!reinterpret_cast<Probe>(base+FloorQuery.rva)(actor,from,def,hit.data(),up.data(),&parent))return false;
        std::copy_n(hit.begin(),3,point.begin());std::copy_n(up.begin(),3,normal.begin());return true;
    }__except(NR_FREEZE_FILTER(144, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool RememberSupport(Ptr rigid,Support& out){
    using Bind=Support*(__fastcall*)(Support*,Ptr);
    __try{return rigid&&reinterpret_cast<Bind>(base+RememberRigid.rva)(&out,rigid)==&out&&out[1]&&ResolveSupport(out)==rigid;}
    __except(NR_FREEZE_FILTER(145, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
