// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "paired_kill_trace.hpp"
#include "native_melee_action.hpp"
#include <optional>

namespace standalone::paired_kill {
// The caller supplies only memory reads. No resolver, definition getter or VM call.
struct Controller : victim_roots::Action {
    U owner{},definition{},resource{},key{};
    std::uint32_t revision{};
    bool operator==(const Controller&)const=default;
};
template<class Read> bool Resident(Controller& c,Read read){
    if(!c.instance)return !c.generation;
    const U at=c.instance+0xe90;
    std::uint32_t generation{},live{};
    return c.generation&&read(c.instance+0x94,generation)&&generation==c.generation&&
        read(at,c.definition)&&c.definition&&read(at+8,c.resource)&&c.resource&&
        read(at+16,c.key)&&c.key&&read(at+0x20,c.revision)&&
        read(c.resource+0x58,live)&&live==c.revision&&read(c.definition,c.name)&&c.name&&
        read(c.instance+0xd18,c.lineage);
}
struct Health {
    U pool{};int hp{-1},mode{-1};float fraction{-1};
    bool operator==(const Health&)const=default;
};
template<class Read> std::optional<Health> Primary(U body,U table,Read read){
    Health h{};U vt{},again{};
    struct Parts {int whole;float fraction;} hp{};
    if(!body||!read(body+0x610,h.pool)||!h.pool||!read(h.pool,vt)||vt!=table||
       !read(h.pool+0x40,hp)||!read(h.pool+0x70,h.mode)||
       !read(body+0x610,again)||again!=h.pool||!read(again,vt)||vt!=table)return {};
    if(hp.whole>=0&&hp.whole<=1000000&&hp.fraction>=0&&hp.fraction<1){
        h.hp=hp.whole;h.fraction=hp.fraction;
    }
    return h;
}
struct Cursor {
    U instance{},sampler{},art{},data{};
    float phase{},seconds{};
    bool operator==(const Cursor&)const=default;
};
// TW layer registry and Method6 state tracks. Only the already selected sampler
// can establish which resident clip actually supplies the clock.
template<class Read,class Bound>
std::optional<Cursor> CursorAt(U body,U clip,Read read,Bound bound){
    U ac{},registry{};unsigned count{},budget=128;
    if(!body||!clip||!read(body+0x1b8,ac)||!ac||!read(ac+0x20,count)||count>64||
       !read(ac+0x28,registry)||!registry)return {};
    std::optional<Cursor> found;
    for(unsigned i=0;i<count;++i){
        U row=registry+i*0x20,layer{},tracks{};unsigned kind{},n{};std::uint8_t enabled{};
        if(!read(row+0x14,enabled))return {};
        if(!enabled)continue;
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
    return found;
}
}
