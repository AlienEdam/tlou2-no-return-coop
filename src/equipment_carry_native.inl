// Included in equipment_native.hpp on the game's script thread.
struct InventoryHead {
    std::uint32_t count{},capacity{};
    std::uintptr_t entries{};
    bool operator==(const InventoryHead&)const=default;
};
inline constexpr std::uintptr_t InventoryVtable=0x2cb9600;

// Mirror the retail item-at lookup and GetAttachmentPoint after verifying both
// generations. The attachment table is a counted array of 64-byte entries.
template<class Read> bool AttachedSocket(Read& read,mem::Handle owner,std::uintptr_t actor,std::uintptr_t weapon,GearId& socket){
    socket=0;
    std::uintptr_t part{},parent{},group{},entries{};std::uint32_t gen{},count{};std::uint8_t index{};
    if(!read(weapon+0x4b0,part))return false;
    if(!part)return true;
    if(!Pointer(part)||!read(part+0x10,parent)||!read(part+0x18,gen))return false;
    if(!parent&&!gen)return true;
    if(!parent||!gen)return false;
    if(parent!=owner.slot||gen!=owner.generation)return true;
    if(Live(read,parent,gen)!=actor||!read(part+0x28,index)||
       !read(actor+0x1f0,group)||!Pointer(group)||!read(group,count)||count>256)return false;
    if(index==0xff)return true;
    if(index>=count||!read(group+8,entries)||!Pointer(entries)||!read(entries+index*0x40+0x20,socket))return false;
    return socket!=0;
}
template<class Read,class Displayed> Carry ObserveCarry(Read& read,std::uintptr_t base,mem::Handle seat,std::uintptr_t actor,GearId hand,Displayed displayed){
    Carry out;std::uintptr_t inventory{},vtable{};InventoryHead head{},end{};std::uint32_t slots{};
    if(!actor||Live(read,seat.slot,seat.generation)!=actor||!read(actor+0x2ec8,inventory)||!Pointer(inventory)||
       !read(inventory,vtable)||vtable!=base+InventoryVtable||!read(inventory+0x10,head)||
       head.count>96||head.count>head.capacity||(head.count&&!Pointer(head.entries))||
       !read(inventory+0x3f8,slots)||slots<HolsterSlots||slots>24)return {};
    for(unsigned i=0;i<HolsterSlots;++i){
        GearId id{};
        if(!read(inventory+0x48+0x28*i,id))return {};
        if(!id||encounter_join::FindWeaponArt(id)){out.holsters[i]=id;out.slotMask|=static_cast<std::uint8_t>(1u<<i);}
    }
    std::uint32_t type{};
    if(!read(base+0x4194b68,type)||type>=4096)return {};
    for(unsigned i=0;i<head.count;++i){
        mem::Handle h{};
        if(!read(head.entries+0x38*i+0x28,h))return {};
        if(!h.slot&&!h.generation)continue;
        const auto obj=Live(read,h.slot,h.generation);
        std::uintptr_t types{};std::uint64_t mask{};GearId id{},point{};
        if(!obj||!read(obj+0x40,types)||!Pointer(types)||!read(types+0x28+8*(type/64),mask))return {};
        if(!(mask&(1ULL<<(type%64))))continue;
        if(!read(obj+0x840,id))return {};
        if(id==hand||id==HealthKit||!encounter_join::FindWeaponArt(id))continue;
        if(!AttachedSocket(read,seat,actor,obj,point))return {};
        if(!point)continue;
        const std::optional<bool> shown=displayed(id,obj);
        if(!shown)return {};
        if(!*shown)continue;
        if(out.count==CarryLimit)return {};
        out.worn[out.count++]={id,point};
    }
    std::sort(out.worn.begin(),out.worn.begin()+out.count,[](auto a,auto b){return a.weapon<b.weapon;});
    std::uintptr_t currentInv{};
    if(!read(inventory+0x10,end)||end!=head||!read(actor+0x2ec8,currentInv)||currentInv!=inventory||
       Live(read,seat.slot,seat.generation)!=actor)return {};
    out.valid=true;return out.Sane()?out:Carry{};
}
template<class Read> Carry ObserveCarry(Read& read,std::uintptr_t base,mem::Handle seat,std::uintptr_t actor,GearId hand){
    return ObserveCarry(read,base,seat,actor,hand,[](GearId,std::uintptr_t){return true;});
}
inline Carry ReadCarry(mem::Handle seat,std::uintptr_t actor,GearId hand){
    Reader read;return ObserveCarry(read,mem::game,seat,actor,hand);
}
#include "equipment_props_native.inl"
inline Carry ReadDisplayedCarry(mem::Handle seat,std::uintptr_t actor,GearId hand){
    Reader read;
    return ObserveCarry(read,mem::game,seat,actor,hand,[](GearId id,std::uintptr_t object)->std::optional<bool>{
        if(!VisibleModel(id))return false;
        bool shown{};
        if(!PropVisible(object,shown))return std::nullopt;
        return shown;
    });
}
inline void CheckHand(Observation& item,mem::Handle seat,std::uintptr_t actor){
    if(!item.valid||item.switching||!item.object)return;
    item.propLayout=VisibleModel(item.id);
    if(!item.propLayout)return;
    Reader read;GearId point{};bool shown{};
    if(!AttachedSocket(read,seat,actor,item.object,point)){item.valid=false;return;}
    item.attached=HandSocket(point)&&PropVisible(item.object,shown)&&shown;
}
inline bool Actions::RepairHand(const Observation& item){
    if(!item.object||item.id!=target.id||!item.propLayout||!Current())return false;
    const auto seat=lease->partner;
    Prop prop;Reader read;GearId point{};
    auto current=[&]{
        if(!Current()||mem::Resolve(prop.handle)!=item.object)return false;
        const auto hand=Selected(seat,model.partner);
        return hand.valid&&!hand.switching&&hand.id==item.id&&hand.object==item.object;
    };
    if(!FindProp(model,seat,item.id,prop)||prop.object!=item.object||!current()||
       !AttachedSocket(read,seat,model.partner,item.object,point))return false;
    if(!HandSocket(point)){
        std::uint32_t aimSide{};
        if(!mem::Read(model.partner+0x4820,aimSide)||aimSide>1||!current()||
           !tw_player_weapon::ApplyIf(seat,model.partner,item.id,aimSide==0,current)||
           !AttachedSocket(read,seat,model.partner,item.object,point)||!HandSocket(point))return false;
    }
    return EnsurePropVisible(seat,prop,true,current);
}
inline bool SelectHolster(const Model& m,unsigned slot,GearId id){
    using Fn=void(__fastcall*)(std::uintptr_t,unsigned,GearId,std::uintptr_t);
    if(slot>=HolsterSlots)return false;
    __try{
        reinterpret_cast<Fn>(mem::game+0xbc2900)(m.inventory+0x38,slot,id,m.inventory+0x10);
        GearId got{};return mem::Read(m.inventory+0x48+slot*0x28,got)&&got==id;
    }__except(NR_FREEZE_FILTER(71, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
template<class Current> bool AttachStowed(const Model& m,mem::Handle seat,const Prop& item,GearId socket,Current current){
    using Point=unsigned(__fastcall*)(std::uintptr_t,std::uintptr_t);
    using Build=void(__fastcall*)(std::uintptr_t,void*,std::uintptr_t,unsigned);
    using Apply=void(__fastcall*)(std::uintptr_t,const void*,std::uintptr_t,float);
    alignas(16) std::array<std::uint8_t,0xc0> attachment{};
    GearId point{};
    __try{
        const auto obj=item.object;Reader read;
        if(!obj||mem::Resolve(item.handle)!=obj||!AttachedSocket(read,seat,m.partner,obj,point))return false;
        if(point==socket)return true;
        const auto side=reinterpret_cast<Point>(mem::game+0xbc7b60)(m.inventory,obj);
        // The partner rig and weapon must agree on a native attachment; a peer
        // cannot select arbitrary bones or supply a transform or an object handle.
        const bool matched=BuildMatchingStow(side,socket,[&](unsigned candidate){
            reinterpret_cast<Build>(mem::game+0x1161f20)(obj,attachment.data(),m.partner,candidate);
            std::memcpy(&point,attachment.data()+8,sizeof(point));return point;
        });
        if(!matched||!current()||mem::Seat(1)!=seat||mem::Resolve(seat)!=m.partner||mem::Resolve(item.handle)!=obj)return false;
        reinterpret_cast<Apply>(mem::game+0x1168060)(obj,attachment.data(),m.partner,0.f);
        return AttachedSocket(read,seat,m.partner,obj,point)&&point==socket;
    }__except(NR_FREEZE_FILTER(71, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool WantedCarry(const Actions& game,Carry& out,std::uint64_t at){
    auto& state=native_join::shared;
    std::lock_guard guard(state.mutex);
    if(!state.actorAllowed||state.resetPending||!state.peerFresh||!state.flow.Paired()||
       state.flow.Attempt()!=game.model.ticket||!state.boardsMatch||!state.rulesMatch||!state.other.bodyReady||
       state.other.place!=game.lease->place||state.other.look!=game.model.look||state.other.held!=game.target||
       !state.other.carry.valid||at>=state.other.carryUntil)return false;
    out=state.other.carry;return true;
}
inline bool WantedInventory(const Actions& game,Inventory& out,std::uint64_t at){
    auto& state=native_join::shared;
    std::lock_guard guard(state.mutex);
    if(!state.actorAllowed||state.resetPending||!state.peerFresh||!state.flow.Paired()||
       state.flow.Attempt()!=game.model.ticket||!state.boardsMatch||!state.rulesMatch||!state.other.bodyReady||
       state.other.place!=game.lease->place||state.other.look!=game.model.look||state.other.held!=game.target||
       !state.other.inventory.valid||at>=state.other.inventoryUntil)return false;
    out=state.other.inventory;return true;
}
struct GearStats {
    std::atomic<std::uint64_t> sampled{},matched{},changes{},selected{},attached{},removed{},hidden{},deferred{};
    std::atomic<GearId> requestedHand{},seenHand{},lastGear{},lastSocket{};
};
inline GearStats gearStats;
inline std::string CarryStatus(){
    return ",\"wornEquipment\":{\"samples\":"+std::to_string(gearStats.sampled.load())+
        ",\"matched\":"+std::to_string(gearStats.matched.load())+",\"layouts\":"+std::to_string(gearStats.changes.load())+
        ",\"selected\":"+std::to_string(gearStats.selected.load())+",\"attached\":"+std::to_string(gearStats.attached.load())+
        ",\"removed\":"+std::to_string(gearStats.removed.load())+",\"hidden\":"+std::to_string(gearStats.hidden.load())+
        ",\"handPropRepairs\":"+std::to_string(handPropRepairs.load())+",\"deferred\":"+std::to_string(gearStats.deferred.load())+
        ",\"ownerHand\":"+std::to_string(gearStats.requestedHand.load())+",\"observerHand\":"+std::to_string(gearStats.seenHand.load())+
        ",\"lastChangedWeapon\":"+std::to_string(gearStats.lastGear.load())+",\"lastChangedSocket\":"+std::to_string(gearStats.lastSocket.load())+"}";
}
inline void PresentCarry(Actions& game,const Observation& hand,const Inventory& inventory,std::uint64_t now){
    static Model lastModel{};static Carry lastWanted{};static std::uint64_t due{},readyAt{};static GearId readyItem{};
    Carry wanted;
    if(!hand.valid||hand.switching||!WantedCarry(game,wanted,now)||!partner_backpack::MayCorrectCarry(game.lease->partner))return;
    if(game.model!=lastModel||wanted!=lastWanted){
        lastModel=game.model;lastWanted=wanted;due=readyAt=readyItem=0;++gearStats.changes;
    }
    if(now<due)return;
    due=now+120;++gearStats.sampled;gearStats.requestedHand=game.target.id;gearStats.seenHand=hand.id;
    if(!game.Current())return;
    const auto seat=game.lease->partner;
    const auto seen=ReadDisplayedCarry(seat,game.model.partner,hand.id);
    if(!seen.valid){++gearStats.deferred;return;}
    const auto change=NextCarry(wanted,seen,game.target.id,[&](GearId id){return inventory.valid&&inventory.Find(id)&&VisibleModel(id);});
    if(change.action==CarryAction::None){++gearStats.matched;return;}
    gearStats.lastGear=change.weapon;gearStats.lastSocket=change.socket;
    auto current=[&]{
        Carry nowWanted;
        if(!game.Current()||!WantedCarry(game,nowWanted,GetTickCount64())||nowWanted!=wanted)return false;
        Inventory ownerNow;
        const bool known=WantedInventory(game,ownerNow,GetTickCount64());
        return known==inventory.valid&&(!known||ownerNow==inventory);
    };
    if(!current())return;
    if(change.weapon&&(change.action==CarryAction::Select||change.action==CarryAction::Stow)){
        if(change.weapon==HealthKit)return;
        if(inventory.valid&&!inventory.Find(change.weapon)){++gearStats.deferred;return;}
        bool has{};
        if(!game.Art(change.weapon)||!game.Has(change.weapon,has)){readyAt=readyItem=0;++gearStats.deferred;return;}
        if(!has){
            if(readyItem!=change.weapon){readyItem=change.weapon;readyAt=now;}
            if(now>=readyAt&&now-readyAt>=1000&&current()&&game.Give(change.weapon)){readyAt=now;++grants;}
            ++gearStats.deferred;return;
        }
    }
    Context scope;
    const bool applied=InScope(scope,game.model.partner,[&]{
        if(!current()||!game.InPartner())return false;
        const auto currentHand=Selected(seat,game.model.partner);
        if(!currentHand.valid||currentHand.switching||currentHand.id!=hand.id)return false;
        if(change.action==CarryAction::Select)return physical_trace::Around("partner-select-holster",[&]{return SelectHolster(game.model,change.slot,change.weapon);});
        if(change.weapon==currentHand.id||change.weapon==game.target.id)return false;
        Prop prop;
        if(!FindProp(game.model,seat,change.weapon,prop))return false;
        auto unchanged=[&]{
            if(!current()||mem::Resolve(prop.handle)!=prop.object)return false;
            const auto active=Selected(seat,game.model.partner);
            return active.valid&&!active.switching&&active.id==currentHand.id;
        };
        if(change.action==CarryAction::Stow)
            return unchanged()&&AttachStowed(game.model,seat,prop,change.socket,unchanged)&&
                   (!VisibleModel(change.weapon)||EnsurePropVisible(seat,prop,true,unchanged));
        if(change.action==CarryAction::Hide||!inventory.valid)
            return VisibleModel(change.weapon)&&EnsurePropVisible(seat,prop,false,unchanged);
        if(inventory.Find(change.weapon))return false;
        const auto live=ReadCarry(seat,game.model.partner,currentHand.id);
        if(!live.valid||!live.Socket(change.weapon)||live.Selected(change.weapon))return false;
        std::uint64_t value{};
        return unchanged()&&Invoke(CarryRemove,game.vm,1,&change.weapon,value)&&current()&&
            Invoke(equipment::Has,game.vm,1,&change.weapon,value)&&value==0;
    });
    if(!applied){++gearStats.deferred;return;}
    if(change.action==CarryAction::Select)++gearStats.selected;
    if(change.action==CarryAction::Stow)++gearStats.attached;
    if(change.action==CarryAction::Hide||(change.action==CarryAction::Remove&&!inventory.valid))++gearStats.hidden;
    else if(change.action==CarryAction::Remove)++gearStats.removed;
}
