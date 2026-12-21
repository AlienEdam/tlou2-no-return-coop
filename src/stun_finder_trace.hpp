#pragma once
#include "awareness.hpp"
#include "stun_watch.hpp"
#include "clicker_reaction.hpp"
#include "retail_pins.hpp"
#include "off_guard.hpp"
#include "enemy_evaluation_fiber.hpp"
#include "human_state_native.hpp"
#include "tw_player_root_commit.hpp"
#include "tw_player_paired.hpp"
#include <vector>

namespace standalone::stun_finder {
using Id=std::uint64_t;
namespace mem=native_join::native;
using Actor=guest_combat::Actor;
struct Comparison {
    Actor actor{};
    float observed{},limit{};
    bool reached{};
};
enum class EarlyExit : unsigned { None, Requester, SceneTask, GlobalSwitch, TargetLookup, OwnerQuery };
inline constexpr std::array<const char*,6> EarlyNames{
    "none", "physical requester predicate", "current scene task gate", "finder enable flag",
    "controller target lookup returned empty", "physical owner query returned false"
};
// The outer finder sees only the converted object. Record the raw selector
// result and whether the fallback search supplied a resolvable handle.
enum class LookupDetail : unsigned { Unmeasured, NoQueryHandleRead, NoSlot, NoGeneration, Unresolved, TypeFilter };
inline constexpr std::array<const char*,6> LookupNames{
    "unmeasured", "selector returned null before query handle read", "query returned empty slot",
    "query returned zero generation", "query handle did not resolve", "selected object failed type filter"
};
struct Pass {
    Id controller{};
    Comparison facing{},range{};
    Actor competitor{};
    int nativeWindow{-1},stockFact{-1};
    EarlyExit early{};
    Actor queryActor{};
    bool queryHandleRead{},queryHasSlot{};
    unsigned queryHandleGeneration{};
    LookupDetail lookup{};
    struct Selection {
        Id eventAction{},eventResult{},source{},slot{};
        Id action{},participant{},row{};
        unsigned participants{},kind{},scans{},copies{};
        bool copied{};
    } selection{};
    bool valuesOnly{},queryUnavailable{};
};
inline r21_enemy_evaluation::FiberValues<Pass> passes;
using Probe=void(__fastcall*)(Id,Id,unsigned,unsigned,Id,Id);
extern "C" Probe NrFinderFacingCheck,NrFinderRangeCheck;
extern "C" void *NrFinderFacingStock,*NrFinderRangeStock;
extern "C" void NrFinderFacingDispatch();
extern "C" void NrFinderRangeDispatch();

extern "C" void (__fastcall* NrFinderEarlyCheck)(Id,unsigned,Id);
extern "C" void* NrFinderEarlyStock[5];
extern "C" void NrFinderRequesterExit(),NrFinderTaskExit(),NrFinderGlobalExit(),
                NrFinderLookupExit(),NrFinderOwnerExit();
inline const std::array EarlyDispatch{&NrFinderRequesterExit,&NrFinderTaskExit,&NrFinderGlobalExit,
                                      &NrFinderLookupExit,&NrFinderOwnerExit};
// Each site is a conditional edge to the same stock empty-result path in the pinned finder.
using stun_finder_pins::EarlySites;
extern "C" void (__fastcall* NrFinderQueryCheck)(Id,Id,unsigned);
extern "C" void* NrFinderQueryStock;
extern "C" void NrFinderQueryDispatch();
inline void __fastcall RecordQuery(Id controller,Id slot,unsigned generation){
    if(!passes.Any())return;
    melee_trace::ErrorState preserve;
    auto* pass=const_cast<Pass*>(passes.Current());
    if(!pass||pass->controller!=controller)return;
    pass->queryHandleRead=true;
    if(obs::enabled.load(std::memory_order_relaxed))pass->selection.slot=obs::Tag(slot);
    pass->queryHasSlot=slot!=0;
    pass->queryHandleGeneration=generation;
}
inline void __fastcall RecordEarly(Id controller,unsigned index,Id actor){
    if(!passes.Any()||index>=EarlySites.size())return;
    melee_trace::ErrorState preserve;
    auto* pass=const_cast<Pass*>(passes.Current());
    if(!pass||pass->controller!=controller||pass->early!=EarlyExit::None)return;
    pass->early=static_cast<EarlyExit>(index+1);
    if(pass->early==EarlyExit::TargetLookup){
        if(actor)pass->lookup=LookupDetail::TypeFilter;
        else if(pass->queryUnavailable)pass->lookup=LookupDetail::Unmeasured;
        else if(!pass->queryHandleRead)pass->lookup=LookupDetail::NoQueryHandleRead;
        else if(!pass->queryHasSlot)pass->lookup=LookupDetail::NoSlot;
        else if(!pass->queryHandleGeneration)pass->lookup=LookupDetail::NoGeneration;
        else pass->lookup=LookupDetail::Unresolved;
    }
    if(!pass->valuesOnly&&pass->early==EarlyExit::OwnerQuery&&actor)pass->queryActor=guest_combat::Identify(actor);
}

inline void Capture(bool range,Id controller,Id body,unsigned observed,unsigned limit,Id extra,Id fact){
    if(!passes.Any())return;
    melee_trace::ErrorState preserve;
    auto* pass=const_cast<Pass*>(passes.Current());
    if(!pass||pass->controller!=controller)return;
    if(pass->valuesOnly)return;
    Comparison value{guest_combat::Identify(body),std::bit_cast<float>(observed),std::bit_cast<float>(limit),true};
    if(range){
        pass->range=value;pass->nativeWindow=int(extra&1);pass->stockFact=int(fact&1);
    }else{
        pass->facing=value;pass->competitor=guest_combat::Identify(extra);
    }
}
inline void __fastcall Facing(Id c,Id body,unsigned cost,unsigned other,Id competitor,Id unused){
    Capture(false,c,body,cost,other,competitor,unused);
}
inline void __fastcall Range(Id c,Id body,unsigned gap,unsigned max,Id nativeWindow,Id fact){
    Capture(true,c,body,gap,max,nativeWindow,fact);
}
// The event scanner and descriptor copier have the same verified contracts
// as rescue_event_native::ScanFn and r25_defender_snapshot::CopyFn. Observe
// only the two direct calls from the pinned selector, never all event scans.
using Scan=Id(__fastcall*)(Id,unsigned,Id,Id,unsigned);
using CopyWinner=void*(__fastcall*)(void*,const void*);
using FindParticipant=Id(__fastcall*)(Id,Id);
inline FindParticipant findParticipant{};
inline Scan scanAction{};
inline CopyWinner copyWinner{};
inline Pass* Selecting(){
    return obs::enabled.load(std::memory_order_relaxed)&&passes.Any()?const_cast<Pass*>(passes.Current()):nullptr;
}
// The participant lookup also runs outside the search. Only record the
// original direct edge under the active physical finder on this fiber.
inline Id __fastcall Participant(Id action,Id actor){
    const auto value=findParticipant(action,actor);
    melee_trace::ErrorState preserve;
    if(auto* pass=Selecting()){
        auto& s=pass->selection;
        ++s.participants;s.action=obs::Tag(action);s.participant=obs::Tag(actor);s.row=obs::Tag(value);
    }
    return value;
}
inline Id __fastcall CheckEvent(Id action,unsigned kind,Id filter,Id group,unsigned index){
    const auto value=scanAction(action,kind,filter,group,index);
    melee_trace::ErrorState preserve;
    if(auto* pass=Selecting()){
        auto& s=pass->selection;
        ++s.scans;s.kind=kind;s.eventAction=obs::Tag(action);s.eventResult=obs::Tag(value);
    }
    return value;
}
inline void* __fastcall CopyResult(void* dst,const void* src){
    auto* value=copyWinner(dst,src);
    melee_trace::ErrorState preserve;
    if(auto* pass=Selecting()){
        auto& s=pass->selection;
        ++s.copies;s.source=obs::Tag(reinterpret_cast<Id>(src));s.copied=value&&value==dst;
    }
    return value;
}
inline void ObserveSelector(Id base){
    if(!obs::enabled.load())return;
    namespace p=stun_finder_pins;
    auto call=[&](Id at,Id to,auto& original,auto observer,unsigned bit){
        original=reinterpret_cast<std::remove_reference_t<decltype(original)>>(base+to);
        if(MH_CreateCallHook(reinterpret_cast<void*>(base+at),reinterpret_cast<void*>(original),
                             reinterpret_cast<void*>(observer))==MH_OK)obs::stockMask.fetch_or(Id{1}<<bit);
    };
    call(p::CachedVeto,p::CachedVetoTarget,scanAction,&CheckEvent,0);
    call(p::WinnerCopy,p::WinnerCopyTarget,copyWinner,&CopyResult,1);
    if(pin_match::Strict(base+p::ParticipantTarget,0x65,0xe957e7654ec1161fULL))
        call(p::Participant,p::ParticipantTarget,findParticipant,&Participant,2);
}
inline void Summary(const Pass& p,Id scope,bool host){
    const auto& s=p.selection;
    if(p.queryUnavailable){
        obs::Note(obs::Stock,"target selector","scope host controllerTag checks actionTag requesterTag participantTag scans type eventActionTag eventTag copies sourceTag returnedDestination handleUnknown early lookup",
            {scope,host,obs::Tag(p.controller),s.participants,s.action,s.participant,s.row,s.scans,s.kind,s.eventAction,
             s.eventResult,s.copies,s.source,s.copied,true,p.early,p.lookup});
        return;
    }
    obs::Note(obs::Stock,"target selector","scope host controllerTag checks actionTag requesterTag participantTag scans type eventActionTag eventTag copies sourceTag returnedDestination handle slotTag generation early lookup",
        {scope,host,obs::Tag(p.controller),s.participants,s.action,s.participant,s.row,s.scans,s.kind,s.eventAction,
         s.eventResult,s.copies,s.source,s.copied,p.queryHandleRead,s.slot,p.queryHandleGeneration,p.early,p.lookup});
}
// Keep the return-value observers and the lookup exit. The query adapter
// reads two stack operands and belongs exclusively to the strike trace.
inline void PrepareValues(Id base){
    namespace p=stun_finder_pins;
    if(!pin_match::Strict(base+p::Selector.rva,p::Selector.size,p::Selector.expected)||
       !pin_match::Strict(base+p::Finder.rva,p::Finder.size,p::Finder.expected)||!passes.Prepare())return;
    ObserveSelector(base);
    NrFinderEarlyCheck=&RecordEarly;
    if(MH_CreateHook(reinterpret_cast<void*>(base+EarlySites[3]),reinterpret_cast<void*>(EarlyDispatch[3]),
        &NrFinderEarlyStock[3])==MH_OK)obs::stockMask.fetch_or(64);
}
inline bool Prepare(Id base){
    using pin_match::Matches;
    if(!Matches(base,stun_finder_pins::Finder)||
       !Matches(base,human_state::native::StunPredicate)||
       !Matches(base,{"action controller lookup",0x47eab0,9,0x86917d517051bdfdULL})||!passes.Prepare())return false;
    if(!Matches(base,stun_finder_pins::Selector)||!Matches(base,stun_finder_pins::ObjectFilter))return false;
    ObserveSelector(base);
    NrFinderQueryCheck=&RecordQuery;
    if(MH_CreateHook(reinterpret_cast<void*>(base+stun_finder_pins::QueryHandleRead),
                     reinterpret_cast<void*>(&NrFinderQueryDispatch),&NrFinderQueryStock)!=MH_OK)return false;
    NrFinderEarlyCheck=&RecordEarly;
    for(std::size_t i=0;i<EarlySites.size();++i){
        if(MH_CreateHook(reinterpret_cast<void*>(base+EarlySites[i]),reinterpret_cast<void*>(EarlyDispatch[i]),
                         &NrFinderEarlyStock[i])!=MH_OK)return false;
    }
    obs::stockMask.fetch_or(32|64);
    NrFinderFacingCheck=&Facing;NrFinderRangeCheck=&Range;
    return MH_CreateHook(reinterpret_cast<void*>(base+0xec5388),reinterpret_cast<void*>(&NrFinderFacingDispatch),&NrFinderFacingStock)==MH_OK&&
           MH_CreateHook(reinterpret_cast<void*>(base+0xec5505),reinterpret_cast<void*>(&NrFinderRangeDispatch),&NrFinderRangeStock)==MH_OK;
}
struct Copy {
    r20_awareness::Target life{};
    unsigned generation{};
    int nativeStun{-1};
    std::optional<float> horizontalMeters, facingCosine;
    Id woundSerial{};
};
struct Press {bool available{};std::vector<Copy> copies;tw_player_paired::State controller{tw_player_paired::State::Unverified};};
inline bool Position(Id actor,native_join::Body& body){
    return actor&&animation::ReadWorldBody(actor,body)&&native_join::ValidBody(body);
}
// The finder rotates local +Z into world space and ranks using the 3-D direction.
inline std::optional<float> RootFacing(const native_join::Body& player,const native_join::Body& target){
    const auto& q=player.v;
    const float dx=target.v[0]-q[0],dy=target.v[1]-q[1],dz=target.v[2]-q[2];
    const float length=std::sqrt(dx*dx+dy*dy+dz*dz);
    if(!(length>0.f)||!std::isfinite(length))return {};
    const float x=2.f*(q[4]*q[6]+q[7]*q[5]),y=2.f*(q[5]*q[6]-q[7]*q[4]);
    const float z=1.f-2.f*(q[4]*q[4]+q[5]*q[5]);
    return std::clamp((dx*x+dy*y+dz*z)/length,-1.f,1.f);
}
inline void SampleWoundTarget(Copy& copy,Id body,const native_join::Body* playerRoot){
    Id agent{},data{};
    if(mem::Read(body+0x1bc8,agent)&&agent&&mem::Read(agent+8,data))
        if(auto v=human_state::native::Stun(mem::game,agent,data))copy.nativeStun=int(*v);
    native_join::Body enemy{};
    if(playerRoot&&Position(body,enemy)){
        copy.horizontalMeters=std::hypot(playerRoot->v[0]-enemy.v[0],playerRoot->v[2]-enemy.v[2]);
        copy.facingCosine=RootFacing(*playerRoot,enemy);
    }
}
// A signed wound on the authoritative NPC can have an empty physical finder.
inline Press ReadHostWoundPress(const nr_enemy::Link& link,Id scope,Id now,Id physical){
    Press press;
    std::array<clicker_reaction::HostWoundTarget,128> targets;
    const auto count=clicker_reaction::ledger.HostPressTargets({link.hostBoot,link.joinBoot,link.run,link.encounter},now,targets);
    if(!count||!physical||physical!=mem::Player(0))return press;
    press.available=true;
    if(!*count)return press;
    press.controller=tw_player_paired::detail::Observe(mem::game,physical,true).state;
    native_join::Body playerRoot{};
    const bool positioned=Position(physical,playerRoot);
    for(unsigned i=0;i<*count;++i){
        const auto& t=targets[i];
        const Actor actor{{t.slot,t.generation,0},t.target.hostId};
        const auto current=[&]{return scope==enemies::scopeVersion.load()&&physical==mem::Player(0)&&
            t.body!=physical&&t.body!=mem::Player(1)&&mem::Resolve(actor.handle)==t.body&&actor.Matches(t.body);};
        if(!current())continue;
        Copy copy{{t.target.spawner,t.target.hostId,t.target.guestId,t.target.occurrence},t.generation};
        copy.woundSerial=t.serial;
        SampleWoundTarget(copy,t.body,positioned?&playerRoot:nullptr);
        if(current())press.copies.push_back(copy);
    }
    return press;
}
inline Press ReadPress(const nr_enemy::Link& link,Id scope,Id now,Id physical){
    Press press;
    if(link.host)return ReadHostWoundPress(link,scope,now,physical);
    auto& authority=r15_awareness::channel.authority;
    std::array<r20_awareness::Authority::StunnedCopy,r20_awareness::Capacity> rows;
    const auto count=authority.TryStunnedCopies(link,scope,now,rows);
    if(!count)return press;
    if(physical&&physical==mem::Player(0))
        press.controller=tw_player_paired::detail::Observe(mem::game,physical,true).state;
    if(*count==0){press.available=true;return press;}
    const auto player=guest_combat::Identify(physical), partner=guest_combat::Identify(mem::Player(1));
    native_join::Body playerRoot{};
    const bool positioned=Position(physical,playerRoot);
    for(unsigned i=0;i<*count;++i){
        const auto& row=rows[i];const auto& b=row.binding;
        if(b.seat0!=r20_awareness::Identity(player)||b.seat1!=r20_awareness::Identity(partner))continue;
        const Actor actor{{b.npc.slot,b.npc.generation,0},b.npc.id};
        const Id body=mem::Resolve(actor.handle);
        const auto current=[&]{
            const auto view=enemies::book.TryTrialAt(row.slot);
            return body&&actor.Matches(body)&&r15_awareness::Paired(view,link)==b.target&&view.key.book==b.book&&
                   !view.peerKilled&&!view.guestDeathReported&&scope==enemies::scopeVersion.load()&&
                   authority.Revision(row.slot)==row.revision&&GetTickCount64()<row.until;
        };
        if(!current()||!r20_off_guard::Infected(body))continue;
        Copy copy{b.target,b.npc.generation};
        SampleWoundTarget(copy,body,positioned?&playerRoot:nullptr);
        if(current())press.copies.push_back(copy);
    }
    if(scope!=enemies::scopeVersion.load()||!player.Matches(mem::Player(0))||!partner.Matches(mem::Player(1)))return {};
    press.available=true;return press;
}
inline void WriteComparison(std::ostream& out,const Comparison& c){
    if(!c.reached){out<<"null";return;}
    out<<"{\"actor\":"<<c.actor.id<<",\"generation\":"<<c.actor.handle.generation;
    if(std::isfinite(c.observed)&&std::isfinite(c.limit))
        out<<",\"observed\":"<<c.observed<<",\"limit\":"<<c.limit;
    // Both stock branches use JA. An unordered comparison falls through.
    out<<",\"rejected\":"<<(c.observed>c.limit)<<'}';
}
inline void WritePass(std::ostream& out,const Pass& p){
    out<<",\"finderEarlyExit\":\""<<EarlyNames[static_cast<unsigned>(p.early)]
       <<"\",\"finderQueryActor\":"<<p.queryActor.id<<",\"finderQueryGeneration\":"<<p.queryActor.handle.generation;
    out<<",\"finderLookupDetail\":\""<<LookupNames[static_cast<unsigned>(p.lookup)]<<'"'
       <<",\"finderQueryHandleGeneration\":";
    if(p.queryUnavailable)out<<"null";else out<<p.queryHandleGeneration;
    const auto& s=p.selection;
    out<<",\"selector\":{\"participantChecks\":"<<s.participants<<",\"action\":\""<<s.action
       <<"\",\"requesterTag\":\""<<s.participant<<"\",\"rowTag\":\""<<s.row<<"\",\"participantMissing\":";
    if(s.participants==1)out<<(s.row?"false":"true");else out<<"null";
    out<<",\"eventScans\":"<<s.scans<<",\"eventType\":"<<s.kind
       <<",\"actionTag\":\""<<s.eventAction<<"\",\"eventTag\":\""<<s.eventResult<<"\",\"cachedVeto\":";
    if(s.scans==1&&s.kind==7)out<<(s.eventResult?"true":"false");else out<<"null";
    out<<",\"winnerCopies\":"<<s.copies<<",\"sourceTag\":\""<<s.source<<"\",\"returnedDestination\":";
    if(s.copies==1)out<<(s.copied?"true":"false");else out<<"null";
    if(p.queryUnavailable)out<<",\"handleRead\":null,\"slotTag\":null}";
    else out<<",\"handleRead\":"<<p.queryHandleRead<<",\"slotTag\":\""<<s.slot<<"\"}";
    out<<",\"finderFacingCosts\":";WriteComparison(out,p.facing);
    out<<",\"competingActor\":"<<p.competitor.id<<",\"competingGeneration\":"<<p.competitor.handle.generation
       <<",\"finderRangeMeters\":";WriteComparison(out,p.range);
    out<<",\"finderNativeStunAndTiming\":"<<p.nativeWindow<<",\"finderAlternateOrRemoteFact\":"<<p.stockFact;
}
inline void WritePress(std::ostream& out,const Press& press){
    const char* controller=press.controller==tw_player_paired::State::Ordinary?"ordinary":
        press.controller==tw_player_paired::State::Paired?"paired":"unverified";
    out<<",\"physicalMeleeController\":\""<<controller<<"\",\"stunnedCopySnapshotAvailable\":"<<press.available<<",\"hostStunnedCopies\":[";
    bool comma=false;
    for(const auto& c:press.copies){
        if(comma)out<<',';
        comma=true;
        out<<"{\"spawner\":"<<c.life.spawner<<",\"occurrence\":"<<c.life.ordinal<<",\"hostId\":"<<c.life.hostId
           <<",\"guestId\":"<<c.life.guestId<<",\"generation\":"<<c.generation<<",\"pressNativeStun\":"<<c.nativeStun;
        if(c.woundSerial)out<<",\"peerWoundSerial\":"<<c.woundSerial;
        if(c.horizontalMeters)out<<",\"pressHorizontalMeters\":"<<*c.horizontalMeters;
        if(c.facingCosine)out<<",\"pressFacingCosine\":"<<*c.facingCosine;
        out<<'}';
    }
    out<<']';
}
}
