#pragma once
#include "src/stunned_runner_prompt.hpp"
#include "tests_r21_enemy_evaluation.hpp"

namespace stunned_runner_prompt_tests {
namespace g=standalone::stunned_runner_prompt;
namespace f=r21_enemy_evaluation_fixture;
namespace off=standalone::r20_off_guard;
using g::Id;
extern "C" int NrTestStunnedPrompt(std::uintptr_t,std::uintptr_t,Id,Id);
extern "C" void NrTestStunnedPromptStock();
extern "C" void NrTestStunnedPromptSkip();
inline nr_enemy::View row{};
inline bool remap{};
inline unsigned reads{};
inline bool __fastcall FixtureCheck(std::uintptr_t controller,std::uintptr_t target,Id grab,Id strike){
    return g::Guard(controller,target,grab,strike,[](Id id){
        auto current=row;++reads;
        if(id!=row.key.id)return nr_enemy::View{};
        if(remap&&reads==2)++current.peerId;
        SetLastError(913);
        return current;
    });
}
inline void Exercise(f::State& actors){
    const auto base=g::mem::game;
    const auto slot=base+off::InfectedTable+off::OffGuardSlot;
    Check(VirtualAlloc(reinterpret_cast<void*>(slot&~std::uintptr_t{4095}),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,
          "fixture supplies the stock infected predicate slot");
    f::Store(slot,base+off::OffGuardRva);
    const auto oldCheck=g::NrStunnedPromptCheck;const auto oldStock=g::NrStunnedPromptStock;const auto oldSkip=g::NrStunnedPromptSkip;
    g::NrStunnedPromptCheck=&FixtureCheck;
    g::NrStunnedPromptStock=reinterpret_cast<void*>(&NrTestStunnedPromptStock);
    g::NrStunnedPromptSkip=reinterpret_cast<void*>(&NrTestStunnedPromptSkip);
    alignas(16) std::array<std::uint8_t,0x15c0> remote{},physical{};
    const auto ctrl=reinterpret_cast<std::uintptr_t>(remote.data()),local=reinterpret_cast<std::uintptr_t>(physical.data());
    const auto enemy=actors.npc.address;
    std::uintptr_t npcType{},remoteController{},hostController{};
    Check(g::mem::Read(enemy,npcType)&&g::mem::Read(actors.partner.address+0x3108,remoteController)&&
          g::mem::Read(actors.host.address+0x3108,hostController),"fixture saves both controllers and the original target type");
    const auto type=base+standalone::tw_player_paired::ControllerTable;
    f::Store(ctrl,type);f::Store(local,type);f::Store(enemy,base+off::InfectedTable);
    f::Store(ctrl+0x118,actors.partner.address);f::Store(local+0x118,actors.host.address);
    f::Store(actors.partner.address+0x3108,ctrl);f::Store(actors.host.address+0x3108,local);
    f::Store(ctrl+0x1530,actors.npc.Target());f::Store(local+0x1530,actors.npc.Target());
    const bool practice=native_join::practiceProfile;native_join::practiceProfile=false;
    row={};row.key={2,5,4,standalone::runner_swing::Spawner,actors.npc.id,2};row.peerId=77;
    row.paired=row.alive=row.peerAlive=true;row.health=6;
    const auto ask=[&](std::uintptr_t which,std::uintptr_t target,Id grab,Id strike,bool partner,std::uint16_t pending=0x101){
        f::Store(which+0x15a3,pending);reads=0;
        const auto skipped=g::skipped.load(),dropped=g::discarded.load();
        SetLastError(512);
        const auto result=NrTestStunnedPrompt(which,target,grab,strike);
        const auto error=GetLastError();
        std::uint16_t after{};
        Check(result==(partner?2:1)&&error==512&&g::mem::Read(which+0x15a3,after)&&after==(partner?0:pending),
              "the actual register adapter selects the exact stock or quiet tail and preserves the input owner");
        const unsigned count=partner?(unsigned((pending&255)!=0)+unsigned((pending>>8)!=0)):0;
        Check(g::skipped.load()==skipped+unsigned(partner)&&g::discarded.load()==dropped+count,
              "journal reports only verified partner choices and queued inputs");
    };
    const auto dual=[&](bool skip){ask(ctrl,enemy,g::GrabLabel,g::StrikeLabel,skip);};
    const auto savedHost=standalone::guest_combat::activeHost.load(),savedGuest=standalone::guest_combat::activeGuest.load();
    for(bool host:{true,false}){
        standalone::guest_combat::activeHost=host;standalone::guest_combat::activeGuest=!host;
        ask(local,enemy,g::GrabLabel,g::StrikeLabel,false);
        dual(true);
        ask(ctrl,enemy,g::GrabLabel,g::StrikeLabel,true,0);
        ask(ctrl,enemy,g::GrabLabel,g::StrikeLabel,true,0x100);
        ask(local,enemy,g::GrabLabel,g::StrikeLabel,false);
    }
    standalone::guest_combat::activeHost=savedHost;standalone::guest_combat::activeGuest=savedGuest;
    ask(ctrl,enemy,g::GrabLabel,0,false);ask(ctrl,enemy,0,g::StrikeLabel,false);
    ask(ctrl,enemy,g::StrikeLabel,g::GrabLabel,false);
    ask(ctrl,actors.host.address,g::GrabLabel,g::StrikeLabel,false);
    auto stale=actors.npc.Target();++stale.generation;f::Store(ctrl+0x1530,stale);dual(false);
    f::Store(ctrl+0x1530,actors.npc.Target());f::Store(enemy,type);dual(false);f::Store(enemy,base+off::InfectedTable);
    f::Store(actors.partner.address+0x3108,local);dual(false);f::Store(actors.partner.address+0x3108,ctrl);
    ++row.key.spawner;dual(false);--row.key.spawner;
    row.friendly=true;dual(false);row.friendly=false;row.alive=false;dual(false);row.alive=true;
    row.paired=false;dual(false);row.paired=true;remap=true;dual(false);remap=false;
    native_join::practiceProfile=true;dual(false);native_join::practiceProfile=practice;
    f::Store(enemy,npcType);f::Store(actors.partner.address+0x3108,remoteController);f::Store(actors.host.address+0x3108,hostController);
    g::NrStunnedPromptCheck=oldCheck;g::NrStunnedPromptStock=oldStock;g::NrStunnedPromptSkip=oldSkip;
}
inline void Run(){
    f::NativeBoundary(&Exercise);
    std::puts("PASS r177 stunned runner grab and strike HUD and input follow the requesting player");
}
}
