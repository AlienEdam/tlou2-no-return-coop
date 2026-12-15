// Included in equipment. All measurements refer to the physical seat even inside a partner VM scope.
namespace physical_trace {
using namespace inventory_trace;
inline thread_local Location location{};
inline bool Verified(std::uintptr_t base){
    using namespace retail::inventory_diagnostic;
    return base&&pin_match::Matches(base,Counts)&&pin_match::Matches(base,Full)&&
        pin_match::Matches(base,LongUpgrade)&&pin_match::Matches(base,FeatureFlag)&&pin_match::Matches(base,Wheel)&&
        pin_match::Matches(base,retail::player_progress::ShortWheel);
}
inline int HolsterFlag(std::uintptr_t base,GearId upgrade){
    using Fn=bool(__fastcall*)(GearId,bool);
    __try{return reinterpret_cast<Fn>(base+retail::inventory_diagnostic::LongUpgrade.rva)(upgrade,false);}
    __except(EXCEPTION_EXECUTE_HANDLER){return -1;}
}
inline bool WheelVerified(std::uintptr_t base){
    using namespace retail::inventory_diagnostic;
    std::uintptr_t getter{};
    return base&&mem::Read(base+InventoryVtable+0x220,getter)&&getter==base+SelectionBase.rva&&
        pin_match::Matches(base,SelectionBase)&&pin_match::Matches(base,SlotDefinition)&&
        pin_match::Matches(base,SlotItem)&&pin_match::Matches(base,WheelBinding);
}
// The stock selection object begins at inventory + 0x38. Match the active
// slot definition so T2, V2 and the alternate layouts use their own index.
template<class Read> WheelSlot ReadThrowableWheel(Read& read,std::uintptr_t inv){
    unsigned count{},end{};
    if(!read(inv+0x3f8,count)||!count||count>24)return {};
    WheelSlot result;
    std::uintptr_t chosen{};
    for(unsigned i=0;i<count;++i){
        const auto slot=inv+0x38+0x28*i;
        std::uintptr_t definition{};
        if(!read(slot,definition))return {};
        if(!definition)continue;
        std::array<Id,2> items{};
        if(!Pointer(definition)||!read(definition+0x18,items[0])||!read(definition+0x20,items[1]))return {};
        if(!Throwable(items[0])||!Throwable(items[1])||items[0]==items[1])continue;
        if(result.index>=0||!read(slot+0x10,result.item))return {};
        result.index=static_cast<int>(i);chosen=definition;
    }
    if(result.index<0)return {};
    const auto slot=inv+0x38+0x28*static_cast<unsigned>(result.index);
    std::uintptr_t definition{};Id selected{};
    return read(inv+0x3f8,end)&&end==count&&read(slot,definition)&&definition==chosen&&
           read(slot+0x10,selected)&&selected==result.item?result:WheelSlot{};
}
template<class Read> bool ReadRows(Read& read,std::uintptr_t inv,Owner& row,std::uintptr_t base=0){
    upgrade_native::Head head{},end{};
    if(!read(inv+0x10,head)||!upgrade_native::SaneHead(head))return false;
    std::array<bool,2> found{};
    for(unsigned i=0;i<head.count;++i){
        GearId id{};mem::Handle item{};
        if(!upgrade_native::Entry(read,head,i,id,item))return false;
        if(encounter_join::FindWeaponArt(id))row.weapons[row.count++]=id;
        if(id!=Brick&&id!=Bottle)continue;
        const unsigned which=id==Bottle?1u:0u;
        if(found[which])continue; // Stock returns the first matching row.
        found[which]=true;
        auto& amount=which?row.bottle:row.brick;
        if(!read(head.entries+0x38*i+0x10,amount))return false;
        const auto object=Live(read,item.slot,item.generation);
        row.materialized[which]=object!=0;
        const upgrade_native::Item instance{id,item,object,i};
        row.instances[which]={item.slot,item.generation,
            base&&object&&upgrade_native::SameItem(read,base,head,instance)};
    }
    unsigned slots{};
    if(!read(inv+0x3f8,slots)||slots<row.slots.size()||slots>24)return false;
    for(unsigned i=0;i<row.slots.size();++i)if(!read(inv+0x48+0x28*i,row.slots[i]))return false;
    return read(inv+0x10,end)&&end==head;
}
inline Owner Snapshot(){
    Owner row;row.place=location;
    const auto seat=mem::Seat(0);const auto actor=mem::Resolve(seat);
    row.generation=seat.generation;row.actorSlot=seat.slot;
    std::uintptr_t inv{},vt{},again{};
    if(!actor||!mem::Read(actor+0x2ec8,inv)||!Pointer(inv)||!mem::Read(inv,vt)||vt!=mem::game+InventoryVtable)return row;
    static const bool verified=Verified(mem::game);
    Reader read;
    if(!verified||!ReadRows(read,inv,row,mem::game))return row;
    static const bool wheelVerified=WheelVerified(mem::game);
    if(wheelVerified)row.wheel=ReadThrowableWheel(read,inv);
    row.inventory=inv;
    const auto hand=Selected(seat,actor);
    row.handKnown=hand.valid&&!hand.switching;
    if(row.handKnown)row.hand=hand.id;
    row.longUpgrade=HolsterFlag(mem::game,0xfb455b345769e931ULL);
    row.shortUpgrade=HolsterFlag(mem::game,retail::player_progress::ShortHolster);
    row.valid=mem::Seat(0)==seat&&mem::Resolve(seat)==actor&&read(actor+0x2ec8,again)&&again==inv;
    return row;
}
inline void Sample(native_join::Place place,Id now){
    if(!enabled.load(std::memory_order_relaxed))return;
    const Location next{place.node,place.sub,place.start};
    static thread_local Id due{};
    if(now<due&&next==location)return;
    location=next;due=now+150;
    RecordOwner(now,Snapshot(),true);
}
template<class Call> bool Around(const char* writer,Call call,StockCall source={}){
    if(!enabled.load(std::memory_order_relaxed))return call();
    const auto entryError=GetLastError();
    const auto before=Snapshot();
    SetLastError(entryError);
    const bool ok=call();
    const auto stockError=GetLastError();
    auto after=Snapshot();
    RecordStockCall(GetTickCount64(),before,after,writer,source);
    SetLastError(stockError);
    return ok;
}
}
