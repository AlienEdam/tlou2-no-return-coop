// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "paired_down.hpp"
#include "infected_matcher_program.hpp"
#include "player_dodge_native.hpp"

namespace standalone::paired_down::native {
namespace mem=native_join::native;
using Actor=guest_combat::Actor;
template<class Read> auto Stable(Read read){
    auto first=read();
    if(!first||read()!=first)return decltype(first){};
    return first;
}
// The caller supplies only memory reads. No resolver, definition getter or VM call.
struct Controller : victim_roots::Action {
    U owner{},definition{},resource{},key{};
    std::uint32_t revision{};
    bool operator==(const Controller&)const=default;
};
template<class Read> bool Resident(Controller& c,Read read){
    if(!c.instance)return !c.generation;
    const U at=c.instance+0xe90;
    std::uint32_t generation{},residentRevision{};
    return c.generation&&read(c.instance+0x94,generation)&&generation==c.generation&&
        read(at,c.definition)&&c.definition&&read(at+8,c.resource)&&c.resource&&
        read(at+16,c.key)&&c.key&&read(at+0x20,c.revision)&&
        read(c.resource+0x58,residentRevision)&&residentRevision==c.revision&&read(c.definition,c.name)&&c.name&&
        read(c.instance+0xd18,c.lineage);
}
struct Cursor {
    U instance{},sampler{},art{},data{};
    float phase{},seconds{};
    bool operator==(const Cursor&)const=default;
};
// TW layer registry and Method6 state tracks. Only the already selected sampler
// can establish which resident clip actually supplies the clock.
template<class Read,class Bound>
std::optional<Cursor> CursorAt(U body,U clip,Read read,Bound bound,bool* scanned=nullptr,bool identityOnly=false){
    if(scanned)*scanned=false;
    U ac{},registry{};unsigned count{},budget=128;
    if(!body||!clip||!read(body+0x1b8,ac)||!ac||!read(ac+0x20,count)||count>64||
       !read(ac+0x28,registry)||!registry)return {};
    std::optional<Cursor> found;
    for(unsigned i=0;i<count;++i){
        U row=registry+i*0x20,layer{},tracks{};unsigned kind{},n{};std::uint8_t layerEnabled{};
        if(!read(row+0x14,layerEnabled))return {};
        if(!layerEnabled)continue;
        if(!read(row+8,layer)||!layer||!read(layer+8,kind))return {};
        if(kind!=2)continue;
        if(!read(layer+0x640,n)||n>32||!read(layer+0x638,tracks)||(n&&!tracks))return {};
        for(unsigned j=0;j<n;++j){
            U track{},list{};std::uint16_t size{};
            if(!budget--||!read(tracks+j*8,track)||!track||!read(track+0x12,size)||size>budget||
               !read(track,list)||(size&&!list))return {};
            budget-=size;
            for(unsigned k=0;k<size;++k){
                Cursor c{};U sid{},resolved{};std::uint16_t frames{};float fps{};bool absolute{};
                if(!read(list+k*8,c.instance)||!c.instance||!read(c.instance+0x108,sid))return {};
                if(sid!=clip)continue;
                if(identityOnly&&!found){found=c;continue;}
                if(found||!bound(c,absolute)||!c.sampler||!c.art||!read(c.art+0x18,resolved)||resolved!=clip||
                   !read(c.art+0x38,c.data)||!c.data||!read(c.data+0x22,frames)||frames<2||
                   !read(c.data+0x1c,fps)||!std::isfinite(fps)||fps<12||fps>120)return {};
                if(absolute)c.phase/=float(frames-1);
                if(!std::isfinite(c.phase)||c.phase<0||c.phase>1)return {};
                c.seconds=float(frames-1)/fps;
                found=c;
            }
        }
    }
    if(scanned)*scanned=true;
    return found;
}
inline constexpr auto memoryRead=[](U at,auto& v){return mem::Read(at,v);};
inline std::optional<Controller> Current(const Actor& actor,U body,bool player,bool* seen=nullptr,
                                        const char** failed=nullptr){
    auto read=[&]()->std::optional<Controller>{
        const auto fail=[&](const char* why)->std::optional<Controller>{if(failed)*failed=why;return {};};
        if(!actor.Matches(body))return fail("actor changed before controller read");
        Controller c{};mem::Handle h{};U table{},agent{},data{},method{},owner{};
        if(player){
            if(!mem::Read(body,table)||table!=mem::game+tw_player_locator::PlayerVtable)return fail("player type unavailable");
            if(!mem::Read(body+0x3108,c.owner)||!c.owner)return fail("missing player controller");
            if(!mem::Read(c.owner,table)||table!=mem::game+tw_player_paired::ControllerTable)return fail("wrong player controller type");
            if(!mem::Read(c.owner+0x118,owner)||owner!=body)return fail("player controller owner changed");
            if(!mem::Read(c.owner+0x130,h))return fail("player action handle unreadable");
        }else{
            if(!mem::Read(body,table)||!mem::Read(table+melee_getter::Slot,method)||
               method!=mem::game+melee_getter::NpcGetter)return fail("attacker getter unavailable");
            if(!mem::Read(body+0x1bc8,agent)||!agent)return fail("missing attacker agent");
            if(!mem::Read(agent+8,data)||!data)return fail("missing attacker agent data");
            if(!mem::Read(data+0x28,c.owner)||!c.owner)return fail("missing attacker controller");
            if(!mem::Read(c.owner,table)||!mem::Read(table+0xe8,method)||
               method!=mem::game+melee_getter::NpcControllerAction)return fail("wrong attacker controller type");
            if(!mem::Read(c.owner+0x18,h))return fail("attacker action handle unreadable");
        }
        if(seen)*seen=true;
        if(h.slot||h.generation){
            c.instance=mem::Resolve(h);c.generation=h.generation;
            if(!c.instance)return fail("nonempty action handle unresolved");
            if(!Resident(c,memoryRead))return fail("action generation or definition unavailable");
            if(mem::Resolve(h)!=c.instance)return fail("action handle replaced");
        }
        if(!actor.Matches(body))return fail("actor changed after controller read");
        return c;
    };
    const auto first=read();
    if(!first)return {};
    const auto second=read();
    if(first==second)return first;
    if(second&&failed)*failed="unstable action handle or definition";
    return {};
}
inline std::optional<Cursor> Sample(U body,U clip,bool* scanned=nullptr,std::optional<float> stopPhase={},bool identityOnly=false){
    const auto read=[&](bool& complete){
        return CursorAt(body,clip,memoryRead,[&](Cursor& c,bool& absolute){
            infected_matcher::BoundSample b{};
            if(!infected_matcher::ReadBoundSample(c.instance,b,memoryRead,stopPhase.has_value()))return false;
            c.art=b.art;c.sampler=b.player;c.phase=stopPhase.value_or(b.time);absolute=!stopPhase&&b.absolute;return true;
        },&complete,identityOnly);
    };
    bool a{},b{};
    const auto first=read(a),second=read(b);
    const bool stable=a&&b&&first==second;
    if(scanned)*scanned=stable;
    return stable?first:std::nullopt;
}
}
