#pragma once
#include "grapple_rescue_selection.hpp"
#include "guest_hit_owners.hpp"

namespace standalone::grapple_rescue {
using Actor=guest_combat::Actor;
struct Cast {
    std::array<Actor,3> actor{};
    std::array<Id,3> body{};
    bool operator==(const Cast&) const=default;
    bool Bound(bool localVictim) const{
        if(!body[0]||!body[1]||!body[2]||body[0]==body[1]||body[0]==body[2]||body[1]==body[2])return false;
        if(!SameActor(mem::Seat(0),actor[localVictim?1:0].handle)||!SameActor(mem::Seat(1),actor[localVictim?0:1].handle))return false;
        for(unsigned i=0;i<body.size();++i)if(!actor[i].id||!actor[i].Matches(body[i]))return false;
        return true;
    }
    std::array<Id,3> Ids() const{return {actor[0].id,actor[1].id,actor[2].id};}
    std::array<unsigned,3> Gens() const{return {actor[0].handle.generation,actor[1].handle.generation,actor[2].handle.generation};}
};
struct NativeSync {Id scope{},through{};Attempt id{};Cast cast{};Family family{Family::Knife};bool reverse{};unsigned entryGeneration{};};
inline std::atomic<std::shared_ptr<const NativeSync>> nativeSync,observerSync;

// Only a committed cooperative intro owns a victim. Stock may move the entry
// between its constructor and its event, so compare its generation and move.
inline Id VictimRowParameters(const NativeSync& owner,Id action,Id row){
    unsigned generation{},count{};
    Id definition{},move{},module{},list{},rows{},parameters{};
    std::uint8_t type{};
    if(!owner.entryGeneration||!action||!row||
       !mem::Read(action+0x94,generation)||generation!=owner.entryGeneration||
       !mem::Read(action+0xe90,definition)||!definition||!mem::Read(definition,move)||
       move!=owner.id.grab.Stock(owner.family).entry||
       !mem::Read(definition+8,module)||module!=Symbol("buddy-melee-struggle-saves")||
       !mem::Read(definition+0xb0,list)||!list||!mem::Read(list,count)||count<6||
       !mem::Read(list+8,rows)||!rows||row!=rows+4*0x38||
       !mem::Read(row+0x10,type)||type!=109||!mem::Read(row+0x28,parameters))return 0;
    return parameters;
}

inline bool CurrentVictimCast(const NativeSync& owner,Id action,Id scope){
    if(owner.scope!=scope||GetTickCount64()>owner.through)return false;
    auto cast=owner.cast;
    for(unsigned i=0;i<cast.body.size();++i)cast.body[i]=mem::Resolve(cast.actor[i].handle);
    std::array<mem::Handle,4> roles{};
    return cast.Bound(!owner.reverse)&&mem::Read(action+0x1108,roles)&&
        SameActor(roles[0],cast.actor[0].handle)&&SameActor(roles[1],cast.actor[2].handle)&&
        !roles[2].slot&&!roles[2].generation&&!roles[3].slot&&!roles[3].generation;
}

// The stock row evaluates its actor-name program, then resolves that name
// before preparing the participant list. Only its caller-owned result changes.
inline void BindVictimSymbol(Id& name,Id function,const Id* arguments,Id scope){
    if(name!=Symbol("player")||!arguments)return;
    const auto owner=nativeSync.load();
    if(!owner||owner->cast.actor[1].id==name)return;
    std::array<Id,2> source{};
    if(!mem::Read(reinterpret_cast<Id>(arguments+10),source))return;
    const auto parameters=VictimRowParameters(*owner,source[0],source[1]);
    Id program{};
    if(parameters&&function&&mem::Read(parameters+0x18,program)&&program==function&&
       CurrentVictimCast(*owner,source[0],scope)&&nativeSync.load()==owner)
        name=owner->cast.actor[1].id;
}

// The stock participant search can yield. Confirm the performer again at
// its constructor boundary, including when the symbol lookup failed.
inline bool VictimCommitMatches(const NativeSync& owner,Id action,Id row,void* args,Id scope){
    Id definition{},name{},module{};
    mem::Handle performer{};
    const auto descriptor=reinterpret_cast<Id>(args);
    return descriptor&&VictimRowParameters(owner,action,row)&&CurrentVictimCast(owner,action,scope)&&
        mem::Read(descriptor,definition)&&definition&&mem::Read(definition,name)&&
        name==owner.id.grab.Stock(owner.family).victim&&mem::Read(definition+8,module)&&
        module==Symbol("buddy-melee-struggle-saves")&&mem::Read(descriptor+8,performer)&&
        SameActor(performer,owner.cast.actor[1].handle);
}
}
