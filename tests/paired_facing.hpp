#pragma once
#include "../src/paired_facing.hpp"
#include <vector>

namespace paired_facing_tests {
inline void Run(){
    using namespace standalone::paired_facing;
    std::array<unsigned char,0x100> descriptor{};
    std::array<unsigned char,0x140> definition{},inlineTracks{};
    std::array<Id,2> alternate{};
    std::array<std::array<unsigned char,0xe0>,2> actors{};
    std::array<std::array<Id,6>,2> tracks{},handles{};
    auto ptr=[](auto& object){return reinterpret_cast<Id>(&object);};
    auto put=[](Id at,const auto& value){std::memcpy(reinterpret_cast<void*>(at),&value,sizeof(value));};
    Descriptor cast{};cast.definition=ptr(definition);
    const Id move=139;
    put(ptr(definition),move);
    for(unsigned i=0;i<2;++i){
        const Id actor=ptr(actors[i]),slot=ptr(handles[i]);
        cast.roles[i]={slot,23+i,0};
        handles[i][1]=actor;
        put(actor+0x80,slot);put(actor+0x94,cast.roles[i].generation);put(actor+0xc0,Id{400+i});
        tracks[i][4]=500+i;put(ptr(definition)+0x68+i*8,ptr(tracks[i]));
        const Id frame=ptr(descriptor)+0x50+0x50*i;
        put(frame,Id{0x7fcccccc7fccccccULL});put(frame+0x20,Rotation{0,0,0,1});put(frame+0x40,i?Rotation{0,1,0,0}:Rotation{0,0,0,1});
    }
    put(ptr(descriptor),cast);
    std::vector<Role> result;
    auto read=[](Id at,auto& val){std::memcpy(&val,reinterpret_cast<const void*>(at),sizeof(val));return true;};
    auto observe=[&](auto rig){
        result.clear();
        Observe(ptr(descriptor),ptr(definition),move,read,rig,
            [&](unsigned i,const Cast& selected,const Role& r){
                Check(i==result.size()&&selected.slot==cast.roles[i].slot,"descriptor order");
                result.push_back(r);
            });
    };
    auto drawn=[&](Id actor,Rotation& q){q=actor==ptr(actors[0])?Rotation{0,1,0,0}:Rotation{0,0,0,-1};return true;};
    observe(drawn);
    Check(result.size()==2&&result[0].entity==400&&result[0].clip==500&&std::abs(result[0].rigYaw)==180&&
          result[0].inputYaw==0&&result[1].rigYaw==0&&std::abs(result[1].inputYaw)==180,"independent ordered rig and input headings");
    alternate[1]=ptr(inlineTracks);put(ptr(definition)+0x120,ptr(alternate));
    put(ptr(inlineTracks)+0x20,Id{900});put(ptr(inlineTracks)+0xc0,Id{901});
    observe(drawn);
    Check(result.size()==2&&result[0].clip==900&&result[1].clip==901,"stock inline role definitions");
    put(ptr(definition)+0x120,Id{});
    std::swap(cast.roles[0],cast.roles[1]);put(ptr(descriptor),cast);
    put(ptr(descriptor)+0x58,Id{3});
    observe(drawn);
    Check(result.size()==2&&result[0].entity==401&&result[0].clip==500&&std::isnan(result[0].inputYaw),"swapped cast and parented input");
    observe([](Id,Rotation&){return false;});
    Check(result.size()==2&&std::isnan(result[0].rigYaw)&&std::abs(result[1].inputYaw)==180,"missing drawn rig");
    observe([&](Id actor,Rotation& q){put(ptr(actors[1])+0x94,99u);return drawn(actor,q);});
    Check(result.empty(),"recycled participant during read");
    put(ptr(actors[1])+0x94,24u);
    cast.roles[2]=cast.roles[0];put(ptr(descriptor),cast);observe(drawn);
    Check(result.empty(),"third performer excluded");
    Check(std::isnan(Heading({0,0,0,0}))&&std::isnan(Heading({.70710678f,0,0,.70710678f})),"invalid or vertical heading");
    std::cout<<"PASS r400 ordered selection captures independent world facings and refuses ambiguous casts\n";
}
}
