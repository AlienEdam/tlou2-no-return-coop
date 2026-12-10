#pragma once
// Player clip-table and named feather mask resolution for the pinned No Return game.
// Layout and the four animation entry points follow Twelve Weeks (GPL-3.0).
#include "../../../pin_match.hpp"
#include <Windows.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>
#include "anim_census_core.hpp"

namespace nr_player_assets {
using Lookup=void*(__fastcall*)(std::uintptr_t,void*,std::uint64_t);
using Entry=std::uintptr_t(__fastcall*)(std::uintptr_t,std::uint32_t);
using Register=std::uint32_t(__fastcall*)(std::uintptr_t,std::uint64_t,std::uintptr_t);
using Factors=float(__fastcall*)(std::uintptr_t,std::uintptr_t,int,float,std::uint64_t*,std::uint64_t*,float);
struct Functions {std::uintptr_t table{};Lookup lookup{};Entry entry{};Register login{};Factors derive{};};
inline Functions engine{};
inline constexpr std::uintptr_t TableLookup=0x167e1f0,MaskTable=0x84f8520,GetEntry=0x14f1ac0,
    Login=0x14f1fc0,Derive=0x14f1110;
inline constexpr std::uint32_t Invalid=0xffffffffu;
inline std::atomic<std::uint64_t> clipResolved{},maskNamed{},maskPrepared{},maskDrawn{},maskMisses{};
template<class T> inline bool Read(std::uintptr_t address,T& out){
    if(address<0x10000)return false;
    __try{std::memcpy(&out,reinterpret_cast<const void*>(address),sizeof(out));return true;}
    __except(NR_FREEZE_FILTER(26, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline void Configure(std::uintptr_t base){
    const bool verified=base&&::standalone::pin_match::Matches(base,{"mask table lookup",TableLookup,40,0xb7d35cef2a1c9b41ull})&&
        ::standalone::pin_match::Matches(base,{"mask entry",GetEntry,40,0x5eef20129a2e857dull})&&
        ::standalone::pin_match::Matches(base,{"mask login",Login,40,0xd72c25a9ddc8a730ull})&&
        ::standalone::pin_match::Matches(base,{"mask factors",Derive,40,0xf121838a94956687ull});
    engine=verified?Functions{base+MaskTable,reinterpret_cast<Lookup>(base+TableLookup),reinterpret_cast<Entry>(base+GetEntry),
        reinterpret_cast<Register>(base+Login),reinterpret_cast<Factors>(base+Derive)}:Functions{};
}
inline bool Rig(std::uintptr_t actor,std::uintptr_t& instance,std::uintptr_t& skel){
    return Read(actor+0x1c0,instance)&&instance>=0x10000&&Read(instance+0x28,skel)&&skel>=0x10000;
}
inline std::uintptr_t BaseTable(std::uintptr_t actor,std::uintptr_t jobSkeleton){
    std::uintptr_t instance{},skeleton{},control{},entries{};std::uint32_t count{};
    if(!Rig(actor,instance,skeleton)||jobSkeleton!=skeleton||!Read(actor+0x1b8,control)||control<0x10000
        ||!Read(control+0x20,count)||count>128||!Read(control+0x28,entries)||entries<0x10000)return 0;
    for(unsigned k=0;k<count;++k){
        const auto entry=entries+32ull*k;std::uint64_t name{};std::uintptr_t layer{},table{};
        if(Read(entry,name)&&name==0x9a7ce19baa54c278ull&&Read(entry+8,layer)&&layer>=0x10000
            &&Read(layer+0x10,table)&&table>=0x10000)return table;
    }
    return 0;
}
inline std::uintptr_t Clip(std::uintptr_t table,std::uint64_t name,bool* rejectedCandidate=nullptr,std::uintptr_t* observed=nullptr){
    if(!engine.lookup||!table||!name)return 0;
    alignas(16) unsigned char result[32]{};
    __try{engine.lookup(table,result,name);}
    __except(NR_FREEZE_FILTER(27, EXCEPTION_EXECUTE_HANDLER)){return 0;}
    std::uintptr_t asset{};std::memcpy(&asset,result+16,sizeof(asset));std::uint64_t found{};
    if(observed)*observed=asset;
    if(asset<0x10000)return 0;
    if(!Read(asset+0x18,found)||found!=name){
        if(rejectedCandidate)*rejectedCandidate=true;
        return 0;
    }
    ++clipResolved;return asset;
}
struct LayerTables {
    std::array<std::uintptr_t,32> tables{};
    unsigned count{};
    bool read{},readable{},bounded{};
    void Capture(std::uintptr_t actor,std::uintptr_t jobSkeleton,std::uintptr_t base){
        read=true;
        std::uintptr_t instance{},skel{},control{},entries{},tableType{};
        std::uint32_t layers{};
        if(!base||!Rig(actor,instance,skel)||skel!=jobSkeleton||!Read(base,tableType)||!tableType||
           !Read(actor+0x1b8,control)||!control||!Read(control+0x20,layers)||layers>128||
           !Read(control+0x28,entries)||!entries)return;
        readable=true;
        for(unsigned i=0;i<layers;++i){
            if(count==tables.size()){bounded=true;break;}
            std::uintptr_t layer{},table{},type{};
            if(!Read(entries+32ull*i+8,layer)||!layer||!Read(layer+0x10,table)||!table||table==base||
               !Read(table,type)||type!=tableType||std::find(tables.begin(),tables.begin()+count,table)!=tables.begin()+count)continue;
            tables[count++]=table;
        }
    }
};
inline std::uint64_t Name(std::uint32_t index,std::uint32_t rig){
    if(!engine.entry||!rig||index==Invalid)return 0;
    std::uintptr_t entry{};__try{entry=engine.entry(engine.table,index);}
    __except(NR_FREEZE_FILTER(28, EXCEPTION_EXECUTE_HANDLER)){return 0;}
    std::uint32_t skeleton{};std::uint64_t sid{};
    return entry>=0x10000&&Read(entry,skeleton)&&skeleton==rig&&Read(entry+8,sid)?sid:0;
}
inline bool NameMasks(std::uint32_t* list,unsigned count,std::uint32_t rig){
    using namespace nr_census;
    for(unsigned i=0;i<count;){const auto size=CmdSize(list[i]);if(!size||size>count-i)return false;
        if(CmdOp(list[i])==OpFeather){
            if(size!=12)return false;const auto id=Name(list[i+10],rig);if(!id)return false;
            std::memcpy(list+i+10,&id,8);++maskNamed;
        }
        i+=size;
    }
    return true;
}

// A job requests a name. The game's player-frame callback registers it on the actual remote actor.
// Only stable names and local registry indices are cached. Channel factors are recreated per job.
struct Mask {std::uint64_t name{},retry{};std::uint32_t index{Invalid};};
struct MaskBinding {
    SRWLOCK maskLock=SRWLOCK_INIT;
    std::uintptr_t boundActor{},boundSkel{},boundInstance{};
    std::uint32_t boundGeneration{};
    std::array<Mask,128> masks{};
    unsigned nextMask{},serviceCursor{};
};
inline std::array<MaskBinding,34> maskBindings{};
inline void Service(std::uintptr_t actor,unsigned actorSlot=33){
    auto& [maskLock,boundActor,boundSkel,boundInstance,boundGeneration,masks,nextMask,serviceCursor]=maskBindings[actorSlot];
    if(!engine.login)return;
    std::uintptr_t instance{},skel{};std::uint32_t rig{},generation{};
    if(!actor||!Rig(actor,instance,skel)||!Read(skel+0x34,rig)||!Read(actor+0x94,generation)||!generation)actor=0;
    const auto now=GetTickCount64();
    for(unsigned pass=0;pass<4;++pass){
        AcquireSRWLockExclusive(&maskLock);
        if(actor!=boundActor||instance!=boundInstance||skel!=boundSkel||generation!=boundGeneration){
            masks={};nextMask=serviceCursor=0;boundActor=actor;boundInstance=instance;boundSkel=skel;boundGeneration=generation;
        }
        std::uint64_t name{};unsigned slot{};
        if(actor)for(unsigned j=0;j<masks.size();++j){
            slot=(serviceCursor+j)%static_cast<unsigned>(masks.size());auto& entry=masks[slot];
            if(entry.name&&entry.index==Invalid&&now>=entry.retry){
                name=entry.name;entry.retry=now+1000;serviceCursor=slot+1;break;
            }
        }
        ReleaseSRWLockExclusive(&maskLock);if(!name)break;
        std::uint32_t index=Invalid;
        __try{index=engine.login(engine.table,name,instance);}
        __except(NR_FREEZE_FILTER(29, EXCEPTION_EXECUTE_HANDLER)){index=Invalid;}
        if(index==Invalid||Name(index,rig)!=name)continue;
        AcquireSRWLockExclusive(&maskLock);
        if(boundActor==actor&&boundSkel==skel&&boundInstance==instance&&boundGeneration==generation&&masks[slot].name==name){
            masks[slot].index=index;++maskPrepared;
        }
        ReleaseSRWLockExclusive(&maskLock);
    }
}
inline bool Materialize(std::uintptr_t actor,std::uintptr_t skel,std::uint32_t rig,std::uint32_t* d,unsigned actorSlot=33){
    auto& [maskLock,boundActor,boundSkel,boundInstance,boundGeneration,masks,nextMask,serviceCursor]=maskBindings[actorSlot];
    std::uint64_t name{};std::memcpy(&name,d+10,8);
    if(!engine.derive||!name||!TryAcquireSRWLockExclusive(&maskLock))return false;
    std::uint32_t index=Invalid;unsigned slot=0;
    if(actor==boundActor&&skel==boundSkel){
        for(;slot<masks.size();++slot)if(masks[slot].name==name)break;
        if(slot==masks.size()){slot=nextMask++%static_cast<unsigned>(masks.size());masks[slot]={name,0,Invalid};}
        index=masks[slot].index;
    }
    ReleaseSRWLockExclusive(&maskLock);
    if(index==Invalid){++maskMisses;return false;}
    if(Name(index,rig)!=name){
        if(TryAcquireSRWLockExclusive(&maskLock)){
            if(actor==boundActor&&skel==boundSkel&&masks[slot].name==name)masks[slot]={name,0,Invalid};
            ReleaseSRWLockExclusive(&maskLock);
        }
        ++maskMisses;return false;
    }
    std::uint64_t factors{},counts{};
    __try{engine.derive(engine.table,skel,static_cast<int>(index),1.f,&factors,&counts,1.f);}
    __except(NR_FREEZE_FILTER(30, EXCEPTION_EXECUTE_HANDLER)){return false;}
    if(!factors||!counts)return false;
    std::memcpy(d+6,&counts,8);std::memcpy(d+8,&factors,8);d[10]=index;d[11]=0;++maskDrawn;return true;
}
}
