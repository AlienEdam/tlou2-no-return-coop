#pragma once
#include "lib/run-join/encounter-start/start_core.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace standalone::wave_roster {
using Id=std::uint64_t;
using Counts=std::array<std::uint8_t,5>;
using encounter_start::Sid;
inline std::size_t Type(Id schema){
    constexpr std::array schemas{Sid("npc-infected-runner"),Sid("npc-infected-stalker"),Sid("npc-infected-clicker"),
                                 Sid("npc-infected-shambler"),Sid("npc-infected-bloater")};
    if(schema==Sid("npc-infected-clicker-armored"))return 2;
    return std::find(schemas.begin(),schemas.end(),schema)-schemas.begin();
}
struct Array {Id data{};std::int32_t count{},capacity{};};
struct Member {Id schema{},options{};};
struct Group {Id intensity{},ordinary{},special{};};
static_assert(sizeof(Array)==16&&sizeof(Member)==16&&sizeof(Group)==24);
struct Candidate {
    Id schema{};std::array<std::int32_t,16> tags{};unsigned count{};bool donor{};
};
// The VM reads the two retail descriptors synchronously to evaluate its own tag
// predicate. The snapshot owns the integers, including on a scene transition.
struct VmMember {
    Member row{};Array options{};std::array<std::int32_t,16> tags{};
    Id Set(const Candidate& c){
        tags=c.tags;options={reinterpret_cast<Id>(tags.data()),static_cast<int>(c.count),-1};
        row={c.schema,c.count?reinterpret_cast<Id>(&options):0};
        return reinterpret_cast<Id>(&row);
    }
};
struct Plan {
    std::vector<Candidate> rows;
    std::size_t next{};
    bool incomplete{};
    Counts seen{};
    template<class Read> void Collect(Id opening,Id groups,Counts wanted,bool donors,Read read){
        rows.clear();next=0;incomplete=false;seen={};
        unsigned budget=4096;
        auto array=[&](Id addr,unsigned cap,std::size_t stride,Array& a){
            return addr&&read(addr,a)&&a.count>=0&&static_cast<unsigned>(a.count)<=cap&&
                (!a.count||(a.data&&a.data<=UINTPTR_MAX-stride*static_cast<unsigned>(a.count)));
        };
        auto collect=[&](Id descriptor,bool donor){
            Array members{};if(!array(descriptor,128,sizeof(Member),members))return false;
            for(int i=0;i<members.count;++i){
                if(!budget)return false;
                --budget;
                Member row{};if(!read(members.data+i*sizeof(Member),row))return false;
                const auto type=Type(row.schema);if(type>=wanted.size()||!wanted[type])continue;
                Candidate c{};c.schema=row.schema;c.donor=donor;
                if(row.options){
                    Array tags{};if(!array(row.options,static_cast<unsigned>(c.tags.size()),sizeof(int),tags))return false;
                    c.count=static_cast<unsigned>(tags.count);
                    for(unsigned j=0;j<c.count;++j)if(!read(tags.data+j*sizeof(int),c.tags[j]))return false;
                }
                if(std::none_of(rows.begin(),rows.end(),[&](const auto& prior){
                    return c.schema==prior.schema&&c.count==prior.count&&c.tags==prior.tags;
                })){
                    if(rows.size()>=128)return false;
                    rows.push_back(c);
                }
                seen[type]=1;
            }
            return true;
        };
        if(!collect(opening,false)){rows.clear();seen={};incomplete=true;return;}
        if(!donors)return;
        const auto openingCount=rows.size();const auto openingSeen=seen;
        auto pool=[&](){
            Array list{};if(!array(groups,32,sizeof(Group),list))return false;
            for(int i=0;i<list.count;++i){
                Group group{};if(!read(list.data+i*sizeof(Group),group))return false;
                for(Id bucket:{group.ordinary,group.special}){
                    if(!bucket)continue;
                    Array choices{};if(!array(bucket,128,sizeof(Id),choices))return false;
                    for(int n=0;n<choices.count;++n){
                        Id roster{};if(!budget||!read(choices.data+n*sizeof(Id),roster))return false;
                        --budget;
                        if(roster!=opening&&!collect(roster,true))return false;
                    }
                }
            }
            return true;
        };
        if(!pool()){rows.resize(openingCount);seen=openingSeen;incomplete=true;}
    }
};
enum class Proof {Ready,MissingSpawner,MissingEnemySet,MissingInfectedSet,MissingLevel,MissingBloaterSet,Unchecked};
constexpr std::array ProofName{"ready","spawner missing","enemy level set unloaded","infected assets unloaded",
                               "infected spawner level unloaded","bloater package unloaded","residency unverified"};
template<class Set,class Level,class Exists>
Proof Resident(std::size_t type,Id spawner,Set loaded,Level level,Exists exists){
    if(type>=5||!spawner||!exists(spawner))return Proof::MissingSpawner;
    if(!loaded(Sid("t2r-lvl-wave-manager-enemy-npcs")))return Proof::MissingEnemySet;
    if(!loaded(Sid("t2r-infected-all-rogue")))return Proof::MissingInfectedSet;
    if(!level(Sid("t2r-infected-enemies-multispawners")))return Proof::MissingLevel;
    if(type==4&&!loaded(Sid("npc-infected-bloater")))return Proof::MissingBloaterSet;
    return Proof::Ready;
}
}
