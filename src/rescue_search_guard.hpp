#pragma once
#include "grapple_rescue_selection.hpp"
#include "player_melee_participants.hpp"
#include "retail_pins.hpp"
#include "tw_player_paired.hpp"

namespace standalone::grapple_rescue::search {
namespace parts=player_melee_participants;
namespace paired=tw_player_paired;
using Resolve=Id(__fastcall*)(Id);
inline Resolve stockResolve{},stockAttackerRow{};
inline constexpr std::array typeTables{paired::PlayerRow,paired::CharacterRow,paired::NetCharacterRow};
inline constexpr std::array typeNames{"Player","Character","NetCharacter"};
inline std::array<Resolve,3> stockGetters{};
inline unsigned getterMask{};

inline SearchRole Role(const Selection& s,Id row,unsigned actor){
    SearchRole result{};
    mem::Handle handle{};
    if(!row||!mem::Read(row+parts::snapshot::HandleOffset,handle))return result;
    result.handleRead=true;
    result.slot=handle.slot;
    result.generation=handle.generation;
    result.emptyHandle=!handle.slot&&!handle.generation;
    result.prepared=parts::Prepared(row);
    result.actor=guest_combat::Identify(mem::Resolve(handle)).id;
    result.matches=result.actor==s.actors[actor]&&SameActor(handle,s.handles[actor]);
    return result;
}
inline std::array<SearchRole,2> Roles(const Selection& s,parts::Rows rows){
    return {Role(s,rows.attacker,0),Role(s,rows.defender,2)};
}
inline const char* RegisteredType(const Selection& s){
    const auto helper=mem::Resolve(s.handles[0]);
    const auto sample=paired::detail::Observe(mem::game,helper,true);
    if(sample.state==paired::State::Unverified)return "unverified";
    const char* matched=nullptr;
    for(const auto& row:sample.rows){
        if(!helper||row.process.live!=helper||row.id!=s.actors[0]||row.process.generation!=s.handles[0].generation)continue;
        if(matched)return "ambiguous";
        for(unsigned i=0;i<typeTables.size();++i)
            if(row.table==mem::game+typeTables[i])matched=typeNames[i];
    }
    return matched?matched:"no registered helper";
}
inline void Changed(SearchWitness& w,const char* step,unsigned pass){
    if(!w.changeStep){w.changeStep=step;w.changedPass=pass;}
}
struct PreparationScope {
    Selection& s;
    Id row;
    unsigned pass;
    HelperCopy copy;
    explicit PreparationScope(Selection& selection):s(selection),row(std::exchange(s.preparingHelperRow,0)),
        pass(s.preparePass),copy(s.pendingCopy){}
    ~PreparationScope(){s.preparingHelperRow=row;s.preparePass=pass;s.pendingCopy=copy;}
};
inline void ObserveHelper(Id list,Id row,std::optional<Id> resolved){
    if(!search_capture::rescue)return;
    melee_trace::ErrorState preserve;
    const auto* key=search_capture::finds.Current();
    if(!key||!key->params||list!=key->params+0x40)return;
    const auto attacker=parts::Roles(list).attacker;
    if(resolved&&row!=attacker)return;
    mem::Handle h{};
    search_capture::HelperSample sample{};sample.row=attacker;
    sample.handleRead=attacker&&mem::Read(attacker+parts::snapshot::HandleOffset,h);
    sample.slot=h.slot;sample.generation=h.generation;
    sample.process=resolved?*resolved:mem::Resolve(h);
    search_capture::Note(*key,[&](auto& search){
        auto& dest=resolved?search.secondUse:search.beforePrepare;if(!dest)dest=sample;
    });
}
inline void ObserveSecond(Id row,Id process){
    if(!search_capture::rescue)return;
    melee_trace::ErrorState preserve;
    if(const auto* key=search_capture::finds.Current())ObserveHelper(key->params+0x40,row,process);
}
inline void Preparation(void* raw,std::uint32_t mode,r24_melee_owner::PrepareFn stock){
    ObserveHelper(reinterpret_cast<Id>(raw),0,{});
    auto* s=ThisSelection();
    if(!s||!s->searchList){stock(raw,mode);return;}
    PreparationScope frame(*s);
    const auto list=reinterpret_cast<Id>(raw);
    if(s->searchList!=list){stock(raw,mode);return;}
    auto& w=s->witness;
    SearchRole input;
    {
        melee_trace::ErrorState preserve;
        ++ownerStockPreparations;
        if(w.preparations++)++ownerRepeatedPreparations;
        s->preparePass=w.preparations;
        s->preparingHelperRow=parts::Roles(list).attacker;
        input=Role(*s,s->preparingHelperRow,0);
        if(search_capture::rescue&&!w.beforePreparation)w.beforePreparation=Roles(*s,parts::Roles(list));
        w.registeredHelperType=RegisteredType(*s);
        w.getterMonitorMask=getterMask;
    }
    stock(raw,mode);
    melee_trace::ErrorState preserve;
    const auto rows=parts::Roles(list);
    const auto& ready=w.prepared.emplace(Roles(*s,rows));
    if(rows.attacker==s->preparingHelperRow&&input.matches&&ready[0].emptyHandle){
        if(!w.countedPreparationLoss){++ownerPreparedHelperEmpties;w.countedPreparationLoss=true;}
        Changed(w,"during stock preparation",s->preparePass);
    }
}
inline void BeforeCopy(Id row,Id source){
    auto* s=ThisSelection();
    if(!s||!s->searchList||!row||row!=s->preparingHelperRow)return;
    auto& copy=s->pendingCopy;
    copy={};
    copy.before=Role(*s,row,0);
    mem::Handle handle{};
    copy.handleRead=source&&mem::Read(source+parts::snapshot::HandleOffset,handle);
    copy.emptyHandle=copy.handleRead&&!handle.slot&&!handle.generation;
    copy.slot=handle.slot;
    copy.generation=handle.generation;
    const auto helper=mem::Resolve(s->handles[0]),victim=mem::Resolve(s->handles[1]);
    copy.selfVerified=source&&helper&&victim&&parts::snapshot::SelfSource(victim,helper,source);
}
inline void AfterCopy(Id row){
    auto* s=ThisSelection();
    if(!s||!s->searchList||!row||row!=s->preparingHelperRow)return;
    auto& copy=s->pendingCopy;
    copy.after=Role(*s,row,0);
    auto& w=s->witness;
    if(!w.changeStep)w.helperCopy=copy;
    if(copy.before.matches&&copy.after.emptyHandle)Changed(w,"stock snapshot copy",s->preparePass);
}

// Observe the actual typed getter only while stock prepares this rescue.
template<unsigned Kind> Id __fastcall ParticipantGetter(Id participant){
    const Id result=stockGetters[Kind](participant);
    auto* s=ThisSelection();
    if(!s||!s->searchList||!s->preparingHelperRow||!participant)return result;
    melee_trace::ErrorState preserve;
    Id table{},captured{};
    if(!mem::Read(participant,table)||table!=mem::game+typeTables[Kind]||
       !mem::Read(participant+0x40,captured)||!captured||captured!=s->actors[0])return result;
    auto& w=s->witness;
    ++w.getterCalls;++ownerHelperGetterCalls;
    if(!w.getterReturnedNull)w.helperGetter=typeNames[Kind];
    if(!result){++ownerNullHelperGetterResults;w.getterReturnedNull=true;}
    else if(result==mem::Resolve(s->handles[0]))w.getterReturnedHelper=true;
    return result;
}

inline Id NoMatch(Selection& s,const char* reason){
    s.checkedHelper={};
    if(!s.witness.preparationRefusal){
        if(search_capture::rescue&&s.searchList)search_capture::Early(s.searchList-0x40,reason);
        ++ownerHelperUseRefusals;
        ++helperStockEarlyOuts;
        s.witness.preparationRefusal=reason;
        s.witness.helperUsePath="stock no-match";
    }
    return 0;
}
inline Id VerifiedHelper(const Selection& s){
    const Id body=mem::Resolve(s.handles[0]);
    if(!body)return 0;
    const auto actor=guest_combat::Identify(body);
    return actor.id==s.actors[0]&&actor.handle.generation==s.handles[0].generation&&
           SameActor(actor.handle,s.handles[0])&&actor.Matches(body)?body:0;
}
inline const char* UseContext(const Selection& s,Id row,parts::Rows rows,const std::array<SearchRole,2>& roles){
    if(!row||rows.attacker!=row)return "rescue helper row missing or changed at use";
    if(!roles[0].handleRead)return "rescue helper row unreadable at use";
    if(s.witness.correctedHelperInput&&(!roles[0].matches||!roles[0].prepared))
        return "prepared search row differs from the physical helper";
    if(!roles[1].matches)return "rescue infected handle missing or changed at use";
    Id entry{};
    if(!mem::Read(s.searchList-0x40+0x4a40,entry)||entry!=s.attempt.grab.Stock(s.family).entry)
        return "rescue search entry changed at use";
    if(!s.current||!s.current(s.binding))return "rescue binding changed at use";
    return nullptr;
}
// The row is there, but its actor is empty or no longer exists.
inline bool AttackerGone(Id list){
    return list&&stockAttackerRow&&parts::NoStockActor(stockAttackerRow(list));
}
// Entry of every melee search. A search can begin with a finished row that never had
// an actor: the dodge code (PlayerMeleeController::TryEvade) copies a character's own
// melee record, and the partner copy's record is empty. All 28 stock callers accept
// "no move". A follow-up of a running action keeps its own handling (r390).
inline std::uint8_t GuardSearch(void* params,void* output,r24_melee_owner::FindFn next){
    const auto at=reinterpret_cast<Id>(params);
    const auto error=GetLastError();
    Id parent{},move{};
    const auto* rescue=ThisSelection();
    if(!at||!stockAttackerRow||(rescue&&rescue->searchList==at+0x40)||
       !mem::Read(at,parent)||!mem::Read(at+0x4a40,move)||(parent&&!move)){
        SetLastError(error);return next(params,output);
    }
    if(parts::Prepared(stockAttackerRow(at+0x40))&&AttackerGone(at+0x40)){
        ++emptySearchesDeclined;SetLastError(error);return 0;
    }
    SetLastError(error);
    const auto found=next(params,output);
    if(!found)return found;
    const auto after=GetLastError();
    const bool gone=AttackerGone(at+0x40);
    if(gone)++attackerlessMovesDropped;
    SetLastError(after);return gone?std::uint8_t{0}:found;
}
// Stock tests the first attacker-row lookup for absence. Resolve once at that
// nullable boundary. A zero return lets Find run its own missing-row path.
inline Id __fastcall CheckedHelperRow(Id list){
    const Id row=stockAttackerRow(list);
    auto* s=ThisSelection();
    if(!s||!list||list!=s->searchList){
        // A normal action tick can leave an occupied, prepared attacker row with
        // no actor. Stock checks row presence here, then uses the actor unchecked.
        melee_trace::ErrorState preserve;
        mem::Handle handle{};
        if(row && mem::Read(row+parts::snapshot::HandleOffset,handle) && !handle.slot && !handle.generation &&
           list>=0x40 && parts::Prepared(row)){
            const auto rows=parts::Roles(list);
            Id parent{},requested{};
            unsigned mode{};
            if(rows.attacker==row && parts::Prepared(rows.defender) &&
               mem::Read(list-0x40,parent) && parent && mem::Read(list+0x4a00,requested) && !requested &&
               mem::Read(list+0x4a18,mode) && mode==UINT32_MAX){
                ++emptyPairedContinuationAttackers;
                return 0;
            }
        }
        // Any other search, also one for a named move: stock reads the missing
        // actor right after this lookup. Its own no-attacker branch does not.
        if(parts::NoStockActor(row)){
            ++missingSearchAttackers;
            return 0;
        }
        return row;
    }
    auto& w=s->witness;
    Id expected{};
    SearchRole input{};
    {
        melee_trace::ErrorState preserve;
        ++ownerHelperUseChecks;
        s->checkedHelper={};
        if(w.preparationRefusal)return 0;
        const auto rows=parts::Roles(list);
        const auto& before=w.atUse.emplace(Roles(*s,rows));
        input=before[0];
        if(input.emptyHandle){
            ++ownerEmptyHelperAtUse;
            if(w.prepared&&(*w.prepared)[0].matches)Changed(w,"after stock preparation",w.preparations);
        }
        expected=VerifiedHelper(*s);
        if(!expected)return NoMatch(*s,"bound rescue helper no longer resolves at use");
        if(const char* reason=UseContext(*s,row,rows,before))return NoMatch(*s,reason);
    }
    // The stock resolver may clear the row or return a different actor. Do not
    // call it on an unrelated actor or pass its result directly to the consumer.
    const Id resolved=input.matches?stockResolve(row):0;
    melee_trace::ErrorState preserve;
    const auto rows=parts::Roles(list);
    const auto& after=w.atUse.emplace(Roles(*s,rows));
    if(after[0].emptyHandle&&!input.emptyHandle){
        ++ownerEmptyHelperAtUse;
        Changed(w,"stock helper resolver",w.preparations);
    }
    if(VerifiedHelper(*s)!=expected)return NoMatch(*s,"bound rescue helper changed during resolution");
    if(const char* reason=UseContext(*s,row,rows,after))return NoMatch(*s,reason);
    if(s->witness.correctedHelperInput&&resolved!=expected)return NoMatch(*s,"prepared physical helper resolved to another actor");
    const bool restored=!input.matches||!after[0].matches||resolved!=expected;
    if(restored)w.helperUseReason=input.emptyHandle||after[0].emptyHandle?"empty helper row":
        !input.matches||!after[0].matches?"changed helper row":!resolved?"empty stock resolver result":"different stock resolver result";
    s->checkedHelper={row,expected,restored};
    return row;
}
// Between the stock null check and its actor use, these two call sites consume
// the same result. Neither re-enters the resolver or changes the search row.
inline Id __fastcall RowForHelperUse(Id list){
    auto* s=ThisSelection();
    if(s&&list&&list==s->searchList&&s->checkedHelper.actor)return s->checkedHelper.row;
    return stockAttackerRow(list);
}
inline Id __fastcall HelperAtUse(Id row){
    auto* s=ThisSelection();
    if(!s||!s->searchList||!row||row!=s->checkedHelper.row||!s->checkedHelper.actor)return stockResolve(row);
    // Kept for the whole Find scope (ScopedList restores it): stock reads the row again below.
    const auto checked=s->checkedHelper;
    if(checked.restored){
        ++helperRestoredAtUse;
        s->witness.helperRestored=true;
        s->witness.helperUsePath="verified helper";
    }else{
        ++helperStockAtUse;
        s->witness.helperUsePath="stock helper";
    }
    return checked.actor;
}
// Second use (+0xe41c5c/+0xe41c64). Between the first resolve at +0xe41c32 and this one
// stock calls nothing: it reads helper+0x40, a global and one bit, then branches. The actor
// handed out at the first use therefore cannot retire on this thread before this use, and
// stock passes this result unchecked to the bound-world reader at +0xe41ce5, so returning
// null is the r339 crash (null+0x100). Re-verify only as evidence.
inline Id __fastcall HelperAtSecondUse(Id row){
    auto* s=ThisSelection();
    if(!s||!s->searchList||!row||row!=s->checkedHelper.row||!s->checkedHelper.actor){
        const auto result=stockResolve(row);
        ObserveSecond(row,result);
        if(search_capture::rescue&&s&&s->searchList){
            melee_trace::ErrorState preserve;
            const auto rows=parts::Roles(s->searchList);
            if(rows.attacker==row){s->witness.secondUse=Roles(*s,rows);s->witness.secondProcess=result;}
        }
        return result;
    }
    const auto checked=s->checkedHelper;
    {
        melee_trace::ErrorState preserve;
        if(search_capture::rescue){
            s->witness.secondUse=Roles(*s,parts::Roles(s->searchList));s->witness.secondProcess=checked.actor;
        }
        if(VerifiedHelper(*s)!=checked.actor)++helperSecondUseUnverified;
    }
    ObserveSecond(row,checked.actor);
    if(checked.restored)++helperSecondUseRestored;else ++helperSecondUseStock;
    return checked.actor;
}
// Later use (+0xe428da/+0xe428eb) on the same list, after further native calls. Stock
// null-checks this result, so a helper that no longer verifies gets stock's own result.
inline Id __fastcall HelperAtLaterUse(Id row){
    auto* s=ThisSelection();
    if(!s||!s->searchList||!row||row!=s->checkedHelper.row||!s->checkedHelper.actor)return stockResolve(row);
    const auto checked=s->checkedHelper;
    bool verified{};
    {
        melee_trace::ErrorState preserve;
        verified=VerifiedHelper(*s)==checked.actor;
    }
    if(!verified){++helperLaterUseUnverified;return stockResolve(row);}
    if(checked.restored)++helperLaterUseRestored;else ++helperLaterUseStock;
    return checked.actor;
}
struct ScopedList {
    Selection* s{};
    Id previous{};
    CheckedHelper priorHelper{};
    ScopedList(Selection* selection,Id list):s(selection){
        if(s){previous=std::exchange(s->searchList,list);priorHelper=std::exchange(s->checkedHelper,CheckedHelper{});}
    }
    ~ScopedList(){if(s){s->searchList=previous;s->checkedHelper=priorHelper;}}
};
// In the guest victim's script context, the explicit "player" helper can
// resolve to that victim. Correct the input of this private search before
// stock builds its full participant snapshot and hands it to the worker.
inline bool BindPhysicalHelperInput(Selection& s,parts::Rows rows){
    if(!s.physicalHelperInput||Role(s,rows.attacker,0).matches)return true;
    const auto helper=mem::Resolve(s.handles[0]),victim=mem::Resolve(s.handles[1]);
    if(!helper||!victim||helper==victim||helper!=mem::Player(0)||victim!=mem::Player(1)||
       !s.args||s.args[0]!=Symbol("player")||s.actors[0]!=s.args[0]||
       !rows.attacker||!Role(s,rows.defender,2).matches||!s.current||!s.current(s.binding))return false;
    std::uint8_t ready{};
    if(!mem::Read(rows.attacker+0x1266,ready)||ready||!Role(s,rows.attacker,1).matches)return false;
    const auto& handle=s.handles[0];
    std::memcpy(reinterpret_cast<void*>(rows.attacker+parts::snapshot::HandleOffset),&handle,offsetof(mem::Handle,reserved));
    s.witness.correctedHelperInput=Role(s,rows.attacker,0).matches;
    return s.witness.correctedHelperInput;
}
inline std::uint8_t Find(Selection& s,void* params,void* output,r24_melee_owner::FindFn find){
    const auto list=reinterpret_cast<Id>(params)+0x40;
    ScopedList active(&s,list);
    {
        melee_trace::ErrorState preserve;
        const auto rows=parts::Roles(list);
        s.witness.before=Roles(s,rows);
        // Rows may acquire or replace their handles in stock preparation.
        if(!rows.attacker){
            const auto at=reinterpret_cast<Id>(params);
            const auto ticket=search_capture::rescue&&search_capture::identify?
                search_capture::Begin(at,search_capture::identify(at),freeze::context):search_capture::Key{};
            const auto missing=NoMatch(s,"rescue search requires one helper and one infected row");
            search_capture::End(ticket,true,false,0);
            return static_cast<std::uint8_t>(missing);
        }
        if(!BindPhysicalHelperInput(s,rows)){
            NoMatch(s,"physical helper input could not be verified");return 0;
        }
    }
    const auto result=find(params,output);
    return s.witness.preparationRefusal?0:result;
}
// Registration runs on the startup worker before MinHook enables the set.
struct Registration {
    const char* failure{};
    const char* site{};
};
inline Registration registration;
template<class Match,class Create,class Remove>
Registration RegisterUses(Match match,Create create,Remove remove){
    const auto& pins=retail::rescue_search::UsePins;
    for(const auto& pin:pins)
        if(!match(pin))return {"byte pin mismatch",pin.name};
    for(std::size_t i=0;i<pins.size();++i){
        if(create(i))continue;
        const auto* failed=pins[i].name;
        while(i>0)remove(pins[--i]);
        return {"call registration failed",failed};
    }
    return {};
}
inline bool Prepare(Id base){
    namespace pin=retail::rescue_search;
    constexpr std::array<Resolve,7> callbacks{&CheckedHelperRow,&RowForHelperUse,&HelperAtUse,
        &RowForHelperUse,&HelperAtSecondUse,&RowForHelperUse,&HelperAtLaterUse};
    constexpr std::array callees{pin::AttackerRow,pin::AttackerRow,pin::ResolveRow,
        pin::AttackerRow,pin::ResolveRow,pin::AttackerRow,pin::ResolveRow};
    static_assert(pin::UsePins.size()==callbacks.size()&&callbacks.size()==callees.size());
    const auto address=[base](Id rva){return reinterpret_cast<void*>(base+rva);};
    registration=RegisterUses(
        [base](const auto& p){return pin_match::Matches(base,p);},
        [&](std::size_t i){
            return MH_CreateCallHook(address(pin::UsePins[i].rva),address(callees[i]),
                                     reinterpret_cast<void*>(callbacks[i]))==MH_OK;
        },
        [&](const auto& p){MH_RemoveHook(address(p.rva));});
    if(registration.failure)return false;
    stockResolve=reinterpret_cast<Resolve>(address(pin::ResolveRow));
    stockAttackerRow=reinterpret_cast<Resolve>(address(pin::AttackerRow));
    r24_melee_owner::observePreparation=&Preparation;
    parts::snapshot::observeCopyInput=&BeforeCopy;
    if(paired::Verify(base)){
        const std::array<Resolve,3> observers{&ParticipantGetter<0>,&ParticipantGetter<1>,&ParticipantGetter<2>};
        for(unsigned i=0;i<observers.size();++i){
            if(MH_CreateHook(reinterpret_cast<void*>(base+paired::Pins[10+i].rva),reinterpret_cast<void*>(observers[i]),
                             reinterpret_cast<void**>(&stockGetters[i]))==MH_OK)getterMask|=1u<<i;
        }
    }
    return true;
}
}
