#pragma once
#include "player_shot_surface_fields.hpp"
#include "enemy_wound_surface.hpp"
#include "audio_identity.hpp"
#include "tw_player_locator.hpp"
#include <bit>
#include <intrin.h>

namespace standalone::player_shot_surface::effects {
using Ptr=std::uintptr_t;
using Id=std::uint64_t;
namespace ident=r15_audio::identity;
struct Entry {Id group{};float chance{};std::uint32_t padding{};};
struct Pool {int count{};unsigned padding{};const Entry* entries{};};
static_assert(sizeof(Entry)==16&&offsetof(Entry,chance)==8&&sizeof(Pool)==16&&offsetof(Pool,entries)==8);
struct Table {
    std::array<Entry,64> entries{};unsigned count{};
    Id Hash(Id first,Id second,Id sound)const{
        Id hash=0xcbf29ce484222325ULL;
        const auto mix=[&](Id v){for(unsigned i=0;i<8;++i){hash=(hash^static_cast<std::uint8_t>(v))*0x100000001b3ULL;v>>=8;}};
        mix(first);mix(second);mix(sound);mix(count);
        for(unsigned i=0;i<count;++i){mix(entries[i].group);mix(std::bit_cast<std::uint32_t>(entries[i].chance));}
        return hash;
    }
    bool Possible(Id mask)const{
        if(count<64&&(mask>>count))return false;
        for(unsigned i=0;i<count;++i)if((mask&(Id{1}<<i))&&(!entries[i].group||entries[i].chance<=0))return false;
        return true;
    }
    bool Mark(Id group,Id& mask)const{
        for(unsigned i=0;i<count;++i){
            const Id bit=Id{1}<<i;
            if(group&&entries[i].group==group&&entries[i].chance>0&&!(mask&bit)){mask|=bit;return true;}
        }
        return false;
    }
    Table Selected(Id mask)const{
        Table out=*this;
        // The stock loop still consumes one random draw per authored row. Its return lies in [0,1].
        for(unsigned i=0;i<out.count;++i)out.entries[i].chance=(mask&(Id{1}<<i))?2.f:0.f;
        return out;
    }
};
inline bool ReadTable(const Pool* input,Table& table){
    if(!input)return true;
    Pool list{};
    if(!ident::Read(reinterpret_cast<Ptr>(input),list)||list.count<0||list.count>static_cast<int>(table.entries.size())||
       (list.count&&!list.entries))return false;
    table.count=static_cast<unsigned>(list.count);
    for(unsigned i=0;i<table.count;++i){
        const Ptr p=reinterpret_cast<Ptr>(list.entries)+i*sizeof(Entry);
        if(!ident::Read(p,table.entries[i])||!std::isfinite(table.entries[i].chance))return false;
    }
    return true;
}
struct Observation {
    tw_player_locator::detail::BoundFrame heldFrame{};
    Quad heldFace{};
    DecalFields stamp{};
    Id mesh{};const Quad* originalFace{};
    const Fields* expected{}; // Null for a genuine owner callback.
    Ptr manager{};Id tableHash{},selected{};
    const Table* table{};
    std::uint8_t outputs{};bool invalid{};std::array<std::byte,6> reserved{};
    bool Complete()const{
        return !invalid&&(!expected||(outputs==expected->outputs&&selected==expected->selected&&
            (!expected->tableHash||tableHash==expected->tableHash)));
    }
};
inline thread_local Observation* active{};
inline Ptr image{};
using BundleFn=void(__fastcall*)(Ptr,Ptr,Ptr,Ptr,Ptr,Id,const Pool*,Ptr,Ptr,Id,Id,Id,Ptr);
using ParticleFn=void(__fastcall*)(Ptr,Ptr,Ptr,Id,Ptr,Id,Ptr,Ptr,Ptr);
using DecalFn=void(__fastcall*)(Ptr,Id,Id,Ptr,Ptr,float);
inline BundleFn bundle{};
inline ParticleFn particle{};
inline DecalFn decal{};
inline constexpr Ptr ReadWorld=0x133db30,HasParent=0x133e2e0;
inline bool SameStamp(const DecalFields& expected,const DecalFields& native){
    if(!ValidStamp(expected)||!ValidStamp(native)||expected.group!=native.group||expected.size!=native.size||
       expected.point[3]!=native.point[3])return false;
    float residual{},dot{},a{},b{};
    for(unsigned i=0;i<3;++i){const float d=expected.point[i]-native.point[i];residual+=d*d;}
    for(unsigned i=0;i<4;++i){dot+=expected.rotation[i]*native.rotation[i];a+=expected.rotation[i]*expected.rotation[i];b+=native.rotation[i]*native.rotation[i];}
    return residual<=.000001f&&dot*dot>=.99999f*a*b;
}
inline bool ReadStamp(Id group,float size,Ptr frame,DecalFields& value){
    using Parent=bool(__fastcall*)(Ptr);
    using Read=native_join::Body*(__fastcall*)(Ptr,native_join::Body*);
    native_join::Body pose{};
    __try{
        if(!frame||reinterpret_cast<Parent>(image+HasParent)(frame)||
           reinterpret_cast<Read>(image+ReadWorld)(frame,&pose)!=&pose)return false;
        value.group=group;value.size=size;
        std::copy_n(pose.v.begin(),4,value.point.begin());
        std::copy_n(pose.v.begin()+4,4,value.rotation.begin());return ValidStamp(value);
    }__except(NR_FREEZE_FILTER(130, EXCEPTION_EXECUTE_HANDLER)){return false;}
}
inline bool MatchDecal(const Observation& here,const DecalFields& value,Id mesh,const Quad& face){
    return mesh==here.mesh&&here.originalFace&&*here.originalFace==face&&(!here.expected||SameStamp(here.expected->decal,value));
}
inline void __fastcall DecalHook(Ptr manager,Id group,Id mesh,Ptr frame,Ptr face,float size){
    const auto caller=reinterpret_cast<Ptr>(_ReturnAddress());
    if(enemy_wound_surface::Current()||caller==image+0x1b64773){
        const auto saved=GetLastError();
        if(enemy_wound_surface::SubmitDecal(decal,manager,group,mesh,frame,face,size,caller,
                                          reinterpret_cast<Ptr>(_AddressOfReturnAddress())))return;
        SetLastError(saved);
    }
    auto* here=active;
    if(!here||reinterpret_cast<Ptr>(_ReturnAddress())!=image+0x11a5d24){decal(manager,group,mesh,frame,face,size);return;}
    if(here->expected&&!(here->expected->outputs&Decal))return;
    const auto saved=GetLastError();DecalFields value{};Quad tint{};
    const bool valid=ReadStamp(group,size,frame,value)&&ident::Read(face,tint)&&MatchDecal(*here,value,mesh,tint);
    if(here->expected){
        if(!valid||here->manager||!ident::Read(frame,here->heldFrame))here->invalid=true;
        else{here->heldFace=tint;here->manager=manager;here->stamp=value;}
        SetLastError(saved);return;
    }
    SetLastError(saved);decal(manager,group,mesh,frame,face,size);
    if(valid){here->stamp=value;here->outputs|=Decal;}
}
inline bool BundleAllowed(const Observation& here,Id localHash,bool possible){
    if(!here.expected)return true;
    return !here.invalid&&(!(here.expected->outputs&Decal)||here.manager)&&
           (!here.expected->tableHash||(here.expected->tableHash==localHash&&possible));
}
template<class Submit> inline bool Finish(Observation& here,Submit submit){
    if(!here.expected||here.invalid)return false;
    const bool needsStamp=(here.expected->outputs&Decal)!=0;
    if(here.outputs!=(here.expected->outputs&~Decal)||here.selected!=here.expected->selected||
       (here.expected->tableHash&&here.tableHash!=here.expected->tableHash)||(needsStamp&&!here.manager))return false;
    if(needsStamp){submit();here.outputs|=Decal;}
    return here.Complete();
}
inline bool Commit(Observation& here){
    return Finish(here,[&]{
        decal(here.manager,here.stamp.group,here.mesh,reinterpret_cast<Ptr>(&here.heldFrame),
              reinterpret_cast<Ptr>(&here.heldFace),here.stamp.size);
    });
}
inline void ObserveSound(Ptr caller,const void* returned){
    if(caller==0x11a76de&&returned&&active&&active->table)active->outputs|=Sound;
}
inline void __fastcall ParticleHook(Ptr p,Ptr q,Ptr parent,Id group,Ptr opts,Id value,Ptr owner,Ptr target,Ptr detail){
    auto* here=active;
    const auto site=reinterpret_cast<Ptr>(_ReturnAddress())-image;
    const bool interested=here&&here->table&&(site==0x11a7741||site==0x11a779f||site==0x11a7835);
    if(enemy_wound_surface::Current()&&(site==0x11a7741||site==0x11a779f||site==0x11a7835)){
        const enemy_wound_surface::Values authored(opts);
        particle(p,q,parent,group,opts,value,owner,target,detail);
    }else particle(p,q,parent,group,opts,value,owner,target,detail);
    if(!interested||!group)return;
    if(site==0x11a7741)here->outputs|=ParticleA;
    else if(site==0x11a779f)here->outputs|=ParticleB;
    else if(!here->table->Mark(group,here->selected))here->invalid=true;
}
inline void __fastcall BundleHook(Ptr p,Ptr q,Ptr parent,Ptr target,Ptr owner,Id first,const Pool* choices,Ptr direction,
                                  Ptr options,Id setting,Id second,Id sound,Ptr tangent){
    auto* here=active;
    if(!here||reinterpret_cast<Ptr>(_ReturnAddress())!=image+0x11a5ebc){
        bundle(p,q,parent,target,owner,first,choices,direction,options,setting,second,sound,tangent);return;
    }
    Table actual{},forced{};
    const auto saved=GetLastError();
    if(!ReadTable(choices,actual)){
        here->invalid=true;SetLastError(saved);
        if(!here->expected)bundle(p,q,parent,target,owner,first,choices,direction,options,setting,second,sound,tangent);
        return;
    }
    Pool local{};const auto* expected=here->expected;
    here->tableHash=actual.Hash(first,second,sound);
    if(expected){
        if(!BundleAllowed(*here,here->tableHash,actual.Possible(expected->selected))){
            here->invalid=true;SetLastError(saved);return;
        }
        if(!expected->tableHash){SetLastError(saved);return;}
        forced=actual.Selected(expected->selected);
        local={static_cast<int>(forced.count),0,forced.entries.data()};
        if(choices)choices=&local;
        if(!(expected->outputs&ParticleA))first=0;
        if(!(expected->outputs&ParticleB))second=0;
        if(!(expected->outputs&Sound))sound=0;
    }
    here->table=&actual;
    SetLastError(saved);
    __try{bundle(p,q,parent,target,owner,first,choices,direction,options,setting,second,sound,tangent);}
    __finally{here->table=nullptr;}
}
} // namespace standalone::player_shot_surface::effects
