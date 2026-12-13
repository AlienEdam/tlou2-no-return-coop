#pragma once
#include "player_free_swing.hpp"

namespace infected_native_draw_tests {
using namespace contextual_dodge_motion_tests;
namespace draw=standalone::infected_melee_draw;
namespace pd=standalone::player_dodge;
namespace ea=standalone::enemy_animation;
namespace commands=standalone::r97_commands;
namespace guard=standalone::r20_off_guard;

inline void RunCase(unsigned seat,bool finisher){
    Fixture f;NativeLease session(f,false);
    auto guest=session.link;guest.host=false;
    const Id scope=f.scope+100+seat*2+finisher;
    standalone::enemies::scopeVersion=scope;
    const Id name=nr_runner::Sid(finisher?"meatshield-abby-pistol-whip-finisher":"infected-hr-head-front-c");
    const Id id=31386,peer=31408;
    const auto commitPage=[&](std::uintptr_t at){
        Require(VirtualAlloc(reinterpret_cast<void*>(at&~std::uintptr_t{4095}),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,
                "NPC controller fixture page");
    };
    const auto vtable=f.image.base+guard::InfectedTable,controllerTable=f.image.base+draw::ControllerTable;
    for(auto at:{vtable+guard::OffGuardSlot,vtable+0xe90,controllerTable+0xe8})commitPage(at);
    Put(vtable+guard::OffGuardSlot,f.image.base+guard::OffGuardRva);
    Put(vtable+0xe90,f.image.base+draw::InfectedGetter);
    Put(controllerTable+0xe8,f.image.base+draw::ActionGetter);
    alignas(16) std::array<std::byte,0x1be0> infected{};
    alignas(16) std::array<std::byte,0x40> agent{},data{},controller{};
    const auto body=Address(infected),action=Address(f.action);
    f.enemySlot[1]=body;
    Put(body,vtable);Put(body+0x80,f.enemyHandle.slot);Put(body+0x94,enemyGeneration);Put(body+0xc0,id);
    Put(body+0x1bc8,Address(agent));Put(Address(agent)+8,Address(data));Put(Address(data)+0x28,Address(controller));
    Put(Address(controller),controllerTable);
    const auto player=seat?f.actor:Address(f.physical.object);
    Put(player+0xc0,Id{701});
    const auto playerIdentity=standalone::guest_combat::Identify(player);
    pd::Pair pair{{guest.run,guest.encounter,1,standalone::runner_swing::Spawner,id,0},peer,playerIdentity,{f.enemyHandle,id},player,body};
    f.SetAction(name,rootLineage);
    const mem::Handle process{Address(f.actionSlot),actionGeneration};
    Put(action+0x80,process.slot);Put(action+0x1108,finisher?playerIdentity.handle:mem::Handle{});
    Put(action+0x1118,f.enemyHandle);
    const auto nativeAction=f.proof.action;
    pd::Move move{};move.episode=77;move.name=name;move.witnessedPair=true;move.hostId=peer;move.guestId=id;
    move.spawner=pair.enemy.spawner;move.ordinal=pair.enemy.occurrence;
    const ea::Map map{body,id,91,pair.enemy.spawner,scope,enemyGeneration,pair.enemy.occurrence,peer,f.enemyHandle.slot};
    const standalone::r97_roots::Key key{scope,map.spawner,map.occurrence};
    const auto check=[&]{return draw::Owns(key,body,id,peer,enemyGeneration,false);};
    auto wrong=move;wrong.guestId++;
    pd::NoteNativeVictim(guest,scope,seat,pair,wrong,nativeAction);
    Put(Address(controller)+0x18,process);Require(!check(),"wrong signed target cannot claim a native victim");
    auto host=guest;host.host=true;
    pd::NoteNativeVictim(host,scope,seat,pair,move,nativeAction);
    Require(!check(),"host reverse phase is independent");
    auto hostMove=move;std::swap(hostMove.hostId,hostMove.guestId);
    const auto verifyFrame=[&](bool localHost){
        const auto before=pd::playerMeleeJournal.Json();
        draw::Evaluated(key,body,id,peer,enemyGeneration,localHost);
        const auto after=pd::playerMeleeJournal.Json();
        Require(before!=after&&after.find(seat?"copy-infected-action-evaluated":"owner-infected-action-evaluated")!=std::string::npos,
                "first evaluated frame identifies the actual owner or observer stage");
        draw::Evaluated(key,body,id,peer,enemyGeneration,localHost);
        Require(after==pd::playerMeleeJournal.Json(),"repeated body evaluation contributes one first-frame observation");
    };
    pd::NoteNativeVictim(host,scope,seat,pair,hostMove,nativeAction);
    verifyFrame(true);
    Require(!check(),"host observation grants no guest pose override");
    Put(Address(controller)+0x18,mem::Handle{});
    pd::NoteNativeVictim(guest,scope,seat,pair,move,nativeAction);
    Require(!check(),"accepted descriptor alone cannot own a frame");
    Put(Address(controller)+0x18,process);
    verifyFrame(false);
    Require(check()&&!draw::Owns(key,body,id,peer+1,enemyGeneration,false)&&
            !draw::Owns({scope+1,map.spawner,map.occurrence},body,id,peer,enemyGeneration,false)&&
            !draw::Owns({scope,map.spawner,std::uint16_t(map.occurrence+1)},body,id,peer,enemyGeneration,false)&&
            !draw::Owns(key,body,id,peer,enemyGeneration+1,false),
            "only the scoped bound victim and selected action own the draw");
    const auto previous=commands::nativeVictimPose.exchange(draw::Owns);
    unsigned writes{};
    const auto core=[&]{return ea::CommitGuestCore(map,[&]{++writes;return true;});};
    Require(!core()&&!writes,"late host skeleton cannot overwrite an attached native action");
    Put(action+0x94,actionGeneration+1);
    Require(!check(),"reused native allocation is a new action");
    Put(action+0x94,actionGeneration);Put(action+0x1118,playerIdentity.handle);
    Require(!check(),"action selected another defender");
    Put(action+0x1118,f.enemyHandle);Put(Address(controller)+0x18,mem::Handle{});
    Require(!check()&&core()&&writes==1,"controller release gives the next eligible skeleton back immediately");
    Put(Address(controller)+0x18,process);Put(Address(f.resource)+0x58,18u);
    Require(!check(),"resource revision change is not the same pose");
    Put(Address(f.resource)+0x58,17u);Put(Address(controller),std::uintptr_t{});
    Require(!check(),"other NPC controllers stay native to their usual path");
    std::uint8_t used=1;Require(mem::Read(action+0x32,used)&&!used,"animation worker did not mark the game process used");
    commands::nativeVictimPose=previous;
}
inline void Run(){
    for(unsigned seat:{0u,1u})for(bool finisher:{false,true})RunCase(seat,finisher);
    std::puts("PASS r115 attached infected flinches and finishers on both guest seats");
}
}
