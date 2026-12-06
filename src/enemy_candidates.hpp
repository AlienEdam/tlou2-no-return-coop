#pragma once
#include "coop_revive_target.hpp"
#include "enemy_evaluation.hpp"
#include "melee_owner.hpp"
#include "enemy_search_scope.hpp"
#include "enemy_leaf_data.hpp"
#include "third_party/minhook/include/MinHook.h"
#include <iomanip>

namespace standalone::r22_enemy_candidates {
namespace eval=r21_enemy_evaluation;
namespace mem=native_join::native;
using Id=std::uint64_t;
using Pin=encounter_start_pin::Target;
inline constexpr std::array Pins{
    Pin{"NPC call to FindMeleeMove",0x6e36f0,40,0x7ee1b468b0868726ULL},
    Pin{"FindMeleeMove",0xe41b10,40,0x05a479974efebfc7ULL},
    Pin{"FindMeleeMove candidate gather call",0xe41fbe,40,0xa22428a60c5b9d1cULL},
    Pin{"stock melee candidate gather",0xe51b50,40,0x1c305662328b8e30ULL}
};
using FindFn=std::uint8_t(__fastcall*)(void*,void*);
inline constexpr auto& ProductionPins=r24_melee_owner::Pins;
using GatherFn=void(__fastcall*)(void*,void*,void*,void*,void*);
inline FindFn originalFind{};
inline GatherFn originalGather{};

enum Role:unsigned {Absent,Runner,P1,P2,Other,Unresolved,Multiple,Unreadable};
inline constexpr std::array<const char*,8> RoleNames{"absent","runner","P1","P2","other","unresolved","multiple","unreadable"};
enum Outcome:unsigned {BeforeGather,GatherUnreadable,GatherEmpty,LaterRejected,Selected,NumOutcomes};
inline constexpr std::array<const char*,NumOutcomes> OutcomeNames{"failedBeforeGather","gatherUnreadable","zeroGathered","gatheredThenRejected","stockSelected"};
struct Inputs {
    unsigned participants{};Role attacker{Unreadable},defender{Unreadable};
    bool sourceRead{},hasSet{},setRead{},lookupContextPresent{};
    Id setId{},singleId{};int directMoves{-1};
    bool operator==(const Inputs&)const=default;
};
struct Result {
    Inputs inputs{};unsigned gatherCalls{};
    int groups{-1},candidates{-1};bool selected{};
    bool operator==(const Result&)const=default;
    Outcome End()const{
        if(selected)return Selected;
        if(!gatherCalls)return BeforeGather;
        if(groups<0||candidates<0)return GatherUnreadable;
        return candidates?LaterRejected:GatherEmpty;
    }
};
inline Role Who(mem::Handle h,const eval::Subject& subject){
    const auto body=mem::Resolve(h);if(!body)return Unresolved;
    if(body==subject.enemy.body&&h.generation==subject.enemy.generation)return Runner;
    if(body==subject.host.body&&h.generation==subject.host.generation)return P1;
    if(body==subject.partner.body&&h.generation==subject.partner.generation)return P2;
    return Other;
}
// The stock participant list contains up to four 0x1270-byte rows. Its native
// helpers add role 1 for the attacker and role 2 for the defender before this call.
inline Inputs ReadInputs(const void* params,const eval::Subject& subject){
    Inputs in{};const auto p=reinterpret_cast<std::uintptr_t>(params);if(!p)return in;
    const auto list=p+0x40;
    if(mem::Read(list+0x49c0,in.participants)&&in.participants<=4){
        in.attacker=Absent;in.defender=Absent;
        for(unsigned i=0;i<in.participants;++i){
            const auto row=list+std::uintptr_t{i}*0x1270;
            std::uint8_t role{};mem::Handle h{};
            if(!mem::Read(row+0x1260,role)){in.attacker=Unreadable;in.defender=Unreadable;break;}
            if(role!=1&&role!=2)continue;
            auto& observed=role==1?in.attacker:in.defender;
            const auto who=mem::Read(row+0x140,h)?Who(h,subject):Unreadable;
            observed=observed==Absent?who:Multiple;
        }
    }
    std::uintptr_t selected{},lookupContext{};
    in.sourceRead=mem::Read(p+0x4a30,selected)&&mem::Read(p+0x4a38,lookupContext)&&mem::Read(p+0x4a40,in.singleId);
    if(in.sourceRead){
        in.hasSet=selected!=0;in.lookupContextPresent=lookupContext!=0;
        if(selected)in.setRead=mem::Read(selected,in.setId)&&mem::Read(selected+0x10,in.directMoves)&&in.directMoves>=0;
    }
    return in;
}
struct Attempt {
    eval::Subject subject{};void* params{};void* out{};mutable Result result{};std::uint8_t stockByte{};
    mutable r24_enemy_leaf_data::Search leaves{};
};
inline eval::FiberValues<Attempt> attempts;
struct Bucket {Result result{};Id calls{};};
inline std::array<Bucket,64> cases{};
inline SRWLOCK caseLock=SRWLOCK_INIT;
inline std::array<std::atomic<Id>,NumOutcomes> outcomes{};
inline std::atomic<Id> entered{},finished{},lost{},unlisted{};
inline void Record(const Result& r){
    ++finished;outcomes[r.End()].fetch_add(1,std::memory_order_relaxed);
    if(!TryAcquireSRWLockExclusive(&caseLock)){++unlisted;return;}
    bool found=false;
    for(auto& item:cases){
        if(!item.calls||item.result==r){if(!item.calls)item.result=r;++item.calls;found=true;break;}
    }
    ReleaseSRWLockExclusive(&caseLock);if(!found)++unlisted;
}
inline bool StillMapped(const eval::Subject& subject){
    const auto* frame=eval::frames.Current();
    return frame&&*frame==subject&&runner_trace::Runner(subject.enemy.id)&&
           eval::CurrentSubject(subject.enemy.body,GetTickCount64())==subject;
}
inline void __fastcall RunFind(void* raw){
    auto& call=*static_cast<Attempt*>(raw);
    const DWORD entryError=GetLastError();
    const bool runnerAgainstP2=call.result.inputs.attacker==Runner&&call.result.inputs.defender==P2;
    const auto ticket=runnerAgainstP2?r23_enemy_search_scope::searches.Begin(call.params,call.subject,call.result.inputs.setId):r23_enemy_search_scope::Ticket{};
    if(ticket&&r23_enemy_search_scope::Searches::Sample(ticket.serial)&&r23_enemy_search_scope::searches.Read(call.params).serial==ticket.serial){
        call.leaves.serial=ticket.serial;call.leaves.set=ticket.set;
        call.leaves.beforeAttacker=call.result.inputs.attacker;call.leaves.beforeDefender=call.result.inputs.defender;
    }
    SetLastError(entryError);
    __try {
        call.stockByte=originalFind(call.params,call.out);
        const DWORD resultError=GetLastError();
        call.leaves.ended=call.leaves.serial&&r23_enemy_search_scope::searches.Read(call.params).serial==call.leaves.serial;
        SetLastError(resultError);
    }
    __finally {
        const DWORD stockError=GetLastError();r23_enemy_search_scope::searches.End(ticket);SetLastError(stockError);
    }
}
inline std::uint8_t __fastcall PracticeFind(void* params,void* out){
    if(!runner_trace::Hot()||!eval::frames.Any())return originalFind(params,out);
    const DWORD entryError=GetLastError();const auto* active=eval::frames.Current();
    if(!active||!StillMapped(*active)){SetLastError(entryError);return originalFind(params,out);}
    Attempt call{*active,params,out};call.result.inputs=ReadInputs(params,call.subject);++entered;
    SetLastError(entryError);attempts.Within(&call,&RunFind,&call);
    const DWORD resultError=GetLastError();
    if(StillMapped(call.subject)){
        call.result.selected=call.stockByte!=0;Record(call.result);r24_enemy_leaf_data::Record(call.leaves,call.result.selected);
    }else ++lost;
    SetLastError(resultError);return call.stockByte;
}
inline std::uint8_t FindImplementation(void* params,void* out){
    if(coop_revive_target::BlockMove(reinterpret_cast<std::uintptr_t>(params)))return 0;
    return r24_melee_owner::Find(runner_trace::Hot()?&PracticeFind:originalFind,params,out);
}
inline std::uint8_t __fastcall Find(void* params,void* out){
    namespace mt=::standalone::melee_trace;
    mt::Call edge(mt::AiFind,mt::Word(params),mt::Word(out),0,0,_ReturnAddress(),mt::Active(mt::AiFind)?(mt::SearchSubject(mt::Word(params))):-1);
    mt::SearchInputs(edge,mt::Word(params));
    const auto result=FindImplementation(params,out);
    if(result)mt::Chosen(edge,mt::Word(out));
    return edge.Result(result);
}
inline void __fastcall Gather(void* params,void* list,void* owner,void* positions,void* state){
    // This is the single gather call inside FindMeleeMove. Stock always receives the
    // original five arguments. Other finds, including nested ones, own different params.
    originalGather(params,list,owner,positions,state);
    if(!attempts.Any())return;
    const DWORD resultError=GetLastError();const auto* active=attempts.Current();
    if(active&&params==active->params&&owner==params){
        auto& fact=active->result;++fact.gatherCalls;
        fact.groups=-1;fact.candidates=-1;
        const auto output=reinterpret_cast<std::uintptr_t>(list);
        int groups{},total{};
        if(StillMapped(active->subject)&&output&&mem::Read(output+0x300,groups)&&mem::Read(output+0x304,total)&&groups>=0&&groups<=64&&total>=0){
            fact.groups=groups;fact.candidates=total;
            if(active->leaves.serial&&r23_enemy_search_scope::searches.Read(params).serial==active->leaves.serial){
                const auto after=ReadInputs(params,active->subject);
                active->leaves.prepareReturned=true;active->leaves.afterAttacker=after.attacker;active->leaves.afterDefender=after.defender;
                active->leaves.ReadGroups(output,groups,total);
            }
        }
    }
    SetLastError(resultError);
}
inline bool Prepare(std::uintptr_t game,bool withPractice){
    if(!game||!r24_melee_owner::Prepare(game)||(withPractice&&!attempts.Prepare()))return false;
    originalFind=reinterpret_cast<FindFn>(game+Pins[1].rva);
    originalGather=reinterpret_cast<GatherFn>(game+Pins[3].rva);
    if(MH_CreateCallHook(reinterpret_cast<void*>(game+Pins[0].rva),reinterpret_cast<void*>(originalFind),reinterpret_cast<void*>(&Find))==MH_OK&&
       (!withPractice||MH_CreateCallHook(reinterpret_cast<void*>(game+Pins[2].rva),reinterpret_cast<void*>(originalGather),reinterpret_cast<void*>(&Gather))==MH_OK))return true;
    if(withPractice)attempts.Close();
    return false;
}
inline std::string Stats(){
    std::array<Bucket,64> copy{};
    AcquireSRWLockShared(&caseLock);copy=cases;ReleaseSRWLockShared(&caseLock);
    std::ostringstream out;out<<"{\"mappedPracticeFinds\":"<<entered<<",\"finished\":"<<finished<<",\"bindingLost\":"<<lost<<",\"unlisted\":"<<unlisted;
    for(unsigned i=0;i<NumOutcomes;++i)out<<",\""<<OutcomeNames[i]<<"\":"<<outcomes[i];
    out<<",\"pairedOwnerPreparations\":"<<r24_melee_owner::pairedPreparations<<",\"pairedOwnerFallbacks\":"<<r24_melee_owner::pairedFallbacks
       <<",\"partnerOwners\":"<<r24_melee_owner::usedPartner
       <<",\"stockPlayerContexts\":"<<r24_melee_owner::explicitContexts<<",\"ownerIdentityRefusals\":"<<r24_melee_owner::identityRefusals;
    out<<",\"cases\":[";bool first=true;
    for(const auto& bucket:copy){
        if(!bucket.calls)continue;
        const auto& r=bucket.result;const auto& in=r.inputs;
        if(!first)out<<',';first=false;
        out<<"{\"calls\":"<<bucket.calls<<",\"outcome\":\""<<OutcomeNames[r.End()]<<"\",\"participants\":"<<in.participants
           <<",\"attacker\":\""<<RoleNames[in.attacker]<<"\",\"defender\":\""<<RoleNames[in.defender]<<"\",\"sourceReadable\":"<<std::boolalpha<<in.sourceRead
           <<",\"hasSet\":"<<in.hasSet<<",\"setReadable\":"<<in.setRead<<",\"setId\":\"0x"<<std::hex<<in.setId<<"\",\"singleMove\":\"0x"<<in.singleId<<std::dec
           <<"\",\"lookupContextPresent\":"<<in.lookupContextPresent<<",\"directSetMoves\":"<<in.directMoves<<",\"gatherCalls\":"<<r.gatherCalls
           <<",\"gatheredGroups\":"<<r.groups<<",\"gatheredCandidates\":"<<r.candidates<<"}";
    }
    out<<"]}";return out.str();
}
}
