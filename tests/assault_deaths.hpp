#pragma once
#include "../src/assault_waves.hpp"

namespace r64_assault_tests {
namespace wave=standalone::assault_waves;
using Id=wave::Id;
struct ScriptEvent {
    alignas(8) std::array<std::uint8_t,0x418> fiber{};
    alignas(8) std::array<std::uint8_t,0x238> process{};
    alignas(8) std::array<std::uint8_t,0x130> local{};
    std::array<Id,2> handle{};

    template<class T,std::size_t N> static void Put(std::array<std::uint8_t,N>& to,std::size_t at,T value){
        std::memcpy(to.data()+at,&value,sizeof(value));
    }
    template<std::size_t N> static void Event(std::array<std::uint8_t,N>& to,std::size_t at,Id id){
        Put(to,at,wave::NpcDied);Put(to,at+0x128,std::int16_t{3});
        Put(to,at+0x28,encounter_start::Box{id,0,7,0});
    }
    ScriptEvent(Id localId,Id heldId){
        Event(local,0,localId);Event(process,0x100,heldId);
        Put(process,0x94,std::uint32_t{9});
        handle[1]=reinterpret_cast<Id>(process.data());
        Put(fiber,0x380,0);Put(fiber,0x18,reinterpret_cast<Id>(local.data()));
    }
    void Held(std::uint32_t generation){
        Put(fiber,0x20,reinterpret_cast<Id>(handle.data()));Put(fiber,0x28,generation);
    }
    Id Address()const{return reinterpret_cast<Id>(fiber.data());}
    Id Read()const{
        return wave::DeathVictim(Address(),[](Id address,auto& value){return native_join::native::Read(address,value);});
    }
};
inline void Units(){
    ScriptEvent f(31386,27976);
    Check(f.Read()==31386,"inline NPC death identifies the subject of the current callback");
    f.Held(9);Check(f.Read()==27976,"live script process owns the active event");
    f.Held(8);Check(f.Read()==31386,"expired generation selects the retail inline event");
    f.Held(9);f.handle[1]=0;Check(f.Read()==31386,"unloaded script process uses the inline event");
    ScriptEvent g(31386,27976);
    ScriptEvent::Put(g.fiber,0x380,1);
    Check(g.Read()==0,"empty nested frame cannot borrow its parent's event");
    ScriptEvent::Put(g.fiber,0x38+0x18,reinterpret_cast<Id>(g.local.data()));
    Check(g.Read()==31386,"top event in a nested script dispatch");
    ScriptEvent::Put(g.local,0,wave::Start);Check(!g.Read(),"unrelated event cannot identify a victim");
    ScriptEvent::Event(g.local,0,31386);ScriptEvent::Put(g.local,0x34,std::uint16_t{2});
    Check(!g.Read(),"integer in place of a symbol cannot identify a victim");
    ScriptEvent::Event(g.local,0,0);Check(!g.Read(),"missing local NPC ID");
    ScriptEvent::Event(g.local,0,31386);ScriptEvent::Put(g.local,0x128,std::int16_t{17});Check(!g.Read(),"invalid event length");
    ScriptEvent::Put(g.fiber,0x380,16);Check(!g.Read(),"invalid script depth");
    ScriptEvent::Put(g.fiber,0x380,-1);Check(!g.Read(),"no active event");
    ScriptEvent h(31386,27976);
    unsigned reads{};
    auto changed=[&](Id address,auto& value){
        if(address==h.Address()+0x380&&++reads==2)ScriptEvent::Put(h.fiber,0x380,-1);
        return native_join::native::Read(address,value);
    };
    Check(!wave::DeathVictim(h.Address(),changed),"changed event frame during the snapshot");
    std::cout<<"PASS r64 local Assault death event identity, nested frames and expired handles\n";
}
}
