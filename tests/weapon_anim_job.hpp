#pragma once
#include "displayed_handoff.hpp"

// r217 (GOAL 59): r216 crashed P2's game when a pistol's animation job reached the
// melee-controller getter at vtable +0xe90. Weapon classes keep data (0x200) or an
// unrelated method there. Only a known character getter may run.
namespace r217_tests {
inline constexpr char Marker[]="PASS r217 the melee getter runs only on characters, never on weapon animation jobs";
inline int calls{};
inline std::uintptr_t __fastcall Getter(std::uintptr_t){++calls;return 0x5150;}
struct Body{
    alignas(16) std::array<std::uint8_t,0x200> bytes{};
    std::array<std::uintptr_t,2> entry{};
    std::uintptr_t Address()const{return reinterpret_cast<std::uintptr_t>(bytes.data());}
    void Init(std::uint64_t id,std::uintptr_t table){
        entry[1]=Address();
        const auto slot=reinterpret_cast<std::uintptr_t>(entry.data());const std::uint32_t generation=5;
        std::memcpy(bytes.data(),&table,8);std::memcpy(bytes.data()+0x80,&slot,8);
        std::memcpy(bytes.data()+0x94,&generation,4);std::memcpy(bytes.data()+0xc0,&id,8);
    }
};
inline void Run(){
    namespace mg=standalone::melee_getter;
    namespace vr=standalone::victim_roots;
    constexpr std::uintptr_t game=0x140000000;
    Check(mg::Known(game,game+0x4d1c90)&&mg::Known(game,game+0xec5d40),"r217 NPC and player melee getters are known");
    Check(!mg::Known(game,0x200)&&!mg::Known(game,game+0x1182310)&&!mg::Known(game,0),"r217 weapon slot values are not melee getters");

    std::array<std::uintptr_t,0xe98/8> weapon{},character{};
    weapon[0xe90/8]=0x200;
    character[0xe90/8]=reinterpret_cast<std::uintptr_t>(&Getter);
    auto w=std::make_unique<Body>(),c=std::make_unique<Body>();
    w->Init(9001,reinterpret_cast<std::uintptr_t>(weapon.data()));
    c->Init(9002,reinterpret_cast<std::uintptr_t>(character.data()));
    const auto weaponActor=standalone::guest_combat::Identify(w->Address());
    const auto characterActor=standalone::guest_combat::Identify(c->Address());
    Check(weaponActor.id==9001&&weaponActor.Matches(w->Address()),"r217 a weapon matches its own handle, so identity proves no character");
    Check(standalone::enemy_animation::Family(w->Address())==0,"r217 a weapon animation job is no character family");

    calls=0;mg::testGetter=0;
    const auto before=mg::refused.load();
    std::uintptr_t instance=1;
    Check(!vr::ReadCurrentInstance(weaponActor,w->Address(),instance)&&calls==0&&mg::refused.load()==before+1,
          "r217 the weapon slot value 0x200 is refused before any call");
    weapon[0xe90/8]=reinterpret_cast<std::uintptr_t>(&Getter);
    Check(!vr::ReadCurrentInstance(weaponActor,w->Address(),instance)&&calls==0&&mg::refused.load()==before+2,
          "r217 an unrelated method in the weapon slot is refused before any call");

    mg::testGetter=reinterpret_cast<std::uintptr_t>(&Getter);
    instance=0;
    Check(vr::ReadCurrentInstance(characterActor,c->Address(),instance)&&instance==0x5150&&calls==1&&mg::refused.load()==before+2,
          "r217 a character's known getter still runs");
    mg::testGetter=0;
    std::cout<<Marker<<'\n';
}
}
