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
template<class Read> bool ReadRows(Read& read,std::uintptr_t inv,Owner& row){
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
        row.materialized[which]=Live(read,item.slot,item.generation)!=0;
    }
    unsigned slots{};
    if(!read(inv+0x3f8,slots)||slots<row.slots.size()||slots>24)return false;
    for(unsigned i=0;i<row.slots.size();++i)if(!read(inv+0x48+0x28*i,row.slots[i]))return false;
    return read(inv+0x10,end)&&end==head;
}
inline Owner Snapshot(){
    Owner row;row.place=location;
    const auto seat=mem::Seat(0);const auto actor=mem::Resolve(seat);
    row.generation=seat.generation;
    std::uintptr_t inv{},vt{},again{};
    if(!actor||!mem::Read(actor+0x2ec8,inv)||!Pointer(inv)||!mem::Read(inv,vt)||vt!=mem::game+0x2cb9600)return row;
    static const bool verified=Verified(mem::game);
    Reader read;
    if(!verified||!ReadRows(read,inv,row))return row;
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
    owners.Add(now,Snapshot(),true);
}
template<class Call> bool Around(const char* writer,Call call){
    if(!enabled.load(std::memory_order_relaxed))return call();
    const auto entryError=GetLastError();
    const auto before=Snapshot();
    SetLastError(entryError);
    const bool ok=call();
    const auto stockError=GetLastError();
    auto after=Snapshot();
    if(before.valid&&after.valid&&before!=after){
        const auto now=GetTickCount64();
        owners.Add(now,before,true);after.writer=writer;owners.Add(now,after,false);
    }
    SetLastError(stockError);
    return ok;
}
}
