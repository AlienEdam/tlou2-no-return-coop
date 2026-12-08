#pragma once
#include "grapple_rescue_selection.hpp"
#include "player_melee_participants.hpp"
#include "retail_pins.hpp"
#include "tw_player_paired.hpp"

namespace standalone::grapple_rescue::search {
namespace parts=player_melee_participants;
namespace paired=tw_player_paired;
using Resolve=Id(__fastcall*)(Id);
inline Resolve stockResolve{};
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
inline void Preparation(void* raw,std::uint32_t mode,r24_melee_owner::PrepareFn stock){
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

struct RefusedAtUse {};
[[noreturn]] inline void Refuse(Selection& s,const char* reason){
    s.witness.preparationRefusal=reason;
    ++ownerHelperUseRefusals;
    throw RefusedAtUse{};
}
[[noreturn]] inline void EmptyAtUse(Selection& s){
    auto& w=s.witness;
    ++ownerEmptyHelperAtUse;
    if(w.prepared&&(*w.prepared)[0].matches)Changed(w,"after stock preparation",w.preparations);
    Refuse(s,"rescue helper handle empty at use");
}
inline void CheckUseRows(Selection& s,Id row,bool resolverReturned){
    const auto rows=parts::Roles(s.searchList);
    auto& w=s.witness;
    const auto& ready=w.atUse.emplace(Roles(s,rows));
    if(!row||row!=rows.attacker)Refuse(s,"rescue helper row missing or changed at use");
    if(ready[0].emptyHandle){
        if(resolverReturned)Changed(w,"stock helper resolver",w.preparations);
        EmptyAtUse(s);
    }
    if(!ready[0].matches)Refuse(s,"rescue helper handle unreadable or changed at use");
    if(!ready[1].matches)Refuse(s,"rescue infected handle missing or changed at use");
}
inline Id __fastcall HelperAtUse(Id row){
    auto* s=ThisSelection();
    if(!s||!s->searchList||(row&&row!=s->searchList&&row!=s->searchList+parts::snapshot::RowStride))
        return stockResolve(row);
    Id expected{};
    {
        melee_trace::ErrorState preserve;
        ++ownerHelperUseChecks;
        CheckUseRows(*s,row,false);
        Id move{};
        if(!mem::Read(s->searchList-0x40+0x4a40,move)||move!=s->attempt.grab.Stock(s->family).entry)
            Refuse(*s,"rescue search entry changed at use");
        if(!s->current||!s->current(s->binding))Refuse(*s,"rescue binding changed at use");
        expected=mem::Resolve(s->handles[0]);
    }
    const auto actor=stockResolve(row);
    melee_trace::ErrorState preserve;
    CheckUseRows(*s,row,true);
    if(!actor)Refuse(*s,"stock resolver returned no rescue helper at use");
    if(actor!=expected)Refuse(*s,"stock resolver returned a different rescue helper at use");
    return actor;
}
struct ScopedList {
    Selection* s{};
    Id previous{};
    ScopedList(Selection* selection,Id list):s(selection),previous(s?std::exchange(s->searchList,list):0){}
    ~ScopedList(){if(s)s->searchList=previous;}
};
inline std::uint8_t Find(Selection& s,void* params,void* output,r24_melee_owner::FindFn find){
    const auto list=reinterpret_cast<Id>(params)+0x40;
    ScopedList active(&s,list);
    {
        melee_trace::ErrorState preserve;
        const auto rows=parts::Roles(list);
        s.witness.before=Roles(s,rows);
        // Rows may acquire or replace their handles in stock preparation.
        if(!rows.attacker){s.witness.preparationRefusal="rescue search requires one helper and one infected row";return 0;}
    }
    try{return find(params,output);}
    catch(const RefusedAtUse&){return 0;}
}
inline bool Prepare(Id base){
    namespace pin=retail::rescue_search;
    stockResolve=reinterpret_cast<Resolve>(base+pin::ResolveRow);
    if(MH_CreateCallHook(reinterpret_cast<void*>(base+pin::HelperUseCall),reinterpret_cast<void*>(stockResolve),
                         reinterpret_cast<void*>(&HelperAtUse))!=MH_OK)return false;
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
