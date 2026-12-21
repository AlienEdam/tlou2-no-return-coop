#pragma once
#include "rescue_speech.hpp"
#include "rescue_successors.hpp"
#include "coop_revive_health.hpp"
#include "grapple_rescue_cast.hpp"
#include "enemy_evaluation_fiber.hpp"
#include "retail_pins.hpp"
#include "rescue_helper_trace.hpp"
#include <utility>

namespace standalone::grapple_rescue::successors {
namespace memory=native_join::native;
inline Event Identify(Id action,Id row) {
    melee_trace::ErrorState preserve;
    std::uint8_t type{};Id def{},move{},list{},rows{};unsigned gen{},count{};
    if(!row||!action||!memory::Read(row+0x10,type)||type!=109||
       !memory::Read(action+0xe90,def)||!def||!memory::Read(def,move)||!FamilyFor(move)||
       !memory::Read(def+0xb0,list)||!list||!memory::Read(list,count)||count<6||
       !memory::Read(list+8,rows)||!rows||(row!=rows+4*0x38&&row!=rows+5*0x38)||
       !memory::Read(action+0x94,gen))return {};
    return {records.Stock(enemies::scopeVersion.load(),action,gen,move),unsigned(row==rows+5*0x38)};
}
// Complete a post-eligibility skip only when the stock dispatch frame returns.
inline void FinishVisit(Event e){
    if(!e.serial)return;
    melee_trace::ErrorState preserve;
    records.Update(e,[](Row& r){
        if(r.pendingGate){r.gate=r.pendingGate;r.pendingGate=nullptr;}
    });
}
inline void Eligible(Id action,Id row,bool passed){
    melee_trace::ErrorState preserve;
    const auto e=Identify(action,row);
    if(!e.serial)return;
    Id limit{};const bool read=memory::Read(action+0x1618,limit);
    records.Update(e,[&](Row& r){
        ++r.visits;
        if(r.dispatches)return;
        if(!passed){r.gate="stock eligibility returned false";return;}
        r.gate=nullptr;
        r.pendingGate=!read?"post-eligibility gate unreadable":4+e.row>=limit?"row outside action event range":
            "previously processed event and phase gate";
    });
}
using Handler=void(__fastcall*)(Id,Id,float,float,float,std::uint8_t);
using Request=bool(__fastcall*)(Id,Id,Id,Id,float,Id,Id);
struct VictimDispatch {
    std::shared_ptr<const NativeSync> owner;
    Id action{},row{};
    VictimSource source{};
    Event event{};
    mutable Id savedName{};
    mutable bool corrected{};
};
inline r21_enemy_evaluation::FiberValues<VictimDispatch> victimDispatch;
using LookupActor=Id(__fastcall*)(Id,Id);
inline LookupActor stockLookup{};
// The name "player" can resolve to the helper. Correct only that live alias,
// before stock prepares the roles. Never edit a selected move or force a start.
inline const char* PlayerRefusal(const Cast& cast,bool& busy){
    if(const auto why=coop_revive::channel.StandingRefusal(&busy))return why;
    for(unsigned i=0;i<2;++i){
        bool dead{};
        if(!coop_revive_health::Dead({cast.actor[i],cast.body[i]},dead))
            return i?"victim health unreadable":"helper health unreadable";
        if(dead)return i?"victim dead":"helper dead";
    }
    return nullptr;
}
inline const char* PlayerRefusal(const Cast& cast){bool busy{};return PlayerRefusal(cast,busy);}
inline bool LivingPlayers(const Cast& cast){return !PlayerRefusal(cast);}
// The authored selector may yield. Its original body addresses are no
// longer safe for the death predicates even when the same handles survived.
inline const char* SavedSelection(const NativeSync& owner,unsigned& moved){
    const auto cast=owner.cast.Resolved();
    for(unsigned i=0;i<3;++i)if(cast.body[i]!=owner.cast.body[i])moved|=1u<<i;
    if(!cast.Bound(!owner.reverse))return "saved selection lost a participant";
    if(const auto reason=PlayerRefusal(cast))return reason;
    return cast.Bound(!owner.reverse)?nullptr:"saved selection moved during health check";
}
inline Id __fastcall ResolveSavedPlayer(Id manager,Id name){
    const Id selected=stockLookup(manager,name);
    if(!victimDispatch.Any())return selected;
    melee_trace::ErrorState preserve;
    const auto* dispatch=victimDispatch.Current();
    if(!dispatch||!dispatch->owner||!name||std::exchange(dispatch->savedName,Id{})!=name)return selected;
    const auto& owner=*dispatch->owner;
    const auto cast=owner.cast.Resolved();
    const auto record=[&](const char* result,Id actor){
        records.Update(dispatch->event,[&](Row& r){r.actorLookup=result;});
        return actor;
    };
    if(!selected)return record("stock lookup empty",selected);
    if(name!=cast.actor[1].id||owner.scope!=enemies::scopeVersion.load()||
       victimSync.load()!=dispatch->owner||!cast.Bound(!owner.reverse))
        return record("saved cast changed",selected);
    if(selected==cast.body[1])return record("stock victim",selected);
    if(selected!=cast.body[0])return record("unrelated actor",selected);
    if(!LivingPlayers(cast))return record("saved player or helper dead or unreadable",selected);
    const auto fresh=AuthoredVictim(owner,dispatch->action,dispatch->row);
    if(!fresh.move||fresh.move!=dispatch->source.move||fresh.program!=dispatch->source.program||
       fresh.generation!=dispatch->source.generation||!CurrentVictimCast(owner,dispatch->action,enemies::scopeVersion.load())||
       !cast.Bound(!owner.reverse)||victimSync.load()!=dispatch->owner)
        return record("saved row changed",selected);
    dispatch->corrected=true;
    return record("helper alias resolved to saved player",cast.body[1]);
}
inline Handler stockHandler{};
inline Request stockRequest{};
inline void __fastcall Dispatch(Id action,Id row,float current,float prior,float blend,std::uint8_t flag){
    const auto e=Identify(action,row);
    if(e.serial)rescue_alignment::helper::Dispatch(action,e.row,current,prior,blend);
    {melee_trace::ErrorState preserve;records.Update(e,[](Row& r){if(!r.dispatches)r.firstDispatchMs=GetTickCount64();
        ++r.dispatches;r.gate=nullptr;
        r.pendingGate=nullptr;});}
    // Keep the accepted identity through a yielding stock selector. If the
    // owner releases meanwhile, its eventual constructor must still refuse.
    VictimDispatch victim{victimSync.load(),action,row,{},e};
    {
        melee_trace::ErrorState preserve;
        const char* sourceGate="no committed rescue owner at dispatch";
        if(victim.owner&&VictimRowParameters(*victim.owner,action,row,&sourceGate)){
            // Keep a failed capture under our constructor guard. Restoring
            // conflicting slots later cannot make this selection trustworthy.
            sourceGate=IntroCastGate(*victim.owner,action,enemies::scopeVersion.load(),true);
            if(!sourceGate){
                victim.source=AuthoredVictim(*victim.owner,action,row);
                if(!victim.source.move)sourceGate="authored target or actor selector unreadable";
            }
            if(!sourceGate)sourceGate="matched committed intro, authored row and actors";
        }else victim.owner.reset();
        if(e.serial&&!e.row)records.Update(e,[&](Row& r){r.sourceGate=sourceGate;});
    }
    auto invoke=[&]{stockHandler(action,row,current,prior,blend,flag);};
    if(victim.owner||victimDispatch.Any())
        victimDispatch.Within(victim.owner?&victim:nullptr,[](void* raw){(*static_cast<decltype(invoke)*>(raw))();},&invoke);
    else invoke();
    melee_trace::ErrorState preserve;records.Update(e,[](Row& r){r.handlerReturned=true;});
}
// Playback uses the actual stock return, independently of diagnostic
// sampling or contention on the history lock.
struct SharedReturn {
    std::shared_ptr<const NativeSync> parent;
    unsigned generation{};
};
inline std::atomic<std::shared_ptr<const SharedReturn>> sharedReturn,signedVictimReturn;
inline void SignedVictim(const RescueReceipt& receipt,const Action& a){
    if(receipt&&a.generation&&a.move==receipt->id.grab.Stock(receipt->family).victim&&
       RescueOrigin(observerSync.load())==RescueOrigin(receipt)&&
       SameActor({a.slots[0],a.generations[0]},receipt->cast.actor[1].handle)&&
       SameActor({a.slots[1],a.generations[1]},receipt->cast.actor[2].handle))
        signedVictimReturn.store(std::make_shared<const SharedReturn>(SharedReturn{receipt,a.generation}));
}
struct SelectionEvent : Event {
    mutable void* descriptor{};
    std::shared_ptr<const NativeSync> victimOwner{};
    Id action{},eventRow{};
    VictimSource source{};
    bool corrected{};
    std::shared_ptr<const NativeSync> sharedParent{};
};
struct VictimRetry;
// A removal may close the intro between the rejected constructor and the script tick.
// Only that rejected row survives. It cannot authorize another dispatch or input.
inline std::atomic<std::shared_ptr<const VictimRetry>> removedRow;
// Stays armed while the consumer owns the row, including a yielding selection.
inline std::atomic<std::shared_ptr<const VictimRetry>> watchedRow;
struct VictimRetry {
    std::shared_ptr<const NativeSync> owner;
    VictimSource source;
    Event event;
    Id requested{},victimClip{},action{},row{};
    bool CurrentSource()const{
        if(watchedRow.load().get()!=this||!owner||owner->scope!=enemies::scopeVersion.load()||GetTickCount64()>owner->through)return false;
        const auto active=victimSync.load();
        if(!active)return removedRow.load().get()==this&&owner->cast.Resolved().Bound(!owner->reverse);
        if(active!=owner)return false;
        const auto now=AuthoredVictim(*owner,action,row);
        return now.move&&now.move==source.move&&now.program==source.program&&now.generation==source.generation;
    }
};
inline std::atomic<std::shared_ptr<const VictimRetry>> victimRetry;
// A successful competing allocation cancels the retry, even if it clears
// before the next sample. Row five itself is the expected paired follow-up.
inline void RecordCompetingAction(const NativeSync& owner,Id descriptor){
    Id def{},move{};std::array<memory::Handle,4> roles{};
    if(!descriptor||!owner.entryGeneration||!memory::Read(descriptor,def)||!def||
       !memory::Read(def,move)||!move||!memory::Read(descriptor+8,roles))return;
    const auto& m=owner.id.grab.Stock(owner.family);
    if(move==owner.Entry()||move==m.victim||move==m.sync)return;
    unsigned mask{};
    for(auto role:roles)for(unsigned i=0;i<3;++i)
        if(SameActor(role,owner.cast.actor[i].handle))mask|=1u<<i;
    if(mask)records.Competing(owner.scope,owner.id.grab.token,owner.id.press,owner.entryGeneration,move,GetTickCount64(),mask);
}
inline void ActionStarted(void* descriptor){
    if(const auto owner=nativeSync.load())RecordCompetingAction(*owner,reinterpret_cast<Id>(descriptor));
    auto row=watchedRow.load();
    if(!row)return;
    const auto& receipt=*row->owner;
    const auto& actors=receipt.cast.actor;
    const Id at=reinterpret_cast<Id>(descriptor);
    Id def{};std::array<memory::Handle,4> roles{};
    if(at&&memory::Read(at+8,roles)){
        const auto participant=[&](auto role){
            return SameActor(role,actors[0].handle)||SameActor(role,actors[1].handle)||SameActor(role,actors[2].handle);
        };
        if(std::none_of(roles.begin(),roles.end(),participant))return;
        if(memory::Read(at,def)&&SyncDefinition(def,roles,actors[0].handle,actors[2].handle,
                                                receipt.id.grab.Stock(receipt.family)))return;
    }
    watchedRow.compare_exchange_strong(row,{});
}
// Validate while the entry is still live. Never read the retired action after stock removal.
inline std::shared_ptr<const VictimRetry> RemovingRow(Id action,Id helper,Id removed){
    if(!helper||helper!=removed)return {};
    const auto retry=victimRetry.load();
    if(!retry||!retry->owner||retry->action!=action||retry->owner->cast.actor[0].id!=helper||
       retry->owner!=victimSync.load()||!retry->CurrentSource())return {};
    return retry;
}
inline void CloseIntro(Id scope,Id move,unsigned generation,Id helper,Id infected,Id removed,
                       const std::shared_ptr<const VictimRetry>& row){
    const auto original=victimSync.load();
    if(!EndVictimIntro(scope,move,generation,helper,infected,removed))return;
    if(row&&row->owner==original&&row==victimRetry.load()&&!victimSync.load())removedRow.store(row);
}
struct VictimScript {
    Cast cast;
    bool localVictim{};
    Id move{};
    bool (*current)(const void*){};
    const void* binding{};
    const Id* arguments{};
    mutable void* selected{};
    mutable bool searched{},consumed{};
    mutable Id allocation{};
    mutable VictimCheck check{};
};
inline r21_enemy_evaluation::FiberValues<VictimScript> victimScript;
inline r21_enemy_evaluation::FiberValues<SelectionEvent> activeRequest;
inline void StockResult(void* descriptor,Id result){
    if(!activeRequest.Any())return;
    melee_trace::ErrorState preserve;
    const auto* e=activeRequest.Current();
    if(e&&e->descriptor==descriptor)records.Update(*e,[&](Row& r){++r.stockConstructors;r.constructorReturn=result;});
}
struct RequestCall {Id action,row,selection,actor;float phase;Id sixth,seventh;bool result;};
inline void __fastcall Invoke(void* raw){
    auto& c=*static_cast<RequestCall*>(raw);
    c.result=stockRequest(c.action,c.row,c.selection,c.actor,c.phase,c.sixth,c.seventh);
}
inline bool __fastcall Select(Id action,Id row,Id selection,Id actor,float phase,Id sixth,Id seventh){
    // Other callers of the same stock function mask any outer rescue during re-entry.
    Event e{};
    std::shared_ptr<const NativeSync> owner,parent;
    VictimSource source{};bool corrected{};
    if(reinterpret_cast<Id>(_ReturnAddress())==memory::game+0xee0e53){
        melee_trace::ErrorState preserve;
        e=Identify(action,row);
        if(const auto* dispatch=victimDispatch.Current();dispatch&&dispatch->action==action&&dispatch->row==row)
            {owner=dispatch->owner;source=dispatch->source;corrected=dispatch->corrected;}
        const auto current=nativeSync.load();
        unsigned generation{};Id def{},list{},rows{},entry{};
        if(current&&current->entryGeneration&&memory::Read(action+0x94,generation)&&generation==current->entryGeneration&&
           memory::Read(action+0xe90,def)&&def&&memory::Read(def,entry)&&entry==current->Entry()&&
           memory::Read(def+0xb0,list)&&list&&memory::Read(list+8,rows)&&rows&&row==rows+5*0x38&&
           !IntroCastGate(*current,action,enemies::scopeVersion.load(),true))parent=current;
    }
    if(!e.serial&&!owner&&!parent&&!activeRequest.Any())return stockRequest(action,row,selection,actor,phase,sixth,seventh);
    {melee_trace::ErrorState preserve;records.Update(e,[](Row& r){++r.requests;});}
    RequestCall call{action,row,selection,actor,phase,sixth,seventh,false};
    SelectionEvent frame{e,nullptr,std::move(owner),action,row,source,corrected,parent};
    activeRequest.Within(e.serial||frame.victimOwner||parent?&frame:nullptr,&Invoke,&call);
    melee_trace::ErrorState preserve;
    records.Update(e,[&](Row& r){r.returned=true;r.accepted=call.result;});
    return call.result;
}
inline Action ReadAllocation(Id result){
    Action a{};a.instance=result;
    Id def{};std::array<memory::Handle,4> roles{};
    if(result){
        if(memory::Read(result+0xe90,def)&&def)memory::Read(def,a.move);
        memory::Read(result+0x94,a.generation);
        if(memory::Read(result+0x1108,roles))for(unsigned k=0;k<4;++k){
            a.generations[k]=roles[k].generation;a.slots[k]=roles[k].slot;
            if(auto body=memory::Resolve(roles[k]))memory::Read(body+0xc0,a.participants[k]);
        }
    }
    return a;
}
inline void CommitResult(Id result,const char* refusal){
    if(!activeRequest.Any())return;
    melee_trace::ErrorState preserve;
    const auto* e=activeRequest.Current();if(!e)return;
    const auto a=ReadAllocation(result);
    if(const auto& owner=e->sharedParent;owner&&a.generation&&RescueOrigin(owner)==RescueOrigin(nativeSync.load())&&
       a.move==owner->id.grab.Stock(owner->family).sync&&
       SameActor({a.slots[0],a.generations[0]},owner->cast.actor[0].handle)&&
       SameActor({a.slots[1],a.generations[1]},owner->cast.actor[2].handle))
        sharedReturn.store(std::make_shared<const SharedReturn>(SharedReturn{owner,a.generation}));
    if(e->row<2)records.Edit(e->serial,[&](Intro& i){
        speech::Guard gate;if(!gate.held)return;
        auto key=speech::context;key.scope=i.scope;key.grab=i.grab;key.attempt=i.press;key.victimHost=i.victimHost;
        key.stage=5;
        speech::Emit(key,"successor commit",{{"intro",i.serial},{"row",e->row+4},{"allocated",result!=0},
            {"action",a.move},{"generation",a.generation},{"helper",i.cast[0]},{"victim",i.cast[1]},{"attacker",i.cast[2]}},refusal);
    });
    records.Update(*e,[&](Row& r){++r.commits;if(result){r.allocationMs=GetTickCount64();r.allocation=a;records.pendingSamples.store(true,std::memory_order_relaxed);}});
}
inline bool Prepare(std::uintptr_t base){
    using Pin=encounter_start_pin::Target;
    constexpr std::array pins{
        Pin{"stock type 109 entry",0xee0730,48,0x525eb4f78e4a1c5ULL},
        Pin{"stock successor request entry",0xefac40,48,0x8ee432c84a2851d8ULL},
        Pin{"successor row gates",0xee10eb,0xa6,0xdc8639d401d00f4dULL},
        Pin{"type 109 handler arguments",0xee8d74,0x27,0x738f2d619e5c6598ULL},
        Pin{"successor request arguments and return",0xee0e2e,0x2b,0x1410f6f6a246db59ULL},
        Pin{"successor commit and returned action",0xefb4b0,0x5a,0x83a08ad26919d3fdULL}};
    for(const auto& pin:pins)if(!enemies::Matches(base,pin))return false;
    const auto at=[base](auto rva){return reinterpret_cast<void*>(base+rva);};
    stockHandler=reinterpret_cast<Handler>(at(0xee0730));
    namespace event=retail::rescue_save_event;
    stockLookup=reinterpret_cast<LookupActor>(at(event::LookupActor));
    return victimDispatch.Prepare()&&activeRequest.Prepare()&&victimScript.Prepare()&&
        MH_CreateCallHook(at(event::LookupCall),at(event::LookupActor),reinterpret_cast<void*>(&ResolveSavedPlayer))==MH_OK&&
        MH_CreateCallHook(at(0xee8d96),at(0xee0730),reinterpret_cast<void*>(&Dispatch))==MH_OK&&
        MH_CreateHook(at(0xefac40),reinterpret_cast<void*>(&Select),reinterpret_cast<void**>(&stockRequest))==MH_OK;
}
}
