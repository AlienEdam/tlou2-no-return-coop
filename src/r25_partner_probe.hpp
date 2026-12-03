#pragma once
#include "r24_enemy_events.hpp"
#include "r21_combat_coordinator.hpp"

// Retail's probe scheduler enumerates players, issues two virtual operations per
// actor, and records their native handles for its separate generation-checked drain.
namespace standalone::r25_partner_probe {
namespace mem=native_join::native;
namespace eval=r21_enemy_evaluation;
namespace coord=r21_combat_coordinator;
namespace event=r24_enemy_events;
using Pin=encounter_start_pin::Target;
using Id=std::uint64_t;
inline constexpr std::uintptr_t DriverRva=0xec8270,TailRva=0xec8342,ActorCallRva=0xec82d9,KickRva=0xec7bb0;
inline constexpr std::uintptr_t PlayerRva=0xda9050,ComponentTable=0x2d20ff8,ProviderTable=0x2d15fd8;
inline constexpr std::uintptr_t QueueRva=0x4133eb0,CountRva=0x413406c,DrainCallRva=0x2b9f79,DrainRva=0xec83a0;
inline constexpr std::array Pins{
    Pin{"Stock player probe loop, same-actor dispatches and handle queue",DriverRva,0x105,0x4a7bf81ecfcde230ULL},
    Pin{"Probe loop continuing player-count getter",TailRva,40,0xb752a7f407df9fdfULL},
    Pin{"Probe loop physical indexed player and null branch",ActorCallRva,40,0x73ce2c9c440f995bULL},
    Pin{"Physical player stock probe kick and provider dispatch",KickRva,0x19a,0x77512758bd682d8fULL},
    Pin{"Startup constructs exactly two 16-byte completion handles",0x16e7c0,0x21,0xcd2df374751f239bULL},
    Pin{"Frame calls the ordinary probe drain",DrainCallRva,40,0x84225ae72561dddaULL},
    Pin{"Queued probe completion checks the actor generation",DrainRva,0xb5,0x79e8cf0600bbe632ULL},
    Pin{"Player companion operation on its own provider",0xec7ba0,14,0x58fabe6a083ff491ULL},
    Pin{"Player completion operation on its own provider",0xed09a0,16,0xadf68b0fb9e9204eULL},
    Pin{"Physical indexed player accessor",PlayerRva,64,0x99b1c681942ca106ULL},
    Pin{"Native component records owning player",0x2028400,25,0xe77307055e4bc846ULL},
    Pin{"Ordinary player count returns one",coord::CountRva,6,0x31b5d0af35a4361fULL},
    Pin{"GameInfo lookup for the probe loop",coord::SettingsGetter,14,0xa5a5ddf8cfb071fcULL}
};
using DriverFn=void(__fastcall*)();
using GetInfoFn=void*(__fastcall*)(unsigned,unsigned);
using IndexedFn=std::uintptr_t(__fastcall*)(unsigned);
using KickFn=void(__fastcall*)(void*);
inline DriverFn originalDriver{};
inline DriverFn originalDrain{};
inline std::uintptr_t queueAddress{},countAddress{};
inline GetInfoFn getInfo{};
inline IndexedFn indexed{};
inline KickFn originalKick{};
inline auto readLink=&enemies::CurrentLink;

struct Component {
    std::uintptr_t object{},provider{};
    bool operator==(const Component&)const=default;
};
struct Pair {
    eval::Encounter room{};
    mem::Handle hostSeat{},partnerSeat{},hostHandle{},partnerHandle{};
    std::uintptr_t host{},partner{};
    Component hostMelee{},partnerMelee{};
    Id ticket{},look{};
    explicit operator bool()const{return static_cast<bool>(room)&&partnerMelee.object;}
    bool operator==(const Pair&)const=default;
};
inline bool Active(){
    return guest_combat::activeHost.load(std::memory_order_acquire)&&enemies::worldActive.load(std::memory_order_acquire)&&
           native_join::shared.actorAllowed.load(std::memory_order_acquire);
}
inline Component Controller(std::uintptr_t actor){
    Component c{};std::uintptr_t vt{},owner{},providerVt{};
    if(!actor||!mem::Read(actor+0x3108,c.object)||!c.object||!mem::Read(c.object,vt)||vt!=mem::game+ComponentTable||
       !mem::Read(c.object+0x118,owner)||owner!=actor||!mem::Read(c.object+0x150,c.provider)||!c.provider||
       !mem::Read(c.provider,providerVt)||providerVt!=mem::game+ProviderTable)return {};
    return c;
}
inline Pair Current(){
    if(!Active())return {};
    const auto version=enemies::scopeVersion.load(std::memory_order_acquire);
    const auto link=readLink();
    const auto room=eval::Scope(link,version);
    if(!room||!link.host||!link.Fresh(GetTickCount64()))return {};
    const auto lease=animation::publishedBinding.load(std::memory_order_acquire);
    if(!lease||!lease->ticket||!lease->look||lease->place.start!=room.run)return {};
    const auto hs=mem::Seat(0),ps=mem::Seat(1);
    const auto host=mem::Resolve(hs),partner=mem::Resolve(ps);
    if(!host||!partner||host==partner||hs!=lease->local||ps!=lease->partner)return {};
    const auto hostOwner=guest_combat::Identify(host),partnerOwner=guest_combat::Identify(partner);
    if(hostOwner.id!=eval::PlayerId||partnerOwner.id!=eval::PartnerId||!animation::OwnedEncounterPartner(ps,partner,room.run))return {};
    const auto a=Controller(host),b=Controller(partner);
    if(!a.object||!b.object||a.object==b.object||a.provider==b.provider)return {};
    const auto after=readLink();
    if(!after.host||!after.Same(link)||!after.Fresh(GetTickCount64())||!Active()||
       enemies::scopeVersion.load(std::memory_order_acquire)!=version||mem::Seat(0)!=hs||mem::Seat(1)!=ps||
       animation::publishedBinding.load(std::memory_order_acquire)!=lease)return {};
    return {room,hs,ps,hostOwner.handle,partnerOwner.handle,host,partner,a,b,lease->ticket,lease->look};
}
inline std::atomic<Id> extendedPasses{},admittedP2{},indexRefused{},stockP2{},scopedP2{},scopeRefused{},maskedNested{},noFiber{},
                       queueRefusals{},retainedCompletions{};
struct Pass {
    Pair pair{};Id serial{},drain{};
    bool mayOffer{},recover{};
    mutable bool sawHost{},offered{},admitted{};
};
struct QueueState {
    std::mutex guard;
    unsigned running{},draining{};
    Id serial{},drain{};
    Pair pending{};
};
inline QueueState queue;
inline eval::FiberValues<Pass> passes;
struct DriverCall {DWORD error{};};
inline void __fastcall RunDriver(void* raw){SetLastError(static_cast<DriverCall*>(raw)->error);originalDriver();}
inline bool QueueCount(unsigned expected){
    unsigned value{};return mem::Read(countAddress,value)&&value==expected;
}
// The last dword of a handle comes from native stack padding. Only the slot
// and generation are written by the constructor and consumed by the drain.
inline bool QueueActor(unsigned slot,std::uintptr_t actor){
    mem::Handle h{};
    if(slot>=2||!actor||!mem::Read(queueAddress+slot*sizeof(h),h))return false;
    const auto id=guest_combat::Identify(actor);
    return id.id&&id.handle.slot==h.slot&&id.handle.generation==h.generation&&mem::Resolve(h)==actor;
}
inline bool HostQueued(const Pair& p){
    return QueueCount(1)&&QueueActor(0,p.host)&&QueueCount(1);
}
inline bool BothQueued(const Pair& p){
    return QueueCount(2)&&QueueActor(0,p.host)&&QueueActor(1,p.partner)&&QueueCount(2);
}
inline void BeginPass(Pass& p){
    std::lock_guard guard(queue.guard);
    p.serial=++queue.serial;p.drain=queue.drain;
    if(++queue.running!=1||queue.draining)return;
    if(QueueCount(0)){queue.pending={};p.mayOffer=static_cast<bool>(p.pair);return;}
    if(p.pair&&queue.pending==p.pair&&BothQueued(p.pair))p.recover=true;
    else queue.pending={};
    if(p.pair)++queueRefusals;
}
inline bool OfferStillValid(const Pass& p){
    std::lock_guard guard(queue.guard);
    return p.mayOffer&&queue.running==1&&!queue.draining&&p.serial==queue.serial&&p.drain==queue.drain&&HostQueued(p.pair);
}
inline void EndPass(const Pass& p){
    // Do not hold a lock while stock can wait on a game job. The driver and the
    // sole drain rendezvous here only for observing the two native queue rows.
    const bool same=(p.recover||p.admitted)&&Current()==p.pair;
    std::lock_guard guard(queue.guard);
    if(queue.running==1&&!queue.draining&&queue.drain==p.drain&&same){
        if(p.admitted&&BothQueued(p.pair))queue.pending=p.pair;
        else if(p.recover&&p.serial==queue.serial&&queue.pending==p.pair&&HostQueued(p.pair)&&QueueActor(1,p.pair.partner)){
            // A repeated stock producer resets count, writes P1 at index zero,
            // and leaves our previously queued P2 row intact. Publish that same
            // row again only AFTER stock returns, with no unchecked append left.
            auto* count=reinterpret_cast<volatile LONG*>(countAddress);
            if(InterlockedCompareExchange(count,2,1)==1)++retainedCompletions;
        }
    }
    --queue.running;
}
inline void __fastcall Driver(){
    DriverCall call{GetLastError()};Pass pass{Current()};
    BeginPass(pass);
    __try{passes.Within(pass.mayOffer?&pass:nullptr,&RunDriver,&call);}
    __finally{const auto error=GetLastError();EndPass(pass);SetLastError(error);}
}
inline void BeginDrain(){
    std::lock_guard guard(queue.guard);++queue.draining;++queue.drain;queue.pending={};
}
inline void EndDrain(){
    std::lock_guard guard(queue.guard);--queue.draining;
}
inline void __fastcall Drain(){
    const auto entry=GetLastError();BeginDrain();SetLastError(entry);
    __try{originalDrain();}
    __finally{const auto error=GetLastError();EndDrain();SetLastError(error);}
}
inline bool KnownCount(const void* object){
    std::uintptr_t table{},fn{};
    return object&&mem::Read(reinterpret_cast<std::uintptr_t>(object),table)&&table==mem::game+coord::GameInfoTable&&
        mem::Read(table+0xc8,fn)&&fn==mem::game+coord::CountRva;
}
inline void* __fastcall ContinueCount(unsigned kind,unsigned index){
    void* info=getInfo(kind,index);
    if(!passes.Any())return info;
    const auto error=GetLastError();const auto* pass=passes.Current();void* result=info;
    if(pass&&pass->sawHost){
        pass->sawHost=false;
        if(!kind&&!index&&KnownCount(info)&&Current()==pass->pair&&OfferStillValid(*pass)){
            if(event::OnEngineFiber()){
                pass->offered=true;++extendedPasses;
                result=const_cast<void*>(coord::CountObject(coord::Cursor::Two,info));
            }else ++noFiber;
        }
    }
    SetLastError(error);return result;
}
inline std::uintptr_t __fastcall IndexedPlayer(unsigned index){
    if(!passes.Any())return indexed(index);
    const auto entry=GetLastError();const auto* pass=passes.Current();
    const bool offered=pass&&index==1&&pass->offered;
    if(offered){
        pass->offered=false;
        const auto prior=event::OnEngineFiber()?event::CurrentPlayer():0;
        if((prior!=pass->pair.host&&prior!=pass->pair.partner)||Current()!=pass->pair||!OfferStillValid(*pass)){
            ++indexRefused;SetLastError(entry);return 0;
        }
    }
    SetLastError(entry);const auto actor=indexed(index);const auto error=GetLastError();auto result=actor;
    if(pass&&index==0){pass->sawHost=actor==pass->pair.host;pass->offered=false;}
    if(offered){
        const auto prior=event::OnEngineFiber()?event::CurrentPlayer():0;
        if(actor!=pass->pair.partner||(prior!=pass->pair.host&&prior!=pass->pair.partner)||
           Current()!=pass->pair||!OfferStillValid(*pass)){result=0;++indexRefused;}
        else {pass->admitted=true;++admittedP2;}
    }
    SetLastError(error);return result;
}
struct Override {alignas(16) mutable std::array<Id,8> saved{};Pair pair{};mutable bool installed{};};
inline eval::FiberValues<Override> overrides;
struct KickCall {void* component{};DWORD error{};};
inline void __fastcall Stock(void* raw){
    const auto& call=*static_cast<KickCall*>(raw);SetLastError(call.error);originalKick(call.component);
}
inline void __fastcall OneKick(void* raw){
    const auto& call=*static_cast<KickCall*>(raw);
    const auto pair=Current();
    if(!pair||pair.partnerMelee.object!=reinterpret_cast<std::uintptr_t>(call.component)){Stock(raw);return;}
    if(!event::OnEngineFiber()){++noFiber;Stock(raw);return;}
    const auto prior=event::CurrentPlayer();
    if(prior==pair.partner){++stockP2;Stock(raw);return;}
    if(prior!=pair.host){++scopeRefused;Stock(raw);return;}
    Override scope{};scope.pair=pair;
    if(!event::changePlayer(scope.saved.data(),pair.partner,true)){++scopeRefused;Stock(raw);return;}
    scope.installed=true;bool ran=false;
    __try{
        if(event::CurrentPlayer()==pair.partner&&Current()==pair){
            ++scopedP2;ran=true;overrides.Within(&scope,&Stock,raw);
        }else ++scopeRefused;
    }__finally{
        const auto error=GetLastError();
        if(scope.installed)event::changePlayer(scope.saved.data(),0,false);
        SetLastError(error);
    }
    if(!ran)Stock(raw);
}
inline void __fastcall Kick(void* component){
    if(!Active()&&!overrides.Any()){originalKick(component);return;}
    KickCall call{component,GetLastError()};const auto* outer=overrides.Current();
    if(!outer){OneKick(&call);return;}
    if(!outer->installed||event::CurrentPlayer()!=outer->pair.partner){
        overrides.Within(nullptr,&OneKick,&call);return;
    }
    if(!event::changePlayer(outer->saved.data(),0,false)){Stock(&call);return;}
    outer->installed=false;++maskedNested;
    __try{overrides.Within(nullptr,&OneKick,&call);}
    __finally{
        const auto error=GetLastError();
        if(event::OnEngineFiber()&&Current()==outer->pair&&event::CurrentPlayer()==outer->pair.host)
            outer->installed=event::changePlayer(outer->saved.data(),outer->pair.partner,true);
        SetLastError(error);
    }
}
inline void Close(){
    overrides.Close();passes.Close();
    std::lock_guard guard(queue.guard);queue.pending={};
}
inline bool Prepare(std::uintptr_t base){
    if(!base||!passes.Prepare()||!overrides.Prepare()){Close();return false;}
    getInfo=reinterpret_cast<GetInfoFn>(base+coord::SettingsGetter);
    indexed=reinterpret_cast<IndexedFn>(base+PlayerRva);
    queueAddress=base+QueueRva;countAddress=base+CountRva;
    originalDrain=reinterpret_cast<DriverFn>(base+DrainRva);
    if(MH_CreateHook(reinterpret_cast<void*>(base+DriverRva),reinterpret_cast<void*>(&Driver),
                     reinterpret_cast<void**>(&originalDriver))==MH_OK&&
       MH_CreateCallHook(reinterpret_cast<void*>(base+ActorCallRva),reinterpret_cast<void*>(indexed),
                         reinterpret_cast<void*>(&IndexedPlayer))==MH_OK&&
       MH_CreateCallHook(reinterpret_cast<void*>(base+TailRva),reinterpret_cast<void*>(getInfo),
                         reinterpret_cast<void*>(&ContinueCount))==MH_OK&&
       MH_CreateCallHook(reinterpret_cast<void*>(base+DrainCallRva),reinterpret_cast<void*>(originalDrain),
                         reinterpret_cast<void*>(&Drain))==MH_OK&&
       MH_CreateHook(reinterpret_cast<void*>(base+KickRva),reinterpret_cast<void*>(&Kick),
                     reinterpret_cast<void**>(&originalKick))==MH_OK)return true;
    Close();return false;
}
inline std::string Stats(){
    std::ostringstream s;s<<"{\"extendedPasses\":"<<extendedPasses<<",\"admittedPhysicalP2\":"<<admittedP2
        <<",\"refusedSecondIndex\":"<<indexRefused<<",\"stockAlreadyP2\":"<<stockP2<<",\"enteredAndReadBackP2\":"<<scopedP2
        <<",\"contextRefusals\":"<<scopeRefused<<",\"withoutEngineFiber\":"<<noFiber<<",\"maskedNested\":"<<maskedNested
        <<",\"blockedOccupiedQueue\":"<<queueRefusals<<",\"retainedPendingP2\":"<<retainedCompletions<<"}";
    return s.str();
}
}
