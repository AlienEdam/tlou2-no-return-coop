#pragma once
#include "r23_enemy_search_scope.hpp"
#include <algorithm>
#include <iomanip>

namespace standalone::r24_enemy_leaf_data {
using Id=std::uint64_t;
namespace mem=native_join::native;
inline constexpr Id AttackType=0x1c2cd41b57d58a6eULL;
// The four distinct external hash keys all name a six-leaf resource whose
// first field says "infected-runner-close-attacks". Only its actual rows distinguish them.
struct AuthoredGroup {Id key;std::array<Id,6> leaves;};
inline constexpr AuthoredGroup Authored[]{
    {0x2a9f27f4a100f192ULL,{0xa660caf10af65bc3ULL,0x0ccc8fdff17e9f1fULL,0xc81ec7315a56e424ULL,0x0677e62a24430d69ULL,0x4f0fbf524eb5cc69ULL,0x7269f88a73286476ULL}},
    {0x744196131dabec8fULL,{0x47e83685417cb440ULL,0x68e865becaa27f24ULL,0xbcb3723ffe2af5a5ULL,0xb3d2439ff4f499d2ULL,0x5ddbc369556b8ed2ULL,0x09fb8fc5557ba51bULL}},
    {0x65e0d86d82e5568fULL,{0xa5f84c606206c2a6ULL,0x41d57fd89e7b8360ULL,0xf2b22bb03d598abdULL,0x6576622a53459674ULL,0xed7e59841bc70ff2ULL,0x6c0eff788a6872a7ULL}},
    {0x25fbb6eb62667a56ULL,{0x6f270fc09dea15abULL,0x41ac240e2760a689ULL,0x52b6502474d3830eULL,0x21199f2a11c993d5ULL,0x2593b8c3d3cb6aefULL,0x86de2152368141ecULL}}
};
enum class Membership:unsigned char {NotObserved,Clear,Included,Changed,Unreadable};
inline constexpr const char* MembershipNames[]{"notObserved","clear","included","changed","unreadable"};
enum class Definition:unsigned char {NoCall,Accepted,Missing,WrongType,AlsoList,Unreadable,Mixed};
inline constexpr const char* DefinitionNames[]{"noTypedCall","stockAccepted","missingRegisteredDefinition","wrongRegisteredType","alsoResolvesAsList","rawUnobserved","changed"};
inline Membership Merge(Membership was,Membership next){
    if(was==Membership::NotObserved||was==next)return next;
    if(was==Membership::Unreadable||next==Membership::Unreadable)return Membership::Unreadable;
    return Membership::Changed;
}
struct Leaf {
    Id id{},rawType{};
    Membership global{},actor{};
    Definition definition{};
    unsigned routes{};
    bool operator==(const Leaf&)const=default;
};
struct Search {
    Id serial{},set{},authoredKey{};
    std::array<Leaf,12> leaves{};
    unsigned count{},groups{},beforeAttacker{7},beforeDefender{7},afterAttacker{7},afterDefender{7};
    bool complete{},gatherSeen{},prepareReturned{},ended{};
    void ReadGroups(std::uintptr_t output,int groupCount,int total){
        gatherSeen=true;complete=false;count=groups=0;authoredKey=0;
        if(!output||groupCount<0||groupCount>64||total<0||total>static_cast<int>(leaves.size()))return;
        for(int group=0;group<groupCount;++group){
            int size{};std::uintptr_t values{};
            if(!mem::Read(output+0x200+4ull*group,size)||size<0||size>total-static_cast<int>(count)||
                !mem::Read(output+8ull*group,values)||(size&&!values))return;
            for(int i=0;i<size;++i){
                Id id{};if(!mem::Read(values+8ull*i,id))return;
                leaves[count++]={id};
            }
        }
        complete=count==static_cast<unsigned>(total);
        groups=static_cast<unsigned>(groupCount);
        if(!complete||groups!=1||count!=6)return;
        for(const auto& band:Authored){
            bool matches=true;
            for(unsigned i=0;i<count;++i)matches&=leaves[i].id==band.leaves[i];
            if(matches){authoredKey=band.key;break;}
        }
    }
    Leaf* Unique(Id id){
        if(!complete||!id)return nullptr;
        Leaf* result=nullptr;
        for(unsigned i=0;i<count;++i)if(leaves[i].id==id){if(result)return nullptr;result=&leaves[i];}
        return result;
    }
    // These memberships are observations at the original getter, not claims
    // that an interpreter branch fired for a specific row at that instant.
    void MarkList(Membership Leaf::*which,std::uintptr_t header,unsigned countOffset,unsigned valuesOffset){
        if(!complete)return;
        std::uint32_t size{};std::uintptr_t values{};
        bool readable=!header||(mem::Read(header+countOffset,size)&&size<=128&&
            (!size||(mem::Read(header+valuesOffset,values)&&values)));
        std::array<Id,128> ids{};
        if(readable&&size)for(unsigned i=0;i<size;++i)if(!mem::Read(values+8ull*i,ids[i])){readable=false;break;}
        for(unsigned i=0;i<count;++i){
            const auto mark=!readable?Membership::Unreadable:
                std::find(ids.begin(),ids.begin()+size,leaves[i].id)!=ids.begin()+size?Membership::Included:Membership::Clear;
            leaves[i].*which=Merge(leaves[i].*which,mark);
        }
    }
};
struct Observation {
    Id set{},authoredKey{};
    Leaf leaf{};
    unsigned attacker{},defender{};
    bool prepared{},searchSelected{};
    bool operator==(const Observation&)const=default;
};
struct Bucket {Observation value;Id count{};};
inline SRWLOCK ledgerLock=SRWLOCK_INIT;
inline std::array<Bucket,128> ledger{};
inline std::atomic<Id> searches{},unreadableGroups{},unlisted{},movedRoles{},prepared{},empty{};
inline void Record(const Search& src,bool searchSelected){
    if(!src.ended)return;
    ++searches;
    if(src.prepareReturned){++prepared;if(src.beforeAttacker!=src.afterAttacker||src.beforeDefender!=src.afterDefender)++movedRoles;}
    if(!src.gatherSeen||!src.complete){++unreadableGroups;return;}
    if(!src.count){++empty;return;}
    if(!TryAcquireSRWLockExclusive(&ledgerLock)){unlisted+=src.count;return;}
    for(unsigned i=0;i<src.count;++i){
        const Observation row{src.set,src.authoredKey,src.leaves[i],src.afterAttacker,src.afterDefender,src.prepareReturned,searchSelected};
        bool found=false;
        for(auto& b:ledger)if(!b.count||b.value==row){b.value=row;++b.count;found=true;break;}
        if(!found)++unlisted;
    }
    ReleaseSRWLockExclusive(&ledgerLock);
}
} // namespace standalone::r24_enemy_leaf_data
