#pragma once
#include "grapple_rescue_trace.hpp"
#include "lib/join-run/native_memory.hpp"

namespace standalone::grapple_rescue {
namespace mem=native_join::native;
struct Selection {
    Attempt attempt{};Id scope{};
    std::array<Id,3> actors{};
    std::array<mem::Handle,3> handles{};
    const Id* args{};
    void* fiber{};
    void* selected{};
    Id passedPredicate{},accepted{};
    bool entered{},committing{};
    const void* binding{};
    bool (*current)(const void*){};
    void (*armSync)(const void*,const Attempt&){};
    Family family{Family::Knife};
    bool searched{},predicateSeen{},insidePredicate{};
    Id failedLine{},unverifiedLine{};
};
inline thread_local Selection* selecting{};
inline Selection* ThisSelection(){return selecting&&selecting->fiber==GetCurrentFiber()?selecting:nullptr;}
inline bool SameActor(mem::Handle a,mem::Handle b){
    if(!a.slot||!b.slot||!a.generation||a.generation!=b.generation)return false;
    const auto actor=mem::Resolve(a);return actor&&(a.slot==b.slot||actor==mem::Resolve(b));
}
using Evaluate=Id*(__fastcall*)(Id*,Id,unsigned,const Id*);
inline Evaluate evaluate{};
// All six retail entry lambdas use these source lines in buddy-standing-macros.dcx.
inline const char* FitCondition(Id line){
    switch(line){
    case 1322:return "attack data";
    case 1323:return "defender symbol";
    case 1324:return "physical victim alive";
    case 1326:return "approach angle";
    case 1334:return "defender facing";
    case 1342:return "helper character";
    case 1343:return "defender character";
    case 1345:return "helper weapon";
    case 1346:return "defender weapon";
    case 1348:return "infected alive";
    case 1350:return "stock range";
    case 1351:return "victim struggle";
    case 1353:return "struggle reference";
    case 1379:return "line of motion";
    case 1381:return "navigation clearance";
    case 1383:return "save already active";
    default:return nullptr;
    }
}
using DebugFailure=Id*(__fastcall*)(Id*,Id,const Id*,void*);
inline DebugFailure stockDebugFailure{};
inline Id* __fastcall FitFailure(Id* out,Id count,const Id* args,void* vm){
    if(auto* s=ThisSelection();s&&s->insidePredicate&&!s->failedLine&&count==3&&args){
        melee_trace::ErrorState preserve;Id line{};
        static constexpr char source[]="t2r/src/game/scriptx/melee/buddy-standing/imports/buddy-standing-macros.dcx";
        Id file{};std::array<char,sizeof source> text{};
        if(mem::Read(reinterpret_cast<Id>(args+2),line)&&FitCondition(line)){
            if(mem::Read(reinterpret_cast<Id>(args+1),file)&&file&&mem::Read(file,text)&&
               std::memcmp(text.data(),source,sizeof source)==0)s->failedLine=line;
            else s->unverifiedLine=line;
        }
    }
    return stockDebugFailure(out,count,args,vm);
}
inline Id* __fastcall EvaluateFit(Id* out,Id fn,unsigned count,const Id* args){
    auto* s=ThisSelection();bool bound=false,previous=false;
    if(s){
        melee_trace::ErrorState preserve;
        Id helper{},enemy{};
        bound=s->entered&&count==16&&args&&mem::Read(reinterpret_cast<Id>(args+1),helper)&&
            mem::Read(reinterpret_cast<Id>(args+2),enemy)&&helper==s->actors[0]&&enemy==s->actors[2];
        previous=std::exchange(s->insidePredicate,bound);
        if(bound){s->predicateSeen=true;s->failedLine=s->unverifiedLine=0;}
    }
    const auto result=evaluate(out,fn,count,args);
    if(s)s->insidePredicate=previous;
    if(bound&&result==out){
        melee_trace::ErrorState preserve;
        Id answer{};
        if(mem::Read(reinterpret_cast<Id>(out),answer)){
            s->passedPredicate=static_cast<std::uint32_t>(answer)?fn:0;
            journal.Note(s->passedPredicate?"stock fit passed":"stock fit declined",s->scope,s->attempt,
                         s->failedLine?s->failedLine:s->unverifiedLine,{}, {},nullptr,s->failedLine?FitCondition(s->failedLine):
                         s->unverifiedLine?"stock line with unverified source":nullptr);
        }
    }
    return result;
}
inline bool Selected(Selection& s,void* out){
    Id def{},name{},module{},list{},array{},predicate{},track{},clip{};unsigned count{};
    std::array<mem::Handle,4> slots{};
    if(!out||!s.passedPredicate||!mem::Read(reinterpret_cast<Id>(out),def)||!mem::Read(def,name)||
       name!=s.attempt.grab.Stock(s.family).entry||!mem::Read(def+8,module)||module!=Symbol("buddy-melee-struggle-saves")||
       !mem::Read(def+0x80,list)||!mem::Read(list,count)||count!=1||!mem::Read(list+8,array)||
       !mem::Read(array,predicate)||predicate!=s.passedPredicate||!mem::Read(def+0x68,track)||
       !mem::Read(track+0x20,clip)||clip!=s.attempt.grab.Stock(s.family).intro||
       !mem::Read(reinterpret_cast<Id>(out)+8,slots)||!SameActor(slots[0],s.handles[0])||!SameActor(slots[1],s.handles[2])||
       slots[2].slot||slots[2].generation||slots[3].slot||slots[3].generation||!s.current||!s.current(s.binding))return false;
    return true;
}
inline void (*observePhysicalCommit)(void*,Id){};
inline bool (*ownerSync)(void*,Id){};
}
