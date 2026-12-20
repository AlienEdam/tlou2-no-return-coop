#pragma once
#include "grapple_rescue_trace.hpp"
#include "search_capture.hpp"
#include "fit_capture.hpp"
#include "rescue_fit_history.hpp"
#include "lib/join-run/native_memory.hpp"

namespace standalone::grapple_rescue {
namespace mem=native_join::native;
struct CheckedHelper {Id row{},actor{};bool restored{};};
struct Selection {
    Attempt attempt{};Id scope{};
    std::array<Id,3> actors{};
    std::array<mem::Handle,3> handles{};
    const Id* args{};
    void* fiber{};
    void* selected{};
    Id passedPredicate{},accepted{};
    Id returnedDefinition{},returnedPredicate{};
    bool entered{},committing{},physicalHelperInput{};
    const void* binding{};
    bool (*current)(const void*){};
    void (*armSync)(const void*,const Attempt&){};
    void (*selectedEntry)(const void*,const Attempt&){};
    Family family{Family::Knife};
    const char* commitStep{"script did not present the selected entry"};
    bool searched{},predicateSeen{},insidePredicate{};
    Id failedLine{},unverifiedLine{};
    SearchWitness witness{};
    void (*capturePredicatePoses)(const Selection&){};
    Id searchList{},preparingHelperRow{};
    unsigned preparePass{};
    HelperCopy pendingCopy{};
    CheckedHelper checkedHelper{};
    rescue_event::OwnerOffer ownerOffer{};
    rescue_reference::Seed reference{};
    search_capture::Key* ticket{};
};
// The stock finder may resume its caller fiber on another worker.
inline r21_enemy_evaluation::FiberValues<Selection*> selecting;
inline Selection* ThisSelection(){
    if(!selecting.Any())return nullptr;
    melee_trace::ErrorState preserve;
    const auto slot=selecting.Current();
    return slot?*slot:nullptr;
}
template<class F> void WithSelection(Selection& selection,F&& run){
    auto* slot=&selection;
    struct Call {Selection* active;std::remove_reference_t<F>* run;};
    Call call{slot,&run};
    selecting.Within(&slot,[](void* data){
        auto& action=*static_cast<Call*>(data);
        if(ThisSelection()==action.active)(*action.run)();
    },&call);
}
inline bool SameActor(mem::Handle a,mem::Handle b){
    if(!a.slot||!b.slot||!a.generation||a.generation!=b.generation)return false;
    const auto actor=mem::Resolve(a);return actor&&(a.slot==b.slot||actor==mem::Resolve(b));
}
using Evaluate=Id*(__fastcall*)(Id*,Id,unsigned,const Id*);
inline Evaluate evaluate{};
using CandidateEnabled=bool(__fastcall*)(const void*);
inline CandidateEnabled stockCandidateEnabled{};
inline bool __fastcall CandidateInSearch(const void* definition){
    if(auto* s=ThisSelection();s&&s->entered&&s->searchList&&s->witness.preparationRefusal)return false;
    const bool enabled=stockCandidateEnabled(definition);
    if(auto* s=ThisSelection();s&&s->entered){
        melee_trace::ErrorState preserve;
        ++s->witness.candidates;
        Id name{};
        if(definition&&mem::Read(reinterpret_cast<Id>(definition),name)&&name==s->attempt.grab.Stock(s->family).entry){
            ++s->witness.named;
            if(enabled)++s->witness.enabled;
        }
    }
    return enabled;
}
inline const char* MissingPredicate(const Selection& s){
    const auto& w=s.witness;
    if(!w.atUse&&(!w.before[0].matches||!w.before[1].matches))return "named search input role missing or changed";
    if((!w.after[0].matches&&!w.helperRestored)||!w.after[1].matches)return "stock preparation lost a named search role";
    if(!w.candidates)return "no candidate reached the stock definition gate";
    if(!w.named)return "requested entry absent from evaluated candidates";
    if(!w.enabled)return "stock definition registry refused the requested entry";
    if(!w.vmCalls)return "named candidate did not reach its script predicate";
    return "named predicate received a different actor pair";
}
// All six retail entry lambdas use these source lines in buddy-standing-macros.dcx.
inline const char* FitCondition(Id line){
    const auto at=std::find(rescue_condition::Lines.begin(),rescue_condition::Lines.end(),line);
    return at!=rescue_condition::Lines.end()?rescue_condition::Names[at-rescue_condition::Lines.begin()]:nullptr;
}
using DebugFailure=Id*(__fastcall*)(Id*,Id,const Id*,void*);
inline DebugFailure stockDebugFailure{};
inline Id* __fastcall FitFailure(Id* out,Id count,const Id* args,void* vm){
    if(search_capture::rescue){melee_trace::ErrorState preserve;rescue_condition::Failure(count,args);}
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
inline fit_capture::Pending BeforeFit(const search_capture::Rating& rating,Id fn,unsigned count,const Id* args){
    if(!search_capture::fitVm)return {};
    const auto job=rating.worker?fit_capture::WorkerJob():std::array<Id,2>{};
    fit_capture::Fields f{0,0,0,0,reinterpret_cast<Id>(GetCurrentFiber()),rating.key.serial,rating.key.params,
        rating.wire,rating.episode,rating.phase,job[0],job[1],rating.move,fn,r15_context::Current().context};
    if(count==16&&args&&rating.common){
        for(unsigned i=0;i<2;++i){
            Id argument{},body{},id{},slot{};unsigned gen{};
            if(mem::Read(reinterpret_cast<Id>(args+i+1),argument)&&mem::Read(rating.common+0x1f8+8*i,body)&&body&&
               mem::Read(body+0xc0,id)&&id==argument&&mem::Read(body+0x80,slot)&&mem::Read(body+0x94,gen)&&
               mem::Resolve({slot,gen,0})==body){f[15+2*i]=id;f[16+2*i]=gen;}
        }
    }
    return fit_capture::Enter(f);
}
inline bool BindCondition(const search_capture::Rating& r,Id fn,unsigned count,const Id* args,rescue_condition::Frame& f){
    auto& obs=f.obs;obs.worker=r.worker;
    const auto refuse=[&](const char* why){obs.bindRefusal=why;return false;};
    if(!search_capture::rescue)return refuse("trace disabled");
    if(!r.key)return refuse("no search ticket");
    if(!r.move)return refuse("no rating move");
    if(!fn)return refuse("no predicate function");
    if(count!=16)return refuse("predicate argument count differs");
    std::array<Id,3> ids{};
    if(!args||!mem::Read(reinterpret_cast<Id>(args),ids))return refuse("predicate arguments unavailable");
    for(unsigned i=0;i<2;++i)obs.actors[i].actor=ids[i+1];
    Id move{},list{},items{},predicate{};unsigned predicates{};
    if(!ids[0]||!mem::Read(ids[0],move))return refuse("move definition unavailable");
    if(move!=r.move)return refuse("definition move differs from rating");
    if(!mem::Read(ids[0]+0x80,list)||!list||!mem::Read(list,predicates))return refuse("predicate list unavailable");
    if(predicates!=1)return refuse("predicate list count differs");
    if(!mem::Read(list+8,items)||!items||!mem::Read(items,predicate))return refuse("predicate entry unavailable");
    if(predicate!=fn)return refuse("predicate entry differs from function");
    if(!r.common)return refuse("rating common unavailable");
    std::array<unsigned,2> generations{};
    for(unsigned i=0;i<2;++i){
        obs.bindRole=i?"infected":"helper";Id body{},slot{};
        if(!mem::Read(r.common+0x1f8+8*i,body)||!body)return refuse("rating participant unavailable");
        if(!mem::Read(body+0xc0,obs.actors[i].boundActor))return refuse("participant identity unreadable");
        if(!mem::Read(body+0x80,slot)||!mem::Read(body+0x94,generations[i]))return refuse("participant handle unreadable");
        if(mem::Resolve({slot,generations[i],0})!=body)return refuse("participant handle did not resolve to rating body");
    }
    obs.bindRole=nullptr;obs.bindRefusal="ticket unavailable or ambiguous";
    search_capture::Note(r.key,[&](const auto& search){
        if(!search.press.press){refuse("missing physical press");return;}
        if(search.press.move&&search.press.move!=move){refuse("pressed move differs from rating");return;}
        for(unsigned i=0;i<2;++i){
            obs.bindRole=i?"infected":"helper";
            if(search.press.actors[2*i]!=obs.actors[i].boundActor){refuse("ticket actor differs");return;}
            if(search.press.generations[2*i]!=generations[i]){refuse("ticket generation differs");return;}
        }
        obs.bindRole=nullptr;obs.bindRefusal=nullptr;f.fn=fn;f.definition=ids[0];
        f.ownerOffer=search.press.ownerOffer;
        f.reference.seed=search.press.reference;
        obs.struggle.helperGeneration=search.press.generations[0];
        obs.struggle.partnerVictim=search.press.seat==1&&search.press.move==move&&
            search.press.actors[0]==Symbol("player")&&search.press.actors[1]==Symbol("player-2");
        obs.struggle.victim=search.press.actors[1];obs.struggle.generation=search.press.generations[1];
    });
    return f.fn!=0;
}
inline Id* ForwardFit(Id* out,Id fn,unsigned count,const Id* args){
    if(!search_capture::Enabled())return evaluate(out,fn,count,args);
    const auto before=GetLastError();const auto* at=search_capture::ratings.Current();
    if(!at&&!search_capture::fitVm&&!rescue_condition::Current()){SetLastError(before);return evaluate(out,fn,count,args);}
    auto rating=at?*at:search_capture::Rating{};
    if(!at){
        rating.worker=true;
        Id definition{};
        if(count==16&&args&&mem::Read(reinterpret_cast<Id>(args),definition)&&definition)mem::Read(definition,rating.move);
    }
    auto pending=BeforeFit(rating,fn,count,args);Id* result{};bool returned=false;
    rescue_condition::Frame frame{};auto* bound=BindCondition(rating,fn,count,args,frame)?&frame:nullptr;
    if(auto* candidate=rating.candidate;candidate&&!candidate->line){
        std::array<Id,3> actual{};Id move{};
        if(fn&&count==16&&args&&mem::Read(reinterpret_cast<Id>(args),actual)&&actual[0]&&
           mem::Read(actual[0],move)&&move==rating.move){
            frame.generic=true;frame.fn=fn;frame.definition=actual[0];
            frame.obs.actors[0].actor=actual[1];frame.obs.actors[1].actor=actual[2];
            frame.obs.helperArg=actual[1];frame.obs.argsRead=mem::Read(reinterpret_cast<Id>(args),frame.obs.predicateArgs);
            bound=&frame;
        }
    }
    auto previous=search_capture::rescue?rescue_condition::frames.Current():nullptr;
    if(bound)rescue_condition::NrRescueFrameCount.fetch_add(1,std::memory_order_release);
    if(bound||previous)rescue_condition::frames.Set(bound?&bound:nullptr);
    SetLastError(before);
    __try{result=evaluate(out,fn,count,args);returned=true;}
    __finally{
        const auto after=GetLastError();Id answer{};
        if(bound||previous)rescue_condition::frames.Set(previous);
        if(bound)rescue_condition::NrRescueFrameCount.fetch_sub(1,std::memory_order_release);
        const bool measured=returned&&out&&result==out&&mem::Read(reinterpret_cast<Id>(out),answer);
        fit_capture::End(pending,returned,measured?static_cast<unsigned>(answer)!=0:UINT64_MAX);
        if(search_capture::rescue)search_capture::Note(rating.key,[&](auto& search){
            if(!search.press.press)return;
            if(search.press.reference.sample&&rating.move==search.press.move){
                auto& row=frame.reference;
                row.seed=search.press.reference;row.ticket=rating.key.serial;row.worker=rating.worker;row.move=rating.move;
                rescue_condition::FinishReference(frame);
                if(search.references.size()<128)search.references.push_back(row);
                else ++search.lostRatings;
            }
            frame.obs.failedPredicate=(!search.press.move||search.press.move==rating.move)&&measured&&!static_cast<unsigned>(answer);
            if(auto* candidate=rating.candidate;candidate&&!candidate->line){
                frame.obs.ordinal=candidate->ordinal;frame.obs.move=rating.move;frame.obs.predicate=fn;
                frame.obs.worker=rating.worker;frame.obs.fiber=candidate->fiber;frame.obs.commonHelper=candidate->commonHelper;
                if(measured)frame.obs.scriptResult=answer;
                *candidate=frame.obs;
            }
            if(!rating.candidate&&search.press.move==rating.move){
                frame.obs.move=rating.move;frame.obs.predicate=fn;frame.obs.worker=rating.worker;
                if(measured)frame.obs.scriptResult=answer;
                search.Save(frame.obs);
            }else if(!rating.candidate&&frame.obs.failedPredicate)search.Save(frame.obs);
            if(auto* leaf=search.Entry(rating.move)){
                leaf->predicate=fn;if(measured)++(static_cast<unsigned>(answer)?leaf->vmYes:leaf->vmNo);
            }
        });
        SetLastError(after);
    }
    return result;
}
inline Id* __fastcall EvaluateFit(Id* out,Id fn,unsigned count,const Id* args){
    auto* s=ThisSelection();bool bound=false,previous=false;
    if(s){
        melee_trace::ErrorState preserve;
        Id definition{},name{},helper{},enemy{};
        const bool named=s->entered&&count==16&&args&&mem::Read(reinterpret_cast<Id>(args),definition)&&definition&&
            mem::Read(definition,name)&&name==s->attempt.grab.Stock(s->family).entry;
        if(named){
            ++s->witness.vmCalls;s->witness.predicate=fn;
            mem::Read(reinterpret_cast<Id>(args+1),helper);mem::Read(reinterpret_cast<Id>(args+2),enemy);
            s->witness.vmHelper=helper;s->witness.vmInfected=enemy;
        }
        bound=named&&helper==s->actors[0]&&enemy==s->actors[2];
        previous=std::exchange(s->insidePredicate,bound);
        if(bound){
            s->predicateSeen=true;s->failedLine=s->unverifiedLine=0;
            if(s->capturePredicatePoses)s->capturePredicatePoses(*s);
        }
    }
    const auto result=ForwardFit(out,fn,count,args);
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
    const auto refuse=[&](const char* reason){s.commitStep=reason;return false;};
    if(!out||!s.args||!mem::Read(reinterpret_cast<Id>(out),def)||!mem::Read(def,name)||
       name!=s.attempt.grab.Stock(s.family).entry)return refuse("entry definition differs or unreadable");
    if(!mem::Read(def+8,module)||module!=Symbol("buddy-melee-struggle-saves"))return refuse("entry module differs or unreadable");
    if(!mem::Read(def+0x80,list)||!mem::Read(list,count)||count!=1||!mem::Read(list+8,array)||
       !mem::Read(array,predicate)||!StockSelectedPredicate(s.witness.found,s.args[4]==1,predicate,s.predicateSeen,s.passedPredicate))
        return refuse("entry fit predicate unavailable or declined");
    if(s.selected&&(s.returnedDefinition!=def||s.returnedPredicate!=predicate))return refuse("returned definition or predicate changed");
    if(!mem::Read(def+0x68,track)||!mem::Read(track+0x20,clip)||clip!=s.attempt.grab.Stock(s.family).intro)
        return refuse("entry intro clip differs or unreadable");
    if(!mem::Read(reinterpret_cast<Id>(out)+8,slots))return refuse("entry slots unreadable");
    if(!SameActor(slots[0],s.handles[0]))return refuse("entry helper slot differs");
    if(!SameActor(slots[1],s.handles[2]))return refuse("entry infected slot differs");
    if(slots[2].slot||slots[2].generation||slots[3].slot||slots[3].generation)return refuse("entry has additional participants");
    if(!s.current||!s.current(s.binding))return refuse("entry commit no longer current");
    s.returnedDefinition=def;s.returnedPredicate=predicate;
    return true;
}
inline Id SprintAtMoveEntry(void* args){
    const auto press=sprintReservation.state.load();
    if(!press||(press&SprintReservation::canceled)||!args)return 0;
    melee_trace::ErrorState preserve;
    const auto* entry=ThisSelection();
    if(entry&&entry->selected==args&&entry->attempt.press==press&&entry->scope==sprintReservation.scope.load())return 0;
    mem::Handle helper{};
    const mem::Handle reserved{sprintReservation.slot.load(),sprintReservation.generation.load()};
    if(!mem::Read(reinterpret_cast<Id>(args)+8,helper)||!helper.slot||!helper.generation||
       helper.generation!=reserved.generation||(helper.slot!=reserved.slot&&!SameActor(helper,reserved)))return 0;
    return press;
}
inline void (*observePhysicalCommit)(void*,Id,Id){};
inline bool (*ownerSync)(void*,Id){};
}
