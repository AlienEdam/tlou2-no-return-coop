#pragma once
#include "audio_identity.hpp"
#include "breakable_glass.hpp"
#include <cstddef>

namespace standalone::breakables::geometry {
namespace identity=r15_audio::identity;
using Ptr=std::uintptr_t;
using identity::Read;
inline constexpr unsigned Stride=0x110;
struct Group {Ptr address{},bodies{};std::uint32_t count{};};
inline Group Bodies(Ptr owner){
    Group g;Ptr back{};
    if(!owner||!Read(owner+0x258,g.address)||!g.address||!Read(g.address+8,back)||back!=owner||
       !Read(g.address+0x14,g.count)||!g.count||g.count>65536||
       !Read(g.address+0x60,g.bodies)||!g.bodies||g.bodies>UINTPTR_MAX-Ptr(g.count)*Stride)return {};
    return g;
}
template<class Joint> bool Identify(Ptr rigid,Key& key,Joint joint){
    Ptr group{},owner{};
    if(!rigid||!Read(rigid+0x68,owner)||!owner||!Read(rigid+0x70,group))return false;
    const auto g=Bodies(owner);
    if(!g.bodies||g.address!=group||rigid<g.bodies)return false;
    const auto delta=rigid-g.bodies;
    if(delta%Stride||delta/Stride>=g.count||!Read(owner+0xc0,key.object)||!key.object||
       !Read(owner+0x48,key.type)||!key.type||!joint(rigid,key.joint))return false;
    key.slot=static_cast<std::uint32_t>(delta/Stride);return true;
}
template<class Lookup,class Joint> Ptr Resolve(const Key& key,Lookup lookup,Joint joint){
    const Ptr owner=lookup(key.object);
    const auto g=Bodies(owner);
    if(key.slot>=g.count)return 0;
    const auto rigid=g.bodies+Ptr(key.slot)*Stride;
    Key actual;
    return Identify(rigid,actual,joint)&&actual==key?rigid:0;
}
// Stock keeps the currently attached child indices at [+8], with their count at [+1a].
// The child ordering may differ after swap-removal. Mix each distinct asset slot independently.
inline Id PieceHash(unsigned slot){
    Id v=slot+0x9e3779b97f4a7c15ULL;
    v=(v^(v>>30))*0xbf58476d1ce4e5b9ULL;v=(v^(v>>27))*0x94d049bb133111ebULL;
    return v^(v>>31);
}
inline Id Snapshot(Ptr rigid,std::vector<std::uint16_t>* attached){
    std::uint32_t flags{},capacity{};Ptr data{},indices{},group{};
    if(!rigid||!Read(rigid+0xc8,flags))return 0;
    if(flags&0x100000)return Collapsed;
    std::uint16_t count{};
    if(!Read(rigid+0xd8,data)||!data||!Read(data+0x1a,count)||!Read(data+8,indices)||(count&&!indices)||
       !Read(rigid+0x70,group)||!group||!Read(group+0x14,capacity)||count>capacity)return 0;
    Id hash=PieceHash(65536u+count);
    for(unsigned i=0;i<count;++i){
        std::int16_t index{};
        if(!Read(indices+2u*i,index)||index<0||static_cast<unsigned>(index)>=capacity)return 0;
        if(attached)attached->push_back(static_cast<std::uint16_t>(index));
        hash+=PieceHash(static_cast<unsigned>(index));
    }
    return hash|StateBit;
}
inline Id State(Ptr rigid){return Snapshot(rigid,nullptr);}
inline int Attached(Ptr rigid,const Pieces& lost){
    std::vector<std::uint16_t> slots;
    if(!Snapshot(rigid,&slots))return -1;
    return std::any_of(slots.begin(),slots.end(),[&](auto slot){return lost.Contains(slot);})?1:0;
}
struct alignas(16) NativeImpact {
    std::array<float,4> point{},direction{};
    float magnitude{};
    std::uint32_t flags{};
    std::array<std::uint8_t,8> unused{};
    std::array<float,5> response{};
    std::uint8_t tag{0xff};
    std::array<std::uint8_t,11> tail{};
};
static_assert(sizeof(NativeImpact)==0x50&&offsetof(NativeImpact,magnitude)==0x20&&
    offsetof(NativeImpact,response)==0x30&&offsetof(NativeImpact,tag)==0x44);
}
