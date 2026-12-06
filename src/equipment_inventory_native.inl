// Included after Actions and the retail inventory/attachment readers.
namespace owner_inventory {
namespace up=upgrade_native;
struct Receipt {
    std::atomic<std::uint64_t> grants{},retired{},applied{},retried{},weapon{},desired{},readback{};
};
inline Receipt receipt;
inline std::string Status(){
    return ",\"ownedWeaponInventory\":{\"grants\":"+std::to_string(receipt.grants.load())+
        ",\"retired\":"+std::to_string(receipt.retired.load())+",\"variantsApplied\":"+std::to_string(receipt.applied.load())+
        ",\"variantRetries\":"+std::to_string(receipt.retried.load())+",\"weapon\":"+std::to_string(receipt.weapon.load())+
        ",\"desiredMask\":"+std::to_string(receipt.desired.load())+",\"readbackMask\":"+std::to_string(receipt.readback.load())+"}";
}
struct View {
    std::uintptr_t inventory{};
    up::Head head{};
    std::array<up::Item,InventoryLimit> entries{};
    const up::Item* Find(GearId id)const{
        for(unsigned i=0;i<head.count;++i)if(entries[i].id==id)return &entries[i];
        return nullptr;
    }
};
template<class Read> bool ReadView(Read& read,std::uintptr_t base,mem::Handle seat,std::uintptr_t actor,View& view){
    std::uintptr_t table{};up::Head end{};
    if(!actor||Live(read,seat.slot,seat.generation)!=actor||!read(actor+0x2ec8,view.inventory)||!Pointer(view.inventory)||
       !read(view.inventory,table)||table!=base+InventoryVtable||!read(view.inventory+0x10,view.head)||!up::SaneHead(view.head))return false;
    for(unsigned i=0;i<view.head.count;++i){
        auto& row=view.entries[i];row.index=i;
        if(!up::Entry(read,view.head,i,row.id,row.handle))return false;
        row.object=Live(read,row.handle.slot,row.handle.generation);
        if(row.object&&!up::SameItem(read,base,view.head,row))row.object=0;
    }
    // The engine may reorder or replace an entry without resizing the array.
    for(unsigned i=0;i<view.head.count;++i){
        GearId id{};mem::Handle h{};
        if(!up::Entry(read,view.head,i,id,h)||id!=view.entries[i].id||!up::SameHandle(h,view.entries[i].handle))return false;
    }
    return read(actor+0x2ec8,table)&&table==view.inventory&&read(view.inventory+0x10,end)&&end==view.head&&
        Live(read,seat.slot,seat.generation)==actor;
}
template<class Read> bool FindProfile(Read& read,std::uintptr_t base,GearId weapon,std::uintptr_t& profile,bool& vacancy){
    profile=0;vacancy=false;
    for(unsigned i=0;i<16;++i){
        const auto at=base+up::ProfileRva+16*i;GearId id{};
        if(!read(at,id))return false;
        if(!id)vacancy=true;
        if(id==weapon){profile=at;break;}
    }
    return true;
}
inline bool ExplicitPrivate(const up::Item& row){
    using ClassFlag=bool(__fastcall*)(std::uintptr_t);
    std::uint8_t force{};std::uintptr_t vt{},fn{};
    if(!mem::Read(mem::game+0x4082fbb,force))return false;
    if(force)return true;
    // These are the retail getter's first two tests. The concrete stock class
    // can require a private mask, including on a crafted melee weapon.
    using namespace tw_player_inputs::detail;
    if(!mem::Read(row.object,vt)||vt<mem::game+ReadOnlyBegin||vt>mem::game+ReadOnlyEnd-0xbb8||
       !mem::Read(vt+0xbb0,fn)||fn<mem::game+CodeBegin||fn>=mem::game+CodeEnd)return false;
    __try{return reinterpret_cast<ClassFlag>(fn)(row.object);}
    __except(NR_FREEZE_FILTER(71,EXCEPTION_EXECUTE_HANDLER)){return false;}
}
template<class Read,class StockWord,class Private> bool OwnerWordFrom(Read& read,std::uintptr_t base,const up::Item& row,std::uint64_t& mask,StockWord stockWord,Private isPrivate){
    if(!AllowedUpgradeMask(row.id)){mask=0;return true;}
    std::uintptr_t profile{};bool vacancy{};if(!FindProfile(read,base,row.id,profile,vacancy))return false;
    std::uintptr_t source=row.object+up::InstanceMask;
    if(!row.object){
        // Retail player-weapon-upgrade apply/remove both use the owner's saved
        // entry when an owned weapon hasn't materialized. A stale handle is ambiguous.
        if(row.handle.slot||row.handle.generation||!profile)return false;
        source=profile+8;
    }
    else if(profile){
        source=stockWord(row.object);
        if(source!=row.object+up::InstanceMask&&source!=profile+8)return false;
    }
    if(!read(source,mask)||(mask&~AllowedUpgradeMask(row.id)))return false;
    if(profile&&source==profile+8){GearId key{};return read(profile,key)&&key==row.id;}
    // With no save entry and a free slot, a profile-backed gun's first stock
    // lookup can replace nonzero construction bits with a new zero mask. Wait
    // for the owner to establish it. A full table always falls back to the body.
    return profile||!vacancy||!mask||isPrivate(row);
}
inline bool OwnerWord(const up::Item& row,std::uint64_t& mask){
    Reader read;
    return OwnerWordFrom(read,mem::game,row,mask,[](std::uintptr_t object)->std::uintptr_t{
        if(!up::original)return 0;
        __try{return reinterpret_cast<std::uintptr_t>(up::original(object));}
        __except(NR_FREEZE_FILTER(71,EXCEPTION_EXECUTE_HANDLER)){return 0;}
    },&ExplicitPrivate);
}
template<class Read,class Word> Inventory Capture(Read& read,std::uintptr_t base,mem::Handle seat,std::uintptr_t actor,Word word){
    View view;Inventory out;
    if(!ReadView(read,base,seat,actor,view))return {};
    for(unsigned i=0;i<view.head.count;++i){
        const auto& row=view.entries[i];
        if(!encounter_join::FindWeaponArt(row.id))continue;
        std::uint64_t mask{};
        const bool known=word(row,mask)&&(!row.object||up::SameItem(read,base,view.head,row));
        if(!out.Add({row.id,known?mask:0,known}))return {};
    }
    up::Head end{};std::uintptr_t inv{};
    for(unsigned i=0;i<view.head.count;++i){
        GearId id{};mem::Handle h{};
        if(!up::Entry(read,view.head,i,id,h)||id!=view.entries[i].id||!up::SameHandle(h,view.entries[i].handle))return {};
    }
    if(!read(actor+0x2ec8,inv)||inv!=view.inventory||!read(inv+0x10,end)||end!=view.head||Live(read,seat.slot,seat.generation)!=actor)return {};
    out.valid=true;return out;
}
inline bool Mutable(GearId id){return id!=HealthKit&&VisibleModel(id);}
inline bool Resident(GearId id){
    static Packages packages;const auto* plan=encounter_join::FindWeaponArt(id);
    if(!plan)return false;
    for(unsigned j=0;j<plan->count;++j)if(!packages.Loaded(encounter_join::WeaponPackages[plan->packages[j]]))return false;
    return true;
}
template<class Missing,class Ready> unsigned ReadyGrant(const Inventory& wanted,unsigned& cursor,Missing missing,Ready ready){
    unsigned probed=0;
    for(unsigned n=0;n<wanted.count&&probed<2;++n){
        const auto i=cursor%wanted.count;cursor=(i+1)%wanted.count;
        if(!missing(i))continue;
        ++probed;
        if(ready(wanted.items[i].weapon))return i;
    }
    return wanted.count;
}
inline bool LeaseIsCurrent(std::uint64_t serial){
    const auto lease=animation::publishedBinding.load(std::memory_order_acquire);
    return native_join::shared.actorAllowed.load(std::memory_order_acquire)&&lease&&lease->traceId==serial;
}
inline std::uint64_t RetainedUntil(bool scope,const Inventory& prepared,const Inventory& live,std::uint64_t expires,std::uint64_t now){
    return scope&&live.valid&&prepared==live&&now<expires?(std::min)(expires,now+300):0;
}
inline bool RetainItem(const OwnedWeapon* owner,std::uint64_t currentMask){
    return owner&&(!owner->upgradesKnown||owner->upgrades==(currentMask&AllowedUpgradeMask(owner->weapon)));
}
inline void RetainDuringSwitch(std::uint64_t now){
    const auto prior=up::published.load(std::memory_order_acquire);
    if(!prior)return;
    const auto lease=animation::publishedBinding.load(std::memory_order_acquire);
    auto& state=native_join::shared;std::lock_guard guard(state.mutex);
    const bool same=!contextFault&&lease&&lease->traceId==prior->lease&&state.actorAllowed&&!state.resetPending&&state.peerFresh&&
        state.flow.Paired()&&state.sessionPresent&&state.flow.Attempt()==lease->ticket&&state.boardsMatch&&state.rulesMatch&&
        state.local.bodyReady&&state.other.bodyReady&&state.other.look==lease->look&&state.local.place==lease->place&&
        native_join::SamePlace(state.local.scene,state.local.place,state.other.scene,state.other.place);
    const auto until=RetainedUntil(same,prior->inventory,state.other.inventory,state.other.inventoryUntil,now);
    if(!until){
        if(!same||!state.other.inventory.valid||now>=state.other.inventoryUntil){up::published.store({},std::memory_order_release);return;}
        // The loadout can also change while the hand is indeterminate. Keep only
        // existing instances still owned with an unknown or matching visual state.
        auto next=std::make_shared<up::Routes>(*prior);next->count=0;
        for(unsigned i=0;i<prior->count;++i){
            const auto& row=prior->items[i];std::uint64_t mask{};
            if(mem::Read(row.object+up::InstanceMask,mask)&&RetainItem(state.other.inventory.Find(row.id),mask))next->items[next->count++]=row;
        }
        next->inventory=state.other.inventory;next->until=(std::min)(now+300,state.other.inventoryUntil);
        up::published.store(next,std::memory_order_release);return;
    }
    if(until>prior->until){auto next=std::make_shared<up::Routes>(*prior);next->until=until;up::published.store(next,std::memory_order_release);}
}
inline bool StillWanted(const Actions& game,const Inventory& wanted){
    Inventory current;
    return game.Current()&&WantedInventory(game,current,GetTickCount64())&&current==wanted;
}
inline bool ReadyToRemove(const Inventory& wanted,GearId id,Held target,const Observation& seen){
    return wanted.valid&&seen.valid&&!seen.switching&&Mutable(id)&&id!=target.id&&id!=seen.id&&!wanted.Find(id);
}
inline bool ChangeInstanceLevels(const up::Item& item,const UpgradePlan& plan,unsigned index,bool enable){
    using Lookup=std::uintptr_t(__fastcall*)(GearId,GearId,bool);
    using Levels=void(__fastcall*)(std::uintptr_t,GearId);
    const auto object=item.object;const auto bundle=plan.bundles[index];
    __try{
        GearId statId{},readback{};std::uintptr_t levels{};
        if(!mem::Read(object+0x870,statId)||statId!=plan.weapon)return false;
        const auto def=reinterpret_cast<Lookup>(mem::game+0x1f31710)(statId,bundle,false);
        if(!Pointer(def)||!mem::Read(def,readback)||readback!=bundle||!mem::Read(def+0x28,levels))return false;
        struct Level {std::uint32_t index,level;};
        std::array<Level,32> expected{};std::uint32_t count{};std::uintptr_t values{};
        if(levels){
            if(!mem::Read(levels,count)||count>expected.size()||!mem::Read(levels+8,values)||
               (count&&!mem::ReadBytes(values,expected.data(),sizeof(Level)*count)))return false;
            for(unsigned i=0;i<count;++i)if(expected[i].index>=0x20||expected[i].level>0xff)return false;
        }
        // Only the two stock level setters on this instance are needed. The normal
        // player upgrade transaction also broadcasts events and touches the save.
        reinterpret_cast<Levels>(mem::game+(enable?0x1f2fde0:0x1f31e50))(object+0x848,bundle);
        if(!mem::Read(object+0x868,readback)||readback!=(enable?bundle:0))return false;
        for(unsigned i=0;i<count;++i){
            const auto level=expected[i].level;std::uint8_t got{};
            if(!mem::Read(object+0x848+expected[i].index,got)||got!=(enable?level:(level?level-1:0)))return false;
        }
        return true;
    }__except(NR_FREEZE_FILTER(71,EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool CommitMask(std::uintptr_t object,std::uint64_t raw,std::uint64_t allowed,std::uint64_t wanted){
    const auto replacement=(raw&~allowed)|wanted;
    __try{
        auto* word=reinterpret_cast<volatile LONG64*>(object+up::InstanceMask);
        if(static_cast<std::uint64_t>(InterlockedCompareExchange64(word,static_cast<LONG64>(replacement),static_cast<LONG64>(raw)))!=raw)return false;
        std::uint64_t got{};return mem::Read(object+up::InstanceMask,got)&&got==replacement;
    }__except(NR_FREEZE_FILTER(71,EXCEPTION_EXECUTE_HANDLER)){return false;}
}
template<class Current,class Change> bool ReconcileBundles(const UpgradePlan& plan,std::uint64_t before,std::uint64_t wanted,std::uint64_t& dirty,Current current,Change change){
    const auto all=AllowedUpgradeMask(plan.weapon);
    if(wanted&~all)return false;
    before&=all;
    if(before==wanted&&!dirty)return true;
    // Removing a tier can touch a stat used by another bundle. Replay surviving
    // levels in the same ascending catalog order as the stock inventory restore.
    for(unsigned i=plan.count;i>0;--i){
        const auto bit=1ULL<<(i-1);
        if(((before|dirty)&bit)&&!(wanted&bit)){
            if(!current())return false;
            dirty|=bit;
            if(!change(i-1,false))return false;
        }
    }
    for(unsigned i=0;i<plan.count;++i){
        const auto bit=1ULL<<i;
        if(wanted&bit){
            if(!current())return false;
            dirty|=bit;
            if(!change(i,true))return false;
        }
    }
    return current();
}
}
inline Inventory ReadOwnedInventory(mem::Handle seat,std::uintptr_t actor){
    if(mem::Seat(0)!=seat||mem::Resolve(seat)!=actor)return {};
    Reader read;
    const auto result=owner_inventory::Capture(read,mem::game,seat,actor,&owner_inventory::OwnerWord);
    return mem::Seat(0)==seat&&mem::Resolve(seat)==actor?result:Inventory{};
}
inline void PresentOwnedInventory(Actions& game,const Inventory& wanted,const Observation& selected,std::uint64_t now){
    namespace oi=owner_inventory;namespace up=upgrade_native;
    static std::uint64_t lastLease{},next{};static Inventory lastWanted;
    static unsigned grantCursor{};
    static std::array<std::uint64_t,InventoryLimit> retry{};
    struct Pending {up::Item item{};std::uint64_t dirty{};};
    static std::array<Pending,InventoryLimit> pending{};
    if(!wanted.Sane()||!game.lease){up::published.store({});return;}
    if(game.lease->traceId!=lastLease||wanted!=lastWanted){
        lastLease=game.lease->traceId;lastWanted=wanted;next=0;retry={};grantCursor=0;
    }
    if(now<next)return;
    next=now+120;
    if(!oi::StillWanted(game,wanted)){up::published.store({});return;}
    Reader read;oi::View view;
    if(!oi::ReadView(read,mem::game,game.lease->partner,game.model.partner,view)){up::published.store({});return;}
    for(auto& p:pending){
        if(!p.dirty)continue;
        const auto* live=view.Find(p.item.id);
        if(!live||!up::SameHandle(live->handle,p.item.handle))p={};
    }
    auto routes=std::make_shared<up::Routes>();
    routes->lease=lastLease;routes->local=game.lease->local;routes->partner=game.lease->partner;
    routes->localActor=game.model.local;routes->partnerActor=game.model.partner;
    routes->partnerInventory=view.inventory;routes->current=&oi::LeaseIsCurrent;routes->inventory=wanted;
    {
        auto& state=native_join::shared;std::lock_guard guard(state.mutex);
        if(state.other.inventory!=wanted||!FreshReport(state.other.heldAge,state.otherAt,now)){up::published.store({});return;}
        routes->until=(std::min)(now+300,state.other.inventoryUntil);
    }
    up::Head local{},partner{};
    if(!read(game.model.local+0x2ec8,routes->localInventory)||!up::HasSeats(read,mem::game,*routes,local,partner)||partner!=view.head){
        up::published.store({});return;
    }
    for(unsigned i=0;i<wanted.count;++i){
        const auto& owner=wanted.items[i];const auto* row=view.Find(owner.weapon);
        if(AllowedUpgradeMask(owner.weapon)&&row&&up::SameItem(read,mem::game,partner,*row)&&up::Excludes(read,local,*row))
            routes->items[routes->count++]=*row;
    }
    if(!oi::StillWanted(game,wanted)){up::published.store({});return;}
    up::published.store(routes,std::memory_order_release);
    for(unsigned i=0;i<routes->count;++i){
        const auto& row=routes->items[i];const auto& owner=*wanted.Find(row.id);const auto& plan=*FindUpgradePlan(row.id);
        if(!owner.upgradesKnown)continue;
        std::uint64_t currentMask{};
        auto progress=std::find_if(pending.begin(),pending.end(),[&](const auto& p){return p.dirty&&up::SameHandle(p.item.handle,row.handle);});
        if(!read(row.object+up::InstanceMask,currentMask))continue;
        if(progress==pending.end()){
            if((currentMask&AllowedUpgradeMask(row.id))==owner.upgrades)continue;
            progress=std::find_if(pending.begin(),pending.end(),[](const auto& p){return !p.dirty;});
            if(progress==pending.end())continue;
            progress->item=row;
        }
        auto current=[&]{return oi::StillWanted(game,wanted)&&up::IsPartnerItem(read,mem::game,*routes,row);};
        // Publish the mask only after all stat readbacks. Lost authority or a
        // concurrent stock change leaves a retryable difference on the next tick.
        const bool applied=oi::ReconcileBundles(plan,currentMask,owner.upgrades,progress->dirty,current,[&](unsigned n,bool on){return oi::ChangeInstanceLevels(row,plan,n,on);})&&
            oi::CommitMask(row.object,currentMask,AllowedUpgradeMask(row.id),owner.upgrades);
        oi::receipt.weapon=row.id;oi::receipt.desired=owner.upgrades;
        std::uint64_t got{};oi::receipt.readback=read(row.object+up::InstanceMask,got)?got:UINT64_MAX;
        if(applied){*progress={};++oi::receipt.applied;}else ++oi::receipt.retried;
    }
    if(!selected.valid||selected.switching)return;
    // Pending native entries are already owned. Give only completely missing IDs
    // after their art has finished loading, with no equip or draw action.
    // WeaponPreloader alone requests new art. Check residency on up to two
    // previously requested plans per tick; a cold first row cannot starve a pickup.
    const auto grant=oi::ReadyGrant(wanted,grantCursor,[&](unsigned i){const auto id=wanted.items[i].weapon;
        return oi::Mutable(id)&&!view.Find(id)&&now>=retry[i];},&oi::Resident);
    if(grant<wanted.count){
        const auto id=wanted.items[grant].weapon;
        retry[grant]=now+600;Context scope;
        const bool received=InScope(scope,game.model.partner,[&]{
            std::uint64_t has{};
            if(!oi::StillWanted(game,wanted)||!game.InPartner()||!Invoke(equipment::Has,game.vm,1,&id,has)||has!=0)return false;
            const std::uint64_t args[]{id,0,0};
            return oi::StillWanted(game,wanted)&&game.InPartner()&&Invoke(equipment::Give,game.vm,3,args,has)&&
                oi::StillWanted(game,wanted)&&game.InPartner()&&Invoke(equipment::Has,game.vm,1,&id,has)&&has==1;
        });
        if(received){++grants;++oi::receipt.grants;}
        return;
    }
    for(unsigned i=0;i<view.head.count;++i){
        const auto& row=view.entries[i];
        if(!oi::ReadyToRemove(wanted,row.id,game.target,selected)||!row.object)continue;
        Context scope;
        const bool removed=InScope(scope,game.model.partner,[&]{
            auto current=[&]{return oi::StillWanted(game,wanted)&&game.InPartner()&&up::IsPartnerItem(read,mem::game,*routes,row)&&
                oi::ReadyToRemove(wanted,row.id,game.target,Selected(game.lease->partner,game.model.partner));};
            std::uint64_t has{};
            return current()&&Invoke(equipment::Has,game.vm,1,&row.id,has)&&has==1&&current()&&Invoke(CarryRemove,game.vm,1,&row.id,has)&&
                oi::StillWanted(game,wanted)&&game.InPartner()&&Invoke(equipment::Has,game.vm,1,&row.id,has)&&has==0;
        });
        if(removed){++gearStats.removed;++oi::receipt.retired;}
        return;
    }
}
