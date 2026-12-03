#pragma once
#include "r22_enemy_candidates.hpp"

namespace standalone::r23_enemy_clip_checks {
namespace scopes=r23_enemy_search_scope;
namespace eval=r21_enemy_evaluation;
namespace mem=native_join::native;
using Id=std::uint64_t;
using Byte=std::uint8_t;
using Pin=encounter_start_pin::Target;
inline constexpr std::array Pins{
    Pin{"serial CanMeleeAttackExecute call",0xe427b1,40,0xd15243b8865564f8ULL},
    Pin{"job CanMeleeAttackExecute call",0xe409f9,40,0xdb57f4a73f3e571aULL},
    Pin{"CanMeleeAttackExecute",0xe3f760,40,0xb13a70f83f78324dULL},
    Pin{"stock attacker has-clip call",0xe40028,40,0x6155f1a87905e10bULL},
    Pin{"stock defender has-clip call",0xe4004f,40,0x2fe44dff6b8a7193ULL},
    Pin{"stock melee has-clip predicate",0xe40a90,40,0x63e81ce9ea069086ULL}
};
using CanFn=Byte(__fastcall*)(const void*,void*,Byte,const void*,const void*,void*,unsigned*,void*,Byte,unsigned,Byte);
using ClipFn=Byte(__fastcall*)(void*,Id,const void*,Byte);
inline CanFn nativeCan{};
inline ClipFn nativeClip{};
enum Outcome:unsigned {NoQuery,AttackerMiss,DefenderMiss,AfterChecks,Unattributed,Accepted,Count};
inline constexpr std::array<const char*,Count> Names{"failedWithoutClipQuery","attackerClipMissing","defenderClipMissing",
    "failedAfterSuccessfulClipChecks","clipArgumentsUnmatched","stockAccepted"};
struct RoleClip {
    Id sid{};
    bool seen{},passed{};
    bool operator==(const RoleClip&)const=default;
};
enum class Presence:unsigned {Unreadable,Empty,Present};
inline constexpr std::array<const char*,3> NumberStates{"unreadable","zero","nonzero"};
inline constexpr std::array<const char*,3> PointerStates{"unreadable","absent","present"};
struct Common {
    Presence permutations{},attackerRow{},defenderRow{};
    r22_enemy_candidates::Role attacker{r22_enemy_candidates::Unreadable},defender{r22_enemy_candidates::Unreadable};
    bool operator==(const Common&)const=default;
};
template<class T> inline Presence PresenceAt(std::uintptr_t address){
    T value{};if(!mem::Read(address,value))return Presence::Unreadable;
    return value?Presence::Present:Presence::Empty;
}
inline r22_enemy_candidates::Role CommonBody(std::uintptr_t address,const eval::Subject& subject){
    namespace roles=r22_enemy_candidates;
    std::uintptr_t body{};if(!mem::Read(address,body))return roles::Unreadable;
    if(!body)return roles::Absent;
    if(body==subject.enemy.body)return roles::Runner;
    if(body==subject.partner.body)return roles::P2;
    return body==subject.host.body?roles::P1:roles::Other;
}
inline Common ReadCommon(const void* data,const void* permutations,const eval::Subject& subject){
    const auto at=reinterpret_cast<std::uintptr_t>(data);
    return {PresenceAt<unsigned>(reinterpret_cast<std::uintptr_t>(permutations)),PresenceAt<std::uintptr_t>(at+0x1e0),
            PresenceAt<std::uintptr_t>(at+0x1e8),CommonBody(at+0x1f8,subject),CommonBody(at+0x200,subject)};
}
struct Evidence {
    Id set{},move{},authoredAttacker{},authoredDefender{};
    RoleClip attacker{},defender{};
    Common common{};
    bool authoredReadable{},unmatched{},accepted{};
    bool operator==(const Evidence&)const=default;
    Outcome End()const{
        if(accepted)return Accepted;
        if(unmatched)return Unattributed;
        if(defender.seen&&!defender.passed)return DefenderMiss;
        if(attacker.seen&&!attacker.passed)return AttackerMiss;
        return attacker.seen||defender.seen?AfterChecks:NoQuery;
    }
};
inline bool Authored(std::uintptr_t move,unsigned offset,Id& clip){
    std::uintptr_t role{};
    if(!mem::Read(move+offset,role))return false;
    return !role||mem::Read(role+0x20,clip);
}
struct Args {
    const void* move{};void* custom{};Byte option{};const void* params{};const void* common{};
    void* permutations{};unsigned* selected{};void* refs{};Byte flag{};unsigned ordinal{};Byte jobFlag{};
    Byte Invoke()const{return nativeCan(move,custom,option,params,common,permutations,selected,refs,flag,ordinal,jobFlag);}
};
struct Attempt {
    scopes::Ticket ticket{};
    Args args{};
    mutable Evidence evidence{};
    Byte answer{};
};
inline eval::FiberValues<Attempt> frames;
inline std::array<std::atomic<Id>,Count> outcomes{};
inline std::atomic<Id> callsWithMatchedParams{},staleAtRater{},differentPreparedRoles{},nullAtRater{};
inline std::atomic<Id> serialCandidates{},jobCandidates{},bindingLost{},unlisted{};
struct Bucket {Evidence evidence{};Id count{};};
inline std::array<Bucket,64> buckets{};
inline SRWLOCK bucketLock=SRWLOCK_INIT;
inline void Record(const Evidence& fact){
    outcomes[fact.End()].fetch_add(1,std::memory_order_relaxed);
    if(!TryAcquireSRWLockExclusive(&bucketLock)){++unlisted;return;}
    bool found=false;
    for(auto& bucket:buckets){
        if(bucket.count&&bucket.evidence!=fact)continue;
        if(!bucket.count)bucket.evidence=fact;
        ++bucket.count;found=true;break;
    }
    ReleaseSRWLockExclusive(&bucketLock);
    if(!found)++unlisted;
}
inline bool Current(const scopes::Ticket& ticket){
    return ticket&&runner_trace::Runner(ticket.subject.enemy.id)&&
           eval::CurrentSubject(ticket.subject.enemy.body,GetTickCount64())==ticket.subject;
}
inline void __fastcall RunCandidate(void* raw){
    auto& attempt=*static_cast<Attempt*>(raw);
    attempt.answer=attempt.args.Invoke();
}
template<bool Worker> Byte __fastcall Can(const void* move,void* custom,Byte option,const void* params,const void* common,
                                        void* permutations,unsigned* selected,void* refs,Byte flag,unsigned ordinal,Byte jobFlag){
    const Args args{move,custom,option,params,common,permutations,selected,refs,flag,ordinal,jobFlag};
    if(!scopes::searches.Any()&&!frames.Any())return args.Invoke();
    const auto entryError=GetLastError();
    Attempt attempt{scopes::searches.Read(params),args};
    if(attempt.ticket)++callsWithMatchedParams;
    bool observe=Current(attempt.ticket)&&move;
    if(attempt.ticket&&!observe){if(move)++staleAtRater;else ++nullAtRater;}
    if(observe){
        const auto roles=r22_enemy_candidates::ReadInputs(params,attempt.ticket.subject);
        observe=roles.attacker==r22_enemy_candidates::Runner&&roles.defender==r22_enemy_candidates::P2&&roles.setId==attempt.ticket.set;
        if(!observe)++differentPreparedRoles;
    }
    if(observe){
        auto& fact=attempt.evidence;fact.set=attempt.ticket.set;fact.common=ReadCommon(common,permutations,attempt.ticket.subject);
        const auto address=reinterpret_cast<std::uintptr_t>(move);
        fact.authoredReadable=mem::Read(address,fact.move)&&Authored(address,0x68,fact.authoredAttacker)&&Authored(address,0x70,fact.authoredDefender);
        (Worker?jobCandidates:serialCandidates).fetch_add(1,std::memory_order_relaxed);
    }
    SetLastError(entryError);
    frames.Within(observe?&attempt:nullptr,&RunCandidate,&attempt);
    const auto stockError=GetLastError();
    if(observe){
        if(Current(attempt.ticket)&&scopes::searches.Read(params).serial==attempt.ticket.serial){
            attempt.evidence.accepted=attempt.answer!=0;Record(attempt.evidence);
        }else ++bindingLost;
    }
    SetLastError(stockError);return attempt.answer;
}
template<bool Attacker> Byte __fastcall Clip(void* actor,Id sid,const void* move,Byte role){
    const auto stock=nativeClip(actor,sid,move,role);
    if(!frames.Any())return stock;
    const auto stockError=GetLastError();
    const auto* attempt=frames.Current();
    if(attempt&&attempt->args.move==move){
        const auto& person=Attacker?attempt->ticket.subject.enemy:attempt->ticket.subject.partner;
        auto& fact=attempt->evidence;
        const auto body=reinterpret_cast<std::uintptr_t>(actor);
        if((role!=0)==Attacker&&body==person.body&&eval::Actor(person).Matches(body)){
            auto& observation=Attacker?fact.attacker:fact.defender;
            observation={sid,true,stock!=0};
        }else fact.unmatched=true;
    }
    SetLastError(stockError);return stock;
}
inline bool Prepare(std::uintptr_t base){
    if(!base||!frames.Prepare())return false;
    nativeCan=reinterpret_cast<CanFn>(base+Pins[2].rva);
    nativeClip=reinterpret_cast<ClipFn>(base+Pins[5].rva);
    const auto hook=[base](unsigned at,auto native,auto replacement){
        return MH_CreateCallHook(reinterpret_cast<void*>(base+Pins[at].rva),reinterpret_cast<void*>(native),reinterpret_cast<void*>(replacement))==MH_OK;
    };
    if(hook(0,nativeCan,&Can<false>)&&hook(1,nativeCan,&Can<true>)&&hook(3,nativeClip,&Clip<true>)&&hook(4,nativeClip,&Clip<false>)){
        scopes::searches.enabled=true;return true;
    }
    frames.Close();return false;
}
inline std::string Stats(){
    std::array<Bucket,64> copy{};
    AcquireSRWLockShared(&bucketLock);copy=buckets;ReleaseSRWLockShared(&bucketLock);
    std::ostringstream out;
    out<<"{\"qualifiedSearches\":"<<scopes::searches.considered<<",\"sampledSearches\":"<<scopes::searches.sampled
       <<",\"searchesUnavailable\":"<<scopes::searches.capacity<<",\"overlappingSearchAddresses\":"<<scopes::searches.collisions<<",\"serialCandidates\":"<<serialCandidates
       <<",\"jobCandidates\":"<<jobCandidates<<",\"bindingLost\":"<<bindingLost<<",\"unlisted\":"<<unlisted;
    for(unsigned i=0;i<Count;++i)out<<",\""<<Names[i]<<"\":"<<outcomes[i];
    out<<",\"cases\":[";bool first=true;
    for(const auto& bucket:copy){
        if(!bucket.count)continue;
        const auto& e=bucket.evidence;
        if(!first)out<<',';first=false;
        out<<"{\"count\":"<<bucket.count<<",\"outcome\":\""<<Names[e.End()]<<"\",\"set\":\"0x"<<std::hex<<e.set
           <<"\",\"move\":\"0x"<<e.move<<"\",\"authoredAttacker\":\"0x"<<e.authoredAttacker<<"\",\"authoredDefender\":\"0x"<<e.authoredDefender
           <<"\",\"attackerQuery\":\"0x"<<e.attacker.sid<<"\",\"defenderQuery\":\"0x"<<e.defender.sid<<std::dec
           <<"\",\"permutationCount\":\""<<NumberStates[static_cast<unsigned>(e.common.permutations)]
           <<"\",\"commonAttackerRow\":\""<<PointerStates[static_cast<unsigned>(e.common.attackerRow)]
           <<"\",\"commonDefenderRow\":\""<<PointerStates[static_cast<unsigned>(e.common.defenderRow)]
           <<"\",\"commonAttacker\":\""<<r22_enemy_candidates::RoleNames[e.common.attacker]
           <<"\",\"commonDefender\":\""<<r22_enemy_candidates::RoleNames[e.common.defender]
           <<"\",\"authoredReadable\":"<<std::boolalpha<<e.authoredReadable<<",\"attackerChecked\":"<<e.attacker.seen
           <<",\"attackerPassed\":"<<e.attacker.passed<<",\"defenderChecked\":"<<e.defender.seen
           <<",\"defenderPassed\":"<<e.defender.passed<<",\"unmatchedClipArguments\":"<<e.unmatched<<"}";
    }
    out<<"]}";return out.str();
}
}
