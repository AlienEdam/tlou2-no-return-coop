#pragma once
#include "equipment_observation.hpp"
#include "r15_script_context.hpp"
#include "animation_native.hpp"
#include "native-join-run/assets.hpp"
#include "run-join/native-encounter-join/friend_core.hpp"
#include "run-join/native-encounter-join/pins.hpp"

namespace standalone::equipment {
namespace mem=native_join::native;
namespace ep=encounter_join_pin;
using ep::Target;
// Starts and complete ranges from retail .pdata. The two script functions are
// registered at their prologues; r97's generated pins for them start 16 bytes in.
inline constexpr Target Give{"give-player-weapon",0xc92c90,0x2c9,0xc87a6e4c6195ac59ULL};
inline constexpr Target Has{"has-weapon?",0x416100,0xeb,0x018b0d741a92e972ULL};
inline constexpr Target RequestDraw{"weapon-component-draw",0xbdb720,0x7e,0x1e8218762d8ea2d2ULL};
inline constexpr Target RequestHolster{"weapon-component-holster",0xbde850,0xaf,0x95dd8ed996db7d14ULL};
inline constexpr Target CanEquip{"player-can-equip",0xd9c920,0x239,0x3e1172a7fd0a34c0ULL};
inline constexpr Target ContextPlayer{"context-player",0xdabea0,0x87,0x5987fea7657ee89fULL};
static_assert(Give.rva+ep::BodySkip==ep::GiveWeapon.rva&&Give.length==ep::GiveWeapon.length+ep::BodySkip);
static_assert(Has.rva+ep::BodySkip==ep::HasWeapon.rva&&Has.length==ep::HasWeapon.length+ep::BodySkip);
inline constexpr std::array<Target,8> Calls={Give,Has,RequestDraw,RequestHolster,CanEquip,ContextPlayer,ep::ContextEnter,ep::ContextLeave};
template<class Matches> bool Verify(Matches&& matches){
    return std::all_of(Calls.begin(),Calls.end(),matches);
}

struct Sample {Held held{};std::uint64_t at{};};
inline Sample Capture(mem::Handle seat,std::uint64_t look,native_join::Place place,std::uint64_t now){
    static mem::Handle lastSeat{};static std::uint64_t lastLook{},sampled{};
    static native_join::Place lastPlace{};static Sample last{};
    if(!seat.slot||!look||!place.node||!place.sub){last={};sampled=0;return {};}
    if(seat==lastSeat&&look==lastLook&&place==lastPlace&&sampled&&now>=sampled&&now-sampled<50)return last;
    lastSeat=seat;lastLook=look;lastPlace=place;sampled=now;last={};
    const auto actor=mem::Resolve(seat);std::uintptr_t component{};
    if(!actor||mem::Seat(0)!=seat||!animation::ReplicaReady(actor,look)||!mem::Read(actor+0x2f60,component))return {};
    Reader read;
    const auto item=Observe(read,mem::game,seat,actor,component,false);
    if(item.valid&&!item.switching&&mem::Seat(0)==seat&&mem::Resolve(seat)==actor){
        const Held held{true,item.id};if(held.Known())last={held,now};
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
       !animation::ReplicaReady(partner.actor,lease->look))return {};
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
inline bool Invoke(const Target& f,void* vm,std::uint64_t argc,const std::uint64_t* args,std::uint64_t& value){
    using Func=std::uint64_t*(__fastcall*)(std::uint64_t*,std::uint64_t,const std::uint64_t*,void*);
    alignas(16) std::uint64_t out[2]{UINT64_MAX,0};
    __try{
        if(reinterpret_cast<Func>(mem::game+f.rva)(out,argc,args,vm)!=out)return false;
        value=out[0];return true;
    }__except(NR_FREEZE_FILTER(69, r15_context::NativeException(GetExceptionCode()))){return false;}
}
inline bool Allowed(std::uintptr_t actor){
    __try{return reinterpret_cast<bool(__fastcall*)(std::uintptr_t)>(mem::game+CanEquip.rva)(actor);}
    __except(NR_FREEZE_FILTER(70, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool Request(const Model& model,std::uint64_t id){
    using Draw=void(__fastcall*)(std::uintptr_t,std::uint64_t,bool,float);
    using Holster=void(__fastcall*)(std::uintptr_t,float,bool,bool);
    __try{
        if(id){
            if(!mem::Write(model.partner+0x5520,static_cast<std::uint8_t>(0)))return false;
            reinterpret_cast<Draw>(mem::game+RequestDraw.rva)(model.component,id,false,0.0f);
        }else reinterpret_cast<Holster>(mem::game+RequestHolster.rva)(model.component,0.2f,true,false);
        return true;
    }__except(NR_FREEZE_FILTER(71, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
struct Packages {
    native_join::appearance::NativeAssets assets{mem::game};
    bool Want(const char* name){return assets.WantName(name)>0;}
    bool Loaded(const char* name){return assets.State(name)==2;}
};
struct Actions {
    const animation::LeasePtr& lease;const Model& model;Held target;void* vm;
    bool Current()const{return !contextFault&&vm&&Authority(lease,target,GetTickCount64())&&ReadModel(lease)==model&&!mem::Paused();}
    bool InPartner()const{std::uintptr_t actor{};return Context{}.Read(actor)&&actor==model.partner;}
    bool Art(std::uint64_t id){
        static Packages packages;static encounter_join::WeaponArt art;
        return art.Step(packages,id)==encounter_join::FriendArt::Loaded;
    }
    bool Has(std::uint64_t id,bool& has){
        if(!Current())return false;
        Context access;
        return InScope(access,model.partner,[&]{std::uint64_t value{};
            if(!Invoke(equipment::Has,vm,1,&id,value)||value>1)return false;
            has=value!=0;return true;});
    }
    bool Give(std::uint64_t id){
        if(!Current())return false;
        Context access;
        return InScope(access,model.partner,[&]{
            std::uint64_t value{};
            if(!Invoke(equipment::Has,vm,1,&id,value)||value>1)return false;
            if(value)return true;
            const std::uint64_t args[]{id,0,0};
            return Current()&&InPartner()&&Invoke(equipment::Give,vm,3,args,value);
        });
    }
    bool Equip(std::uint64_t id){
        if(!Current())return false;
        Context access;
        return InScope(access,model.partner,[&]{
            if(id){
                std::uint64_t value{};
                if(!Allowed(model.partner)||!Invoke(equipment::Has,vm,1,&id,value)||value!=1)return false;
            }
            return Current()&&InPartner()&&Request(model,id);
        });
    }
    bool Draw(std::uint64_t id){return Equip(id);}
    bool Holster(){return Equip(0);}
};
inline std::atomic<std::uint64_t> confirmed{},grants{},draws{},holsters{};
inline std::atomic<Result> lastResult{Result::Idle};
inline void Present(Held target,void* vm,std::uint64_t now){
    static Presenter presenter;static std::uint64_t polled{};
    if(polled&&now>=polled&&now-polled<50)return;
    polled=now;
    if(contextFault){lastResult=Result::Blocked;return;}
    const auto lease=animation::publishedBinding.load();
    if(!target.Known()||!Authority(lease,target,now)){presenter.Reset();lastResult=Result::Idle;return;}
    const auto model=ReadModel(lease);
    if(!model.ticket){presenter.Reset();lastResult=Result::Blocked;return;}
    Reader read;const auto seen=Observe(read,mem::game,lease->partner,model.partner,model.component);
    Actions actions{lease,model,target,vm};
    const auto result=presenter.Step(model,target,seen,now,actions);
    lastResult=result;
    if(result==Result::Matched)++confirmed;
    else if(result==Result::Granted)++grants;
    else if(result==Result::Drew)++draws;
    else if(result==Result::Holstered)++holsters;
}
}
