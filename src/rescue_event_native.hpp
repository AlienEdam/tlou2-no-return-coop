#pragma once
#include "rescue_condition.hpp"
#include "retail_pins.hpp"

namespace standalone::rescue_event_native {
namespace rc=rescue_condition;
namespace mem=native_join::native;
using rescue_event::W;
using rescue_event::Value;
using rescue_event::Sample;
inline rc::Frame* Active(bool inScan=false){
    if(!rc::NrRescueFrameCount.load(std::memory_order_acquire))return nullptr;
    auto* f=rc::Current();
    return f&&f->eventCall&&f->inEventScan==inScan?f:nullptr;
}
template<class T> Value Field(W base,unsigned offset){
    T value{};return base&&mem::Read(base+offset,value)?Value{value}:Value{};
}
using Resolve=W(__fastcall*)(W,unsigned,unsigned);
using Unary=W(__fastcall*)(W);
using ScanFn=W(__fastcall*)(W,unsigned,W,W,unsigned);
using WindowFn=bool(__fastcall*)(W,float,float,float);
using EligibleFn=bool(__fastcall*)(W,int,W,float);
inline Resolve resolve{};
inline Unary character{},track{},definition{};
inline ScanFn scan{};
inline WindowFn window{};
inline EligibleFn eligible{};
struct PreserveError {
    DWORD saved=GetLastError();
    ~PreserveError(){SetLastError(saved);}
};
inline W __fastcall ResolveActor(W args,unsigned type,unsigned flags){
    const W result=resolve(args,type,flags);PreserveError preserve;
    if(auto* f=Active())f->obs.struggle.lookup=result;
    return result;
}
inline W __fastcall AsCharacter(W process){
    const W result=character(process);PreserveError preserve;
    if(auto* f=Active();f&&f->obs.struggle.lookup==process){
        auto& e=f->obs.struggle;e.character=result;e.physical=mem::Player(0);
        e.actorId=Field<W>(result,0xc0);e.actorGeneration=Field<unsigned>(result,0x94);
        const auto local=e.physical.value_or(0);
        const auto partner=mem::Player(1);
        if(e.partnerVictim)e.partner=partner;
        const auto victim=e.partnerVictim?partner:local;
        const auto helper=e.partnerVictim?local:partner;
        if(f->obs.rootMatched&&!f->obs.bindRefusal&&e.ResolvedHelper(f->obs.actors[0].boundActor,
                result,helper,victim,Field<W>(victim,0xc0),Field<unsigned>(victim,0x94))&&
           local==mem::Player(0)&&partner==mem::Player(1)){
            // The stock event scanner still decides whether the grabbed player's event is active.
            e.usedPhysicalVictim=!e.partnerVictim;e.usedPartnerVictim=e.partnerVictim;
            e.character=victim;e.actorId=e.victim;e.actorGeneration=e.generation;
            return victim;
        }
        // A signed reverse query may already resolve to the right partner.
        // A stale or unrelated body must never supply its own active event.
        if(e.partnerVictim&&e.StockQuery()&&f->obs.rootMatched&&!f->obs.bindRefusal&&
           (result!=victim||!victim||e.actorId!=e.victim||e.actorGeneration!=e.generation||
            victim!=mem::Player(1)))return 0;
    }
    return result;
}
inline W __fastcall Scan(W action,unsigned kind,W filter,W group,unsigned index){
    const auto before=GetLastError();
    if(auto* outer=Active(true)){
        outer->eventCall=false;W nested{};
        __try {SetLastError(before);nested=scan(action,kind,filter,group,index);}
        __finally {outer->eventCall=true;}
        return nested;
    }
    auto* f=Active();
    if(!f||f->obs.struggle.event!=kind||f->obs.struggle.filter!=filter){
        SetLastError(before);return scan(action,kind,filter,group,index);
    }
    auto& e=f->obs.struggle;e.action=action;e.actionGeneration=Field<unsigned>(action,0x94);
    f->inEventScan=true;
    W result{};SetLastError(before);
    __try {result=scan(action,kind,filter,group,index);}
    __finally {
        const auto after=GetLastError();f->inEventScan=false;
        if(!AbnormalTermination()){e.scanResult=result;e.finalGeneration=Field<unsigned>(action,0x94);}
        SetLastError(after);
    }
    return result;
}
template<bool First> W __fastcall Track(W action){
    const W result=track(action);PreserveError preserve;
    if(auto* f=Active(true)){
        auto& e=f->obs.struggle;(First?e.firstTrack:e.secondTrack)=result;
    }
    return result;
}
inline W __fastcall Definition(W ref){
    const W result=definition(ref);PreserveError preserve;
    if(auto* f=Active(true)){
        auto& e=f->obs.struggle;e.definition=result;e.move=Field<W>(result,0);
        const auto list=Field<W>(result,0xb0);
        if(list&&!*list){e.rows=0;e.kindRows=0;}
        if(list&&*list){
            e.rows=Field<unsigned>(*list,0);auto data=Field<W>(*list,8);
            if(e.rows&&*e.rows<=256&&data&&(*data||!*e.rows)){
                unsigned matches{};bool readable=true;
                for(unsigned i=0;i<*e.rows;++i){
                    const auto kind=Field<std::uint8_t>(*data+i*0x38ull,0x10);
                    if(!kind){readable=false;break;}
                    matches+=kind==e.event;
                }
                if(readable)e.kindRows=matches;
                f->eventRows=*data;
            }
        }
    }
    return result;
}
inline bool MatchingRow(const rc::Frame& f,W row){
    return f.eventRows&&row>=f.eventRows&&(row-f.eventRows)%0x38==0&&
        f.obs.struggle.rows&&(row-f.eventRows)/0x38<*f.obs.struggle.rows&&
        Field<std::uint8_t>(row,0x10)==f.obs.struggle.event;
}
// The pinned call supplies the row's time descriptor and three stock animation
// clock floats. The adapter adds the row pointer that the stock loop holds.
extern "C" bool NrRescueEventWindow(W,float,float,float);
inline bool Window(W descriptor,float a,float b,float c,W row){
    // The stock timing helper returns true to exclude this row.
    const bool excluded=window(descriptor,a,b,c);PreserveError preserve;
    if(auto* f=Active(true);f&&MatchingRow(*f,row)){
        auto& e=f->obs.struggle;
        if(!e.timed){
            e.firstRow=(row-f->eventRows)/0x38;e.firstWindow=!excluded;
            e.firstTimingFlags=Field<std::uint8_t>(descriptor,4);
            e.clockBits={std::bit_cast<unsigned>(a),std::bit_cast<unsigned>(b),std::bit_cast<unsigned>(c)};
        }
        ++e.timed;e.inWindow+=!excluded;
    }
    return excluded;
}
inline bool __fastcall Eligible(W action,int index,W row,float clock){
    const bool result=eligible(action,index,row,clock);PreserveError preserve;
    if(auto* f=Active(true);f&&f->obs.struggle.action==action&&MatchingRow(*f,row)){
        ++f->obs.struggle.eligibleCalls;f->obs.struggle.eligibleYes+=result;
    }
    return result;
}
using EventGetter=W*(__fastcall*)(W*,W,const W*,void*);
inline EventGetter eventGetter{};
inline W* __fastcall OwnerEvent(W* out,W count,const W* args,void* vm){
    auto* result=eventGetter(out,count,args,vm);
    PreserveError preserve;
    auto* f=Active();
    if(f&&f->reference.seed.sample&&out&&result==out&&count==3)f->reference.nativeEvent=*out;
    if(!f||!f->ownerOffer.sequence||!f->obs.rootMatched||f->obs.bindRefusal||!out||result!=out||
       *out||count!=3||!args)return result;
    auto& e=f->obs.struggle;
    std::array<W,3> query{};
    if(mem::Read(reinterpret_cast<W>(args),query)&&e.actor==query[0]&&e.event==query[1]&&!query[2]&&
       e.MissingPartnerAction(f->ownerOffer.kind)&&e.VictimArgument(f->obs.actors[0].boundActor)&&
       e.partner==mem::Player(1)&&e.physical==mem::Player(0)&&
       Field<W>(*e.partner,0xc0)==e.victim&&Field<unsigned>(*e.partner,0x94)==e.generation&&
       f->ownerOffer.Active(f->ownerOffer.kind)){
        *out=1;e.usedOwnerEvent=true;
    }
    return result;
}
// Only observe the original call sites while this fiber is inside the
// matching, fingerprinted rescue call. No extra actor, action or AP query.
inline rescue_reference::Row* Reference(unsigned pc){
    if(!rc::NrRescueFrameCount.load(std::memory_order_acquire))return nullptr;
    auto* f=rc::Current();
    return f&&f->reference.seed.sample&&f->obs.rootMatched&&f->callIndex<std::size(rc::Calls)&&
        rc::Calls[f->callIndex].pc==pc?&f->reference:nullptr;
}
inline rescue_reference::Lookup* Attack(){
    if(auto* r=Reference(401))return &r->first;
    if(auto* r=Reference(406))return &r->second;
    return nullptr;
}
using Context=W(__fastcall*)();
inline Resolve attackActor{};
inline Unary attackDefinition{};
inline Context contextPlayer{};
inline W __fastcall AttackActor(W cursor,unsigned type,unsigned flags){
    const W result=attackActor(cursor,type,flags);PreserveError preserve;
    if(auto* l=Attack()){
        l->resolved=result;l->id=Field<W>(result,0xc0);l->generation=Field<unsigned>(result,0x94);
    }
    return result;
}
inline W __fastcall AttackDefinition(W instance){
    const W result=attackDefinition(instance);PreserveError preserve;
    if(auto* l=Attack()){l->instance=instance;l->definition=result;}
    return result;
}
inline W __fastcall ContextPlayer(){
    const W result=contextPlayer();PreserveError preserve;
    if(auto* r=Reference(416)){
        r->player=result;r->playerId=Field<W>(result,0xc0);r->playerGeneration=Field<unsigned>(result,0x94);
    }
    return result;
}
inline bool Prepare(W base){
    namespace pins=retail::rescue_capture;
    for(const auto& p:pins::EventPrograms)if(!pin_match::Matches(base,p))return false;
    for(const auto& p:pins::EventCalls)if(!pin_match::Matches(base,p))return false;
    const auto bind=[&](unsigned i,auto& original,auto hook){
        original=reinterpret_cast<std::remove_reference_t<decltype(original)>>(base+pins::EventTargets[i]);
        return MH_CreateCallHook(reinterpret_cast<void*>(base+pins::EventCalls[i].rva),
                                 reinterpret_cast<void*>(original),reinterpret_cast<void*>(hook))==MH_OK;
    };
    return MH_CreateHook(reinterpret_cast<void*>(base+pins::EventPrograms[1].rva),
                         reinterpret_cast<void*>(&OwnerEvent),reinterpret_cast<void**>(&eventGetter))==MH_OK&&
           bind(0,resolve,&ResolveActor)&&bind(1,character,&AsCharacter)&&bind(2,scan,&Scan)&&
           bind(3,track,&Track<true>)&&bind(4,track,&Track<false>)&&bind(5,definition,&Definition)&&
           bind(6,window,&NrRescueEventWindow)&&bind(7,eligible,&Eligible)&&
           bind(8,attackActor,&AttackActor)&&bind(9,attackDefinition,&AttackDefinition)&&bind(10,contextPlayer,&ContextPlayer);
}
}
