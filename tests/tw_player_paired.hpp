#pragma once
#include "../src/tw_player_paired.hpp"
#include <stdexcept>

namespace tw_player_paired_tests {
namespace paired=standalone::tw_player_paired;
using paired::State;
inline void Require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
template<class T> inline std::uintptr_t Address(T& value){return reinterpret_cast<std::uintptr_t>(&value);}
template<class T> inline void Put(std::uintptr_t addr,const T& value){std::memcpy(reinterpret_cast<void*>(addr),&value,sizeof value);}
struct Fixture {
    static constexpr std::uintptr_t base=0x140000000ULL;
    alignas(16) std::array<std::byte,0x3150> player{};
    alignas(16) std::array<std::byte,0x170> controller{};
    alignas(16) std::array<std::byte,0x1120> action{};
    alignas(16) std::array<std::byte,0x210> self{},other{},npc{};
    std::array<std::uintptr_t,2> actionHandle{},playerHandle{},npcHandle{};
    Fixture(){
        const auto me=Address(player),enemy=Address(npc),combat=Address(controller),instance=Address(action);
        Put(me,base+standalone::tw_player_locator::PlayerVtable);
        Put(me+0x94,31u);Put(me+0xc0,std::uint64_t{51});
        Put(combat,base+paired::ControllerTable);Put(combat+0x118,me);
        Put(instance+0x94,43u);
        Put(enemy+0x94,39u);Put(enemy+0xc0,std::uint64_t{57});
        actionHandle[1]=instance;playerHandle[1]=me;npcHandle[1]=enemy;
        Put(Address(self),base+paired::PlayerRow);Put(Address(self)+0x10,instance);
        Put(Address(self)+0x40,std::uint64_t{51});Put(Address(self)+0xd0,Address(playerHandle));Put(Address(self)+0xd8,31u);
        Put(Address(other),base+paired::CharacterRow);Put(Address(other)+0x10,instance);
        Put(Address(other)+0x40,std::uint64_t{57});Put(Address(other)+0x1c0,Address(npcHandle));Put(Address(other)+0x1c8,39u);
    }
    State Read(){return paired::Classify(base,Address(player));}
};
inline void Units(){
    Fixture f;
    const auto me=Address(f.player),ctrl=Address(f.controller),action=Address(f.action),self=Address(f.self),other=Address(f.other);
    Require(f.Read()==State::Ordinary,"stable missing physical melee component is ordinary");
    Put(me+0x3108,ctrl);
    Require(f.Read()==State::Ordinary,"initialized player component with empty action handle is ordinary");
    Put(ctrl+0x130,Address(f.actionHandle));Put(ctrl+0x138,43u);
    Put(action+0x10e8,self);
    Require(f.Read()==State::Ordinary,"ordinary solo attack and solo dodge retain movement");
    Put(action+0x10f0,self);
    Require(f.Read()==State::Ordinary,"second row alias cannot establish a second actor");
    Put(action+0x10f0,other);
    Require(f.Read()==State::Paired,"independent live attacker and defender rows yield native root ownership");
    Put(action+0x10e8,other);Put(action+0x10f0,self);
    Require(f.Read()==State::Paired,"participant order / peer attacker or defender is symmetric");
    Put(other,Fixture::base+paired::NetCharacterRow);
    Put(other+0xd0,Address(f.npcHandle));Put(other+0xd8,39u);
    Require(f.Read()==State::Paired,"a live enrolled NetCharacter also owns partnered movement");
    Put(other,Fixture::base+0x100);
    Require(f.Read()==State::Unverified,"foreign participant type cannot authorize movement");
    Put(other,Fixture::base+paired::CharacterRow);
    Put(other+0x10,action+0x10);
    Require(f.Read()==State::Unverified,"participant transferred to another action refuses placement");
    Put(other+0x10,action);
    Put(Address(f.npc)+0x94,40u);
    Require(f.Read()==State::Ordinary,"unresolved stale opponent handle does not own physical placement");
    Put(Address(f.npc)+0x94,39u);Put(other+0x40,std::uint64_t{1});
    Require(f.Read()==State::Unverified,"mismatched physical actor identity is unproven");
    Put(other+0x40,std::uint64_t{57});Put(action+0x10f0,std::uintptr_t{});
    Require(f.Read()==State::Ordinary,"action that does not contain this physical actor releases the native hold");
    Put(action+0x10f0,self);Put(action+0x94,44u);
    Require(f.Read()==State::Ordinary,"recycled action process is outside the current native action");
    Put(ctrl,std::uintptr_t{0x10000});
    Require(f.Read()==State::Unverified,"foreign controller cannot authorize ordinary placement");
    Put(ctrl,Fixture::base+paired::ControllerTable);Put(ctrl+0x118,Address(f.npc));
    Require(f.Read()==State::Unverified,"stale controller owner rejected");
    Require(!paired::Verify(0),"paired ownership fails preflight without retail image");
}
} // namespace tw_player_paired_tests
