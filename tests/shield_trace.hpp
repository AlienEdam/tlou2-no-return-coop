#pragma once
#include "../src/shield_observe.hpp"
#include "../src/shield_file.hpp"
#include <chrono>
#include <iostream>
#include <stdexcept>

namespace shield_tests {
namespace st=standalone::shield_trace;
using st::U;
inline void Require(bool v){if(!v)throw std::runtime_error("shield evidence fixture");}
template<class T> void Set(U p,T x){std::memcpy(reinterpret_cast<void*>(p),&x,sizeof(x));}
inline void Run(){
    std::vector<unsigned char> storage(0x4251000);
    const U base=reinterpret_cast<U>(storage.data());
    const auto saved=st::mem::game;st::mem::game=base;
    const U p=base+0x10000,ctrl=p+0x4000,link=ctrl+0x1000,npc=link+0x1000,other=npc+0x4000;
    const U slots=other+0x4000,info=slots+0x1000,agent=info+0x1000,data=agent+0x1000;
    const U melee=data+0x1000,act=melee+0x1000,def=act+0x2000,bank=def+0x1000;
    const auto setHandle=[&](U at,U actor,unsigned n){
        const auto slot=slots+32*n;
        Set(at,st::mem::Handle{slot,n,0});Set(slot+8,actor);Set(actor+0x94,n);
    };
    Set(p,base+0x2cfc988);Set(p+0xc0,U{5});Set(p+0x3110,ctrl);Set(ctrl,base+0x2d1d550);
    Set(base+0x2d1d550+0x68,base+0xeaa720);Set(base+0x2d1d550+0xa0,base+0xea9e80);
    Set(base+0x2cfc988+0xe98,base+0xec5d60);
    Set(base+0x4250bb0,info);Set(info,base+0x2b35728);Set(base+0x2b35728+0xc8,base+0x3ab4f0);
    Set(npc,base+0x2b9c020);Set(npc+0xc0,U{888});
    Set(base+0x2b9c020+0x110,base+0x304790);Set(base+0x2b9c020+0x1760,base+0x4d22a0);
    Set(base+0x2b9c020+0xe98,base+0x4d1cc0);
    Set(npc+0x1bc8,agent);Set(agent+8,data);
    Require(st::Holder(p).state==st::No&&st::Npc(npc,p).state==st::No);
    setHandle(ctrl+0x130,link,1);setHandle(link+0x250,npc,2);
    const auto copy=storage;
    const auto held=st::Holder(p);
    Require(held.state==st::Yes&&held.id==888&&held.victim.generation==2);
    const auto begin=std::chrono::steady_clock::now();
    for(unsigned i=0;i<100000;++i)Require(st::Holder(p)==held&&st::Npc(npc,p).state==st::No);
    const auto elapsed=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-begin).count();
    Require(copy==storage);
    std::cout<<"PASS r640 physical shield and NPC, 100000 paired reads unchanged, us per pair "<<elapsed/100000.<<'\n';
    Set(npc+0x94,3u);Require(st::Holder(p).state==st::Unknown);
    Set(npc+0x94,2u);Set(ctrl+0x130,U{8});Require(st::Holder(p).state==st::Unknown);
    setHandle(ctrl+0x130,link,1);
    Set(base+0x4082fbb,std::uint8_t{1});Require(st::Npc(npc,p).state==st::Unknown);
    Set(npc+0x2aec,std::uint8_t{8});Require(st::Npc(npc,p).state==st::Yes);
    Set(npc+0x2aec,std::uint8_t{});Set(base+0x4082fbb,std::uint8_t{});
    Set(data+0x28,melee);Set(melee,base+0x2bc2c70);Set(base+0x2bc2c70+0xe8,base+0x623810);
    setHandle(melee+0x18,act,3);Set(act+0xe90,standalone::human_state::native::DefinitionCache{def,bank,1,0,4});
    Set(def,U{444});Require(st::Npc(npc,p).state==st::Unknown);
    Set(bank+0x58,4u);
    for(unsigned bit:{32u,51u}){
        Set(def+0x60,U{1}<<bit);const auto s=st::Npc(npc,p);
        Require(s.state==st::Yes&&s.flag==st::No&&s.action==444);
    }
    Set(data+0x28,U{});const U row=bank+0x1000,pc=row+0x1000;
    Set(p+0x3108,pc);Set(pc,base+0x2d20ff8);Set(pc+0x118,p);setHandle(pc+0x130,act,3);
    Set(act+0x10e8,row);Set(row,base+0x2d1f8e0);Set(row+0x10,act);Set(row+0x40,U{5});
    setHandle(row+0xd0,p,4);setHandle(act+0x1118,npc,2);
    Require(st::Npc(npc,p).state==st::Yes);
    setHandle(act+0x1118,other,5);Require(st::Npc(npc,p).state==st::No);
    Set(base+0x2d1d550+0xa0,U{});Require(st::Holder(p).state==st::Unknown);
    st::mem::game=saved;
    std::cout<<"PASS r640 identity, stale generation, unreadable path, revision, NPC bits and player fallback\n";
    st::Queue<2> q;st::Row r{};r.actor=1;
    Require(q.Push(r));r.actor=2;Require(q.Push(r)&&!q.Push(r));
    Require(q.Take(&r,1)==1&&r.actor==1);Require(q.Push(r));
    Require(q.Take(&r,1)==1&&r.actor==2);Require(q.Take(&r,1)==1&&r.actor==1);
    q.busy.test_and_set();Require(!q.Push(r));q.busy.clear();
    std::cout<<"PASS r640 queue order, wrap, capacity and contention\n";
}
}
