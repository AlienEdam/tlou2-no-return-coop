#pragma once
#include "continuous_fire_trace.hpp"
#include "player_shot_wire.hpp"
#include "partner_backpack.hpp"
#include "equipment_observation.hpp"
#include "inventory_trace.hpp"
#include "retail_pins.hpp"
#include "equipment_preload.hpp"
#include <optional>
#include "equipment_upgrade_hook.hpp"
#include "script_context.hpp"
#include "animation_native.hpp"
#include "lib/join-run/assets.hpp"
#include "lib/join-run/menu_document.hpp"
#include "lib/run-join/encounter-join/friend_core.hpp"
#include "lib/run-join/encounter-join/pins.hpp"
#include "equipment_carry_checks.hpp"
#include "tw_player_weapon.hpp"
#include <optional>

namespace standalone::equipment {
namespace mem=native_join::native;
namespace ep=encounter_join_pin;
using ep::Target;
// Starts and complete ranges from retail .pdata. The two script functions are
// registered at their prologues; r97's generated pins for them start 16 bytes in.
inline constexpr Target Give{"give-player-weapon",0xc92c90,0x2c9,0xc87a6e4c6195ac59ULL};
inline constexpr Target Has{"has-weapon?",0x416100,0xeb,0x018b0d741a92e972ULL};
inline constexpr Target InstantDraw{"player-instant-draw-weapon-by-name",0xca0ea0,0xf4,0x75094207bebe4e22ULL};
inline constexpr Target InstantHolster{"holster-player-weapon-instantly",0xc93640,0xc4,0x217852286adafd85ULL};
inline constexpr Target SelectByName{"weapon-component-instant-select",0xbde7c0,0x85,0x7feea56f5b649717ULL};
inline constexpr Target VisibleDispatch{"set-visible object dispatch",0xd5e985,0xf,0x4a0e0ba29fb62b50ULL};
inline constexpr Target ReadHidden{"all-view render visibility",0x1483aa0,0x6a,0x6d4bcfb514ae2b9aULL};
inline constexpr Target CanEquip{"player-can-equip",0xd9c920,0x239,0x3e1172a7fd0a34c0ULL};
inline constexpr Target ContextPlayer{"context-player",0xdabea0,0x87,0x5987fea7657ee89fULL};
static_assert(Give.rva+ep::BodySkip==ep::GiveWeapon.rva&&Give.length==ep::GiveWeapon.length+ep::BodySkip);
static_assert(Has.rva+ep::BodySkip==ep::HasWeapon.rva&&Has.length==ep::HasWeapon.length+ep::BodySkip);
inline constexpr std::array<Target,11> Calls={Give,Has,InstantDraw,InstantHolster,SelectByName,VisibleDispatch,ReadHidden,CanEquip,ContextPlayer,ep::ContextEnter,ep::ContextLeave};
template<class Matches> bool Verify(Matches&& matches){
    return std::all_of(Calls.begin(),Calls.end(),matches)&&std::all_of(CarryCalls.begin(),CarryCalls.end(),matches);
}

inline Carry ReadDisplayedCarry(mem::Handle seat,std::uintptr_t actor,GearId hand);
inline constexpr std::uintptr_t InventoryVtable=0x2cb9600;
inline Inventory ReadOwnedInventory(mem::Handle seat,std::uintptr_t actor);
struct Sample {
    Held held{};std::uint64_t at{};
    Carry carry{};std::uint64_t carryAt{};
    Inventory inventory{};std::uint64_t inventoryAt{};
};
struct OwnerSampleKey {
    mem::Handle seat{};std::uintptr_t actor{},inventory{};std::uint64_t look{};
    std::uint32_t character{};native_join::Place place{};
    bool operator==(const OwnerSampleKey&)const=default;
};
#include "physical_inventory_trace.inl"
inline Sample Capture(mem::Handle seat,std::uint64_t look,std::uint32_t character,native_join::Place place,std::uint64_t now){
    static OwnerSampleKey lastKey{};static std::uint64_t sampled{};static Sample last{};
    const auto actor=mem::Resolve(seat);
    std::uintptr_t inventory{},component{};
    if(!seat.slot||!look||!place.node||!place.sub||!actor||mem::Seat(0)!=seat||
       !mem::Read(actor+0x2ec8,inventory)||!Pointer(inventory)){last={};lastKey={};sampled=0;return {};}
    const OwnerSampleKey key{seat,actor,inventory,look,character,place};
    const bool sameBody=key==lastKey;
    if(sameBody&&sampled&&now>=sampled&&now-sampled<50)return last;
    const auto previous=last;
    lastKey=key;sampled=now;last={};
    if(!animation::ReplicaReady(actor,look))return {};
    if(sameBody&&previous.inventoryAt&&now>=previous.inventoryAt&&now-previous.inventoryAt<120){
        last.inventory=previous.inventory;last.inventoryAt=previous.inventoryAt;
    }else{
        last.inventory=ReadOwnedInventory(seat,actor);last.inventoryAt=now;
    }
    if(mem::Seat(0)!=seat||mem::Resolve(seat)!=actor)return {};
    if(!mem::Read(actor+0x2f60,component))return last;
    Reader read;
    const auto item=Observe(read,mem::game,seat,actor,component,false);
    if(item.valid&&!item.switching&&mem::Seat(0)==seat&&mem::Resolve(seat)==actor){
        const Held held{true,item.id};
        if(held.Known()){
            last.held=held;last.at=now;
            if(sameBody&&previous.held==held&&previous.carryAt&&now>=previous.carryAt&&now-previous.carryAt<120){
                last.carry=previous.carry;last.carryAt=previous.carryAt;
            }else{
                last.carry=ReadDisplayedCarry(seat,actor,item.id);last.carryAt=now;
            }
        }
    }
    return last;
}
struct Parts {std::uintptr_t actor{},component{},inventory{},drawContext{},attachments{};};
inline bool PartsOf(mem::Handle h,unsigned seat,Parts& parts){
    std::uintptr_t owner{},vt{};unsigned actual{};
    parts.actor=mem::Resolve(h);
    return parts.actor&&mem::Seat(seat)==h&&mem::Read(parts.actor,vt)&&vt==mem::game+0x2cfc988&&
        mem::Read(parts.actor+0x5528,actual)&&actual==seat&&
        mem::Read(parts.actor+0x2f60,parts.component)&&Pointer(parts.component)&&
        mem::Read(parts.component+0x68,owner)&&owner==parts.actor&&
        mem::Read(parts.actor+0x2ec8,parts.inventory)&&Pointer(parts.inventory)&&
        mem::Read(parts.inventory,vt)&&vt==mem::game+0x2cb9600&&
        mem::Read(parts.actor+0x1b0,parts.drawContext)&&Pointer(parts.drawContext)&&
        mem::Read(parts.actor+0x1f0,parts.attachments)&&Pointer(parts.attachments);
}
inline bool Distinct(const Parts& local,const Parts& partner){
    return local.actor!=partner.actor&&local.component!=partner.component&&local.inventory!=partner.inventory&&
        local.attachments!=partner.attachments&&local.drawContext!=partner.drawContext;
}
inline Model ReadModel(const animation::LeasePtr& lease){
    Parts local{},partner{};
    if(!lease||!native_join::shared.actorAllowed||animation::publishedBinding.load()!=lease||
       !PartsOf(lease->local,0,local)||!PartsOf(lease->partner,1,partner)||!Distinct(local,partner)||
       !animation::ReplicaReady(partner.actor,lease->ActorLook()))return {};
    return {lease->ticket,lease->place.node,lease->place.sub,lease->look,lease->place.start,lease->partner.generation,
        lease->local.generation,local.actor,partner.actor,partner.component,partner.inventory,partner.drawContext,partner.attachments};
}
inline bool Authority(const animation::LeasePtr& lease,Held target,std::uint64_t now){
    const auto& state=native_join::shared;
    std::lock_guard guard(native_join::shared.mutex);
    return lease&&state.actorAllowed&&!state.resetPending&&state.flow.Attempt()==lease->ticket&&state.flow.Paired()&&
        state.sessionPresent&&state.peerFresh&&state.boardsMatch&&state.rulesMatch&&FreshReport(state.other.heldAge,state.otherAt,now)&&
        state.other.bodyReady&&state.local.bodyReady&&state.other.look==lease->look&&state.other.held==target&&
        state.local.place==lease->place&&native_join::SamePlace(state.local.scene,state.local.place,state.other.scene,state.other.place);
}
inline bool ScopeChange(void* state,std::uintptr_t actor,bool enter){
    using Enter=void*(__fastcall*)(void*,void*);using Leave=void(__fastcall*)(void*);
    __try{
        if(enter)reinterpret_cast<Enter>(mem::game+ep::ContextEnter.rva)(state,reinterpret_cast<void*>(actor));
        else reinterpret_cast<Leave>(mem::game+ep::ContextLeave.rva)(state);
        return true;
    }__except(NR_FREEZE_FILTER(67, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline std::atomic<bool> contextFault{};
struct Context {
    bool Read(std::uintptr_t& actor)const{
        __try{actor=reinterpret_cast<std::uintptr_t(__fastcall*)()>(mem::game+ContextPlayer.rva)();return true;}
        __except(NR_FREEZE_FILTER(68, EXCEPTION_EXECUTE_HANDLER)){return false;}
    }
    bool Change(void* state,std::uintptr_t actor,bool enter)const{return ScopeChange(state,actor,enter);}
    bool Faulted()const{return contextFault.load();}
    void Fault()const{contextFault=true;}
};
template<class Access,class Work> bool InScope(Access& access,std::uintptr_t actor,Work&& work){
    alignas(16) std::uint64_t state[8]{};
    std::uintptr_t previous{},actual{};
    if(access.Faulted()||!access.Read(previous))return false;
    if(!access.Change(state,actor,true)){
        if(!access.Read(actual)||actual!=previous){
            // Enter can fail after installing the new player. Restore from the
            // same native token before letting the original script continue.
            if(!access.Change(state,0,false)||!access.Read(actual)||actual!=previous)access.Fault();
        }
        return false;
    }
    struct Restore {
        Access& backend;void* token;std::uintptr_t before;bool open=true;
        bool Close(){
            open=false;std::uintptr_t restored{};
            const bool left=backend.Change(token,0,false);
            if(left&&backend.Read(restored)&&restored==before)return true;
            backend.Fault();return false;
        }
        ~Restore(){if(open)Close();}
    } restore{access,state,previous};
    const bool result=access.Read(actual)&&actual==actor&&work();
    const bool closed=restore.Close();
    return result&&closed;
}
inline bool StockInvoke(const Target& f,void* vm,std::uint64_t argc,const std::uint64_t* args,std::uint64_t& value){
    using Func=std::uint64_t*(__fastcall*)(std::uint64_t*,std::uint64_t,const std::uint64_t*,void*);
    alignas(16) std::uint64_t out[2]{UINT64_MAX,0};
    __try{
        if(reinterpret_cast<Func>(mem::game+f.rva)(out,argc,args,vm)!=out)return false;
        value=out[0];return true;
    }__except(NR_FREEZE_FILTER(69, r15_context::NativeException(GetExceptionCode()))){return false;}
}
template<class Stock> bool InvokeWithTrace(const Target& f,std::uint64_t argc,const std::uint64_t* args,Stock stock){
    const bool mutates=f.rva==Give.rva||f.rva==CarryRemove.rva||f.rva==InstantDraw.rva||f.rva==InstantHolster.rva;
    if(!mutates||!inventory_trace::enabled.load(std::memory_order_relaxed))return stock();
    return physical_trace::Around(f.name,stock,{argc&&args?args[0]:0});
}
inline bool Invoke(const Target& f,void* vm,std::uint64_t argc,const std::uint64_t* args,std::uint64_t& value){
    return InvokeWithTrace(f,argc,args,[&]{return StockInvoke(f,vm,argc,args,value);});
}

// Both native callers use the same context, possession and trace boundaries.
// Reconciliation additionally requires an authoritative readback.
template<bool Reconcile,class Access,class Current,class Stock>
bool Grant(Access& access,std::uintptr_t partner,GearId id,Current current,Stock stock){
    if(!Reconcile&&!current())return false;
    return InScope(access,partner,[&]{
        auto ready=[&]{
            std::uintptr_t actor{};
            return current()&&access.Read(actor)&&actor==partner;
        };
        std::uint64_t value{};
        auto invoke=[&](const Target& f,unsigned argc,const GearId* args){
            return InvokeWithTrace(f,argc,args,[&]{return stock(f,argc,args,value);});
        };
        if((Reconcile&&!ready())||!invoke(Has,1,&id)||value>1)return false;
        if(value)return !Reconcile;
        const GearId args[]{id,0,0};
        if(!ready()||!invoke(Give,3,args))return false;
        return !Reconcile||(ready()&&invoke(Has,1,&id)&&value==1);
    });
}
inline auto GrantStock(void* vm){
    return [vm](const Target& f,unsigned argc,const GearId* args,GearId& value){
        return StockInvoke(f,vm,argc,args,value);
    };
}

inline bool Allowed(std::uintptr_t actor){
    __try{return reinterpret_cast<bool(__fastcall*)(std::uintptr_t)>(mem::game+CanEquip.rva)(actor);}
    __except(NR_FREEZE_FILTER(70, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
struct Packages {
    native_join::appearance::NativeAssets assets{mem::game};
    bool Want(const char* name){return assets.WantName(name)>0;}
    bool Loaded(const char* name){return assets.State(name)==2;}
};
inline bool AssetReady(GearId id){
    static std::optional<Packages> packages;
    static encounter_join::WeaponArt art;
    static std::uintptr_t previous{};
    std::uintptr_t registry{};
    if(!mem::Read(mem::game+nr::profile::AssetRegistry,registry)||!Pointer(registry))return false;
    if(registry!=previous){
        packages.emplace();
        art={};
        previous=registry;
    }
    return art.Step(*packages,id)==encounter_join::FriendArt::Loaded;
}
inline std::atomic<std::uint64_t> preloadChecks{};
inline void Preload(std::uint64_t ticket,unsigned character,const Inventory* inventory,std::uint64_t now){
    static WeaponPreloader loader;
    const auto checks=loader.Poll(ticket,character,inventory,now,&AssetReady);
    if(checks)preloadChecks.fetch_add(checks,std::memory_order_relaxed);
}
struct Actions {
    const animation::LeasePtr& lease;const Model& model;Held target;void* vm;
    bool Current()const{return !contextFault&&vm&&Authority(lease,target,GetTickCount64())&&ReadModel(lease)==model&&!mem::Paused();}
    bool InPartner()const{std::uintptr_t actor{};return Context{}.Read(actor)&&actor==model.partner;}
    bool Art(std::uint64_t id){return AssetReady(id);}
    bool Has(std::uint64_t id,bool& has){
        if(!Current())return false;
        Context access;
        return InScope(access,model.partner,[&]{std::uint64_t value{};
            if(!Invoke(equipment::Has,vm,1,&id,value)||value>1)return false;
            has=value!=0;return true;});
    }
    bool Give(std::uint64_t id){
        Context access;
        return Grant<false>(access,model.partner,id,[&]{return Current();},GrantStock(vm));
    }
    bool SelectInstant(std::uint64_t id){
        if(!Current())return false;
        Context access;
        return InScope(access,model.partner,[&]{
            std::uint64_t value{};
            if(id){
                if(!Allowed(model.partner)||!Invoke(equipment::Has,vm,1,&id,value)||value!=1)return false;
            }
            if(!Current()||!InPartner())return false;
            // These are the retail instant operations. Their normal VM return is void.
            // Read the component back to distinguish refusal from a committed selection.
            const std::uint64_t draw[]{id,0,1},holster[]{0,0};
            if(!Invoke(id?InstantDraw:InstantHolster,vm,id?3:2,id?draw:holster,value)||!Current())return false;
            const auto seen=Selected(lease->partner,model.partner);
            return seen.valid&&!seen.switching&&seen.id==id;
        });
    }
    bool RepairHand(const Observation& item);
};
inline std::atomic<std::uint64_t> confirmed{},grants{},draws{},holsters{},handPropRepairs{};
#include "equipment_carry_native.inl"
inline bool WantedInventory(const Actions& game,Inventory& out,std::uint64_t now);
#include "equipment_inventory_native.inl"
inline std::atomic<Result> lastResult{Result::Idle};
inline void Present(Held target,void* vm,std::uint64_t now){
    static Presenter presenter;static std::uint64_t polled{};
    if(polled&&now>=polled&&now-polled<50)return;
    polled=now;
    if(contextFault){upgrade_native::published.store({},std::memory_order_release);lastResult=Result::Blocked;return;}
    const auto lease=animation::publishedBinding.load();
    if(!target.Known()||!Authority(lease,target,now)){
        owner_inventory::RetainDuringSwitch(now);presenter.Reset();lastResult=Result::Idle;return;
    }
    const auto model=ReadModel(lease);
    if(!model.ticket){
        upgrade_native::published.store({},std::memory_order_release);presenter.Reset();lastResult=Result::Blocked;return;
    }
    Actions actions{lease,model,target,vm};
    auto readHand=[&]{
        auto item=Selected(lease->partner,model.partner);
        CheckHand(item,lease->partner,model.partner);
        return item;
    };
    auto seen=readHand();
    Inventory inventory;
    if(WantedInventory(actions,inventory,now)){
        PresentOwnedInventory(actions,inventory,seen,now);
        if(!actions.Current()){upgrade_native::published.store({},std::memory_order_release);return;}
        seen=readHand();
    }else upgrade_native::published.store({},std::memory_order_release);
    const auto result=presenter.Step(model,target,seen,now,actions,true);
    lastResult=result;
    if(result==Result::Matched)++confirmed;
    else if(result==Result::Granted)++grants;
    else if(result==Result::Drew)++draws;
    else if(result==Result::Holstered)++holsters;
    else if(result==Result::Reattached)++handPropRepairs;
    if(result==Result::Drew||result==Result::Holstered||result==Result::Granted||result==Result::Reattached)
        seen=readHand();
    PresentCarry(actions,seen,inventory,now);
    // Independent of the fire channel. The signed weapon alone can open a
    // comparison window on the observer even when no stream packet arrives.
    if(continuous_fire::On()&&(target.id==player_shots::FlamethrowerItem||seen.id==player_shots::FlamethrowerItem)){
        continuous_fire::Watch(now);
        continuous_fire::effects.Add(now,"partner gear","start node sub look generation wanted seen valid switching attached result",
            model.start,model.node,model.sub,model.look,model.generation,target.id,seen.id,seen.valid,seen.switching,seen.attached,result);
    }
}
}
