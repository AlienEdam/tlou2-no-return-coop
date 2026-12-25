#pragma once
#include "../src/partner_grab_prompt.hpp"
#include "enemy_evaluation.hpp"

namespace partner_grab_prompt_tests {
namespace g=standalone::partner_grab_prompt;
namespace f=r21_enemy_evaluation_fixture;
using g::Id;
struct Image {
    alignas(16) std::array<unsigned char,0x1620> action{};
    alignas(16) std::array<unsigned char,0x190> def{};
    std::array<Id,15> owner{};
    std::array<Id,2> list{},hudFn{};
    std::array<Id,7> constants{};
    std::array<std::array<Id,7>,85> rows{};
    Id info{g::Mash};
    std::array<g::mem::Handle,4> roles{};
    std::uintptr_t Action(){return reinterpret_cast<std::uintptr_t>(action.data());}
    std::uintptr_t Def(){return reinterpret_cast<std::uintptr_t>(def.data());}
    std::uintptr_t Row(unsigned i){return reinterpret_cast<std::uintptr_t>(rows[i].data());}
    void SetRoles(){f::Store(Action()+0x1108,roles);}
    void Populate(const g::Layout& l){
        const auto a=Action(),d=Def();f::Store(a+0x94,23u);f::Store(a+0xe90,d);
        f::Store(a+0xe98,reinterpret_cast<Id>(owner.data()));f::Store(a+0xea0,Id{1});
        f::Store(a+0xeb0,8u);owner[0x58/8]=8;f::Store(d,l.move);f::Store(d+8,g::InfectedModule);f::Store(d+16,g::GrabType);
        f::Store(d+0x188,reinterpret_cast<Id>(&info));f::Store(d+0xb0,reinterpret_cast<Id>(list.data()));
        f::Store(d+0x98,Id{0x18000});list={l.count,Row(0)};rows={};
        hudFn[1]=reinterpret_cast<Id>(constants.data());constants[5]=l.move;constants[6]=g::Mash;
        rows[l.hud][0]=reinterpret_cast<Id>(hudFn.data());
        rows[l.hud][2]=rows[l.hud-2][2]=0x3c;rows[l.escape][2]=rows[l.escape+1][2]=0x6d;
        rows[l.begin][2]=0x5f;rows[l.begin+1][2]=rows[l.begin+3][2]=0x60;
        rows[l.begin+2][2]=rows[l.begin+4][2]=0x61;rows[l.begin+7][2]=0x62;
        SetRoles();
    }
};
inline unsigned calls{};
inline std::uintptr_t expectedAction{},expectedEntry{},currentPlayer{},resetResult{},secondReset{};
inline bool __fastcall Stock(std::uintptr_t action,int index,std::uintptr_t entry,float frame){
    Check(action==expectedAction&&index==71&&entry==expectedEntry&&frame==0.375f&&GetLastError()==141,
          "unrelated stock event receives the exact original arguments");
    ++calls;SetLastError(247);return true;
}
inline std::uintptr_t __fastcall Current(){SetLastError(515);return currentPlayer;}
inline Id* __fastcall Removal(Id* out,std::uintptr_t,unsigned count,const Id*){
    Check(count==7&&GetLastError()==144,"stock cleanup receives its original call");
    resetResult=g::ResetPlayer();Check(GetLastError()==515,"current player lookup last error survives selection");
    secondReset=g::ResetPlayer();*out=43;SetLastError(248);return out;
}
inline void Exercise(f::State& actors){
    Image data;const auto old=g::stockEligible;const auto oldRemoved=g::stockRemoval;const auto oldCurrent=g::stockCurrent;
    const bool practice=native_join::practiceProfile;native_join::practiceProfile=false;
    const auto net=g::mem::game+0x4082fbb;
    Check(VirtualAlloc(reinterpret_cast<void*>(net&~std::uintptr_t{4095}),4096,MEM_COMMIT,PAGE_READWRITE)!=nullptr,
          "fixture supplies the retail network flag");
    g::stockEligible=&Stock;g::stockRemoval=&Removal;g::stockCurrent=&Current;
    Check(g::removal.Prepare(),"fixture prepares removal scope");
    expectedAction=data.Action();
    const auto ask=[&](std::uintptr_t entry,bool suppressed){
        expectedEntry=entry;const auto prior=calls;SetLastError(141);
        const auto eligible=g::Eligibility(data.Action(),71,entry,0.375f);
        Check(eligible==!suppressed&&calls==prior+(suppressed?0u:1u)&&GetLastError()==(suppressed?141u:247u),
              "only the exact copied event declines before the stock callback and native work");
    };
    for(const auto& l:g::Layouts){
        data.roles={actors.npc.Target(),actors.partner.Target(),{}, {}};data.Populate(l);
        for(auto i:{l.begin,l.begin+1,l.begin+2,l.begin+3,l.begin+4,l.begin+7,l.hud-2,l.hud,l.escape,l.escape+1})
            ask(data.Row(i),true);
        f::Store(net,std::uint8_t{1});ask(data.Row(l.escape),false);ask(data.Row(l.hud),true);f::Store(net,std::uint8_t{0});
        data.rows[l.count-1][2]=0x6d;ask(data.Row(l.count-1),false); // Another authored transition.
        data.rows[0][2]=0x3c;ask(data.Row(0),false);
        data.roles[1]=actors.host.Target();data.SetRoles();ask(data.Row(l.hud),false);ask(data.Row(l.escape),false);
        data.roles[1]=actors.partner.Target();data.roles[2]=actors.host.Target();data.SetRoles();ask(data.Row(l.hud),false);
        data.roles[2]={};data.roles[0]=actors.host.Target();data.SetRoles();ask(data.Row(l.begin),false);
        data.roles[0]=actors.npc.Target();++data.roles[1].generation;data.SetRoles();ask(data.Row(l.hud),false);
        data.roles[1]=actors.partner.Target();data.SetRoles();
        ++data.owner[0x58/8];ask(data.Row(l.hud),false);--data.owner[0x58/8];
        ++data.constants[6];ask(data.Row(l.hud),false);--data.constants[6];
        ++data.list[0];ask(data.Row(l.begin),false);--data.list[0];
        std::array<Id,7> unrelated{};unrelated[2]=0x3c;ask(reinterpret_cast<Id>(unrelated.data()),false);
        native_join::practiceProfile=true;ask(data.Row(l.hud),false);native_join::practiceProfile=false;
        const auto removed=[&](Id selected,Id defender,bool protect){
            const std::array<Id,7> args{actors.npc.id,actors.npc.id,defender,0,0,0,data.Action()};
            Id out{};currentPlayer=selected;SetLastError(144);
            const auto result=g::Removed(&out,0x18000,7,args.data());
            Check(result==&out&&out==43&&GetLastError()==248&&resetResult==(protect?0:selected)&&secondReset==selected,
                  "only the first local-counter reset in the exact partner removal is skipped");
            Check(g::ResetPlayer()==selected&&!g::removal.Any(),"an unrelated physical reset remains available after cleanup");
        };
        removed(actors.host.address,actors.partner.id,true);removed(actors.partner.address,actors.partner.id,false);
        removed(actors.host.address,actors.host.id,false);
    }
    // The holder dies while this PC's player is still mashing.
    {
        namespace sr=standalone::struggle_release;
        std::array<Id,16> health{};const auto component=reinterpret_cast<Id>(health.data());
        Id saved{};g::mem::Read(actors.npc.address+0x610,saved);
        f::Store(actors.npc.address+0x610,component);f::Store(component,g::mem::game+standalone::guest_combat::HealthVtable);
        f::Store(component+0x4c,100);
        const auto leave=[&](Id gone,int hp,Id move,Id defender){
            sr::guard.Clear();const auto before=sr::guard.armed.load();
            data.roles={actors.npc.Target(),defender==actors.host.id?actors.host.Target():actors.partner.Target(),{}, {}};
            auto l=g::Layouts[0];l.move=move;data.Populate(l);f::Store(component+0x40,hp);
            const std::array<Id,7> args{gone,actors.npc.id,defender,0,0,0,data.Action()};
            Id out{};currentPlayer=actors.host.address;SetLastError(144);g::Removed(&out,0x18000,7,args.data());
            return sr::guard.armed.load()-before;
        };
        const auto standing=g::Layouts[0].move;
        Check(leave(actors.npc.id,0,standing,actors.host.id)==1&&sr::guard.Blocks(actors.host.address,GetTickCount64()),
              "a dead holder leaves the held player's last presses unused");
        Check(!leave(actors.npc.id,40,standing,actors.host.id),"getting free from a living enemy keeps melee");
        Check(!leave(actors.host.id,0,standing,actors.host.id),"the player leaving first keeps melee");
        Check(!leave(actors.npc.id,0,standing,actors.partner.id),"the partner's struggle does not block this player");
        Check(!leave(actors.npc.id,0,0xbbf1ea22d682d7d1ULL,actors.host.id),"the stock escape move keeps melee");
        sr::Guard quiet;quiet.Arm(5,1000);
        Check(quiet.Blocks(5,1000)&&quiet.Blocks(5,1599)&&!quiet.Blocks(5,1600)&&!quiet.Blocks(6,1100)&&!quiet.Blocks(0,1100),
              "only that player's presses are unused, for 600 ms");
        sr::guard.Clear();f::Store(actors.npc.address+0x610,saved);
    }
    // Crawler and shambler struggles have other layouts and the same mash icon.
    for(const Id move:{Id{0x68c69550039c704dULL},Id{0x90f3c142ace354a7ULL},Id{0xbb45674a7b532b23ULL}}){
        auto l=g::Layouts[0];l.move=move;l.count=40;l.hud=11;l.begin=3;l.escape=30;
        data.roles={actors.npc.Target(),actors.partner.Target(),{}, {}};data.Populate(l);
        const auto before=g::hiddenOtherHud.load();
        ask(data.Row(l.hud),true);Check(g::hiddenOtherHud==before+1,"a struggle without a listed layout hides its own mash icon");
        ask(data.Row(l.begin),false);ask(data.Row(l.escape),false);
        ++data.constants[6];ask(data.Row(l.hud),false);--data.constants[6];
        ++data.owner[0x58/8];ask(data.Row(l.hud),false);--data.owner[0x58/8];
        data.roles[1]=actors.host.Target();data.SetRoles();ask(data.Row(l.hud),false);
        data.roles[1]=actors.partner.Target();data.roles[2]=actors.host.Target();data.SetRoles();ask(data.Row(l.hud),false);
        data.roles[2]={};data.SetRoles();ask(data.Row(l.hud),true);
    }
    g::removal.Close();g::stockEligible=old;g::stockRemoval=oldRemoved;g::stockCurrent=oldCurrent;native_join::practiceProfile=practice;
}
inline void Run(){
    f::NativeBoundary(&Exercise);
    std::puts("PASS r172 partner grab escape HUD and input isolation on standing, wall and low-cover struggles");
    std::puts("PASS r819 the partner's mash icon is hidden for crawler and shambler struggles");
    std::puts("PASS r820 presses left over from a struggle do not swing after the holder is killed");
}
}
