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
    Set(npc+0x80,slots+64);Set(slots+72,npc);
    const auto copy=storage;
    const auto held=st::Holder(p);
    Require(held.state==st::Yes&&held.id==888&&held.victim.generation==2);
    const auto begin=std::chrono::steady_clock::now();
    for(unsigned i=0;i<100000;++i)Require(st::Holder(p)==held&&st::Npc(npc,p).state==st::No);
    const auto elapsed=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-begin).count();
    Require(copy==storage);
    std::cout<<"PASS r640 physical shield and NPC, 100000 paired reads unchanged, us per pair "<<elapsed/100000.<<'\n';
    Set(npc,base+standalone::r20_off_guard::InfectedTable);
    Require(st::Holder(p).family==1&&st::Holder(p).state==st::Yes);
    Set(npc+0x2aec,std::uint8_t{8});Require(st::Npc(npc,p).flag==st::Unknown);
    Set(npc+0x2aec,std::uint8_t{});
    Set(npc+0x610,bank);Set(bank,base+standalone::guest_combat::HealthVtable);Set(bank+0x4c,100);
    Require(st::Holder(p).zero==st::Yes&&st::Holder(p).state==st::Yes);
    Set(npc+12,std::uint8_t{1});Require(st::Holder(p).inner==st::Retired&&st::Holder(p).state==st::Unknown);
    Set(npc+12,std::uint8_t{});Set(slots+72,U{});Require(st::Holder(p).inner==st::Vacant);
    Set(slots+72,other);Set(other+0x94,3u);Require(st::Holder(p).inner==st::Reused);
    Set(other,base+standalone::r20_off_guard::InfectedTable);Set(other+0x94,2u);Set(other+0xc0,U{888});
    Require(st::Holder(p).state==st::Unknown);
    Set(other+0x80,slots+64);Require(st::Holder(p).state==st::Yes&&st::Holder(p).victim.live==other);
    Set(slots+72,npc);Set(npc,base+0x2b9c020);Set(npc+0x610,U{});
    Require(st::Holder(p).family==2);
    std::cout<<"PASS r654 infected link, zero HP, retirement, vacancy, reuse and relocation\n";
    st::enabled=true;st::scope=11;st::detailUntil=UINT64_MAX;
    std::array<float,8> original{9,2,3,1,0,0,0,1},replacement{1,2,3,1,0,0,0,1};
    unsigned calls{};
    for(unsigned kind=0;kind<=8;++kind){
        standalone::tw_player_root_commit::Frame frame{};frame.local.v=original;
        const void* arg=kind?static_cast<const void*>(original.data()):&frame;
        const auto issue=[&](const void* value){
            st::Call call(npc,kind,value);
            Require(GetLastError()==123&&value==arg);++calls;SetLastError(456);call.End();return U{99};
        };
        SetLastError(123);const bool current=false;
        Require(issue(current?replacement.data():arg)==99&&GetLastError()==456);
        st::Row pair[2];Require(st::queue.Take(pair,2)==2&&pair[0].a==pair[1].a&&pair[1].kind==st::Returned);
        Require(pair[0].flags%16==kind&&pair[0].positions[0][0]==9&&(pair[0].present&15)==(kind==3||kind==4?4u:kind>=5&&kind<=7?3u:8u));
    }
    Require(calls==9);
    st::Call gun(npc,0,nullptr,"gun attempt");Set(npc+0x94,3u);gun.End();st::Row result[2];
    Require(st::queue.Take(result,2)==1&&result[0].kind==st::Gun);
    st::enabled=false;st::scope=0;
    std::cout<<"PASS r640 final arguments, rotation, fallback, order, last error and changed shooter\n";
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
    st::Row action{};Set(act+0xd18,standalone::victim_roots::Lineage{55,4,7});st::Controller(action,p);
    Require(action.d==444&&action.f==55&&action.e==(U{4}<<32|3)&&(action.g&16));
    std::cout<<"PASS r654 resident action name, lineage step and physical role\n";
    setHandle(act+0x1118,other,5);Require(st::Npc(npc,p).state==st::No);
    for(U slot:{U{},other}){
        Set(slots+40,slot);Set(slots+104,slot);
        Require(st::Holder(p).state==st::Unknown&&st::Gone(st::Holder(p).outer));
        Require(st::Npc(npc,p).state==st::Unknown&&st::Npc<true>(npc,p).state==st::No);
    }
    Set(slots+40,link);Set(slots+104,act);Set(act+12,std::uint8_t{1});
    Require(st::Npc<true>(npc,p).state==st::Unknown);Set(act+12,std::uint8_t{});
    Set(base+0x2d1d550+0xa0,U{});Require(st::Holder(p).state==st::Unknown);
    st::mem::game=saved;
    std::cout<<"PASS r640 identity, stale generation, unreadable path, revision, NPC bits and player fallback\n";
    const auto oldWritten=st::written.load(),oldLost=st::diskLost.load();
    const auto oldError=st::ioError.exchange(0);
    const auto oldStage=st::lostByKind[st::Stage].load();
    for(unsigned mode=0;mode<3;++mode){
        st::Sink sink;
        sink.file=CreateFileW(L"NUL",GENERIC_WRITE,FILE_SHARE_WRITE|FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
        Require(sink.file!=INVALID_HANDLE_VALUE);
        sink.limit=5*sizeof(st::Row);
        sink.Checkpoint(false);
        st::Row sampleRow{};sampleRow.kind=st::Stage;
        sink.Save(sampleRow);
        if(mode==0)sink.Checkpoint(false);else sink.Save(sampleRow);
        if(mode==1)sink.Save(sampleRow);else sink.Checkpoint(false);
        Require(sink.capped&&!sink.closed);
        sink.Checkpoint(true);
        Require(st::ioError==ERROR_DISK_FULL&&sink.closed&&sink.bytes==sink.limit&&!sink.count);
        sink.Checkpoint(false);sink.Checkpoint(true);sink.Save(sampleRow);
        Require(sink.bytes==sink.limit&&!sink.count&&st::diskLost==oldLost+1+(mode==1));
        Require(st::lostByKind[st::Stage]==oldStage+1+(mode==1));
        st::lostByKind[st::Stage]=oldStage;
        st::ioError=0;st::diskLost=oldLost;st::written=oldWritten;
    }
    st::ioError=oldError;
    std::cout<<"PASS r645 shield timed and buffered writes reserve one final checkpoint and stop at cap\n";
    st::Queue<4> reserved;st::Row detail{};detail.kind=st::Writer;
    const auto refused=st::full.load(),busy=st::contention.load();
    Require(reserved.Push(detail)&&reserved.Push(detail)&&reserved.Push(detail)&&!reserved.Push(detail));
    detail.kind=st::Player;Require(reserved.Push(detail)&&st::full==refused+1&&st::contention==busy);
    st::Queue<2> q;st::Row r{};r.actor=1;
    Require(q.Push(r));r.actor=2;Require(q.Push(r)&&!q.Push(r));
    Require(q.Take(&r,1)==1&&r.actor==1);Require(q.Push(r));
    Require(q.Take(&r,1)==1&&r.actor==2);Require(q.Take(&r,1)==1&&r.actor==1);
    q.busy.test_and_set();Require(!q.Push(r));q.busy.clear();
    Require(st::contention==busy+1);
    std::cout<<"PASS r654 queue reserve and split contention counters\n";
    std::cout<<"PASS r640 queue order, wrap, capacity and contention\n";
}
}
