// Included in equipment_native.hpp after the weapon component and inventory have been bound.
inline bool VisibleModel(GearId id){
    const auto* art=encounter_join::FindWeaponArt(id);
    return art&&!(art->count==1&&std::string_view(encounter_join::WeaponPackages[art->packages[0]])=="invisible-cube");
}
inline bool HandSocket(GearId point){
    return point==native_join::menu::Sid("rightHand")||point==native_join::menu::Sid("leftHand");
}
inline bool PropVisible(std::uintptr_t object,bool& visible){
    std::uintptr_t draw{},manager{},again{};
    if(!mem::Read(object+0x1b0,draw)||!Pointer(draw)||
       !mem::Read(mem::game+0x4250bb8,manager)||!Pointer(manager))return false;
    using Hidden=bool(__fastcall*)(std::uintptr_t,int);
    __try{
        visible=!reinterpret_cast<Hidden>(mem::game+ReadHidden.rva)(draw,-1);
        return mem::Read(object+0x1b0,again)&&again==draw&&mem::Read(mem::game+0x4250bb8,again)&&again==manager;
    }__except(NR_FREEZE_FILTER(71, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
struct Prop {
    mem::Handle handle{};
    std::uintptr_t object{};
};
inline bool FindProp(const Model& m,mem::Handle seat,GearId id,Prop& found){
    using Find=mem::Handle*(__fastcall*)(std::uintptr_t,mem::Handle*,GearId);
    const auto local=mem::Seat(0);
    std::uintptr_t localInventory{};
    if(!id||mem::Seat(1)!=seat||mem::Resolve(seat)!=m.partner||mem::Resolve(local)!=m.local||
       !mem::Read(m.local+0x2ec8,localInventory)||!Pointer(localInventory)||localInventory==m.inventory)return false;
    __try{
        if(reinterpret_cast<Find>(mem::game+0xbc7ac0)(m.inventory,&found.handle,id)!=&found.handle)return false;
        found.object=mem::Resolve(found.handle);Reader read;GearId actual{};
        upgrade_native::Head localHead{},again{};
        const upgrade_native::Item item{id,found.handle,found.object,0};
        std::uintptr_t slot{},part{},parent{};std::uint32_t generation{};
        if(!found.object||!read(localInventory+0x10,localHead)||!upgrade_native::SaneHead(localHead)||
           !upgrade_native::Excludes(read,localHead,item)||!read(localInventory+0x10,again)||again!=localHead||
           !IsWeapon(read,mem::game,found.object)||
           !read(found.object+0x80,slot)||slot!=found.handle.slot||!read(found.object+0x840,actual)||actual!=id||
           !read(found.object+0x4b0,part))return false;
        if(part&&(!Pointer(part)||!read(part+0x10,parent)||!read(part+0x18,generation)||
           ((parent||generation)&&(parent!=seat.slot||generation!=seat.generation))))return false;
        return mem::Seat(1)==seat&&mem::Resolve(found.handle)==found.object;
    }__except(NR_FREEZE_FILTER(71, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool SetPropVisible(std::uintptr_t object,bool wanted){
    using Set=void*(__fastcall*)(void*,std::uintptr_t,std::uint8_t);
    std::array<GearId,2> output{};
    __try{return reinterpret_cast<Set>(mem::game+0xd6eac0)(output.data(),object,wanted)==output.data();}
    __except(NR_FREEZE_FILTER(71, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
// The retail show/hide helper posts an object event. Give rendering a chance to
// acknowledge it before retrying, independently for each item and actor generation.
struct VisibilityRequest {mem::Handle owner{},item{};bool wanted{};std::uint64_t due{};};
class VisibilityRequests {
    std::array<VisibilityRequest,CarryLimit*2> requests_{};
public:
    bool NeedsEvent(mem::Handle owner,mem::Handle item,bool wanted,bool shown,std::uint64_t now){
        auto request=std::find_if(requests_.begin(),requests_.end(),[&](const auto& r){return r.owner==owner&&r.item==item;});
        if(shown==wanted){
            // A pending opposite event can still arrive after this sample.
            // Issue one correction for the newer intent, then wait for acknowledgement.
            if(request==requests_.end())return false;
            if(request->wanted==wanted||now>=request->due){*request={};return false;}
        }else if(request!=requests_.end()&&request->wanted==wanted&&now<request->due)return false;
        if(request==requests_.end())request=std::min_element(requests_.begin(),requests_.end(),[](const auto& a,const auto& b){return a.due<b.due;});
        *request={owner,item,wanted,now+500};
        return true;
    }
};
inline VisibilityRequests propVisibilityRequests;
template<class Current> bool EnsurePropVisible(mem::Handle owner,const Prop& item,bool wanted,Current current){
    bool shown{};
    if(!current()||mem::Resolve(item.handle)!=item.object||!PropVisible(item.object,shown))return false;
    if(!propVisibilityRequests.NeedsEvent(owner,item.handle,wanted,shown,GetTickCount64()))return shown==wanted;
    if(!current()||mem::Resolve(item.handle)!=item.object)return false;
    return SetPropVisible(item.object,wanted)&&current()&&mem::Resolve(item.handle)==item.object&&
           PropVisible(item.object,shown)&&shown==wanted;
}
