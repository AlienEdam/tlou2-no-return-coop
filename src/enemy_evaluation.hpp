#pragma once
#include "enemy_evaluation_fiber.hpp"
#include "guest_combat.hpp"
#include <sstream>

namespace standalone::r21_enemy_evaluation {
namespace mem=native_join::native;
using Pin=encounter_start_pin::Target;
inline constexpr std::array Pins{
    Pin{"host NPC melee evaluation",0x6e2d00,40,0x09c8f992eebd0e9fULL},
    Pin{"stock game-object user-ID lookup",0x1b0a970,40,0x518c4ca292e2f41eULL},
    Pin{"NPC's own native target handle",0x4892d0,40,0xa4c441aecd1eeb34ULL}
};
static_assert(nr_runner::Sid("player")==PlayerId&&nr_runner::Sid("player-2")==PartnerId);
using EvaluateFn=void(__fastcall*)(void*);
using LookupFn=std::uintptr_t(__fastcall*)(Id);
using TargetFn=mem::Handle*(__fastcall*)(void*,mem::Handle*);
inline EvaluateFn originalEvaluate{};
inline LookupFn originalLookup{};
inline TargetFn readTarget{};
inline Roster roster;
inline FiberFrames frames;
inline std::array<std::atomic<Id>,3> targets{};
inline std::array<std::atomic<Id>,32> p2Reasons{};
inline std::atomic<Id> pairedEvaluations{},canonicalLookups{},returnedPartner{},retainedStock{},publicationCount{};
inline std::atomic<Id> practiceNoSession{},practiceUnmapped{};

inline Encounter Scope(const nr_enemy::Link& link,Id version){
    return {version,link.hostBoot,link.joinBoot,link.run,link.encounter};
}
inline void Begin(bool host,Id version,const nr_enemy::Link& link){
    roster.Begin(host&&link.host?Scope(link,version):Encounter{});
}
inline void Forget(unsigned index){roster.Forget(index);}
inline Identity Who(const guest_combat::Actor& who,std::uintptr_t address){
    return {address,who.handle.slot,who.id,who.handle.generation};
}
inline guest_combat::Actor Actor(const Identity& who){return {{who.handle,who.generation,0},who.id};}

template<class Eyes>
void Publish(unsigned index,Id version,const nr_enemy::Link& link,const nr_enemy::View& view,const nr_enemy::Binding& binding,
             const guest_combat::Actor& npc,const Eyes& eyes,Id now){
    if(!link.host||!link.Fresh(now)||!view.key||view.key.run!=link.run||view.key.encounter!=link.encounter||
       !view.paired||!view.peerAlive||!view.alive||view.killed||view.friendly||!view.peerId||!binding||
       npc.id!=view.key.id||binding.id!=npc.id||binding.generation!=npc.handle.generation||!npc.Matches(binding.actor)||
       !eyes.Live()||!animation::OwnedEncounterPartner(mem::Seat(1),eyes.bodies[1],link.run)){
        roster.Forget(index);return;
    }
    const auto remaining=nr_enemy::LinkFreshMs-LocalObservationAge(now,link.at);
    const Mapping mapping{view.key.spawner,view.key.id,view.peerId,view.key.book,view.key.occurrence};
    if(roster.Publish(index,Scope(link,version),mapping,Who(npc,binding.actor),Who(eyes.owners[0],eyes.bodies[0]),
                      Who(eyes.owners[1],eyes.bodies[1]),now,now+(std::min)(Id{Lifetime},Id{remaining})))
        publicationCount.fetch_add(1,std::memory_order_relaxed);
}
inline bool Active(Id version){
    return version&&roster.Version()==version&&enemies::scopeVersion.load(std::memory_order_acquire)==version&&
       guest_combat::activeHost.load(std::memory_order_acquire)&&enemies::worldActive.load(std::memory_order_acquire)&&
       native_join::shared.actorAllowed.load(std::memory_order_acquire);
}
template<class OwnsPartner>
inline Subject ReadSubject(std::uintptr_t enemy,Id now,OwnsPartner owns){
    const auto version=roster.Version();if(!Active(version))return {};
    const auto hostSeat=mem::Seat(0),partnerSeat=mem::Seat(1);
    const auto host=mem::Resolve(hostSeat);
    auto subject=roster.Read(enemy,host,version,now);
    if(!subject||hostSeat==partnerSeat||hostSeat.generation!=subject.host.generation||partnerSeat.generation!=subject.partner.generation||
       mem::Resolve(partnerSeat)!=subject.partner.body||!Actor(subject.host).Matches(host)||
       !Actor(subject.enemy).Matches(enemy)||!Actor(subject.partner).Matches(subject.partner.body)||
       !owns(partnerSeat,subject.partner.body,roster.Run())||mem::Seat(0)!=hostSeat||mem::Seat(1)!=partnerSeat||!Active(version))return {};
    subject.hostSeat=hostSeat.slot;subject.partnerSeat=partnerSeat.slot;
    return subject;
}
inline Subject CurrentSubject(std::uintptr_t enemy,Id now){
    return ReadSubject(enemy,now,animation::OwnedEncounterPartner);
}

// This is the stock read-only accessor used by the native evaluator itself. It resolves
// its fallback target through the NPC's own vtable when the direct cached handle expired.
inline unsigned IntrinsicSeat(const Subject& subject){
    mem::Handle target{};
    if(!subject||!readTarget)return 0;
    __try{
        if(readTarget(reinterpret_cast<void*>(subject.enemy.body),&target)!=&target)return 0;
    }__except(NR_FREEZE_FILTER(160, GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION||GetExceptionCode()==EXCEPTION_IN_PAGE_ERROR
              ?EXCEPTION_EXECUTE_HANDLER:EXCEPTION_CONTINUE_SEARCH)){return 0;}
    return TargetSeat(subject,mem::Resolve(target),target.generation);
}
inline void __fastcall RunEvaluation(void* npc){
    const auto gameError=GetLastError();
    const auto subject=CurrentSubject(reinterpret_cast<std::uintptr_t>(npc),GetTickCount64());
    if(!subject){
        if(runner_trace::Hot())practiceUnmapped.fetch_add(1,std::memory_order_relaxed);
        SetLastError(gameError);originalEvaluate(npc);return;
    }
    const auto seat=IntrinsicSeat(subject);
    pairedEvaluations.fetch_add(1,std::memory_order_relaxed);targets[seat].fetch_add(1,std::memory_order_relaxed);
    SetLastError(gameError);
    frames.Within(seat==2?&subject:nullptr,originalEvaluate,npc);
    const auto lastError=GetLastError();
    if(seat==2&&runner_trace::Enabled()&&runner_trace::Runner(subject.enemy.id)&&Actor(subject.enemy).Matches(subject.enemy.body)){
        // A native early exit can leave this field unchanged. Report it as a post-call observation.
        unsigned reason{};
        if(mem::Read(subject.enemy.body+0x37ec,reason)&&reason<p2Reasons.size())p2Reasons[reason].fetch_add(1,std::memory_order_relaxed);
    }
    SetLastError(lastError);
}
inline void __fastcall Evaluate(void* npc){
    if(!roster.Version()&&!frames.Any()){
        if(runner_trace::Hot())practiceNoSession.fetch_add(1,std::memory_order_relaxed);
        originalEvaluate(npc);return;
    }
    // Mask a suspended outer P2 evaluation even when this NPC is unknown, P1-targeted or out of scope.
    frames.Within(nullptr,&RunEvaluation,npc);
}

struct Recheck {Subject entered{};Subject current{};unsigned seat{};};
inline void __fastcall ReadCurrentTarget(void* raw){
    auto& check=*static_cast<Recheck*>(raw);
    check.current=CurrentSubject(check.entered.enemy.body,GetTickCount64());
    if(check.current!=check.entered)return;
    check.seat=IntrinsicSeat(check.current);
    if(check.seat==2)check.current=CurrentSubject(check.entered.enemy.body,GetTickCount64());
}
inline std::uintptr_t __fastcall Lookup(Id requested){
    const auto stock=originalLookup(requested);
    if(requested!=PlayerId||!frames.Any())return stock;
    const auto gameError=GetLastError();
    const Subject* entered=frames.Current();
    if(!entered){SetLastError(gameError);return stock;}
    canonicalLookups.fetch_add(1,std::memory_order_relaxed);
    Recheck check{*entered};
    if(stock==entered->host.body)frames.Within(nullptr,&ReadCurrentTarget,&check);
    const auto result=SelectPlayer(requested,stock,check.entered,check.current,check.seat);
    (result==stock?retainedStock:returnedPartner).fetch_add(1,std::memory_order_relaxed);
    SetLastError(gameError);return result;
}

template<class Hook> bool Prepare(std::uintptr_t base,Hook hook){
    if(!base||!frames.Prepare())return false;
    readTarget=reinterpret_cast<TargetFn>(base+Pins[2].rva);
    if(hook(Pins[0].rva,&Evaluate,originalEvaluate)&&hook(Pins[1].rva,&Lookup,originalLookup))return true;
    frames.Close();return false;
}
inline std::string Stats(){
    std::ostringstream out;
    out<<"{\"published\":"<<publicationCount<<",\"mappedEvaluations\":"<<pairedEvaluations
       <<",\"intrinsicOther\":"<<targets[0]<<",\"intrinsicP1\":"<<targets[1]<<",\"intrinsicP2\":"<<targets[2]
       <<",\"scopedPlayerLookups\":"<<canonicalLookups<<",\"returnedPartner\":"<<returnedPartner
       <<",\"retainedStock\":"<<retainedStock<<",\"practiceNoSession\":"<<practiceNoSession
       <<",\"practiceUnmapped\":"<<practiceUnmapped<<",\"practicePostEvalReasons\":{";
    bool first=true;
    for(unsigned i=0;i<p2Reasons.size();++i){
        const auto count=p2Reasons[i].load(std::memory_order_relaxed);if(!count)continue;
        if(!first)out<<',';first=false;out<<'"'<<i<<"\":"<<count;
    }
    out<<"}}";return out.str();
}
}
