#pragma once
#include "lib/join-run/native_memory.hpp"
#include <optional>

#include <atomic>
namespace standalone::human_state { inline std::atomic<bool> enabled{true}; }

namespace standalone::human_state::native {
namespace mem=native_join::native;
using Ptr=std::uintptr_t;
using Id=std::uint64_t;

// The VM's actor/handle resolvers can mark processes used. Start with the
// already-bound human body. Only the two cover leaves execute retail code.
inline constexpr pin_match::Pin MovementMode{"current cover movement mode",0x1d84f00,130,0x39060cacccdbbb46ULL};
inline constexpr pin_match::Pin CoverRecord{"existing cover handle lookup",0x1c550c0,70,0x560c9e4336d8a5f7ULL};
inline constexpr pin_match::Pin CombatRecord{"current contact combat predicate",0x6ba0c0,228,0x62c827cc3c47d379ULL};
inline constexpr pin_match::Pin ContactClock{"contact clock accessor",0x6b5ef0,92,0xe6eb2edfb75e87a1ULL};
inline constexpr pin_match::Pin StunPredicate{"NPC action controller stun flags",0x601ca0,37,0xc1c57165e01a0e57ULL};
inline bool Method(Ptr table,unsigned offset,Ptr expected){
    Ptr entry{};
    return table&&mem::Read(table+offset,entry)&&entry==expected;
}
template<class R,class... A> bool Invoke(Ptr address,R& result,A... args){
    __try{result=reinterpret_cast<R(__fastcall*)(A...)>(address)(args...);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
inline std::optional<Id> Behavior(Ptr actor){
    Ptr system{},active{},behavior{};Id name{};
    if(!mem::Read(actor+0x2200,system)||!system||!mem::Read(system+0x3d0,active)||!active||
       !mem::Read(active+0x38,behavior)||(behavior&&!mem::Read(behavior+0x20,name)))return {};
    return name;
}
struct Anchor {
    unsigned handle{UINT32_MAX};Id entity{};mem::Handle parent{};
    std::array<float,8> pose{};bool located{};
    const char* reason="record identity unavailable";
};
inline void ReadCoverPose(Ptr base,Ptr record,Ptr table,Anchor& found){
    if(!Method(table,0xc8,base+0x1d79ae0)){found.reason="unrecognized cover position method";return;}
    if(!mem::Read(record+0xd0,found.pose)){found.reason="unreadable cover locator";return;}
    float norm{};for(unsigned i=4;i<8;++i)norm+=found.pose[i]*found.pose[i];
    found.located=std::all_of(found.pose.begin(),found.pose.end(),[](float v){return std::isfinite(v)&&std::abs(v)<=100000.f;})&&std::abs(norm-1.f)<.02f;
    found.reason=found.located?"verified cover locator":"invalid cover locator";
}
inline std::optional<bool> Cover(Ptr base,Ptr actor,Anchor* anchor=nullptr){
    Ptr movement{},record{};unsigned mode{},kind{},handle{},flags{};
    if(!mem::Read(actor+0x1bc0,movement)||!movement||!Invoke(base+MovementMode.rva,mode,movement))return {};
    if(mode==1||mode==2)return false;
    if(!mem::Read(movement+0x7cc,kind))return {};
    if(kind!=2)return false;
    if(!mem::Read(movement+0x7c8,handle))return {};
    if(handle==UINT32_MAX)return false;
    if(!Invoke(base+CoverRecord.rva,record,base+0x939aca0,handle)||(record&&!mem::Read(record+0x70,flags)))return {};
    if(!record||flags)return false;
    if(anchor){
        unsigned current{},kindAgain{};Ptr active{},table{};
        if(mem::Read(record+0x74,current)&&current==handle){
            Anchor found{};found.handle=handle;found.reason="unreadable cover table";
            // The cover-position leaf returns the first half. The stock point
            // transform consumes the adjacent quaternion from this same locator.
            if(mem::Read(record,table))ReadCoverPose(base,record,table,found);
            mem::Handle parent{};
            if(mem::Read(record,table)&&Method(table,0x1a0,base+0x1d7af00)&&mem::Read(record+0xf0,parent)){
                const auto entity=mem::Resolve(parent);
                if(entity&&mem::Read(entity+0xc0,found.entity)&&found.entity&&mem::Resolve(parent)==entity)found.parent=parent;
                else found.entity=0;
            }
            std::array<float,8> again{};
            if(found.located&&(!mem::Read(record+0xd0,again)||again!=found.pose)){
                found.located=false;found.reason="cover locator changed";
            }
            anchor->reason="cover binding changed";
            if(mem::Read(actor+0x1bc0,active)&&active==movement&&mem::Read(active+0x7cc,kindAgain)&&kindAgain==kind&&
               mem::Read(active+0x7c8,current)&&current==handle&&mem::Read(record+0x74,current)&&current==handle)*anchor=found;
        }
    }
    return true;
}
struct Contact {
    Id owner{};std::uint16_t first{},second{};std::uint32_t unused{};
    bool Valid()const{return owner&&first!=UINT16_MAX&&second!=UINT16_MAX;}
    bool Same(const Contact& other)const{return owner==other.owner&&first==other.first&&second==other.second;}
};
inline std::optional<bool> ContactCombat(Ptr base,Ptr node){
    std::int32_t state{};
    if(!mem::Read(node+8,state))return {};
    if(state!=2&&state!=12)return state>2&&state<9&&state!=6;
    mem::Handle handle{};
    if(!mem::Read(node+0x30,handle))return {};
    const auto subject=mem::Resolve(handle);
    if(!subject)return {}; // No clock lookup or process-use mark on a stale contact.
    if(state==2){
        Ptr type{};unsigned index{};Id bits{};
        if(!mem::Read(subject+0x40,type)||!type)return {};
        for(Ptr selector:{0x3db1b18u,0x3db09b8u}){
            if(!mem::Read(base+selector,index)||!mem::Read(type+0x28+8ull*(index/64),bits))return {};
            if(bits&(1ull<<(index%64)))return true;
        }
        return false;
    }
    std::int64_t until{},minimum{},now{};Ptr clock{};
    if(!mem::Read(node+0x618,until)||!mem::Read(base+0x2dcb000,minimum))return {};
    if(until<=minimum)return false;
    if(!mem::Read(subject+0xd0,clock)||!clock||!mem::Read(clock+0x10,now))return {};
    return until>now;
}
inline std::optional<bool> SelectedCombat(Ptr base,Ptr actor){
    Ptr component{},table{},node{};Contact selected{};
    if(!mem::Read(actor+0x3038,component))return {};
    if(!component)return false;
    if(!mem::Read(component,table)||table!=base+0x2b7bbd0||!mem::Read(component+0xc8,selected))return {};
    if(!selected.Valid())return false;
    if(!mem::Read(component+0x280,node))return {};
    // Retail's selected-contact key is (owner, first, second). A new record
    // type or a list in transition is missing evidence, never a new AI query.
    const auto end=component+0x260;
    for(unsigned count=0;node!=end&&count<32;++count){
        std::uint8_t valid{},type{};Contact key{};
        if(!node||!mem::Read(node,table)||!Method(table,0x80,base+0x6ba1d0)||
           !Method(table,0x2a8,base+0x6b6470)||!mem::Read(node+0x75c,valid))return {};
        if(valid&0x80){
            if(!mem::Read(node+0x760,key))return {};
            if(key.Same(selected)){
                if(!Method(table,0,base+0x6b9cd0)||!Method(table,0x70,base+0x6b6300)||!mem::Read(node+0xd0,type))return {};
                if(!(type&2))return false;
                if(!Method(table,0x220,base+CombatRecord.rva)||!Method(table,0x78,base+ContactClock.rva))return {};
                const auto combat=ContactCombat(base,node);
                Contact after{},recordKey{};Ptr current{};
                if(!mem::Read(component+0xc8,after)||!after.Same(selected)||!mem::Read(node+0x760,recordKey)||
                   !recordKey.Same(selected)||!mem::Read(actor+0x3038,current)||current!=component)return {};
                return combat;
            }
        }
        if(!mem::Read(node+0x20,node))return {};
    }
    return node==end?std::optional<bool>{false}:std::nullopt;
}
inline std::optional<bool> Stun(Ptr base,Ptr agent,Ptr data){
    Ptr table{},controller{};unsigned state{},flags{};
    if(!agent||!data||!mem::Read(agent,table)||!Method(table,0x68,base+0x47eab0)||
       !mem::Read(data+0x18,controller)||!controller||!mem::Read(controller,table)||
       !Method(table,0x128,base+StunPredicate.rva)||!mem::Read(controller+0x70,state))return {};
    if(state!=1)return false;
    if(!mem::Read(controller+0x890,flags))return {};
    return (flags&0x181e00)!=0; // The registered query passes false for the optional secondary gate.
}
struct DefinitionCache {
    Ptr definition{},owner{},key{};Id unused{};std::uint32_t revision{};
};
inline std::optional<Id> CachedName(Ptr action){
    const auto address=action+0xe90;
    DefinitionCache before{},after{};std::uint32_t revision{};Id name{};
    if(!mem::Read(address,before)||!before.definition||!before.owner||!before.key||
       !mem::Read(before.owner+0x58,revision)||revision!=before.revision||!mem::Read(before.definition,name)||!name||
       !mem::Read(address,after)||after.definition!=before.definition||after.owner!=before.owner||
       after.key!=before.key||after.revision!=before.revision||
       !mem::Read(before.owner+0x58,revision)||revision!=before.revision)return {};
    return name;
}
inline std::optional<Id> Melee(Ptr base,Ptr actor,Ptr data){
    Ptr table{},controller{};mem::Handle before{},after{};
    if(!data||!mem::Read(actor,table)||!Method(table,0xe90,base+0x4d1c90)||!mem::Read(data+0x28,controller))return {};
    if(!controller)return Id{};
    if(!mem::Read(controller,table)||!Method(table,0xe8,base+0x623810)||!mem::Read(controller+0x18,before))return {};
    if(!before.slot&&!before.generation)return Id{};
    const auto action=mem::Resolve(before);
    if(!action)return {};
    const auto name=CachedName(action);
    if(!mem::Read(controller+0x18,after)||after.slot!=before.slot||after.generation!=before.generation||
       mem::Resolve(after)!=action)return {};
    return name;
}
} // namespace standalone::human_state::native
