// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "shared_pause.hpp"
#include "coop_revive_play.hpp"
#include "pin_match.hpp"
#include "lib/join-run/native_address.hpp"
#include <MinHook.h>
#include <intrin.h>

namespace standalone::shared_pause::native {
namespace mem=native_join::native;
using pin_match::Pin;
// FrameState::Update asks the menu root whether the pause menu is open, then
// stops or starts the clocks when its own answer changes.
inline constexpr Pin Question{"pause menu open",0xfed2c0,0xbf,0xd223692b0668bbb6ULL},
    Asked{"frame state pause question",0x39b743,0x6d,0x533da36ac45e8710ULL},
    Decision{"frame state pause decision",0x39befb,0x83,0x0590c2a98ed62e70ULL};
inline constexpr std::uintptr_t Return=0x39b765,Components=0x4250bb0,Stopped=0x29520;
using QuestionFn=bool(__fastcall*)(void*,int);
inline QuestionFn question{};
inline std::uintptr_t image{};
inline bool enabled=true,installed{};
inline std::atomic<Id> blocked{};

inline bool __fastcall Ask(void* root,int slot){
    const bool open=question(root,slot);
    if(reinterpret_cast<std::uintptr_t>(_ReturnAddress())!=image+Return)return open;
    return channel.Stops(open,GetTickCount64());
}
// If the game code differs the stock pause stays.
inline void Install(std::uintptr_t base){
    if(!enabled||installed)return;
    const pin_match::Optional optional;
    for(const auto& p:{Question,Asked,Decision})if(!pin_match::Matches(base,p))return;
    image=base;
    installed=MH_CreateHook(reinterpret_cast<void*>(base+Question.rva),reinterpret_cast<void*>(&Ask),reinterpret_cast<void**>(&question))==MH_OK;
}
// The stock menu relies on the stopped clock to keep the character still. While
// the game runs behind it, only the menu's own commands stay on.
inline void Frame(void* vm){
    if(!installed||!vm||!channel.Mine()||!coop_revive_play::verified)return;
    std::uintptr_t state{};std::uint8_t stopped{1};
    if(!mem::Read(image+Components+8,state)||!state||!mem::Read(state+Stopped,stopped)||stopped)return;
    using coop_revive_play::Sid;
    // Every menu command the game reads. The native takes up to 54 names.
    if(coop_revive_play::Control(vm,coop_revive_play::retail::Commands,{
        Sid("menu-select"),Sid("menu-select-hold"),Sid("menu-select-vc"),Sid("menu-back"),
        Sid("menu-back-vc"),Sid("menu-left"),Sid("menu-left-hold"),Sid("menu-left-vc"),
        Sid("menu-stick-left"),Sid("menu-stick-left-hold"),Sid("menu-right"),Sid("menu-right-hold"),
        Sid("menu-right-vc"),Sid("menu-stick-right"),Sid("menu-stick-right-hold"),Sid("menu-up"),
        Sid("menu-up-hold"),Sid("menu-up-vc"),Sid("menu-stick-up"),Sid("menu-stick-up-hold"),
        Sid("menu-down"),Sid("menu-down-hold"),Sid("menu-down-vc"),Sid("menu-stick-down"),
        Sid("menu-stick-down-hold"),Sid("menu-stick-up-wide"),Sid("menu-stick-up-hold-wide"),Sid("menu-stick-down-wide"),
        Sid("menu-stick-down-hold-wide"),Sid("menu-nav-neg"),Sid("menu-nav-neg-hold"),Sid("menu-nav-pos"),
        Sid("menu-nav-pos-hold"),Sid("menu-default"),Sid("menu-next-tab"),Sid("menu-next-tab-vc"),
        Sid("menu-prev-tab"),Sid("menu-prev-tab-vc"),Sid("menu-inspect"),Sid("menu-inspect-vc"),
        Sid("pause"),Sid("mouse-scroll-forward"),Sid("mouse-scroll-backward")}))++blocked;
}
}
